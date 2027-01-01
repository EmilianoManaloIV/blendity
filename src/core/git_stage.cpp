// SPDX-License-Identifier: GPL-2.0-or-later
#include "git_stage.h"

#include <set>
#include <utility>

namespace bl::project_git {
namespace {

Result failure(const char *message, bool stale = false) {
  Result result;
  result.error = message;
  result.stale = stale;
  return result;
}

// Match only names returned by checked status. Never give Git a directory
// pathspec, which could include files outside the reviewed set.
bool expand(const std::set<std::string> &changes, const std::string &selection,
            std::set<std::string> &files) {
  if (selection.empty()) return false;
  if (selection.back() != '/') {
    if (!changes.count(selection)) return false;
    files.insert(selection);
    return true;
  }
  auto it = changes.lower_bound(selection);
  if (it == changes.end() || it->compare(0, selection.size(), selection)) return false;
  while (it != changes.end() && !it->compare(0, selection.size(), selection)) {
    files.insert(*it);
    ++it;
  }
  return true;
}

}  // namespace

bool stage_eligible(const StatusEntry &entry, Operation op, const std::set<std::string> &ignored) {
  if (entry.conflicted() || entry.index == '!' || ignored.count(entry.path)) return false;
  if (op == Operation::Stage) return entry.working_tree != ' ' && entry.working_tree != '!';
  return op == Operation::Unstage && entry.index != ' ' && entry.index != '?';
}

Result execute_stage(const Request &request, const std::atomic<bool> *cancel, Runner runner) {
  if (request.operation != Operation::Stage && request.operation != Operation::Unstage)
    return failure("Choose Stage or Unstage.");
  if (request.paths.empty()) return failure("Select files or folders first.");
  if (request.snapshot.empty()) return failure("Refresh project status first.", true);

  Request inspect;
  inspect.root = request.root;
  auto status = execute(inspect, cancel, runner);
  if (!status.ok) return status;
  if (!status.has_repository) return failure("Initialize this project first.");
  if (status.snapshot != request.snapshot)
    return failure("Project changed. Refresh and review before retrying.", true);

  // Status omits ignored untracked files but also lists tracked files
  // matching ignore rules separately. Leave their index versions alone.
  std::set<std::string> ignored(status.ignored_paths.begin(), status.ignored_paths.end());
  std::set<std::string> changes, files;
  for (const auto &entry : status.entries) {
    if (stage_eligible(entry, request.operation, ignored))
      changes.insert(entry.path);
  }
  if (request.paths.size() == 1 && request.paths.front() == ".") {
    files = std::move(changes);
  } else {
    for (const auto &path : request.paths) {
      if (!expand(changes, path, files))
        return failure("A selection has no eligible changes. Review the selected files and folders.");
    }
  }
  if (files.empty()) return failure("No eligible changes in this project.");
  // Even literal Git pathspecs recurse when a staged file was replaced
  // by a directory. Do not restore an unselected descendant with its parent.
  for (const auto &entry : status.entries) {
    if (files.count(entry.path)) continue;
    for (auto slash = entry.path.find('/'); slash != std::string::npos;
         slash = entry.path.find('/', slash + 1)) {
      if (files.count(entry.path.substr(0, slash)))
        return failure("Review the file and its replacement folder together.");
    }
  }
  Request write;
  write.root = request.root;
  write.operation = request.operation;
  write.snapshot = request.snapshot;
  write.paths.assign(files.begin(), files.end());
  return execute(write, cancel, std::move(runner));
}

}  // namespace bl::project_git
