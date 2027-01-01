// SPDX-License-Identifier: GPL-2.0-or-later
#include "git_author.h"

#include "json.h"
#include "project_git.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bl::project_git {
namespace {

bool valid_login(const std::string &login) {
  auto alnum = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
  };
  if (login.empty() || login.size() > 100 || !alnum(login.front()) || !alnum(login.back())) return false;
  return std::all_of(login.begin(), login.end(), [&](char c) { return alnum(c) || c == '-' || c == '_'; });
}

bool same_text(const std::string &a, const std::string &b) {
  auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + 32 : int(c); };
  return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                    [&](char x, char y) { return lower(x) == lower(y); });
}

Json response(const project_github::Output &output) {
  if (output.code || output.truncated || output.out.empty() || output.out.size() > 16384) return {};
  JsonParser parser{output.out.data(), output.out.data() + output.out.size()};
  auto value = parser.value();
  parser.ws();
  if (!parser.ok || parser.p != parser.e || value["errors"].type != Json::Null) return {};
  return value;
}

bool valid_field(const std::string &s) {
  return s.size() < 255 && s.find_first_not_of(" ") != s.npos &&
         std::none_of(s.begin(), s.end(), [](unsigned char c) {
           return c < 32 || c == 127 || c == '<' || c == '>';
         });
}

}  // namespace

bool VerifiedAccount::valid() const { return id && valid_login(login); }

std::optional<VerifiedAccount> verify_author(const std::string &expected_login, const AccountQuery &run) {
  if (!run || !valid_login(expected_login)) return {};
  auto profile = response(run({"api", "--hostname", "github.com", "user", "--jq", "{login,id,name}"}));
  const auto &login = profile["login"].str;
  const double id = profile["id"].number();
  if (!same_text(login, expected_login) || !(id >= 1 && id <= 9007199254740991.0) || std::floor(id) != id)
    return {};
  return VerifiedAccount{login, uint64_t(id), profile["name"].str};
}

PushAccess check_push_access(const std::string &origin, const std::string &expected_login,
                             const AccountQuery &run) {
  auto repo = project_github::parse_repo(origin);
  if (!repo || !run || !valid_login(expected_login)) return PushAccess::Unavailable;
  // One response binds the permission to the active viewer, even during an account switch.
  auto result = response(run({"api", "--hostname", "github.com", "graphql", "-f",
      "query=query($owner:String!,$name:String!){viewer{login} repository(owner:$owner,name:$name)"
      "{nameWithOwner viewerPermission isArchived isDisabled}}",
      "-f", "owner=" + repo->owner, "-f", "name=" + repo->name}));
  const auto &data = result["data"];
  const auto &login = data["viewer"]["login"].str;
  if (!valid_login(login)) return PushAccess::Unavailable;
  if (!same_text(login, expected_login)) return PushAccess::AccountChanged;
  const auto &target = data["repository"];
  if (!same_text(target["nameWithOwner"].str, repo->owner + "/" + repo->name) ||
      target["isArchived"].type != Json::Bool || target["isDisabled"].type != Json::Bool)
    return PushAccess::Unavailable;
  if (target["isArchived"].b || target["isDisabled"].b) return PushAccess::Denied;
  const auto &permission = target["viewerPermission"].str;
  if (permission == "WRITE" || permission == "MAINTAIN" || permission == "ADMIN") return PushAccess::Allowed;
  if (permission == "READ" || permission == "TRIAGE") return PushAccess::Denied;
  return PushAccess::Unavailable;
}

CommitAuthor resolve_author(const RepositoryAuthor &repo, const std::optional<VerifiedAccount> &profile) {
  CommitAuthor author{repo.name.value_or(""), repo.email.value_or("")};
  if (!profile || !profile->valid()) return author;
  if (!repo.name) author.name = valid_field(profile->name) ? profile->name : profile->login;
  if (!repo.email)
    author.email = std::to_string(profile->id) + "+" + profile->login + "@users.noreply.github.com";
  return author;
}

std::vector<std::string> author_options(const Request &q, const RepositoryAuthor &repo) {
  std::vector<std::string> args{"-c", "user.useConfigOnly=true"};
  if (!q.author_name.empty() || !q.author_email.empty()) {
    if (!valid_field(q.author_name) || !valid_field(q.author_email) || q.author_email.find('@') == q.author_email.npos)
      throw std::runtime_error("Enter a name and email for the commit");
    args.insert(args.end(), {"-c", "user.name=" + q.author_name, "-c", "user.email=" + q.author_email});
    return args;
  }
  if (!q.verified_account || (repo.name && repo.email)) return args;
  const auto author = resolve_author(repo, q.verified_account);
  if (author.name.empty() || author.email.empty())
    throw std::runtime_error("Refresh the GitHub account or enter a commit name and email");
  if (!repo.name) args.insert(args.end(), {"-c", "user.name=" + author.name});
  if (!repo.email) args.insert(args.end(), {"-c", "user.email=" + author.email});
  return args;
}

}  // namespace bl::project_git
