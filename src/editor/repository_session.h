// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/repository_state.h"
#include "../core/git_author.h"

namespace bl {

// Per editor. The account is independent of the active checkout's author.
struct RepositorySession : project_git::RepositoryState {
  project_git::RepositoryAuthor repository_author;
  std::optional<project_git::VerifiedAccount> verified_account;

  // Worker entry points. Component staging has its own reviewed transaction
  // in git_partial::stage and must never become a whole-file request.
  static project_git::Result dispatch_git(const project_git::Request &, const std::atomic<bool> *cancel);
  static std::optional<project_git::VerifiedAccount> profile(
      const std::string &login, const std::atomic<bool> *cancel,
      const project_github::Commands *commands = nullptr);
};

}  // namespace bl
