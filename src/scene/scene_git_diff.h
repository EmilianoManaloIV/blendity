// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bl::scene_git_diff {

enum class Kind { Added, Removed, Modified };
struct Change {
  uint64_t object_id;
  // Empty for an object header or whole addition/removal. $scene covers settings and object order.
  // $transform denotes the local transform. Other values are exact component type names.
  std::string component;
  Kind kind;
  std::string before_name, after_name;
};

struct Diff {
  std::string error;
  std::vector<Change> staged, unstaged;
};

// Supply complete bytes for the same scene path, including binary chunks. Run off the UI thread.
// On error neither list is usable. Offer whole-file staging instead.
Diff compare(const std::string &head, const std::string &index, const std::string &saved);

}  // namespace bl::scene_git_diff
