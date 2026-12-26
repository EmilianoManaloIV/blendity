// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_visualgit_changes.h"

#include "../git/a126_git_defaults.h"

#include <array>
#include <utility>

namespace bl::artist126::visualgit {
namespace {

enum Group { Modeling, Materials, Lighting, Scenes, Other };
constexpr std::array<const char *, 5> labels = {"Modeling", "Materials", "Lighting", "Scenes", "Other"};

char ascii_lower(char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

Group asset_group(std::string_view path) {
  const auto slash = path.find_last_of('/');
  const auto filename = slash == path.npos ? path : path.substr(slash + 1);
  const auto dot = filename.find_last_of('.');
  if (dot == filename.npos || dot == 0 || filename.size() - dot > 15) return Other;

  std::string extension(filename.substr(dot));
  for (char &c : extension) c = ascii_lower(c);
  if (extension == ".scene") return Scenes;
  if (extension == ".mesh" || extension == ".obj" || extension == ".fbx" ||
      extension == ".gltf" || extension == ".glb" || extension == ".ply" ||
      extension == ".stl" || extension == ".blend") return Modeling;
  if (extension == ".hdr" || extension == ".exr" || extension == ".ies" ||
      extension == ".lightmap" || extension == ".unity-lighting") return Lighting;

  const auto prefix = filename.substr(0, 16);
  std::string lower_prefix(prefix);
  for (char &c : lower_prefix) c = ascii_lower(c);
  if (lower_prefix.compare(0, 9, "lightmap-") == 0 || lower_prefix.compare(0, 11, "shadowmask-") == 0 ||
      (filename.size() == lower_prefix.size() && lower_prefix == "lightingdata.bin")) return Lighting;

  if (extension == ".sbsar" || extension == ".mat" || extension == ".mtl" || extension == ".ptex" ||
      extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
      extension == ".bmp" || extension == ".tga" || extension == ".dds" ||
      extension == ".psd") return Materials;
  return Other;
}

}  // namespace

Changes changes(const project_git::Result &status, const std::vector<std::string> &excluded,
                git::ScopeRequest scope) {
  scope.excluded.insert(scope.excluded.end(), excluded.begin(), excluded.end());
  if (scope.scope == git::Scope::Feature) {
    // Keep feature membership consistent with the heading, including PNG lightmaps.
    for (const auto &entry : status.entries) {
      const auto group = asset_group(entry.path);
      if (group == Modeling) scope.features.emplace(entry.path, "modeling");
      if (group == Materials) scope.features.emplace(entry.path, "materials");
      if (group == Lighting) scope.features.emplace(entry.path, "lighting");
    }
  }
  auto selection = git::preview_scope(status, scope).selection;
  Changes result{selection.manual, std::move(selection.paths), std::move(selection.error), {}};
  if (!status.ok) return result;

  std::array<std::vector<std::size_t>, labels.size()> groups;
  for (std::size_t i = 0; i < status.entries.size(); ++i) {
    groups[asset_group(status.entries[i].path)].push_back(i);
  }

  result.grouped.reserve(status.entries.size());
  for (const auto &group : groups) {
    result.grouped.insert(result.grouped.end(), group.begin(), group.end());
  }
  return result;
}

std::string group_label(std::string_view path) {
  return labels[asset_group(path)];
}

}  // namespace bl::artist126::visualgit
