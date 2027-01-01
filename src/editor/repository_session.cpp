// SPDX-License-Identifier: GPL-2.0-or-later
#include "repository_session.h"

#include "../core/git_stage.h"
#include "artist126/accounts/a126_accounts_auth.h"

namespace bl {

project_git::Result RepositorySession::dispatch_git(const project_git::Request &request,
                                                    const std::atomic<bool> *cancel) {
  using Op = project_git::Operation;
  if (request.operation != Op::Stage && request.operation != Op::Unstage)
    return project_git::execute(request, cancel);
  if (request.paths.empty() || !request.partial_candidate.empty()) {
    project_git::Result refused;
    refused.error = "Review the file or scene selection before staging.";
    return refused;
  }
  return project_git::execute_stage(request, cancel);
}

std::optional<project_git::VerifiedAccount> RepositorySession::profile(
    const std::string &login, const std::atomic<bool> *cancel, const project_github::Commands *commands) {
  if (login.empty() || (cancel && cancel->load())) return {};
  const artist126::accounts::Cli cli(commands);
  return project_git::verify_author(login, [&](const auto &args) { return cli.run(args, cancel); });
}

}  // namespace bl
