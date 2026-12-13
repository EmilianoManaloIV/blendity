// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace bl::project_github {

struct Repo {
  std::string owner, name;
  std::string url() const;
};
std::optional<Repo> parse_repo(const std::string &https_url);
// Show this fixed command in a user-controlled terminal, then refresh Account.
inline constexpr char browser_login[] = "gh auth login --hostname github.com --git-protocol https --web";

enum class Op { Account, Clone, PreparePublish, CreatePrivate, List, View, Draft };
enum class State { Ok, Invalid, MissingTool, SignIn, Denied, Failed, Cancelled, VerifyRemote, PushRequired };
struct Request {
  Op op = Op::Account;
  std::string repo_url, account, base, branch, title, body;
  std::filesystem::path project; // Clone destination or checkout root for publish and draft operations.
  std::string commit; // Full reviewed HEAD object ID for CreatePrivate.
  int number = 0;
  bool confirmed = false;
};
struct Pull {
  int number = 0;
  bool draft = false;
  std::string title, body, base, head, url;
  struct Commit { std::string oid, title; };
  struct File { std::string path; int additions = 0, deletions = 0; };
  struct Check { std::string name, state; };
  std::vector<Commit> commits;
  std::vector<File> files;
  std::vector<Check> checks;
};
struct Result {
  State state = State::Failed;
  std::string message, account, repo_url;
  std::vector<Pull> pulls;
  std::string commit;
  std::vector<std::string> files; // Complete tracked paths at the reviewed HEAD for PreparePublish.
};
using Env = std::map<std::string, std::optional<std::string>>;
struct Output { int code; std::string out; bool truncated = false; };
struct Commands {
  std::function<std::string(const std::string &)> find;
  std::function<Output(const std::vector<std::string> &, const Env &, const std::atomic<bool> *)> run;
};
// Synchronous worker entry. The caller owns operation ID, root association and UI dispatch.
Result execute(const Request &, const std::atomic<bool> *cancel = nullptr, const Commands *commands = nullptr);

} // namespace bl::project_github
