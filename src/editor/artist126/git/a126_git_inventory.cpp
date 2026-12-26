// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_git_inventory.h"

#include <utility>

namespace bl::artist126::git {
namespace fs = std::filesystem;

fs::path repository_root(fs::path project) {
  std::error_code error;
  if (!project.is_absolute() || !fs::is_directory(project, error)) return {};
  project = fs::canonical(project, error);
  if (error) return {};
  while (!project.empty()) {
    auto marker = fs::symlink_status(project / ".git", error);
    if (fs::exists(marker)) return project;
    if (error && error != std::errc::no_such_file_or_directory) return {};
    auto parent = project.parent_path();
    if (parent == project) break;
    project = std::move(parent);
  }
  return {};
}

RepositoryInventory inspect_repository(const fs::path& project, const std::atomic<bool>* cancel,
                                       project_git::Runner runner) {
  RepositoryInventory inventory;
  inventory.root = repository_root(project);
  if (inventory.root.empty()) {
    inventory.status.error = "No Git repository contains this project";
    return inventory;
  }
  std::error_code error;
  auto directory = fs::canonical(project, error);
  auto relative = directory.lexically_relative(inventory.root);
  if (error || relative.empty() || *relative.begin() == "..") {
    inventory.status.error = "Project directory changed. Reopen Version Control.";
    return inventory;
  }
  if (relative != ".") inventory.project_prefix = relative.generic_u8string();
  project_git::Request request;
  request.root = inventory.root;
  request.operation = project_git::Operation::Inventory;
  inventory.status = project_git::execute(request, cancel, std::move(runner));
  return inventory;
}

}  // namespace bl::artist126::git
