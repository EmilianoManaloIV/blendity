// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "scene_git_diff.h"

namespace bl::git_dependencies {
using scene_git_diff::Change;

struct Dependency {
  Change change;
  std::string reason;
};

struct Review {
  std::string error;
  std::vector<Dependency> required;
  bool ready() const { return error.empty() && required.empty(); }
};

// Worker only. Use exact unstaged rows, including both names. Show required rows to the
// artist and resubmit explicit selections against the same snapshots before staging.
// A Change identifies a row, not its bytes. Invalidate approval if either input changes.
Review review(const std::string &index, const std::string &saved, const std::vector<Change> &selected);

}  // namespace bl::git_dependencies
