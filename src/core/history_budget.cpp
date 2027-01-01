// SPDX-License-Identifier: GPL-2.0-or-later
#include "history_budget.h"
#include "net.h"
#include <filesystem>

#include <algorithm>
#include <charconv>
#include <limits>
#include <vector>

namespace bl {

std::string history_engine_directory(const std::string &project, const std::string &folder) {
  namespace disk = std::filesystem;
  if (folder.find_first_of("\r\n\0", 0, 3) != std::string::npos) return {};
  try {
    const auto source = disk::u8path(project);
    const auto selected = disk::u8path(folder);
    if (!source.is_absolute() || !selected.is_absolute()) return {};
    const auto root = disk::canonical(selected);
    if (root == root.root_path() || !disk::is_directory(root)) return {};
    for (const auto &part : root) {
      auto name = part.u8string();
      for (char &c : name)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
      if (name == "assets" || name == "content") return {};
    }
    const bool unity = disk::is_regular_file(root / "ProjectSettings/ProjectVersion.txt");
    const bool godot = disk::is_regular_file(root / "project.godot");
    int unreal = 0;
    for (const auto &file : disk::directory_iterator(root))
      if (file.path().extension() == ".uproject" && file.is_regular_file()) ++unreal;
    if (int(unity) + int(godot) + unreal != 1) return {};

    // Require an initialized engine cache. Do not manufacture an engine project
    // or follow a redirected cache into unrelated user files.
    const auto cache = root / (unity ? "Library" : godot ? ".godot" : "Saved");
    if (!disk::is_directory(cache) || disk::canonical(cache) != cache) return {};
    const auto id = net::sha256(source.lexically_normal().generic_u8string());
    auto path = cache;
    for (const auto &part : {std::string("Blendity"), std::string("mesh-history"), id}) {
      path /= part;
      const auto status = disk::symlink_status(path);
      if (status.type() == disk::file_type::not_found) continue;
      if (!disk::is_directory(status) || disk::canonical(path) != path) return {};
    }
    return path.u8string();
  } catch (const disk::filesystem_error &) {
    return {};
  }
}

HistoryWrite distribute_history(const project_settings::Store &settings, const ChangeRecord &completed,
                                const std::string &payload, LinkHistory &local,
                                LinkHistory *project, LinkHistory *engine) {
  if (!local.store(completed, payload)) return HistoryWrite::LocalFailed;
  const auto storage = settings.get("history_storage");
  if (storage == "local") return HistoryWrite::Stored;
  auto *copy = storage == "project" ? project : storage == "engine" ? engine : nullptr;
  if (!copy || !copy->store(completed, payload)) return HistoryWrite::CopyFailed;
  // A first store creates the destination. A replay in the local directory also
  // succeeds, so verify directory identity before claiming an independent copy.
  if (!local.distinct_cache(*copy)) return HistoryWrite::CopyFailed;
  return HistoryWrite::Stored;
}

namespace {

struct Blob {
  std::size_t references = 0;
  std::uint64_t bytes = 0;
  bool active = false, frozen = false;
};

struct Inventory {
  std::map<std::string, Blob> blobs;
  std::map<std::string, std::size_t> counts;
  std::vector<const LinkHistoryEntry *> eligible;
  std::uint64_t used = 0, reclaimable = 0;

  bool collect(const std::vector<LinkHistoryEntry> &entries, const HistoryLimits &limits) {
    for (const auto &entry : entries) {
      const auto &change = entry.change;
      const HistoryLimits::Key key{change.stream, change.revision};
      auto &blob = blobs[entry.sha256];
      if (blob.references && blob.bytes != entry.bytes) return false;
      blob.bytes = entry.bytes;
      ++blob.references;
      if (limits.active.count(key)) {
        blob.active = true;
        continue;
      }
      ++counts[change.stream];
      if (limits.frozen.count(key)) blob.frozen = true;
      else eligible.push_back(&entry);
    }
    for (const auto &item : blobs) {
      const auto &blob = item.second;
      if (blob.active) continue;
      if (blob.bytes > std::numeric_limits<std::uint64_t>::max() - used) return false;
      used += blob.bytes;
      if (!blob.frozen) reclaimable += blob.bytes;
    }
    return true;
  }

  void forget(const LinkHistoryEntry &entry) {
    --counts[entry.change.stream];
    if (--blobs[entry.sha256].references == 0) used -= entry.bytes;
  }
};

}  // namespace

HistoryTrim trim_history(LinkHistory &cache, const project_settings::Store &settings,
                         const HistoryLimits &limits, std::uint64_t available_bytes) {
  // filesystem::space reports an unknown measurement as uintmax_t(-1).
  if (available_bytes == std::numeric_limits<std::uint64_t>::max()) return HistoryTrim::Failed;
  const auto value = settings.get("history_budget_bytes");
  std::uint64_t cap = 0;
  const auto end = value.data() + value.size();
  const auto parsed = std::from_chars(value.data(), end, cap);
  if (parsed.ec != std::errc{} || parsed.ptr != end) return HistoryTrim::Failed;

  std::vector<LinkHistoryEntry> entries;
  if (!cache.list(entries)) return HistoryTrim::Failed;
  std::stable_sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) {
    return a.last_used < b.last_used;
  });
  Inventory inventory;
  if (!inventory.collect(entries, limits)) return HistoryTrim::Failed;

  // Include reclaimable bytes so another pass after deletion sees the same capacity.
  constexpr std::uint64_t reserve = 64 * 1024 * 1024;
  const auto room = std::numeric_limits<std::uint64_t>::max() - inventory.reclaimable;
  const auto capacity = std::min(room, available_bytes) + inventory.reclaimable;
  const auto headroom = capacity > reserve ? capacity - reserve : 0;
  const auto pinned = inventory.used - inventory.reclaimable;
  const auto target = cap ? cap : headroom / 10;
  const auto budget = pinned >= target ? target : pinned + std::min(target - pinned, headroom);

  // Satisfy stream limits first so their victims also contribute to global savings.
  for (auto &entry : inventory.eligible) {
    const auto limit = limits.counts.find(entry->change.stream);
    if (limit == limits.counts.end() || inventory.counts[limit->first] <= limit->second) continue;
    if (!cache.erase(entry->change)) return HistoryTrim::Failed;
    inventory.forget(*entry);
    entry = nullptr;
  }
  for (const auto *entry : inventory.eligible) {
    if (inventory.used <= budget) break;
    if (!entry) continue;
    const auto &blob = inventory.blobs.at(entry->sha256);
    if (blob.active || blob.frozen) continue;  // No bytes can be recovered.
    if (!cache.erase(entry->change)) return HistoryTrim::Failed;
    inventory.forget(*entry);
  }
  for (const auto &limit : limits.counts)
    if (inventory.counts[limit.first] > limit.second) return HistoryTrim::Protected;
  return inventory.used > budget ? HistoryTrim::Protected : HistoryTrim::WithinBudget;
}

}  // namespace bl
