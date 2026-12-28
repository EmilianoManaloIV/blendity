// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/accounts/a126_accounts_auth.h"

namespace {
namespace account = bl::artist126::accounts;
namespace github = bl::project_github;
namespace disk = std::filesystem;
using Args = std::vector<std::string>;

constexpr char diagnostic[] = "Fixture only: device code WXYZ-9876, token fixture-secret-value";
constexpr char room[] = "https://github.com/Example/Room.git";
constexpr char studio[] = "https://github.com/Example/Studio";

bool has(const Args &args, const std::string &arg) {
  return std::find(args.begin(), args.end(), arg) != args.end();
}

struct AccountFixture {
  std::string active = "artist-a";
  bool installed = true;
  bool can_switch = true;
  bool apply_switch = true;
  int account_exit = 0;
  std::vector<Args> calls;

  github::Commands commands() {
    return {
      [this](const std::string &name) { return installed && name == "gh" ? "fixture-gh" : ""; },
      [this](const Args &args, const github::Env &env, const std::atomic<bool> *) -> github::Output {
        calls.push_back(args);
        for (const char *name : {"GH_TOKEN", "GITHUB_TOKEN", "GH_ENTERPRISE_TOKEN", "GITHUB_ENTERPRISE_TOKEN",
                                 "GH_DEBUG", "GH_REPO", "GH_FORCE_TTY"}) {
          const auto value = env.find(name);
          CHECK(value != env.end() && !value->second);
        }
        CHECK(env.count("GH_HOST") && env.at("GH_HOST") == "github.com");
        CHECK(env.count("GH_PROMPT_DISABLED") && env.at("GH_PROMPT_DISABLED") == "1");
        if (has(args, "api") && has(args, "user") && has(args, ".login")) {
          if (account_exit) return {account_exit, diagnostic};
          return {0, active + "\r\n"};
        }
        if (has(args, "auth") && has(args, "status") && has(args, "--help"))
          return {0, "fixture supports --no-refresh"};
        if (has(args, "auth") && has(args, "status") && has(args, "--json")) {
          CHECK(has(args, "--hostname") && has(args, "github.com"));
          CHECK(has(args, "--jq") && has(args, "--no-refresh") && !has(args, "--show-token"));
          return {0, R"([{"login":"artist-a","state":"success","active":true},{"login":"artist-b","state":"success","active":false}])"};
        }
        if (has(args, "auth") && has(args, "switch") && has(args, "--user") && has(args, "artist-b")) {
          if (!can_switch) return {1, diagnostic};
          if (apply_switch) active = "artist-b";
          return {0, diagnostic};
        }
        return {1, diagnostic};
      }
    };
  }
};
}  // namespace

void test_a126_accounts_repos();
void test_a126_accounts_activity();

void test_a126_accounts() {
  test_a126_accounts_repos();
  test_a126_accounts_activity();

  test("GitHub browser sign-in expires, cancels and can restart", [] {
    using namespace std::chrono_literals;
    using State = account::BrowserSignIn::State;
    account::BrowserSignIn sign_in;
    const account::BrowserSignIn::TimePoint now{};
    CHECK(std::string(account::device_url) == "https://github.com/login/device");
    CHECK(std::string(github::browser_login).find("--web") != std::string::npos);
    CHECK(sign_in.state(now) == State::Idle);
    sign_in.begin(now);
    CHECK(sign_in.state(now) == State::Waiting);
    CHECK(sign_in.state(now + 14min + 59s) == State::Waiting);
    CHECK(sign_in.state(now + 15min) == State::Expired);
    CHECK(!sign_in.complete(now + 15min));
    CHECK(sign_in.state(now + 15min) == State::Expired);
    sign_in.begin(now + 16min);
    CHECK(sign_in.state(now + 16min) == State::Waiting);
    sign_in.cancel();
    CHECK(sign_in.state(now + 17min) == State::Cancelled);
    CHECK(!sign_in.complete(now + 17min));
    sign_in.begin(now + 18min);
    CHECK(sign_in.complete(now + 19min));
    CHECK(sign_in.state(now + 19min) == State::Idle);
  });

  test("GitHub lists two accounts and verifies which account was switched", [] {
    AccountFixture fixture;
    const auto commands = fixture.commands();
    const account::Cli cli(&commands);
    const auto initial = cli.accounts();
    CHECK(initial.state == github::State::Ok && initial.active == "artist-a");
    CHECK(initial.accounts.size() == 2);
    if (initial.accounts.size() == 2) {
      CHECK(initial.accounts[0].login == "artist-a" && initial.accounts[0].valid && initial.accounts[0].active);
      CHECK(initial.accounts[1].login == "artist-b" && initial.accounts[1].valid && !initial.accounts[1].active);
    }
    fixture.apply_switch = false;
    const auto unverified = cli.switch_account("artist-b");
    CHECK(unverified.state == github::State::Invalid && unverified.active.empty());
    CHECK(fixture.active == "artist-a");
    fixture.apply_switch = true;
    const auto switched = cli.switch_account("artist-b");
    CHECK(switched.state == github::State::Ok && switched.active == "artist-b");
    CHECK(switched.message.find("fixture-secret-value") == std::string::npos);
    const auto refreshed = cli.accounts();
    CHECK(refreshed.state == github::State::Ok && refreshed.active == "artist-b");
    CHECK(refreshed.accounts.size() == 2);
    if (refreshed.accounts.size() == 2) {
      CHECK(!refreshed.accounts[0].active);
      CHECK(refreshed.accounts[1].active);
    }
  });

  test("GitHub account errors and cancelled requests keep credentials private", [] {
    AccountFixture fixture;
    auto commands = fixture.commands();
    fixture.installed = false;
    CHECK(account::Cli(&commands).accounts().state == github::State::MissingTool);
    CHECK(fixture.calls.empty());
    fixture.installed = true;
    const account::Cli cli(&commands);
    std::atomic<bool> cancel{true};
    CHECK(cli.switch_account("artist-b", &cancel).state == github::State::Cancelled);
    CHECK(fixture.calls.empty());

    fixture.account_exit = 401;
    const auto signed_out = cli.active();
    fixture.account_exit = 403;
    const auto denied = cli.active();
    fixture.can_switch = false;
    const auto failed_switch = cli.switch_account("artist-b");
    CHECK(signed_out.state == github::State::SignIn);
    CHECK(denied.state == github::State::Denied);
    CHECK(failed_switch.state == github::State::Failed);
    CHECK(fixture.active == "artist-a");
    for (const auto *reply : {&signed_out, &denied, &failed_switch}) {
      CHECK(reply->active.empty() && reply->accounts.empty());
      CHECK(reply->message.find("WXYZ-9876") == std::string::npos);
      CHECK(reply->message.find("fixture-secret-value") == std::string::npos);
    }
  });

  test("GitHub account preferences survive reopen and belong to each repository", [] {
    const auto root = disk::u8path(test_dir()) / "github-account-preferences";
    const auto legacy = root / "legacy-project.json";
    disk::create_directories(root);
    const std::string original = R"({"name":"Existing project"})";
    CHECK(fs::write_file(legacy.u8string(), original));
    CHECK(account::load_preference(root, room).empty());
    CHECK(account::matches_preference("artist-a", account::load_preference(root, room)));
    CHECK(account::save_preference(root, room, "artist-a"));
    CHECK(account::save_preference(root, studio, "artist-b"));
    CHECK(account::load_preference(root, "https://github.com/example/room") == "artist-a");
    CHECK(account::load_preference(root, studio) == "artist-b");
    CHECK(account::matches_preference("Artist-A", account::load_preference(root, room)));
    CHECK(!account::matches_preference("artist-a", account::load_preference(root, studio)));
    CHECK(!account::save_preference(root, room, diagnostic));
    CHECK(account::load_preference(root, room) == "artist-a");
    CHECK(!account::save_preference(root, "https://fixture-token@github.com/example/room", "artist-b"));
    CHECK(account::save_preference(root, room, "artist-b"));
    CHECK(account::load_preference(root, room) == "artist-b");
    CHECK(account::load_preference(root, studio) == "artist-b");
    std::string contents;
    CHECK(fs::read_prefix(legacy.u8string(), 128, contents) && contents == original);

    for (const auto &entry : disk::recursive_directory_iterator(root)) {
      if (!entry.is_regular_file()) continue;
      CHECK(fs::read_prefix(entry.path().u8string(), 128, contents));
      CHECK(contents.find("WXYZ-9876") == std::string::npos);
      CHECK(contents.find("fixture-secret-value") == std::string::npos);
      CHECK(contents.find("fixture-token") == std::string::npos);
    }
  });
}
