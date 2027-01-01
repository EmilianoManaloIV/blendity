// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "project_git.h"

#include <set>

namespace bl::project_git {

// The editor and worker must agree on both sides of a mixed status row.
bool stage_eligible(const StatusEntry &entry, Operation op, const std::set<std::string> &ignored);

// Worker only. Use the reviewed root and snapshot. Paths are literal status
// names, folder prefixes ending in '/', or "." alone for the whole project.
Result execute_stage(const Request &request, const std::atomic<bool> *cancel = nullptr,
                     Runner runner = {});

}  // namespace bl::project_git
