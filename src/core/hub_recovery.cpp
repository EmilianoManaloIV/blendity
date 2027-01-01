// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_recovery.h"
#include "core.h"
#include "hub_projects.h"
#include "project_files.h"
#include "../scene/material.h"
#include "../scene/scene.h"
#include <algorithm>
#include <filesystem>
#include <set>
#include <string_view>
#include <utility>

namespace bl::hub_recovery {
namespace {
namespace disk = std::filesystem;
using Path = disk::path;
using Paths = std::set<std::string>;

// Non-project references are reported as unresolved, never used as copy paths.
bool portable(const Path &path) {
  if (path.has_root_path() || path.parent_path().empty() || *path.begin() != "Assets") return false;
  for (const auto &part : path) {
    const auto name = part.u8string();
    if (name.empty() || name.back() == '.' || name.back() == ' ' ||
        name.find_first_of(":\\\r\n") != name.npos || name.find('\0') != name.npos) return false;
  }
  return true;
}

struct References : Reflector {
  Paths paths;
  std::set<Material *> visited;
  void add(std::string path) {
    if (path.empty() || path.compare(0, 10, "generated:") == 0) return;
    std::replace(path.begin(), path.end(), '\\', '/');
    const auto channel = path.find(".ptex#");
    if (channel != path.npos) path.resize(channel + 5);
    paths.insert(path);
  }
  bool all_fields() const override { return true; }
  bool serializing() const override { return true; }
  void field(const char *, float &, float, float, float) override {}
  void field(const char *, int &, int, int) override {}
  void field(const char *, bool &) override {}
  void field(const char *, Vec3 &) override {}
  void color(const char *, Vec3 &) override {}
  void enumeration(const char *, int &, const char *const *, int) override {}
  void text(const char *, std::string &) override {}
  void mesh(const char *, MeshPtr &) override {}
  void texture(const char *, TextureRef &ref) override { add(ref.path); }
  void asset(const char *, std::string &path, const char *, const char *) override { add(path); }
  void material_ref(const char *, std::string &path) override { add(path); }
  void material_list(const char *, std::vector<MaterialPtr> &materials) override {
    for (auto &m : materials) {
      if (!m || !visited.insert(m.get()).second) continue;
      add(m->asset_path);
      m->reflect(*this);
    }
  }
};

bool decode(const std::string &file, const std::string &bytes, Scene &scene, std::string &error) {
  // Use the inspected bytes directly for ordinary scenes. The native file loader
  // handles Zstandard frames when the linked editor supports them.
  if (bytes.compare(0, 4, "\x28\xb5\x2f\xfd") == 0) return load_scene(file, scene, error);
  if (bytes.compare(0, 17, "blendity_scene 1\n") != 0 &&
      bytes.compare(0, 18, "blendity_scene 1\r\n") != 0) return false;
  return load_scene_text(bytes, scene, error);
}

Paths references(Scene &scene) {
  References refs;
  refs.add(scene.sequence);
  scene.environment.reflect(refs);
  scene.render.reflect(refs);
  scene.lighting.reflect(refs);
  scene.for_each([&](GameObject &object) {
    for (auto &component : object.components) component->reflect(refs);
  });
  return refs.paths;
}

bool local_directory(const Path &path) {
  std::error_code ec;
  return disk::is_directory(disk::symlink_status(path, ec)) && disk::canonical(path, ec) == path;
}

bool local_file(const Path &path) {
  std::error_code ec;
  return disk::is_regular_file(disk::symlink_status(path, ec)) && disk::canonical(path, ec) == path;
}

bool available(const Path &root, const std::string &asset) {
  auto relative = disk::u8path(asset);
  return portable(relative) && local_file(root / relative);
}

// The scene holds fallback material values. A saved material can now point to
// different maps, or to another material. Visit each relative path once.
Paths dependencies(const Path &root, const Path &source, Paths assets) {
  std::vector<std::string> queue(assets.begin(), assets.end());
  for (size_t i = 0; i < queue.size(); ++i) {
    const auto &path = queue[i];
    if (to_lower(disk::u8path(path).extension().u8string()) != ".mat") continue;
    const auto &dir = available(root, path) ? root : source;
    if (dir.empty() || !available(dir, path)) continue;
    std::string text;
    Material material;
    if (!fs::read_file((dir / disk::u8path(path)).generic_u8string(), text) ||
        !load_material_text(text, material)) continue;
    References refs;
    material.reflect(refs);
    for (const auto &child : refs.paths)
      if (assets.insert(child).second) queue.push_back(child);
  }
  return assets;
}

std::string original(const Path &root, const Path &scene, const std::string &bytes) {
  const auto entry = project_files::entry(root.generic_u8string());
  for (const auto &file : {disk::u8path(entry), root / "Assets" / "Scenes" / scene.filename(),
                           root / "Assets" / scene.filename(), root / scene.filename()}) {
    std::error_code ec;
    if (file.empty() || !local_file(file) || disk::file_size(file, ec) != bytes.size()) continue;
    std::string contents;
    if (fs::read_file(file.generic_u8string(), contents) && contents == bytes) return file.generic_u8string();
  }
  return {};
}

Match check(const Path &root, const Path &scene, const std::string &bytes, const Paths &assets) {
  Match match;
  match.project = root.generic_u8string();
  match.scene = original(root, scene, bytes);
  for (const auto &asset : dependencies(root, {}, assets))
    (available(root, asset) ? match.found : match.missing).push_back(asset);
  return match;
}

void copy_missing(const Path &source, const Path &target, const std::string &asset) {
  if (!available(source, asset)) return;
  const auto relative = disk::u8path(asset);
  Path parent = target;
  std::error_code ec;
  for (const auto &dir : relative.parent_path()) {
    parent /= dir;
    disk::create_directory(parent, ec);
    if (ec || !local_directory(parent)) return;
  }
  // No overwrite, including a file created since inspection.
  const auto dest = target / relative;
  if (!disk::exists(disk::symlink_status(dest, ec)))
    disk::copy_file(source / relative, dest, disk::copy_options::none, ec);
}

bool valid_manifest(const Path &file) {
  // Match project_files::create and remember. A missing entry scene can still be recovered.
  if (!disk::is_regular_file(disk::symlink_status(file)) || disk::file_size(file) > 4096) return false;
  std::string bytes;
  if (!fs::read_file(file.u8string(), bytes) || bytes.find('\0') != bytes.npos) return false;
  project_files::normalize_manifest_lines(bytes);
  constexpr std::string_view signature = "Blendity Project 1\n";
  if (bytes == signature) return true;
  if (bytes.compare(0, signature.size(), signature) || bytes.back() != '\n') return false;
  const auto relative = bytes.substr(signature.size(), bytes.size() - signature.size() - 1);
  if (relative.rfind("Assets/", 0) || relative.find_first_of(":\\\r\n") != relative.npos) return false;
  const auto path = disk::u8path(relative);
  for (const auto &part : path)
    if (part == "." || part == ".." || part.empty()) return false;
  return to_lower(path.extension().u8string()) == ".scene";
}

Result failed(const std::string &message) {
  Result result;
  result.error = message;
  return result;
}
}  // namespace

bool project_root(const Path &root) {
  const auto assets = root / "Assets";
  if (!disk::is_directory(disk::symlink_status(assets)) || disk::canonical(assets) != root / "Assets") return false;
  const auto file = root / "Blendity.project";
  if (disk::exists(disk::symlink_status(file))) return valid_manifest(file);
  return disk::is_directory(assets / "Scenes") || disk::is_directory(root / "research");
}

Report inspect(const std::string &scene, const std::string &preferences) try {
  Report report;
  const auto file = disk::canonical(disk::u8path(scene));
  report.scene = file.generic_u8string();
  Scene decoded;
  std::string bytes;
  if (to_lower(file.extension().u8string()) != ".scene" || !local_file(file) ||
      !fs::read_file(report.scene, bytes) || !decode(report.scene, bytes, decoded, report.error)) {
    if (report.error.empty()) report.error = "Choose a readable Blendity scene.";
    return report;
  }
  report.fingerprint = fnv1a(bytes.data(), bytes.size());
  auto assets = references(decoded);
  report.assets.assign(assets.begin(), assets.end());
  Paths found, unresolved = assets;
  std::set<Path> roots;
  for (auto dir = file.parent_path(); dir.has_relative_path(); dir = dir.parent_path()) {
    if (!local_directory(dir / "Assets")) continue;
    roots.insert(dir);
    break;
  }
  if (!preferences.empty()) {
    for (const auto &project : hub_projects::list(preferences)) {
      if (!project.available) continue;
      std::error_code ec;
      auto root = disk::canonical(disk::u8path(project.path), ec);
      if (!ec && local_directory(root / "Assets")) roots.insert(root);
    }
  }
  for (const auto &root : roots) {
    auto match = check(root, file, bytes, assets);
    if (match.scene.empty() && match.found.empty()) continue;
    found.insert(match.found.begin(), match.found.end());
    unresolved.insert(match.missing.begin(), match.missing.end());
    report.matches.push_back(std::move(match));
  }
  for (const auto &asset : found) unresolved.erase(asset);
  report.missing.assign(unresolved.begin(), unresolved.end());
  return report;
} catch (const std::exception &e) {
  Report report;
  report.error = e.what();
  return report;
}

Result recover(const Report &report, Action action, const std::string &folder,
               const std::string &source_project) try {
  if (action == Action::Cancel) return {};
  if (action != Action::Locate && action != Action::Import && action != Action::NewProject)
    return failed("Choose a recovery action.");
  if (folder.empty()) return failed("Choose a project folder.");
  if (!report.error.empty() || report.scene.empty()) return failed("Inspect the scene first.");
  const auto file = disk::u8path(report.scene);
  std::string bytes;
  if (!local_file(file) || !fs::read_file(report.scene, bytes) ||
      fnv1a(bytes.data(), bytes.size()) != report.fingerprint)
    return failed("The loose scene changed or moved. Inspect it again.");

  Path source;
  if (action != Action::Locate && !source_project.empty()) {
    source = disk::canonical(disk::u8path(source_project));
    if (!local_directory(source / "Assets")) return failed("Choose an available source project.");
  }
  std::string error;
  if (action == Action::NewProject && !project_files::create(folder, error)) return failed(error);
  const auto root = disk::canonical(disk::u8path(folder));
  if (!project_root(root)) return failed("Choose an existing Blendity project with a valid manifest or legacy layout.");
  Result result;
  result.project = root.generic_u8string();
  if (action == Action::Locate) {
    result.scene = original(root, file, bytes);
    if (result.scene.empty()) result.scene = report.scene;
  } else {
    if (!project_files::reserve_scene(result.project, file.stem().u8string(), result.scene, error))
      return failed(error);
    if (!project_files::replace_scene(result.scene, bytes)) {
      std::error_code ignored;
      disk::remove(disk::u8path(result.scene), ignored);
      return failed("Cannot write the imported scene.");
    }
    if (action == Action::NewProject && !project_files::remember(result.project, result.scene, error))
      return failed(error);
  }
  Paths assets(report.assets.begin(), report.assets.end());
  for (const auto &asset : dependencies(root, source, std::move(assets))) {
    if (available(root, asset)) continue;
    if (!source.empty()) copy_missing(source, root, asset);
    if (!available(root, asset)) result.missing.push_back(asset);
  }
  return result;
} catch (const std::exception &e) {
  return failed(e.what());
}
}  // namespace bl::hub_recovery
