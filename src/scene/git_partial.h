// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/project_git.h"
#include "git_dependencies.h"

namespace bl::git_partial {
using scene_git_diff::Change;

// Worker only. Keep the exact index and disk bytes from the artist's review.
// On failure leave the whole-file action to a separate, explicit selection.
project_git::Result stage(project_git::Request request, const std::string &index,
                          const std::string &saved, const std::vector<Change> &selected,
                          const std::atomic<bool> *cancel = nullptr);
}  // namespace bl::git_partial
