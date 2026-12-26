// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_accounts_auth.h"

#include "../../../core/command_capture.h"
#include "../../../core/core.h"
#include "../../../core/json.h"

#include <algorithm>

namespace bl::artist126::accounts {
namespace gh = project_github;

namespace {

bool alphanumeric(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool valid_login(const std::string &login) {
  return !login.empty() && login.size() <= 100 && alphanumeric(login.front()) && alphanumeric(login.back()) &&
         std::all_of(login.begin(), login.end(), [](char c) { return alphanumeric(c) || c == '-' || c == '_'; });
}

bool same_login(const std::string &left, const std::string &right) {
  return to_lower(left) == to_lower(right);
}

bool cancelled(const std::atomic<bool> *cancel) { return cancel && cancel->load(); }

AccountResult result(gh::State state, const char *message) { return {state, message, {}, {}}; }

gh::Output installed_run(const std::vector<std::string> &argv, const gh::Env &environment,
                         const std::atomic<bool> *cancel) {
  auto captured = sys::run_captured(argv, environment, cancel, 30, 512 * 1024);
  int code = captured.exit_code;
  if (code != 0 && captured.stderr_bytes.find("HTTP 403") != std::string::npos) code = 403;
  if (code != 0 && captured.stderr_bytes.find("HTTP 401") != std::string::npos) code = 401;
  return {code, std::move(captured.stdout_bytes), captured.truncated};
}

std::optional<std::vector<Account>> parse_accounts(const gh::Output &output) {
  if (output.code != 0 || output.truncated || output.out.size() > 64 * 1024) return {};
  const auto last = output.out.find_last_not_of(" \t\r\n");
  if (last == std::string::npos || output.out[last] != ']') return {};
  JsonParser parser{output.out.data(), output.out.data() + output.out.size()};
  const auto data = parser.value();
  parser.ws();
  if (!parser.ok || parser.p != parser.e || data.type != Json::Arr || data.size() > 100) return {};
  std::vector<Account> rows;
  for (const auto &entry : data.arr) {
    const auto &login = entry["login"], &state = entry["state"], &active = entry["active"];
    if (login.type != Json::Str || !valid_login(login.str) || state.type != Json::Str || active.type != Json::Bool)
      return {};
    if (std::any_of(rows.begin(), rows.end(), [&](const Account &row) { return same_login(row.login, login.str); }))
      return {};
    rows.push_back({login.str, active.b, state.str == "success"});
  }
  return rows;
}

std::filesystem::path preference_path(const std::filesystem::path &local_directory, const std::string &url) {
  const auto repository = gh::parse_repo(url);
  if (local_directory.empty() || !repository) return {};
  // Prefix each component so GitHub names also work on Windows reserved filenames.
  return local_directory / "github-accounts-v1" / ("owner-" + to_lower(repository->owner)) /
         ("repo-" + to_lower(repository->name) + ".txt");
}

}  // namespace

void BrowserSignIn::begin(TimePoint now) {
  state_ = State::Waiting;
  deadline_ = now + std::chrono::minutes(15);
}

BrowserSignIn::State BrowserSignIn::state(TimePoint now) const {
  return state_ == State::Waiting && now >= deadline_ ? State::Expired : state_;
}

void BrowserSignIn::cancel() { state_ = State::Cancelled; }

bool BrowserSignIn::complete(TimePoint now) {
  if (state(now) != State::Waiting) return false;
  state_ = State::Idle;
  return true;
}

Cli::Cli(const gh::Commands *commands)
    : commands_(commands ? *commands : gh::Commands{
          [](const std::string &name) { return sys::find_executable(name); }, installed_run}),
      executable_(commands_.find("gh")) {}

gh::Output Cli::run(std::vector<std::string> args, const std::atomic<bool> *cancel) const {
  if (executable_.empty() || cancelled(cancel)) return {-1, {}};
  gh::Env environment;
  for (const char *key : {"GH_TOKEN", "GITHUB_TOKEN", "GH_ENTERPRISE_TOKEN", "GITHUB_ENTERPRISE_TOKEN",
                          "GH_DEBUG", "GH_REPO", "GH_FORCE_TTY", "DEBUG", "GH_HTTP_UNIX_SOCKET", "SSLKEYLOGFILE",
                          "GH_EDITOR", "GH_BROWSER"})
    environment[key] = std::nullopt;
  environment["GH_HOST"] = "github.com";
  environment["GH_PROMPT_DISABLED"] = "1";
  environment["GH_NO_UPDATE_NOTIFIER"] = "1";
  environment["GH_NO_EXTENSION_UPDATE_NOTIFIER"] = "1";
  environment["GH_NO_TELEMETRY"] = "1";
  environment["GH_PAGER"] = "cat";
  args.insert(args.begin(), executable_);
  return commands_.run(args, environment, cancel);
}

AccountResult Cli::active(const std::atomic<bool> *cancel) const {
  if (cancelled(cancel)) return result(gh::State::Cancelled, "Cancelled.");
  if (executable_.empty()) return result(gh::State::MissingTool, "Install GitHub CLI to use GitHub accounts.");
  auto output = run({"api", "--hostname", "github.com", "user", "--jq", ".login"}, cancel);
  if (cancelled(cancel)) return result(gh::State::Cancelled, "Cancelled.");
  if (output.code == 403) return result(gh::State::Denied, "GitHub denied access to the account.");
  if (!output.out.empty() && output.out.back() == '\n') output.out.pop_back();
  if (!output.out.empty() && output.out.back() == '\r') output.out.pop_back();
  if (output.code != 0 || output.truncated || !valid_login(output.out))
    return result(gh::State::SignIn, "Could not verify the active account. Check connectivity and GitHub CLI sign-in.");
  auto checked = result(gh::State::Ok, "Signed in.");
  checked.active = std::move(output.out);
  return checked;
}

AccountResult Cli::accounts(const std::atomic<bool> *cancel) const {
  if (cancelled(cancel) || executable_.empty()) return active(cancel);
  const auto help = run({"auth", "status", "--help"}, cancel);
  std::vector<std::string> args{"auth", "status", "--hostname", "github.com", "--json", "hosts", "--jq",
      "[(.hosts[\"github.com\"] // [])[] | {login, state, active}]"};
  if (help.code == 0 && !help.truncated && help.out.find("--no-refresh") != std::string::npos)
    args.emplace_back("--no-refresh");
  const auto rows = parse_accounts(run(std::move(args), cancel));
  auto checked = active(cancel);
  if (checked.state == gh::State::Cancelled) return checked;
  if (rows) {
    checked.accounts = *rows;
    for (auto &row : checked.accounts) row.active = same_login(row.login, checked.active);
  } else if (checked.state == gh::State::Ok) {
    checked.message = "Signed in. Update GitHub CLI to list stored accounts.";
  }
  return checked;
}

AccountResult Cli::switch_account(const std::string &login, const std::atomic<bool> *cancel) const {
  if (cancelled(cancel) || executable_.empty()) return active(cancel);
  if (!valid_login(login)) return result(gh::State::Invalid, "Select a valid GitHub account.");
  const auto switched = run({"auth", "switch", "--hostname", "github.com", "--user", login}, cancel);
  if (cancelled(cancel)) return result(gh::State::Cancelled, "Check the active account before trying again.");
  if (switched.code != 0 || switched.truncated)
    return result(gh::State::Failed, "Could not switch GitHub accounts. Check the active account and retry.");
  auto checked = active(cancel);
  if (checked.state != gh::State::Ok) return checked;
  if (!same_login(checked.active, login))
    return result(gh::State::Invalid, "The selected account could not be verified. Check the active account and retry.");
  checked.message = "Switched GitHub account.";
  return checked;
}

std::string repository_key(const std::string &url) {
  const auto repository = gh::parse_repo(url);
  return repository ? to_lower(repository->url()) : std::string();
}

bool matches_preference(const std::string &active, const std::string &preferred) {
  return valid_login(active) && (preferred.empty() || same_login(active, preferred));
}

std::string load_preference(const std::filesystem::path &local_directory, const std::string &url) {
  const auto path = preference_path(local_directory, url);
  std::string login;
  if (path.empty() || !fs::read_prefix(path.u8string(), 101, login) || !valid_login(login)) return {};
  return login;
}

bool save_preference(const std::filesystem::path &local_directory, const std::string &url, const std::string &login) {
  namespace filesystem = std::filesystem;
  const auto path = preference_path(local_directory, url);
  if (path.empty() || !valid_login(login)) return false;
  std::error_code error;
  filesystem::create_directories(path.parent_path(), error);
  if (error) return false;
  const auto staging = path.parent_path() / ("pending-" + std::to_string(
      std::chrono::steady_clock::now().time_since_epoch().count()));
  if (!filesystem::create_directory(staging, error) || error) return false;
  const auto file = staging / "account";
  if (fs::write_file(file.u8string(), login)) filesystem::rename(file, path, error);
  else error = std::make_error_code(std::errc::io_error);
  std::error_code cleanup;
  filesystem::remove(file, cleanup);
  filesystem::remove(staging, cleanup);
  return !error;
}

}  // namespace bl::artist126::accounts
