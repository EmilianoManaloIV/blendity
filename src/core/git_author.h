// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "project_github.h"
#include <cstdint>

namespace bl::project_git {

struct VerifiedAccount {
  std::string login;
  uint64_t id = 0;
  std::string name;
  bool valid() const;
};

// Worker only. Bind to the selected GitHub CLI session and cancellation flag.
using AccountQuery = std::function<project_github::Output(const std::vector<std::string> &)>;
std::optional<VerifiedAccount> verify_author(const std::string &expected_login, const AccountQuery &run);

enum class PushAccess { Unavailable, AccountChanged, Denied, Allowed };
PushAccess check_push_access(const std::string &origin, const std::string &expected_login,
                             const AccountQuery &run);

struct RepositoryAuthor {
  std::optional<std::string> name, email;
};
struct CommitAuthor {
  std::string name, email;
};
CommitAuthor resolve_author(const RepositoryAuthor &, const std::optional<VerifiedAccount> &);

struct Request;
// Command-local options. Repository fields stay in the validated Git config.
std::vector<std::string> author_options(const Request &, const RepositoryAuthor &);

}  // namespace bl::project_git
