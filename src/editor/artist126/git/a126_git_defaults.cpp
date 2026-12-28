// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_git_defaults.h"

#include <algorithm>
#include <string_view>
#include <unordered_set>

namespace bl::artist126::git {
namespace {

bool staged(const project_git::StatusEntry& entry) {
  return entry.index != ' ' && entry.index != '?' && entry.index != '!';
}

bool temporary(std::string_view path, bool automatic) {
  while (!path.empty()) {
    const auto slash = path.find('/');
    std::string component(path.substr(0, slash));
    for (auto& c : component)
      if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (component == ".blendity-recovery" || component == ".blendity-collaboration" ||
        component.find(".blendity-enrollment-") == 0 ||
        component.find(".blendity-export-") == 0 ||
        component.find(".blendity-source-import-") == 0 ||
        (automatic && slash != path.npos && (component == "library" || component == "temp")))
      return true;
    if (slash == path.npos) break;
    path.remove_prefix(slash + 1);
  }
  return false;
}

}  // namespace

Selection select_changes(const project_git::Result& status,
                         const std::vector<std::string>& excluded) {
  Selection result;
  if (!status.ok || !status.has_repository || status.snapshot.empty()) {
    result.error = status.error.empty() ? "Refresh the Git inventory before choosing changes" : status.error;
    return result;
  }
  if (std::any_of(status.entries.begin(), status.entries.end(),
                  [](const project_git::StatusEntry& entry) { return entry.conflicted(); })) {
    result.error = "Resolve conflicts before choosing changes to commit";
    return result;
  }
  result.snapshot = status.snapshot;
  result.manual = std::any_of(status.entries.begin(), status.entries.end(), staged);
  std::unordered_set<std::string> omitted(excluded.begin(), excluded.end());
  if (!result.manual) omitted.insert(status.ignored_paths.begin(), status.ignored_paths.end());
  for (const auto& entry : status.entries) {
    if ((result.manual && !staged(entry)) || entry.index == '!' || entry.working_tree == '!' ||
        temporary(entry.path, !result.manual) || temporary(entry.original_path, !result.manual) ||
        omitted.count(entry.path) || (!entry.original_path.empty() && omitted.count(entry.original_path)))
      continue;
    result.paths.push_back(entry.path);
  }
  return result;
}

}  // namespace bl::artist126::git
