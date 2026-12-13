// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bl::sys {

struct CapturedCommand {
  int exit_code = -1;
  std::string stdout_bytes, stderr_bytes;
  bool truncated = false;
};

// Capture separate byte streams, with a shared output limit and child-only environment changes.
// argv[0] must be an absolute executable path. Call from a worker.
CapturedCommand run_captured(const std::vector<std::string> &argv,
                             const std::map<std::string, std::optional<std::string>> &environment = {},
                             const std::atomic<bool> *cancel = nullptr, int timeout_s = 30,
                             size_t byte_limit = 8 * 1024 * 1024);

// Search absolute directories in PATH for a program basename. Return an absolute path or an empty string.
std::string find_executable(std::string_view name);

}  // namespace bl::sys
