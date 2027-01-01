// SPDX-License-Identifier: GPL-2.0-or-later
#include "git_change_panel.h"
#include "../core/git_stage.h"
#include "version_control.h"

#include <algorithm>
#include <map>

namespace bl::git_change_panel {

void Tree::recount() {
  counts.resize(checked.size() + 1);
  counts[0] = 0;
  for (size_t i = 0; i < checked.size(); ++i) counts[i + 1] = counts[i] + checked[i];
}

void Tree::toggle(const Row &row) {
  const bool select = counts[row.end] - counts[row.first] != row.end - row.first;
  std::fill(checked.begin() + row.first, checked.begin() + row.end, select);
  recount();
}

std::string Tree::caption(const Row &row) const {
  if (row.first == row.end) return row.title;
  const auto n = counts[row.end] - counts[row.first];
  return (n == 0 ? "[ ] " : n == row.end - row.first ? "[x] " : "[-] Partial ") + row.title;
}

const char *Panel::action_title() const {
  if (scene) return "Stage reviewed components";
  return operation == project_git::Operation::Unstage ? "Unstage chosen files" : "Stage chosen files";
}

void Panel::files(const std::vector<project_git::StatusEntry> &entries, const std::string &prefix,
                  project_git::Operation action, const std::set<std::string> &ignored) {
  *this = {};
  operation = action;
  const auto folder = prefix.empty() ? "" : prefix + "/";
  for (const auto &entry : entries) {
    if (!project_git::stage_eligible(entry, operation, ignored)) continue;
    if (entry.path.compare(0, folder.size(), folder) == 0) paths.push_back(entry.path);
  }
  if (paths.empty()) return;
  std::sort(paths.begin(), paths.end());
  paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
  tree.rows.push_back({"Project", 0, paths.size()});
  // Each slash-terminated prefix is one contiguous interval in sorted Git paths.
  std::map<std::string, size_t> folders;
  for (size_t i = 0; i < paths.size(); ++i) {
    const auto &path = paths[i];
    for (size_t j = folder.size(); j < path.size(); ++j) {
      if (path[j] != '/') continue;
      const auto entry = folders.emplace(path.substr(0, j + 1), tree.rows.size());
      if (entry.second) tree.rows.push_back({"Folder  " + entry.first->first, i, i + 1});
      else tree.rows[entry.first->second].end = i + 1;
    }
    tree.rows.push_back({"File  " + path, i, i + 1});
  }
  tree.checked.resize(paths.size());
  tree.recount();
}

std::string describe(const scene_git_diff::Change &change) {
  const auto &name = change.after_name.empty() ? change.before_name : change.after_name;
  const auto kind = change.kind == scene_git_diff::Kind::Added ? "Add " :
                    change.kind == scene_git_diff::Kind::Removed ? "Remove " : "Edit ";
  if (change.component == "$scene") return "Scene settings or object order (whole file only)";
  return kind + name + " #" + std::to_string(change.object_id) + " / " +
         (change.component.empty() ? "Object" : change.component == "$transform" ? "Transform" : change.component);
}

void group_objects(Scene &scene) {
  auto &changes = scene.changes;
  std::stable_sort(changes.begin(), changes.end(), [](const auto &a, const auto &b) {
    return a.object_id < b.object_id;
  });
  scene.rows.clear();
  // Only saved edits have checkbox indices. Staged changes share pagination, never selection.
  for (const auto &change : scene.staged)
    scene.rows.push_back({"Staged (read only)  " + describe(change), 0, 0});
  if (!scene.staged.empty() && !changes.empty())
    scene.rows.push_back({"Saved changes available to stage", 0, 0});
  for (size_t i = 0; i < changes.size();) {
    const auto &c = changes[i];
    size_t end = i + 1;
    while (end < changes.size() && changes[end].object_id == c.object_id) ++end;
    const auto &name = c.after_name.empty() ? c.before_name : c.after_name;
    scene.rows.push_back({"Object  " + name + " #" + std::to_string(c.object_id), i, end});
    for (; i < end; ++i) scene.rows.push_back({describe(changes[i]), i, i + 1});
  }
}

void Panel::components(std::shared_ptr<const Scene> source) {
  *this = {};
  scene = std::move(source);
  tree.rows = scene->rows;
  tree.checked.resize(scene->changes.size());
  tree.recount();
}

void Panel::toggle(const Row &row) {
  if (row.first == row.end) return;
  tree.toggle(row);
  review.reset();
  dependency_page = 0;
  confirming_scene = false;
}

std::vector<std::string> Panel::selected_files() const {
  std::vector<std::string> result;
  for (size_t i = 0; i < paths.size(); ++i)
    if (tree.checked[i]) result.push_back(paths[i]);
  return result;
}

std::vector<scene_git_diff::Change> Panel::selected_changes() const {
  std::vector<scene_git_diff::Change> result;
  if (!scene) return result;
  for (size_t i = 0; i < scene->changes.size(); ++i)
    if (tree.checked[i]) result.push_back(scene->changes[i]);
  return result;
}


// Worker completions are applied only to the same reviewed selection.
void open_files(VersionControlState &s, project_git::Operation operation) {
  s.start("Collecting project changes", false,
          [entries = s.entries, ignored = s.ignored_paths, operation,
           prefix = s.commit_scope.project_prefix, snapshot = s.snapshot]
          (const std::atomic<bool> *cancel) {
    auto tree = std::make_shared<Panel>();
    if (!cancel->load()) tree->files(entries, prefix, operation, ignored);
    return [tree, snapshot, prefix](VersionControlState &s) {
      if (s.cancelled.load() || snapshot != s.snapshot || prefix != s.commit_scope.project_prefix) {
        s.notice = "Selection expired. Refresh status and select changes again.";
        return;
      }
      s.changes_panel = std::move(*tree);
      const std::string action = s.changes_panel.operation == project_git::Operation::Unstage ? "unstage" : "stage";
      s.notice = s.changes_panel.paths.empty() ? "No eligible files to " + action + " in this project." :
                 "Choose files to " + action + ". Partial means some children are selected.";
    };
  });
}

void open_components(VersionControlState &s, project_git::Request request) {
  request.paths = {request.path};
  request.staged = false;
  s.start("Comparing saved scene", false, [run = s.git_execute, request](const std::atomic<bool> *cancel) mutable {
    auto source = std::make_shared<Scene>();
    source->path = request.path;
    source->snapshot = request.snapshot;
    auto disk = run(request, cancel);
    request.staged = true;
    auto base = disk.ok && !cancel->load() ? run(request, cancel) : project_git::Result{};
    std::string error = !disk.ok ? disk.error : base.error;
    if (!disk.ok || !base.ok || disk.stale || base.stale || disk.snapshot != request.snapshot || base.snapshot != request.snapshot ||
        !base.local.present || !disk.local.present || !disk.incoming.present || !base.incoming.present ||
        base.local.metadata_only || disk.local.metadata_only || disk.incoming.metadata_only ||
        base.incoming.metadata_only || base.incoming.bytes != disk.local.bytes) {
      if (error.empty()) error = "Missing, oversized or changed scene.";
    } else {
      source->index = std::move(disk.local.bytes);
      source->saved = std::move(disk.incoming.bytes);
      auto diff = scene_git_diff::compare(base.local.bytes, source->index, source->saved);
      error = std::move(diff.error);
      source->changes = std::move(diff.unstaged);
      source->staged = std::move(diff.staged);
      if (error.empty() && source->changes.empty() && source->staged.empty()) error = "No object changes.";
      if (error.empty()) group_objects(*source);
    }
    return [source, error](VersionControlState &s) {
      if (s.cancelled.load() || s.snapshot != source->snapshot || s.selected != source->path) {
        s.notice = "Comparison expired. Refresh status and compare again.";
      } else if (!error.empty()) {
        s.notice = "Refresh or stage the whole file separately. " + error;
      } else {
        s.changes_panel.components(source);
        s.notice = source->changes.empty() ? "Staged changes only. No saved changes to stage." :
                   "Choose saved changes, then review dependencies.";
      }
    };
  });
}

void review_components(VersionControlState &s) {
  auto &view = s.changes_panel;
  view.review.reset();
  s.start("Checking scene dependencies", false,
          [source = view.scene, chosen = view.selected_changes()](const std::atomic<bool> *cancel) {
    auto review = cancel->load() ? git_dependencies::Review{} :
                  git_dependencies::review(source->index, source->saved, chosen);
    return [source, review = std::move(review)](VersionControlState &s) mutable {
      if (s.cancelled.load() || s.changes_panel.scene != source || s.snapshot != source->snapshot) {
        s.notice = "Review expired. Refresh status and choose changes again.";
        return;
      }
      s.notice = review.ready() ? "Ready to stage the reviewed changes." :
                 review.error.empty() ? "Select the required changes and review again." :
                                        "Revise the selection or stage the whole file separately.";
      s.changes_panel.review = std::move(review);
    };
  });
}

}  // namespace bl::git_change_panel
