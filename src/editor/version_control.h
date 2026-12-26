// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/project_git.h"
#include "artist126/visualgit/a126_visualgit_panel.h"
#include "../core/project_github.h"

#include "artist126/visualgit/a126_visualgit_changes.h"

#include <future>
#include <unordered_set>
#include <memory>

namespace bl {

struct VersionControlGithubState;

struct VersionControlState {
  using Apply = std::function<void(VersionControlState &)>;
  using Work = std::function<Apply(const std::atomic<bool> *)>;
  using Git = std::function<project_git::Result(const project_git::Request &, const std::atomic<bool> *)>;

  std::string project, root, notice, branch, snapshot, head_oid, origin_url;
  bool github = false, clone = false;
  bool setup = false, history_tab = false, history_loaded = false, history_limited = false;
  std::string setup_url, history_selection;
  std::vector<std::string> setup_preview;
  std::vector<project_git::HistoryCommit> history;
  size_t history_page = 0;
  std::shared_ptr<VersionControlGithubState> remote;
  std::function<void(const std::string &)> open_clone_for_test;
  std::function<project_github::Result(const project_github::Request &, const std::atomic<bool> *)> github_execute;
  Git git_execute = [](const project_git::Request &request, const std::atomic<bool> *cancel) {
    if (request.operation == project_git::Operation::Status && std::filesystem::exists(request.root / ".git")) {
      auto inventory = request;
      inventory.operation = project_git::Operation::Inventory;
      return project_git::execute(inventory, cancel);
    }
    return project_git::execute(request, cancel);
  };

  ~VersionControlState();
  void start(const std::string &label, bool changes_worktree, Work work);
  bool busy() const { return job.valid(); }
  void poll(bool same_project);
  void cancel() { cancelled.store(true); }
  void leave_github_review();

  bool writing = false, repository = false, inspected = false;
  uint64_t operation_id = 0, review_scene = 0;
  std::string label, review_path;
  std::atomic<bool> cancelled{false};
  std::future<Apply> job;

  std::vector<project_git::StatusEntry> entries;
  enum class Files { All, Staged, Unstaged, Conflicts };
  Files files = Files::All;
  std::vector<size_t> staged, unstaged, conflicts;
  std::optional<project_git::Request> pending;
  std::string confirmation, selected, message, author_name, author_email, new_branch, preserve_as;
  std::vector<std::string> details, commit_files;
  size_t commit_page = 0;
  size_t page = 0, detail_page = 0;
  bool branches_tab = false;
  bool has_origin = false, picker_open = false;
  std::vector<project_git::BranchInfo> branches;
  std::string picker_filter, picker_create;
  bool picker_local = true, picker_origin = true;
  size_t picker_local_page = 0, picker_origin_page = 0;
  bool conflict_reviewed = false;
  artist126::visualgit::Panel visual;
  artist126::visualgit::Changes candidates;
  std::unordered_set<std::string> eligible, excluded;
};

}  // namespace bl
