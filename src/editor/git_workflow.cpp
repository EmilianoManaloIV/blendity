// SPDX-License-Identifier: GPL-2.0-or-later
#include "git_workflow.h"
#include "version_control.h"
#include "../core/core.h"

#include <algorithm>

namespace bl::git_workflow {
namespace {
using State = VersionControlState;
using Op = project_git::Operation;
using project_git::Request;

std::string shown(const std::string &text) {
  std::string result;
  for (unsigned char c : text) {
    if (c < 32 || c == 127 || c == '\\') result += strprintf("\\x%02X", static_cast<unsigned>(c));
    else result += static_cast<char>(c);
  }
  return result;
}

std::string author(const Request &q, const Identity &identity) {
  const bool manual = !q.author_name.empty() || !q.author_email.empty();
  const auto &name = manual ? q.author_name : identity.name;
  const auto &email = manual ? q.author_email : identity.email;
  if (name.empty() || email.empty()) return "Author unavailable. Enter a name and email.";
  return "Author  " + shown(name) + " <" + shown(email) + ">";
}

Request review(const State &s, Op operation) {
  Request q;
  q.operation = operation;
  q.root = std::filesystem::u8path(s.root);
  q.snapshot = s.snapshot;
  q.branch = s.branch;
  q.origin_url = s.origin_url;
  q.expected_head = s.head_oid;
  return q;
}

bool staged(const project_git::StatusEntry &e) {
  return !e.conflicted() && e.index != ' ' && e.index != '?' && e.index != '!';
}

std::string summary(const Request &q, const Identity &identity) {
  if (q.operation == Op::Commit)
    return "Local commit on " + shown(q.branch) + " - " + author(q, identity) +
           (identity.account.empty() ? "" : " (signed in as " + shown(identity.account) + ")") +
           " - " + shown(q.message);
  return "Push " + shown(q.branch) + " to " + shown(q.origin_url) + "  " +
         shown(q.expected_head.substr(0, 12)) + " as " + shown(identity.account);
}

void queue_review(State &s, Request q, const Identity &identity) {
  s.confirmation = summary(q, identity);
  s.pending = std::move(q);
}

void review_commit(State &s, const Identity &identity) {
  auto q = review(s, Op::Commit);
  q.message = s.message;
  q.author_name = s.author_name;
  q.author_email = s.author_email;
  q.auto_stage = !s.merge_pending && s.staged.empty();
  s.commit_files.clear();
  s.commit_page = 0;
  size_t staged_count = 0;
  for (const auto &e : s.entries) {
    if (staged(e)) ++staged_count;
    if (!q.auto_stage && !staged(e)) continue;
    if (!s.merge_pending && s.excluded.count(e.path)) continue;
    // Conflict previews can show staged paths, but confirmation remains blocked.
    if (!s.merge_pending && s.conflicts.empty() && !s.eligible.count(e.path)) continue;
    q.paths.push_back(e.path);
    s.commit_files.push_back(std::string(1, q.auto_stage ? e.working_tree : e.index) + "  " +
        shown(e.path) + (e.original_path.empty() ? "" : " (from " + shown(e.original_path) + ")"));
  }
  if (q.paths.empty() && !s.merge_pending) {
    s.notice = "No changes selected.";
    return;
  }
  // Empty paths mean the *entire* index. Never turn an empty selection into that request.
  if (s.merge_pending || (!q.auto_stage && q.paths.size() == staged_count)) q.paths.clear();
  queue_review(s, std::move(q), identity);
}

bool ready(const State &s) {
  return s.repository && !s.root.empty() && !s.snapshot.empty() && !s.pending && !s.busy();
}

}  // namespace

void draw_commit(State &s, const Identity &identity, const Controls &ui) {
  ui.field("vcs_author", s.author_name, "Override author name (optional)");
  ui.field("vcs_email", s.author_email, "Override author email (optional)");
  ui.field("vcs_commit", s.message, "Commit message");
  Request draft;
  draft.author_name = s.author_name;
  draft.author_email = s.author_email;
  ui.label(author(draft, identity));
  const bool manual = !s.staged.empty();
  const char *title = s.merge_pending ? "Finish merge" : manual ? "Commit staged" : "Review commit";
  const bool selected = s.merge_pending ? s.conflicts.empty() :
      (manual && !s.conflicts.empty()) || std::any_of(s.eligible.begin(), s.eligible.end(),
          [&](const auto &path) { return !s.excluded.count(path); });
  const bool enabled = ready(s) && selected && s.message.find_first_not_of(" \t\r\n") != s.message.npos;
  if (ui.button(title, enabled, "Refresh, resolve conflicts, select changes and enter a commit message.") && enabled)
    review_commit(s, identity);
}

void draw_push(State &s, const Identity &identity, const Controls &ui) {
  const bool retry = s.failed_push && s.failed_push->root == std::filesystem::u8path(s.root) &&
      s.failed_push->branch == s.branch && s.failed_push->origin_url == s.origin_url &&
      s.failed_push->expected_head == s.head_oid;
  if (retry) ui.label("Local commit retained. Fetch and review upstream before retrying.");
  ui.label(identity.account.empty() ? "Sign in to push." : "Push account  " + shown(identity.account));
  const bool enabled = ready(s) && !s.branch.empty() && !s.origin_url.empty() &&
      !s.head_oid.empty() && !identity.account.empty() && identity.push_error.empty();
  const char *why = identity.push_error.empty() ?
      "Sign in, link a GitHub origin and refresh a named branch with a commit." : identity.push_error.c_str();
  if (ui.button(retry ? "Retry push" : "Push branch", enabled, why) && enabled)
    queue_review(s, review(s, Op::Push), identity);
}

std::string confirmation_error(const State &s, const Request &q, const Identity &identity) {
  if (q.operation != Op::Commit && q.operation != Op::Push) return {};
  if (!s.repository || s.snapshot.empty() || q.root != std::filesystem::u8path(s.root) ||
      q.snapshot != s.snapshot || q.branch != s.branch || q.expected_head != s.head_oid ||
      q.origin_url != s.origin_url)
    return "Repository changed. Refresh and review again.";
  if (s.confirmation != summary(q, identity))
    return "Account or author changed. Review again.";
  if (q.operation == Op::Push) {
    if (identity.account.empty() || q.expected_head.empty() || q.branch.empty() || q.origin_url.empty())
      return "Check the push account and refresh the branch.";
    return identity.push_error;
  }
  if (!s.conflicts.empty()) return "Resolve all conflicts before committing.";
  const bool manual = !q.author_name.empty() || !q.author_email.empty();
  if (manual ? q.author_name.empty() || q.author_email.empty() : identity.name.empty() || identity.email.empty())
    return "Enter a name and email for the commit.";
  return {};
}

void record_result(State &s, const Request &q, const project_git::Result &result) {
  if (q.operation == Op::Commit && result.ok) {
    if (!result.error.empty()) s.notice = result.error;
    else if (!s.snapshot.empty()) s.notice = "Committed locally. Push separately when ready.";
  }
  if (q.operation != Op::Push) return;
  if (result.ok) {
    s.failed_push.reset();
    return;
  }
  s.failed_push = q;
  s.failed_push->confirmed = false;
  const auto detail = s.snapshot.empty() && !s.notice.empty() ? s.notice : result.error;
  s.notice = "Push not confirmed. Local commits retained. " + detail;
}

}  // namespace bl::git_workflow
