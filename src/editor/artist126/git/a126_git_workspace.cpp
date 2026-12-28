// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_git_workspace.h"

#include <utility>

namespace bl::artist126::git {
namespace {

project_git::Result workspace(project_git::Request request, project_git::Operation operation,
                              const std::atomic<bool>* cancel, project_git::Runner runner) {
  if (!request.editor_ready || !request.confirmed || request.snapshot.empty()) {
    project_git::Result result;
    result.error = "Save editor buffers and confirm the current branch workspace";
    return result;
  }
  request.operation = operation;
  return project_git::execute(request, cancel, std::move(runner));
}

}  // namespace

project_git::Result save_workspace(project_git::Request request, const std::atomic<bool>* cancel,
                                   project_git::Runner runner) {
  return workspace(std::move(request), project_git::Operation::SaveWorkspace, cancel, std::move(runner));
}

project_git::Result restore_workspace(project_git::Request request, const std::atomic<bool>* cancel,
                                      project_git::Runner runner) {
  return workspace(std::move(request), project_git::Operation::RestoreWorkspace, cancel, std::move(runner));
}

}  // namespace bl::artist126::git
