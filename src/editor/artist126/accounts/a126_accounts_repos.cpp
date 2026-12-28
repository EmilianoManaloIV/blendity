// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_accounts_repos.h"

#include "../../../core/core.h"
#include "../../../core/json.h"

#include <set>

namespace bl::artist126::accounts {
namespace gh = project_github;
namespace {

std::optional<RepoVisibility> read_visibility(const Json &value) {
  if (value.type != Json::Str) return {};
  if (value.str == "public") return RepoVisibility::Public;
  if (value.str == "private") return RepoVisibility::Private;
  if (value.str == "internal") return RepoVisibility::Internal;
  return {};
}

std::optional<std::vector<RepositoryRow>> read_page(const gh::Output &output) {
  if (output.truncated || output.out.size() > 16 * 1024) return {};
  const auto last = output.out.find_last_not_of(" \t\r\n");
  if (last == std::string::npos || output.out[last] != ']') return {};
  JsonParser parser{output.out.data(), output.out.data() + output.out.size()};
  auto data = parser.value();
  parser.ws();
  if (!parser.ok || parser.p != parser.e || data.type != Json::Arr || data.size() > repository_page_size)
    return {};
  std::set<std::string> seen;
  std::vector<RepositoryRow> rows;
  for (const auto &row : data.arr) {
    const auto &name = row["full_name"];
    const auto visibility = read_visibility(row["visibility"]);
    const auto &pull = row["pull"], &push = row["push"];
    if (name.type != Json::Str || !visibility || (pull.type != Json::Bool && pull.type != Json::Null) ||
        (push.type != Json::Bool && push.type != Json::Null))
      return {};
    const auto repo = parse_display_repository(name.str);
    if (!repo || !seen.insert(to_lower(name.str)).second) return {};
    auto access = RepoAccess::Unknown;
    if (push.b) access = RepoAccess::Write;
    else if (pull.b && push.type == Json::Bool) access = RepoAccess::ReadOnly;
    rows.push_back({*repo, *visibility, access});
  }
  return rows;
}

RepositoryPage failed(gh::State state, std::string message, int page, std::string account = {}) {
  return {state, std::move(message), std::move(account), page, false, {}};
}

bool matches(const AccountResult &checked, const std::string &expected) {
  return !expected.empty() && matches_preference(checked.active, expected);
}

}  // namespace

std::optional<gh::Repo> parse_display_repository(const std::string &name) {
  constexpr const char *prefix = "https://github.com/";
  const auto separator = name.find('/');
  if (separator == std::string::npos || separator + 1 == name.size()) return {};
  // GitHub allows a leading dash. Use the existing URL parser to validate the rest of the display name.
  auto checked_name = name;
  const bool leading_dash = checked_name[separator + 1] == '-';
  if (leading_dash) checked_name[separator + 1] = '_';
  const auto url = prefix + checked_name;
  auto repository = gh::parse_repo(url);
  if (!repository || repository->url() != url) return {};
  if (leading_dash) repository->name.front() = '-';
  return repository;
}

const char *visibility_label(RepoVisibility visibility) {
  switch (visibility) {
    case RepoVisibility::Public: return "Public";
    case RepoVisibility::Private: return "Private";
    case RepoVisibility::Internal: return "Internal";
  }
  return "Unknown visibility";
}

const char *access_label(RepoAccess access) {
  switch (access) {
    case RepoAccess::ReadOnly: return "Read-only access";
    case RepoAccess::Write: return "Write access";
    case RepoAccess::Unknown: return "Access not verified";
  }
  return "Access not verified";
}

RepositoryPage repositories(const Cli &cli, const std::string &expected_account, int page,
                            const std::atomic<bool> *cancel) {
  if (page < 1 || expected_account.empty())
    return failed(gh::State::Invalid, "Check the active GitHub account and select a repository page.", page);
  const auto before = cli.active(cancel);
  if (before.state != gh::State::Ok) return failed(before.state, before.message, page);
  if (!matches(before, expected_account))
    return failed(gh::State::Invalid, "The active GitHub account changed. Refresh repositories for the new account.",
                  page, before.active);
  const auto endpoint = "user/repos?per_page=" + std::to_string(repository_page_size) + "&page=" +
                        std::to_string(page) + "&sort=full_name&direction=asc";
  const auto output = cli.run({"api", "--hostname", "github.com", endpoint, "--jq",
      "[.[] | {full_name, visibility, pull: .permissions.pull,"
      " push: (if .archived or .disabled then false else .permissions.push end)}]"}, cancel);
  const auto after = cli.active(cancel);
  if (after.state != gh::State::Ok) return failed(after.state, after.message, page);
  if (!matches(after, expected_account))
    return failed(gh::State::Invalid, "The active GitHub account changed. Refresh repositories for the new account.",
                  page, after.active);
  if (output.code == 401)
    return failed(gh::State::SignIn, "Sign in with GitHub CLI before listing repositories.", page, after.active);
  if (output.code == 403)
    return failed(gh::State::Denied, "GitHub denied access to the repository list.", page, after.active);
  if (output.code != 0)
    return failed(gh::State::Failed, "Could not list repositories. Check connectivity and refresh.", page, after.active);
  auto rows = read_page(output);
  if (!rows)
    return failed(gh::State::Failed, "GitHub returned an incomplete or invalid repository list.", page, after.active);
  const bool has_next = rows->size() == repository_page_size;
  return {gh::State::Ok, "Repository list refreshed.", after.active, page, has_next, std::move(*rows)};
}

}  // namespace bl::artist126::accounts
