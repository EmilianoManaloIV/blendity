// SPDX-License-Identifier: GPL-2.0-or-later
#include "diagnostic_events.h"
#include "core.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <thread>

namespace bl::diagnostics {
namespace {
using Clock = std::chrono::steady_clock;
struct Entry {
  Clock::time_point when;
  std::string operation;
};
struct History {
  std::mutex mutex;
  std::condition_variable wake;
  std::deque<Entry> entries;
  Limits settings;
  std::string root;
  std::thread writer;
  bool changed = false, stop = false, missed = false;
  bool saving = false;
  unsigned requested = 0, written = 0;
};

History &history() {
  static History state;
  return state;
}

Limits clamp(Limits l) {
  return {std::clamp(l.minutes, 0, 1440), std::clamp(l.count, 0, 1000),
          std::clamp(l.kib, 0, 1024), std::clamp(l.detail, 0, 2)};
}

void load(History &h) {
  const auto root = directory();
  if (root == h.root) return;
  h.root = root;
  h.entries.clear();
  h.settings = {};
  h.saving = h.missed = false;
  std::string text;
  if (!fs::read_prefix(fs::join(root, "events.cfg"), 64, text)) return;
  std::istringstream in(text);
  Limits l;
  if (in >> l.minutes >> l.count >> l.kib >> l.detail) h.settings = clamp(l);
}

void trim(History &h, Clock::time_point now) {
  const auto &l = h.settings;
  if (!l.minutes || !l.count || !l.kib || !l.detail) {
    h.entries.clear();
    h.saving = false;
    return;
  }
  while (!h.entries.empty() && (h.entries.size() > size_t(l.count) ||
          now - h.entries.front().when >= std::chrono::minutes(l.minutes)))
    h.entries.pop_front();
}

std::string snapshot(History &h) {
  trim(h, Clock::now());
  std::string result;
  auto it = h.entries.rbegin();
  while (it != h.entries.rend()) {
    std::string line = it->operation;
    const auto when = it->when;
    int count = 0;
    while (it != h.entries.rend() && it->operation == line) {
      ++count;
      ++it;
    }
    const bool failure = line == "Error" || line == "Warning" || line == "Save failed" ||
                         line == "Smart Combine failed";
    if (count > 1) line += " x" + std::to_string(count);
    if (failure && h.settings.detail == 2 && it != h.entries.rend()) {
      const auto gap = std::chrono::duration_cast<std::chrono::milliseconds>(when - it->when).count();
      line += " after " + std::to_string(gap) + " ms";
    }
    line += "\n";
    if (line.size() + result.size() > size_t(h.settings.kib) * 1024) break;
    result.insert(0, line);
  }
  return result;
}
}  // namespace

std::string directory() {
  const char *prefs = std::getenv("BLENDITY_PREFS_DIR");
  return fs::join(prefs && *prefs ? prefs : fs::join(fs::home_dir(), ".blendity"), "Reports");
}

Limits limits() {
  auto &h = history();
  std::lock_guard<std::mutex> lock(h.mutex);
  load(h);
  return h.settings;
}

void configure(int minutes, int count, int kib, int detail) {
  auto &h = history();
  std::lock_guard<std::mutex> lock(h.mutex);
  load(h);
  const auto l = h.settings = clamp({minutes, count, kib, detail});
  trim(h, Clock::now());
  h.changed = true;
  h.wake.notify_one();
  if (!fs::make_dirs(h.root) || !fs::write_file(fs::join(h.root, "events.cfg"),
          strprintf("%d %d %d %d\n", l.minutes, l.count, l.kib, l.detail))) h.missed = true;
}

bool allowed(const std::string &operation) {
  static const char *const safe[] = {"Save started", "Save completed", "Save failed",
      "Smart Combine", "Smart Combine failed", "Undo", "Redo", "Open scene", "Import",
      "Export", "Edit", "Play", "Stop", "Warning", "Error"};
  return std::find(std::begin(safe), std::end(safe), operation) != std::end(safe);
}

void event(const std::string &operation) {
  if (!allowed(operation)) return;
  auto &h = history();
  std::lock_guard<std::mutex> lock(h.mutex);
  load(h);
  const auto now = Clock::now();
  trim(h, now);
  const auto &l = h.settings;
  if (!l.minutes || !l.count || !l.kib || !l.detail) return;
  if (operation == "Save started") h.saving = true;
  if (operation == "Save failed" || operation == "Save completed") h.saving = false;
  h.entries.push_back({now, operation});
  trim(h, now);
  h.changed = true;
  h.wake.notify_one();
}

std::string recent() {
  auto &h = history();
  std::lock_guard<std::mutex> lock(h.mutex);
  load(h);
  return snapshot(h);
}

bool publish(const std::string &path, const std::string &contents) {
  namespace disk = std::filesystem;
  const auto tmp = disk::u8path(path + ".tmp");
  std::ofstream stream(tmp, std::ios::binary | std::ios::trunc);
  stream.write(contents.data(), (std::streamsize)contents.size());
  stream.close();
  std::error_code ec;
  if (stream) disk::rename(tmp, disk::u8path(path), ec);
  if (stream && !ec) return true;
  disk::remove(tmp, ec);
  return false;
}

void start_writer(const std::string &path, const std::string &build) {
  auto &h = history();
  std::lock_guard<std::mutex> lock(h.mutex);
  load(h);
  h.stop = false;
  h.changed = true;
  h.writer = std::thread([&h, path, build] {
    std::unique_lock<std::mutex> lock(h.mutex);
    std::string previous;
    while (!h.stop) {
      h.wake.wait_for(lock, std::chrono::seconds(1), [&] { return h.changed || h.stop; });
      if (h.stop) break;
      h.changed = false;
      const auto stamp = h.requested;
      std::string bytes = h.saving ? "saving\n" : "idle\n";
      bytes += build;
      if (h.missed) bytes += "missing\n";
      bytes += snapshot(h);
      lock.unlock();
      const bool ok = bytes == previous || publish(path, bytes);
      if (ok) previous = bytes;
      lock.lock();
      if (!ok) h.missed = true;
      h.written = stamp;
      h.wake.notify_all();
      // Coalesce bursts, but let a pending probe flush immediately.
      h.wake.wait_for(lock, std::chrono::milliseconds(40), [&] { return h.stop || h.requested != stamp; });
    }
  });
}

void flush_writer() {
  auto &h = history();
  std::unique_lock<std::mutex> lock(h.mutex);
  if (!h.writer.joinable()) return;
  const auto stamp = ++h.requested;
  h.changed = true;
  h.wake.notify_one();
  // Diagnostics must never block a scene save indefinitely on slow storage.
  h.wake.wait_for(lock, std::chrono::milliseconds(250), [&] { return h.written >= stamp; });
}

void stop_writer() {
  auto &h = history();
  {
    std::lock_guard<std::mutex> lock(h.mutex);
    h.stop = true;
    h.wake.notify_one();
  }
  if (h.writer.joinable()) h.writer.join();
}

}  // namespace bl::diagnostics
