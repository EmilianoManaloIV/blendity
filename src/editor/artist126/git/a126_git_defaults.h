// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_git_inventory.h"

namespace bl::artist126::git {

struct Selection {
  bool manual = false;
  std::vector<std::string> paths;
  std::string error, snapshot;
};

// Candidates are repo-relative literal paths. Existing index changes take precedence.
Selection select_changes(const project_git::Result& status,
                         const std::vector<std::string>& excluded = {});

}  // namespace bl::artist126::git
