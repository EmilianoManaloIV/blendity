// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "repository_session.h"
#include "git_change_panel.h"
#include "artist126/branch/a126_branch_actions.h"
#include "artist126/visualgit/a126_visualgit_panel.h"
#include "../core/project_github.h"
#include "artist126/branch/a126_branch_history.h"
#include "artist126/branch/a126_branch_picker.h"

#include "artist126/visualgit/a126_visualgit_changes.h"

#include <deque>
#include <future>
#include <unordered_set>
#include <memory>

namespace bl {

struct VersionControlGithubState;
class BranchReviewLock;

struct VersionControlState : RepositorySession {
  git_change_panel::Panel changes_panel;
  std::shared_ptr<const project_github::Commands> account_commands_for_test;
  using Apply = std::function<void(VersionControlState &)>;
  using Work = std::function<Apply(const std::atomic<bool> *)>;
  using Git = std::function<project_git::Result(const project_git::Request &, const std::atomic<bool> *)>;

  std::string project, notice;
  bool github = false, clone = false;
  bool setup = false, history_tab = false, history_loaded = false, history_limited = false;
  std::string setup_url, history_selection;
  std::vector<std::string> setup_preview;
  std::vector<project_git::HistoryCommit> history;
  size_t history_page = 0;
  bool history_more = false;
  std::string history_anchor;
  artist126::branch::HistoryGraph history_graph;
  std::shared_ptr<VersionControlGithubState> remote;
  std::function<void(const std::string &)> open_clone_for_test;
  std::function<project_github::Result(const project_github::Request &, const std::atomic<bool> *)> github_execute;
  Git git_execute = RepositorySession::dispatch_git;

  ~VersionControlState();
  void start(const std::string &label, bool changes_worktree, Work work);
  bool busy() const { return job.valid(); }
  void poll(bool same_project);
  void cancel() { cancelled.store(true); }
  void leave_github_review();

  bool writing = false;
  uint64_t operation_id = 0, review_scene = 0;
  std::string label, review_path;
  std::atomic<bool> cancelled{false};
  std::future<Apply> job;
  std::shared_ptr<BranchReviewLock> review_lock;

  enum class Files { All, Staged, Unstaged, Conflicts };
  Files files = Files::All;
  artist126::branch::ActionPreview branch_preview;
  artist126::branch::Ticket delta_ticket = 0, resume_ticket = 0;
  bool resume_original = false, resume_saved = false;
  uint64_t resume_scene = 0;
  size_t delta_page = 0;
  std::optional<project_git::Request> pending, failed_push;
  std::string confirmation, selected, message, author_name, author_email, new_branch, preserve_as;
  std::vector<std::string> details, commit_files;
  size_t commit_page = 0;
  size_t page = 0, detail_page = 0;
  bool branches_tab = false;
  bool picker_open = false, picker_popup_open = false;
  artist126::branch::PickerView branch_picker;
  artist126::visualgit::Panel visual;
  std::deque<artist126::visualgit::Panel> thumbnails;
  artist126::visualgit::Changes candidates;
  artist126::git::ScopeRequest commit_scope;
  std::string containing_repository;
  std::unordered_set<std::string> eligible, excluded;
};

}  // namespace bl
