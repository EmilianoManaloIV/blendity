// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_projects.h"
#include "core.h"
#include "net.h"
#include "project_files.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <utility>

namespace bl::hub_projects {
namespace {
namespace disk = std::filesystem;

bool absolute(const std::string &path) {
  return !path.empty() && path.size() <= 32768 && path.find('\0') == path.npos && disk::u8path(path).is_absolute();
}

std::string directory(const std::string &prefs) {
  if (!absolute(prefs)) return {};
  const auto dir = fs::join(prefs, "project-bookmarks");
  const auto status = disk::symlink_status(disk::u8path(dir));
  return !disk::exists(status) || disk::is_directory(status) ? dir : std::string{};
}

std::string record(const std::string &dir, const std::string &path) {
  return fs::join(dir, net::sha256(path) + ".path");
}

bool valid_id(const std::string &id) {
  return !id.empty() && id.size() <= 512 && id.find_first_of("\r\n\0", 0, 3) == id.npos;
}

bool regular(const std::string &file) {
  return disk::is_regular_file(disk::symlink_status(disk::u8path(file)));
}

bool remove_marker(const std::string &file) {
  const auto status = disk::symlink_status(disk::u8path(file));
  return !disk::exists(status) || (disk::is_regular_file(status) && fs::remove_file(file));
}

// Never truncate an existing marker, even if another editor created it during the refresh.
bool create_marker(const std::string &file, const std::string &value) {
#ifdef _WIN32
  FILE *fp = _wfopen(disk::u8path(file).c_str(), L"wbx");
#else
  FILE *fp = std::fopen(file.c_str(), "wbx");
#endif
  if (!fp) return false;
  const bool written = std::fwrite(value.data(), 1, value.size(), fp) == value.size();
  if (std::fclose(fp) == 0 && written) return true;
  fs::remove_file(file);
  return false;
}

bool available(const std::string &path) {
  return fs::is_dir(fs::join(path, "Assets"));
}

struct Bookmark {
  Project project;
  disk::file_time_type modified;
};

std::optional<Bookmark> read(const std::string &dir, const DirEntry &entry) try {
  if (entry.is_dir || entry.size > 32768 || fs::extension(entry.name) != ".path") return {};
  const auto file = fs::join(dir, entry.name);
  Project row;
  if (!regular(file) || !fs::read_prefix(file, 32769, row.path) || !absolute(row.path) ||
      entry.name != net::sha256(row.path) + ".path") return {};
  row.identity = net::sha256(row.path);
  if (fs::exists(file + ".id") && (!regular(file + ".id") || !fs::read_prefix(file + ".id", 513, row.identity) ||
                                  !valid_id(row.identity))) return {};
  row.pinned = regular(file + ".pin");
  row.opened = entry.mtime;
  return Bookmark{row, disk::last_write_time(disk::u8path(file))};
} catch (const std::exception &) { return {}; }

// Index mutations and exact lookups need only local metadata, even with disconnected shares.
std::vector<Project> records(const std::string &dir) {
  if (dir.empty()) return {};
  std::vector<Bookmark> bookmarks;
  for (const auto &entry : fs::list(dir))
    if (auto row = read(dir, entry)) bookmarks.push_back(*row);
  // DirEntry reports whole seconds. Keep rapid successive opens in file timestamp order.
  std::sort(bookmarks.begin(), bookmarks.end(), [](const Bookmark &a, const Bookmark &b) {
    if (a.project.pinned != b.project.pinned) return a.project.pinned;
    if (a.modified != b.modified) return a.modified > b.modified;
    return a.project.path < b.project.path;
  });
  std::vector<Project> rows;
  for (auto &bookmark : bookmarks) rows.push_back(std::move(bookmark.project));
  return rows;
}

std::string key(const std::string &path) {
  auto p = disk::u8path(path).lexically_normal();
  if (p.has_relative_path() && !p.has_filename()) p = p.parent_path();
#ifdef _WIN32
  return to_lower(p.generic_u8string());
#else
  return p.generic_u8string();
#endif
}

std::optional<Project> lookup(const std::vector<Project> &rows, const std::string &path) {
  if (!absolute(path)) return {};
  const auto wanted = key(path);
  for (const auto &row : rows)
    if (key(row.path) == wanted) return row;
  const auto canonical = key(fs::normalize(path));
  for (const auto &row : rows)
    if (key(row.path) == canonical) return row;
  return {};
}

bool add(const std::string &dir, const std::string &path, const std::string &identity, bool pinned) {
  if (dir.empty() || !absolute(path) || !available(path) || !fs::make_dirs(dir)) return false;
  const auto file = record(dir, path);
  if (fs::exists(file)) return false;
  // Old editor versions forget .path and .pin only. Discard any orphaned metadata.
  if (!remove_marker(file + ".id") || !remove_marker(file + ".pin")) return false;
  if (identity != net::sha256(path) && !create_marker(file + ".id", identity)) return false;
  if (pinned && !create_marker(file + ".pin", "1")) return false;
  return project_files::remember_bookmark(file, path);
}

bool erase(const std::string &dir, const Project &row) {
  const auto file = record(dir, row.path);
  if (!fs::remove_file(file)) return false;
  return remove_marker(file + ".pin") && remove_marker(file + ".id");
}
}  // namespace

std::string preferences() {
  if (const char *dir = std::getenv("BLENDITY_PREFS_DIR")) return fs::normalize(dir);
  return fs::join(fs::home_dir(), ".blendity");
}

std::vector<Project> list(const std::string &prefs, const std::string &query) try {
  const auto needle = to_lower(query);
  std::vector<Project> result;
  for (auto &row : records(directory(prefs))) {
    if (to_lower(row.path).find(needle) == std::string::npos &&
        to_lower(row.identity).find(needle) == std::string::npos) continue;
    row.available = available(row.path);
    result.push_back(row);
  }

  return result;
} catch (const std::exception &) { return {}; }

std::optional<Project> find_path(const std::string &prefs, const std::string &path) try {
  auto row = lookup(records(directory(prefs)), path);
  if (row) row->available = available(row->path);
  return row;
} catch (const std::exception &) { return {}; }

std::optional<Project> find_identity(const std::string &prefs, const std::string &identity) try {
  std::optional<Project> result;
  for (const auto &row : records(directory(prefs))) {
    if (row.identity != identity) continue;
    if (result) return {};
    result = row;
  }
  if (result) result->available = available(result->path);
  return result;
} catch (const std::exception &) { return {}; }

bool remember(const std::string &prefs, const std::string &path, const std::string &identity) try {
  if (!absolute(path) || (!identity.empty() && !valid_id(identity))) return false;
  const auto dir = directory(prefs);
  const auto rows = records(dir);
  if (auto row = lookup(rows, path)) {
    if ((!identity.empty() && identity != row->identity) || !available(row->path)) return false;
    return project_files::remember_bookmark(record(dir, row->path), row->path);
  }
  const auto root = fs::normalize(path);
  auto id = identity.empty() ? net::sha256(root) : identity;
  // A new project may occupy the previous location of a relocated bookmark.
  auto taken = [&] { return std::any_of(rows.begin(), rows.end(), [&](const Project &row) { return row.identity == id; }); };
  if (!identity.empty() && taken()) return false;
  while (taken()) id = net::sha256(id);
  return add(dir, root, id, false);
} catch (const std::exception &) { return false; }

bool pin(const std::string &prefs, const std::string &path, bool pinned) try {
  const auto dir = directory(prefs);
  const auto row = lookup(records(dir), path);
  if (!row) return false;
  const auto marker = record(dir, row->path) + ".pin";
  return pinned ? regular(marker) || create_marker(marker, "1") : remove_marker(marker);
} catch (const std::exception &) { return false; }

bool relocate(const std::string &prefs, const std::string &old_path, const std::string &new_path) try {
  if (!absolute(new_path)) return false;
  const auto dir = directory(prefs);
  const auto rows = records(dir);
  const auto row = lookup(rows, old_path);
  if (!row) return false;
  // A damaged identity sidecar can make an otherwise valid path ambiguous.
  if (std::count_if(rows.begin(), rows.end(), [&](const Project &p) { return p.identity == row->identity; }) != 1)
    return false;
  if (auto existing = lookup(rows, new_path)) return existing->path == row->path && available(row->path);
  const auto root = fs::normalize(new_path);
  if (!add(dir, root, row->identity, row->pinned)) return false;
  if (erase(dir, *row)) return true;
  // If the old record was locked, avoid leaving two live bookmarks with the same identity.
  if (regular(record(dir, row->path))) erase(dir, Project{root, row->identity});
  return false;
} catch (const std::exception &) { return false; }

bool forget(const std::string &prefs, const std::string &path) try {
  const auto dir = directory(prefs);
  const auto row = lookup(records(dir), path);
  return row && erase(dir, *row);
} catch (const std::exception &) { return false; }
}  // namespace bl::hub_projects
