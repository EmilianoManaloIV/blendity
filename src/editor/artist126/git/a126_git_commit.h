// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_git_defaults.h"

namespace bl::artist126::git {

struct CommitResult {
  bool committed = false, pushed = false;
  std::string error, head, snapshot, branch, origin_url;
  std::filesystem::path root;
};

CommitResult commit(project_git::Request request, const Selection& selection, bool push,
                    const std::atomic<bool>* cancel = nullptr, project_git::Runner runner = {});
CommitResult retry_push(project_git::Request request, const CommitResult& previous,
                        const std::atomic<bool>* cancel = nullptr, project_git::Runner runner = {});

}  // namespace bl::artist126::git
