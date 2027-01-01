// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/project_git.h"

namespace bl {
struct VersionControlState;

namespace git_workflow {

// Resolved on the status worker. A push permission failure never blocks local history.
struct Identity {
  std::string name, email, account, push_error;
};

struct Controls {
  std::function<bool(const char *, bool, const char *)> button;
  std::function<void(const char *, std::string &, const char *)> field;
  std::function<void(const std::string &)> label;
};

void draw_commit(VersionControlState &, const Identity &, const Controls &);
void draw_push(VersionControlState &, const Identity &, const Controls &);
std::string confirmation_error(const VersionControlState &, const project_git::Request &, const Identity &);
void record_result(VersionControlState &, const project_git::Request &, const project_git::Result &);

}  // namespace git_workflow
}  // namespace bl
