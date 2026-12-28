// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../core/project_git.h"

namespace bl::artist126::git {

struct RepositoryInventory {
  std::filesystem::path root;
  std::string project_prefix;  // Repo-relative directory, empty at the repository root.
  project_git::Result status;
};

// Return the nearest worktree candidate. The guarded Git service validates the marker.
std::filesystem::path repository_root(std::filesystem::path project);
RepositoryInventory inspect_repository(const std::filesystem::path& project,
                                       const std::atomic<bool>* cancel = nullptr,
                                       project_git::Runner runner = {});

}  // namespace bl::artist126::git
