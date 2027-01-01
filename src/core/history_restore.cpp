// SPDX-License-Identifier: GPL-2.0-or-later
#include "history_restore.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace bl {
namespace {

namespace disk = std::filesystem;

bool read_selected(LinkHistory &history, const LinkHistoryEntry &selected, std::string &bytes) {
  return history.read(selected.change, bytes) && LinkHistory::verify(selected, bytes);
}

bool write_verified(const disk::path &path, const std::string &bytes) {
  std::ofstream out(path, std::ios::binary);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  out.close();
  if (!out) return false;

  // Compare every byte without allocating a second mesh-sized buffer.
  std::ifstream in(path, std::ios::binary);
  char block[16384];
  for (size_t offset = 0; offset < bytes.size();) {
    const auto n = std::min(sizeof(block), bytes.size() - offset);
    if (!in.read(block, static_cast<std::streamsize>(n)) ||
        !std::equal(block, block + n, bytes.data() + offset)) return false;
    offset += n;
  }
  return in.peek() == EOF && !in.bad();
}

}  // namespace

bool history_download(LinkHistory &history, const LinkHistoryEntry &selected,
                      const std::string &absolute_new_file) {
  if (absolute_new_file.find('\0') != std::string::npos) return false;
  disk::path target;
  try {
    target = disk::u8path(absolute_new_file);
  } catch (const disk::filesystem_error &) {
    return false;
  }
  if (!target.is_absolute() || !target.has_filename()) return false;
  std::string bytes;
  if (!read_selected(history, selected, bytes)) return false;

  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto staging = target.parent_path() / (".blendity-download-" + std::to_string(stamp));
  const auto file = staging / "snapshot";
  std::error_code ec;
  if (!disk::create_directory(staging, ec)) return false;
  bool installed = false;
  if (write_verified(file, bytes)) {
    // Publish the verified inode only if the artist's destination is still free.
    disk::create_hard_link(file, target, ec);
    installed = !ec;
  }
  disk::remove(file, ec);
  disk::remove(staging, ec);
  return installed;
}

RevisionResult HistoryRestore::apply(LinkHistory &history, const LinkHistoryEntry &selected,
                                     std::uint64_t fresh_revision, RestoreChoice choice,
                                     std::uint64_t geometry_generation, const Prepare &prepare) {
  if (!prepare || !selected.change.revision || fresh_revision <= selected.change.revision ||
      selected.change.content_id.empty() ||
      (choice != RestoreChoice::Review && choice != RestoreChoice::Both &&
       choice != RestoreChoice::EngineOnly)) return RevisionResult::Invalid;

  // Restoring old bytes is a new operation. A different choice at the same
  // revision must conflict even when it would install identical engine bytes.
  const std::string id = "restore/" + std::to_string(static_cast<int>(choice)) + "/" +
                         std::to_string(geometry_generation) + "/" +
                         std::to_string(selected.change.revision) + "/" +
                         std::to_string(selected.bytes) + "/" + selected.sha256 + "/" +
                         selected.change.content_id;
  return journal_.apply({selected.change.stream, fresh_revision, id}, [&](const RecoveryRecord &next) {
    std::string bytes;
    if (!read_selected(history, selected, bytes)) return false;
    auto engine = prepare(RestoreSide::Engine, bytes, next);
    if (!engine) return false;
    std::unique_ptr<PreparedRestore> source;
    if (choice == RestoreChoice::Both) {
      source = prepare(RestoreSide::Source, bytes, next);
      if (!source) return false;
    }

    engine->commit();
    if (source) source->commit();
    held_generation_ = geometry_generation;
    choice_ = choice;
    return true;
  });
}

}  // namespace bl
