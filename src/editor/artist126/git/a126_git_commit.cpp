// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_git_commit.h"

#include <unordered_set>
#include <utility>

namespace bl::artist126::git {
namespace {

project_git::Result execute(const project_git::Request& request, project_git::Operation operation,
                            const std::atomic<bool>* cancel, project_git::Runner& runner) {
  auto operation_request = request;
  operation_request.operation = operation;
  return project_git::execute(operation_request, cancel,
                              runner ? project_git::Runner(std::ref(runner)) : project_git::Runner{});
}

}  // namespace

CommitResult commit(project_git::Request request, const Selection& selection, bool push,
                    const std::atomic<bool>* cancel, project_git::Runner runner) {
  using Op = project_git::Operation;
  CommitResult result;
  if (!selection.error.empty() || selection.paths.empty() || selection.snapshot.empty() ||
      selection.snapshot != request.snapshot) {
    result.error = selection.error.empty() ? "Review eligible changes before committing" : selection.error;
    return result;
  }
  const auto before = execute(request, Op::Inventory, cancel, runner);
  const auto eligible = select_changes(before);
  if (!eligible.error.empty() || eligible.snapshot != selection.snapshot ||
      eligible.manual != selection.manual) {
    result.error = eligible.error.empty() ? "Git changes no longer match the commit preview" : eligible.error;
    return result;
  }
  if (push && (!request.confirmed || before.branch.empty() || before.origin_url.empty() ||
               request.branch != before.branch || request.origin_url != before.origin_url)) {
    result.error = "Confirm this branch and GitHub push destination before committing";
    return result;
  }
  std::unordered_set<std::string> available(eligible.paths.begin(), eligible.paths.end());
  for (const auto& path : selection.paths) {
    if (available.erase(path) == 1) continue;
    result.error = "A selected path is no longer eligible for this commit";
    return result;
  }

  request.paths = selection.paths;
  request.auto_stage = !selection.manual;
  // A full index commit also finishes a resolved merge and has no path-count limit.
  if (selection.manual) {
    size_t staged = 0;
    for (const auto& entry : before.entries)
      if (entry.index != ' ' && entry.index != '?' && entry.index != '!') ++staged;
    if (staged == selection.paths.size()) request.paths.clear();
  }
  const auto saved = execute(request, Op::Commit, cancel, runner);
  result.committed = saved.ok;
  result.error = saved.error;
  if (!result.committed) return result;

  result.head = saved.head_oid;
  result.snapshot = saved.snapshot;
  result.root = request.root;
  result.branch = before.branch;
  result.origin_url = before.origin_url;
  if (result.head.empty() || result.head == before.head_oid) {
    result.head.clear();
    if (result.error.empty()) result.error = "Commit saved. Refresh Git history to find the new HEAD.";
    return result;
  }
  if (push) return retry_push(std::move(request), result, cancel, std::move(runner));
  return result;
}

CommitResult retry_push(project_git::Request request, const CommitResult& previous,
                        const std::atomic<bool>* cancel, project_git::Runner runner) {
  using Op = project_git::Operation;
  auto result = previous;
  if (result.pushed) return result;
  if (!result.committed || result.head.empty() || result.branch.empty() || result.origin_url.empty() ||
      !request.confirmed || request.branch != result.branch || request.origin_url != result.origin_url ||
      !project_git::same_root(request.root, result.root)) {
    result.error = "Confirm the saved commit's branch and GitHub destination before pushing";
    return result;
  }
  const auto current = execute(request, Op::Status, cancel, runner);
  if (!current.ok || current.head_oid != result.head || current.branch != result.branch ||
      current.origin_url != result.origin_url) {
    result.error = current.ok ? "The branch or push destination changed. Refresh before pushing." : current.error;
    return result;
  }
  request.snapshot = current.snapshot;
  request.expected_head = result.head;
  auto sent = execute(request, Op::Push, cancel, runner);
  result.pushed = sent.ok;
  result.error = sent.error;
  result.snapshot = current.snapshot;
  return result;
}

}  // namespace bl::artist126::git
