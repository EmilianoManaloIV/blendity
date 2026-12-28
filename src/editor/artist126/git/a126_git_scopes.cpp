// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_git_scopes.h"

#include <algorithm>
#include <set>
#include <string_view>

namespace bl::artist126::git {
namespace {

bool inside(const std::string& prefix, const std::string& path) {
  return prefix.empty() || (path.size() > prefix.size() && path[prefix.size()] == '/' &&
                            path.compare(0, prefix.size(), prefix) == 0);
}

bool valid_prefix(const std::string& prefix) {
  if (prefix.empty()) return true;
  if (prefix.find_first_of("\\:") != prefix.npos || prefix.find('\0') != prefix.npos) return false;
  auto dir = std::filesystem::u8path(prefix);
  if (dir.has_root_path() || dir.generic_u8string() != prefix) return false;
  for (const auto& part : dir)
    if (part.empty() || part == "." || part == "..") return false;
  return true;
}

std::string asset_for(const std::string& path) {
  for (const std::string_view suffix : {".meta", ".import"}) {
    if (path.size() > suffix.size() &&
        path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0)
      return path.substr(0, path.size() - suffix.size());
  }
  return path;
}

std::string feature_for(const ScopeRequest& request, const std::string& path) {
  auto specified = request.features.find(path);
  if (specified != request.features.end()) return specified->second;
  auto asset = asset_for(path);
  specified = request.features.find(asset);
  if (specified != request.features.end()) return specified->second;
  auto ext = std::filesystem::u8path(asset).extension().u8string();
  for (auto& c : ext)
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  if (ext == ".mesh" || ext == ".obj" || ext == ".fbx" || ext == ".glb" ||
      ext == ".gltf" || ext == ".blend") return "modeling";
  if (ext == ".mat" || ext == ".mtl" || ext == ".sbsar" || ext == ".png" ||
      ext == ".jpeg" || ext == ".jpg" || ext == ".tga") return "materials";
  if (ext == ".lightmap" || ext == ".ies" || ext == ".hdr" || ext == ".exr") return "lighting";
  return {};
}

void reference_preview(ScopePreview& preview, const ScopeRequest& request) {
  std::set<std::string> visited(preview.selection.paths.begin(), preview.selection.paths.end());
  auto queue = preview.selection.paths;
  for (size_t i = 0; i < queue.size(); ++i) {
    const auto dependencies = request.dependencies.find(queue[i]);
    if (dependencies == request.dependencies.end()) continue;
    for (const auto& dependency : dependencies->second) {
      if (!visited.insert(dependency).second) continue;
      preview.dependencies.push_back(dependency);
      queue.push_back(dependency);
    }
  }
}

}  // namespace

std::optional<Scope> scope_from_setting(std::string_view value) {
  if (value == "all") return Scope::All;
  if (value == "project") return Scope::Project;
  if (value == "feature") return Scope::Feature;
  return std::nullopt;
}

std::string_view scope_setting(Scope scope) {
  switch (scope) {
    case Scope::All: return "all";
    case Scope::Project: return "project";
    case Scope::Feature: return "feature";
  }
  return {};
}

ScopePreview preview_scope(const project_git::Result& status, const ScopeRequest& request) {
  ScopePreview preview;
  preview.selection = select_changes(status, request.excluded);
  if (!preview.selection.error.empty()) return preview;
  if (!valid_prefix(request.project_prefix) ||
      (request.scope == Scope::Feature && request.feature.empty() && !preview.selection.manual)) {
    preview.selection.error = "Choose a repository-relative project directory and commit feature";
    preview.selection.paths.clear();
    return preview;
  }
  for (const auto& path : preview.selection.paths)
    if (!inside(request.project_prefix, path)) preview.outside_project.push_back(path);

  auto& paths = preview.selection.paths;
  if (!preview.selection.manual && request.scope != Scope::All) {
    paths.erase(std::remove_if(paths.begin(), paths.end(), [&](const std::string& path) {
      return !inside(request.project_prefix, path) ||
             (request.scope == Scope::Feature && feature_for(request, path) != request.feature);
    }), paths.end());
  }
  for (const auto& path : paths)
    if (asset_for(path) != path) preview.related_metadata.push_back(path);
  reference_preview(preview, request);
  return preview;
}

}  // namespace bl::artist126::git
