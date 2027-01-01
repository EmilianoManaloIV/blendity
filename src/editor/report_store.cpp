// SPDX-License-Identifier: GPL-2.0-or-later
#include "report_store.h"
#include "../core/core.h"
#include "../core/diagnostic_events.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <sstream>

namespace bl::reports {
namespace {
std::string path(const std::string &name) {
  return fs::join(diagnostics::directory(), name);
}

bool valid_id(const std::string &id) {
  const size_t sep = id.find('-');
  return sep > 0 && sep < id.size() - 1 && id.size() <= 40 &&
         id.find_first_not_of("0123456789-") == std::string::npos && sep == id.rfind('-');
}

bool read_record(const DirEntry &entry, Record &record) {
  if (entry.is_dir || fs::extension(entry.name) != ".report" || entry.size > 2 * 1024 * 1024) return false;
  record.id = fs::stem(entry.name);
  if (!valid_id(record.id) || fs::exists(path(record.id + ".pending"))) return false;
  std::error_code ec;
  if (std::filesystem::is_symlink(std::filesystem::u8path(path(entry.name)), ec) || ec) return false;
  const std::string header = "Blendity report 1\nSession: " + record.id + "\n";
  if (!fs::read_prefix(path(entry.name), size_t(entry.size), record.text) ||
      record.text.size() != entry.size || record.text.compare(0, header.size(), header) != 0 ||
      record.text.back() != '\n' || record.text.find("\nOutcome: ") == std::string::npos) return false;
  record.timestamp = entry.mtime;
  record.fresh = fs::exists(path(record.id + ".new"));
  record.pinned = fs::exists(path(record.id + ".pin"));
  return true;
}

bool remove_marker(const std::string &name) {
  return !fs::exists(path(name)) || fs::remove_file(path(name));
}
}  // namespace

bool History::pin(Record &record) {
  const std::string name = record.id + ".pin";
  if (!valid_id(record.id)) return false;
  auto claim = diagnostics::claim_history();
  if (!claim || !fs::exists(path(record.id + ".report"))) return false;
  std::error_code ec;
  if (record.pinned ? !std::filesystem::remove(std::filesystem::u8path(path(name)), ec) :
      !std::filesystem::create_directory(std::filesystem::u8path(path(name)), ec)) return false;
  record.pinned = !record.pinned;
  return true;
}

bool History::dismiss(Record &record) {
  if (!valid_id(record.id) || !remove_marker(record.id + ".new")) return false;
  record.fresh = false;
  return true;
}

bool History::erase(const Record &record) {
  if (!valid_id(record.id)) return false;
  auto claim = diagnostics::claim_history();
  if (!claim || (!record.pinned && fs::exists(path(record.id + ".pin"))) ||
      (!record.fresh && fs::exists(path(record.id + ".new"))) ||
      !fs::remove_file(path(record.id + ".report"))) return false;
  std::error_code ec;
  std::filesystem::remove(std::filesystem::u8path(path(record.id + ".pin")), ec);
  return !ec && remove_marker(record.id + ".new");
}

void History::save_limits() {
  failed = !fs::make_dirs(diagnostics::directory()) ||
           !fs::write_file(path("report_limits.cfg"), "1 " + std::to_string(days) + " " + std::to_string(mib));
  if (!failed) load();
}

void History::load() {
  records.clear();
  days = 30;
  mib = 32;
  failed = over_budget = false;
  std::string data;
  if (fs::read_prefix(path("report_limits.cfg"), 64, data)) {
    std::istringstream in(data);
    int version, age, size;
    if (in >> version >> age >> size && version == 1 && age >= 1 && age <= 3650 && size >= 1 && size <= 4096) {
      days = age;
      mib = size;
    }
  }
  auto entries = fs::list(diagnostics::directory());
  std::sort(entries.begin(), entries.end(), [](const DirEntry &a, const DirEntry &b) {
    return a.mtime != b.mtime ? a.mtime > b.mtime : a.name > b.name;
  });
  const auto cutoff = std::time(nullptr) - int64_t(days) * 86400;
  const uint64_t limit = uint64_t(mib) * 1024 * 1024;
  uint64_t used = 0;
  for (const auto &entry : entries) {
    Record record;
    if (!read_record(entry, record)) continue;
    if (record.pinned || record.fresh) used += entry.size;
    records.push_back(std::move(record));
  }
  over_budget = used > limit;
  for (auto it = records.begin(); it != records.end();) {
    if (it->pinned || it->fresh) {
      ++it;
      continue;
    }
    const bool expired = it->timestamp <= cutoff || used + it->text.size() > limit;
    if (expired && !fs::exists(path(it->id + ".pin")) && erase(*it)) {
      it = records.erase(it);
      continue;
    }
    if (expired) failed = true;
    used += it->text.size();
    ++it;
  }
}
std::string redact(const std::string &text) {
  std::string out;
  std::istringstream input(text);
  std::string line;
  bool first = true;
  while (std::getline(input, line)) {
    if (!first) out += '\n';
    first = false;
    std::string lower = line;
    for (char &c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
    bool hide = line.find('\\') != std::string::npos || line.find('@') != std::string::npos ||
                line.find('\0') != std::string::npos;
    for (const char *key : {"password", "passwd", "token", "bearer", "secret", "credential", "api_key",
                            "api key", "apikey", "access key", "private key", "authorization", "cookie",
                            "username", "user:", "user=", "login:", "sessionid", "ghp_", "github_pat_",
                            "sk-", "akia", "eyj", "://", "/home/", "/users/", "/var/", "/tmp/"})
      if (lower.find(key) != std::string::npos) hide = true;
    size_t run = 0;
    for (size_t i = 0; i < line.size(); ++i) {
      const auto c = static_cast<unsigned char>(line[i]);
      if (c == '/' && (!i || std::isspace(static_cast<unsigned char>(line[i - 1])) ||
                       std::string("=:(\"'").find(line[i - 1]) != std::string::npos)) hide = true;
      run = std::isalnum(c) || c == '-' || c == '_' ? run + 1 : 0;
      if (run >= 24) hide = true;
    }
    out += hide ? "[redacted]" : line;
  }
  if (!text.empty() && text.back() == '\n') out += '\n';
  return out;
}
}  // namespace bl::reports
