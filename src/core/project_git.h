// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "git_author.h"
#include "project_git_status.h"

#include <atomic>
#include <functional>
#include <cstdint>
#include <map>
#include <optional>

namespace bl::project_git {

enum class Operation { Status, History, Branches, Diff, Init, Stage, Unstage, Commit,
                       Fetch, Push, CreateBranch, SwitchBranch, PullFastForward,
                       PullMerge, ConflictVersions, Resolve, Manifest, AttachRemote, BindOrigin = AttachRemote,
                       HistoryGraph, PreviewSetup, ApplySetup, Inventory, SaveWorkspace, RestoreWorkspace, PreviewBranch, BranchDelta, MergeBranch };
enum class Side { Base, Local, Incoming };

struct Request {
  std::filesystem::path root;
  Operation operation = Operation::Status;
  std::string snapshot;  // Returned by Status. Required on existing-repository writes.
  std::string path, branch, message;
  std::string author_name, author_email;  // Optional explicit author and committer for Commit.
  std::string origin_url, expected_head;  // BindOrigin requires both and confirmation.
  std::vector<std::string> paths;  // Commit selects staged versions, or the entire index when empty.
  bool staged = false;            // Diff the index against HEAD.
  bool editor_ready = false;      // Caller holds project edit guard, saved scene confirmed.
  bool confirmed = false;         // Explicit push, divergent merge or resolution.
  Side side = Side::Local;
  std::string preserve_as;        // Optional new relative filename for the opposite side.
  Operation branch_action = Operation::Status;
  std::string expected_branch_tip;
  size_t history_offset = 0;
  std::string history_anchor;
  // Supplied together only by git_partial::stage after scene review and reload.
  std::string partial_index, partial_saved, partial_candidate;
  bool auto_stage = false;  // Commit exact reviewed working files when nothing is staged.
  bool remote_branch = false;     // SwitchBranch creates a tracking branch from cached origin/<branch>.
  std::optional<VerifiedAccount> verified_account;  // Never fetched by a commit.
};

struct Version {
  bool present = false;
  std::string bytes, oid, mode;
  uint64_t size = 0;
  bool metadata_only = false;
};

struct HistoryCommit {
  std::string oid, author, date, subject, message;
  std::vector<std::string> parents, refs;
};
struct BranchInfo {
  std::string name, oid, upstream;  // Short name, tip and optional origin/<name>.
  bool remote = false, current = false, selectable = false;
  std::optional<std::pair<unsigned, unsigned>> tracking;  // Ahead, behind upstream.
};
struct Result {
  bool ok = false, stale = false, has_repository = false;
  std::string error, snapshot, checkout_snapshot, branch, text, head_oid, origin_url;
  std::vector<std::string> tracked_paths;  // Manifest returns paths in head_oid.
  bool initial_publish_safe = false;  // Manifest verified one parentless commit and regular files.
  std::vector<StatusEntry> entries;
  std::vector<HistoryCommit> history;
  std::string branch_target_oid, history_anchor;
  bool history_limited = false, history_more = false;
  bool keep_gitignore = false;  // PreviewSetup preserves an existing .gitignore verbatim.
  Version base, local, incoming;
  bool has_origin = false;  // May be true even when the URL cannot be displayed.
  std::vector<BranchInfo> branches;
  std::vector<std::string> ignored_paths;  // Status checks tracked names. Inventory adds ignored-only files.
  bool merge_pending = false;
  RepositoryAuthor repository_author;
};

struct CommandResult {
  int exit_code = -1;
  std::string out, err;
  bool truncated = false;
};
using Environment = std::map<std::string, std::optional<std::string>>;
using Runner = std::function<CommandResult(const std::vector<std::string>&, const Environment&,
                                          const std::atomic<bool>*)>;

// Invoke on a worker. A test runner receives the same complete argv and environment as Git.
Result execute(const Request&, const std::atomic<bool>* cancel = nullptr, Runner runner = {});

}  // namespace bl::project_git
