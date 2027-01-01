// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_migration.h"
#include "../core/core.h"
#include "../core/project_files.h"
#include "../core/project_settings.h"
#include "../scene/migration_scene.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bl::hub {
namespace {
namespace disk = std::filesystem;
using Path = disk::path;
using Inventory = std::map<Path, disk::file_type>;
using Error = std::runtime_error;

void check_local(const Path &path) {
#ifdef _WIN32
  auto attrs = GetFileAttributesW(path.c_str());
  if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
    throw Error("Resolve linked or unavailable files first. " + path.u8string());
#endif
  const auto s = disk::symlink_status(path);
  if (!disk::is_directory(s) && !disk::is_regular_file(s))
    throw Error("Unsupported linked or special file. " + path.u8string());
}

Inventory inventory(const Path &root) {
  check_local(root);
  Inventory files;
  for (const auto &item : disk::recursive_directory_iterator(root)) {
    check_local(item.path());
    files.emplace(item.path().lexically_relative(root), item.symlink_status().type());
  }
  return files;
}

void compare(const Path &a, const Path &b) {
  std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
  std::vector<char> left(65536), right(left.size());
  while (x && y) {
    x.read(left.data(), left.size());
    y.read(right.data(), right.size());
    if (x.gcount() != y.gcount() || !std::equal(left.begin(), left.begin() + x.gcount(), right.begin()))
      throw Error("File changed during migration. " + a.u8string());
  }
  if (!x.eof() || !y.eof() || x.bad() || y.bad()) throw Error("Cannot verify " + a.u8string());
}

void copy_verified(const Path &from, const Path &to, const Inventory &files) {
  if (!disk::create_directory(to)) throw Error("Migration folder already in use.");
  for (const auto &[rel, kind] : files) {
    check_local(from / rel);
    if (kind == disk::file_type::directory) disk::create_directory(to / rel);
    else disk::copy_file(from / rel, to / rel);
  }
  if (inventory(from) != files || inventory(to) != files) throw Error("Project contents changed during copy.");
  for (const auto &[rel, kind] : files)
    if (kind == disk::file_type::regular) compare(from / rel, to / rel);
}

Path reserve(const Path &source) {
  for (int n = 1; n <= 999; ++n) {
    auto dir = source;
    dir += " - Migration " + std::to_string(n);
    if (disk::create_directory(dir)) return dir;
  }
  throw Error("Choose another project location.");
}

void choose_editor(const Path &root) {
  project_settings::Store settings, choice;
  const auto folder = root.u8string();
  const auto side = root / ".blendity-hub";
  if (!settings.read(folder)) throw Error("Cannot read project settings.");
  std::string bytes;
  if (disk::exists(side) && !project_files::read_artist_settings(side.u8string(), bytes))
    throw Error("Cannot read the Hub version choice.");
  bool ok = false;
  if (!bytes.empty() || settings.save() == settings.legacy_payload()) {
    if (!settings.get("preferred_version").empty()) throw Error("Conflicting version choices.");
    disk::create_directory(side);
    ok = choice.load(bytes) && choice.set("preferred_version", "1.2.7") &&
         project_files::save_artist_settings(side.u8string(), bytes, choice.save());
  } else {
    ok = settings.set("preferred_version", "1.2.7") && settings.write(folder);
  }
  if (!ok) throw Error("Could not set the editor version.");
}

void promote(const Path &from, const Path &to) {
  if (disk::exists(to)) throw Error("Resolve duplicate names first. " + to.filename().u8string());
  disk::rename(from, to);
}

void convert(const Path &root, const std::vector<Path> &scenes) {
  const auto folder = root.u8string();
  const auto dest = root / "Assets" / "Scenes";
  disk::create_directories(dest);
  std::string error;
  auto entry = project_files::entry(folder, &error);
  if (!error.empty()) throw Error("Check the project's startup scene. " + error);
  for (const auto &rel : scenes) {
    auto file = root / rel;
    if (rel.parent_path().empty()) {
      const auto stem = to_lower(rel.stem().u8string());
      if (stem.empty() || stem[0] == '.' || stem == "assets" || stem.back() == '.' || stem.back() == ' ' ||
          stem.find_first_of("/\\:") != stem.npos)
        throw Error("Rename the loose scene first. " + rel.u8string());
      const auto lighting = root / rel.stem();
      const auto target = dest / rel.stem();
      if (disk::exists(target)) throw Error("Lighting folder already exists. " + target.u8string());
      // Other assets may also reference this directory at its original path.
      if (disk::is_directory(lighting)) copy_verified(lighting, target, inventory(lighting));
      promote(file, dest / rel);
      file = dest / rel;
    }
    if (!validate_migration_scene(file.u8string(), error)) throw Error(rel.u8string() + " - " + error);
    if (entry.empty()) entry = file.generic_u8string();
  }
  if (!project_files::remember(folder, entry, error) || project_files::entry(folder) != entry)
    throw Error("Could not set the startup scene. " + error);
  choose_editor(root);
}
}  // namespace

MigrationResult migrate_project(const std::string &absolute_folder) {
  MigrationResult result;
  try {
    const auto input = disk::u8path(absolute_folder);
    if (!input.is_absolute()) throw Error("Select a local project folder.");
    check_local(input);
    const auto source = disk::canonical(input);
    if (source == source.root_path() || !disk::is_directory(source)) throw Error("Select a project folder.");
    const auto files = inventory(source);
    std::vector<Path> scenes;
    for (const auto &[rel, kind] : files) {
      if (kind != disk::file_type::regular || to_lower(rel.extension().u8string()) != ".scene") continue;
      if (rel.parent_path().empty() || *rel.begin() == "Assets") scenes.push_back(rel);
    }
    if (scenes.empty()) throw Error("Choose a folder with Blendity scenes in Assets or the project root.");
    const auto dir = reserve(source);
    const auto backup = dir / "Backup";
    const auto stage = dir / ".converting";
    auto output = dir / source.filename();
    output += " - 1.2.7";
    copy_verified(source, dir / ".backing-up", files);
    disk::rename(dir / ".backing-up", backup);
    result.backup = backup.generic_u8string();
    copy_verified(backup, stage, files);
    convert(stage, scenes);
    promote(stage, output);
    result.project = output.generic_u8string();
  } catch (const std::exception &e) {
    result.error = e.what();
  }
  return result;
}
}  // namespace bl::hub
