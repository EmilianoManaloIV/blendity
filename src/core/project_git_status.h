// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace bl::project_git {

struct StatusEntry {
  char index = ' ';
  char working_tree = ' ';
  std::string path;
  std::string original_path;

  bool conflicted() const;
};

// Git status --porcelain=v1 -z --untracked-files=all. On failure, leave entries unchanged.
bool parse_status(std::string_view bytes, std::vector<StatusEntry> &entries, std::string &error);

// Rebuild the three file lists once per status. MM belongs to both change lists.
void group_status(const std::vector<StatusEntry> &entries, std::vector<size_t> &staged,
                  std::vector<size_t> &unstaged, std::vector<size_t> &conflicts);

// Match an existing project directory to the top level reported by Git.
bool same_root(const std::filesystem::path &project, const std::filesystem::path &top_level);

}  // namespace bl::project_git
