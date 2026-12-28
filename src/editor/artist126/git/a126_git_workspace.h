// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_git_inventory.h"

namespace bl::artist126::git {

// Call with the editor save guard held and Live Link paused through checkout and review.
project_git::Result save_workspace(project_git::Request request,
                                   const std::atomic<bool>* cancel = nullptr,
                                   project_git::Runner runner = {});
project_git::Result restore_workspace(project_git::Request request,
                                      const std::atomic<bool>* cancel = nullptr,
                                      project_git::Runner runner = {});

}  // namespace bl::artist126::git
