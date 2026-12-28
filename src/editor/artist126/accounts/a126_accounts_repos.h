// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_accounts_auth.h"

namespace bl::artist126::accounts {

enum class RepoVisibility { Public, Private, Internal };
enum class RepoAccess { Unknown, ReadOnly, Write };

struct RepositoryRow {
  project_github::Repo repo;
  RepoVisibility visibility = RepoVisibility::Private;
  RepoAccess access = RepoAccess::Unknown;
};

struct RepositoryPage {
  project_github::State state = project_github::State::Failed;
  std::string message, account;
  int page = 1;
  bool has_next = false;
  std::vector<RepositoryRow> rows;
};

inline constexpr int repository_page_size = 12;
// Parse a projected API full_name for display. Operations must still validate with project_github::parse_repo.
std::optional<project_github::Repo> parse_display_repository(const std::string &name);
const char *visibility_label(RepoVisibility visibility);
const char *access_label(RepoAccess access);

// Call on the Version Control worker. A full page permits requesting another page.
RepositoryPage repositories(const Cli &cli, const std::string &expected_account, int page,
                            const std::atomic<bool> *cancel = nullptr);

}  // namespace bl::artist126::accounts
