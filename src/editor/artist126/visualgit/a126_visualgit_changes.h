// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../git/a126_git_scopes.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace bl::artist126::visualgit {

struct Changes {
  bool manual = false;
  std::vector<std::string> paths;
  std::string error;
  std::vector<std::size_t> grouped;  // Display order, indexing the original status entries.
};

Changes changes(const project_git::Result &status, const std::vector<std::string> &excluded,
                git::ScopeRequest scope = {});
std::string group_label(std::string_view path);

}  // namespace bl::artist126::visualgit
