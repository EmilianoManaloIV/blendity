// SPDX-License-Identifier: GPL-2.0-or-later
#include "project_git_status.h"

#include <utility>

namespace bl::project_git {

bool StatusEntry::conflicted() const {
  return index == 'U' || working_tree == 'U' ||
         (index == working_tree && (index == 'A' || index == 'D'));
}

namespace {

bool next_field(std::string_view &bytes, std::string_view &field) {
  const auto end = bytes.find('\0');
  if (end == std::string_view::npos) return false;
  field = bytes.substr(0, end);
  bytes.remove_prefix(end + 1);
  return true;
}

bool valid_status(char index, char working_tree) {
  if (index == '?' || working_tree == '?') return index == '?' && working_tree == '?';
  if (index == '!' || working_tree == '!') return index == '!' && working_tree == '!';
  constexpr std::string_view states = " MTADRCU";
  return (index != ' ' || working_tree != ' ') &&
         states.find(index) != std::string_view::npos && states.find(working_tree) != std::string_view::npos;
}

bool renamed_or_copied(char side) {
  return side == 'R' || side == 'C';
}

}  // namespace

bool parse_status(std::string_view bytes, std::vector<StatusEntry> &entries, std::string &error) {
  std::vector<StatusEntry> result;
  while (!bytes.empty()) {
    std::string_view record;
    if (!next_field(bytes, record) || record.size() < 4 || record[2] != ' ' ||
        !valid_status(record[0], record[1])) {
      error = "Git returned an invalid status record";
      return false;
    }
    StatusEntry entry{record[0], record[1], std::string(record.substr(3)), {}};
    if (renamed_or_copied(entry.index) || renamed_or_copied(entry.working_tree)) {
      std::string_view source;
      if (!next_field(bytes, source) || source.empty()) {
        error = "Git returned a move without its original path";
        return false;
      }
      entry.original_path = source;
    }
    result.push_back(std::move(entry));
  }
  entries = std::move(result);
  error.clear();
  return true;
}

void group_status(const std::vector<StatusEntry> &entries, std::vector<size_t> &staged,
                  std::vector<size_t> &unstaged, std::vector<size_t> &conflicts) {
  staged.clear();
  unstaged.clear();
  conflicts.clear();
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto &entry = entries[i];
    if (entry.conflicted()) {
      conflicts.push_back(i);
      continue;
    }
    if (entry.index != ' ' && entry.index != '?' && entry.index != '!') staged.push_back(i);
    if (entry.working_tree != ' ' && entry.working_tree != '!') unstaged.push_back(i);
  }
}

bool same_root(const std::filesystem::path &project, const std::filesystem::path &top_level) {
  if (!project.is_absolute() || !top_level.is_absolute()) return false;
  std::error_code error;
  if (!std::filesystem::is_directory(project, error) || error) return false;
  if (!std::filesystem::is_directory(top_level, error) || error) return false;
  return std::filesystem::equivalent(project, top_level, error) && !error;
}

}  // namespace bl::project_git
