// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/project_git.h"
#include "../scene/git_dependencies.h"
#include <memory>
#include <optional>
#include <set>

namespace bl { struct VersionControlState; }

namespace bl::git_change_panel {

void open_files(VersionControlState &, project_git::Operation operation);
void open_components(VersionControlState &, project_git::Request);
void review_components(VersionControlState &);

struct Row {
  std::string title;
  size_t first, end;  // Empty ranges are read-only review rows.
};

struct Tree {
  std::vector<Row> rows;
  std::vector<bool> checked;
  std::vector<size_t> counts;
  size_t page = 0;

  void toggle(const Row &row);
  std::string caption(const Row &row) const;
  void recount();
};

struct Scene {
  std::string path, snapshot, index, saved;
  std::vector<scene_git_diff::Change> changes;
  std::vector<scene_git_diff::Change> staged;
  std::vector<Row> rows;
};

struct Panel {
  Tree tree;
  project_git::Operation operation = project_git::Operation::Stage;
  const char *action_title() const;
  std::vector<std::string> paths;
  std::shared_ptr<const Scene> scene;
  std::optional<git_dependencies::Review> review;
  size_t dependency_page = 0;
  bool confirming_scene = false;

  void files(const std::vector<project_git::StatusEntry> &entries, const std::string &prefix,
             project_git::Operation action = project_git::Operation::Stage,
             const std::set<std::string> &ignored = {});
  void components(std::shared_ptr<const Scene> source);
  void toggle(const Row &row);
  std::vector<std::string> selected_files() const;
  std::vector<scene_git_diff::Change> selected_changes() const;
};

std::string describe(const scene_git_diff::Change &change);
void group_objects(Scene &scene);

}  // namespace bl::git_change_panel
