// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_branch_actions.h"

namespace bl::artist126::branch {
namespace {

ActionPreview checked_delta(const project_git::Request &request, const Execute &execute,
                            const std::atomic<bool> *cancel) {
  ActionPreview preview;
  if (!execute) {
    preview.error = "Project Git is unavailable.";
    return preview;
  }
  auto result = execute(request, cancel);
  preview.stale = result.stale;
  if (!result.ok) {
    preview.error = std::move(result.error);
    return preview;
  }
  if (result.head_oid.empty() || result.branch_target_oid.empty() || !parse_asset_delta(result.text, preview.delta)) {
    preview.error = "Git returned an incomplete branch preview.";
    return preview;
  }
  preview.source = request.operation == project_git::Operation::BranchDelta ? request.expected_head
                                                                           : std::move(result.head_oid);
  preview.target = std::move(result.branch_target_oid);
  preview.ok = true;
  return preview;
}

}  // namespace

ActionPreview preview_action(project_git::Request request, const Execute &execute,
                             const std::atomic<bool> *cancel) {
  request.branch_action = request.operation;
  request.operation = project_git::Operation::PreviewBranch;
  return checked_delta(request, execute, cancel);
}

ActionPreview actual_delta(project_git::Request request, std::string source, const Execute &execute,
                           const std::atomic<bool> *cancel) {
  request.operation = project_git::Operation::BranchDelta;
  request.expected_head = std::move(source);
  return checked_delta(request, execute, cancel);
}

}  // namespace bl::artist126::branch
