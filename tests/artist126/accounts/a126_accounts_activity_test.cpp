// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/accounts/a126_accounts_activity.h"

#ifndef A126_ACCOUNTS_SERVICE_ONLY
#include "../../../src/editor/version_control.h"
#endif

namespace {
namespace account = bl::artist126::accounts;
namespace github = bl::project_github;
using Args = std::vector<std::string>;

constexpr char diagnostic[] = "fixture-private-diagnostic";
constexpr char repository[] = "https://github.com/Studio/Room";
constexpr char events[] = R"([
  {"type":"PushEvent","repository":"Studio/Room","created_at":"2026-10-01T12:34:56Z"},
  {"type":"PullRequestEvent","repository":"Studio/Desk","created_at":"2026-10-01T11:22:33Z"}
])";
const Args login_call{"fixture-gh", "api", "--hostname", "github.com", "user", "--jq", ".login"};

bool api_read(const Args &args, const std::string &endpoint_prefix) {
  return args.size() == 7 && args[0] == "fixture-gh" && args[1] == "api" && args[2] == "--hostname" &&
         args[3] == "github.com" && args[4].find(endpoint_prefix) == 0 && args[5] == "--jq";
}

bool review_read(const Args &args) {
  return args == Args{"fixture-gh", "pr", "view", "12", "--repo", "github.com/Studio/Room",
                      "--json", "reviewDecision", "--jq", "[.reviewDecision]"};
}

struct ActivityFixture {
  std::string active = "artist-a", active_after_read;
  github::Output event_reply{0, events}, review_reply{0, R"(["APPROVED"])"};
  std::vector<Args> calls;
  bool unexpected = false;
  std::atomic<bool> cancel{false};
  bool cancel_read = false;

  github::Commands commands() {
    return {
      [](const std::string &name) { return name == "gh" ? "fixture-gh" : ""; },
      [this](const Args &args, const github::Env &, const std::atomic<bool> *) -> github::Output {
        calls.push_back(args);
        if (api_read(args, "user") && args.back() == "{login,id,name}")
          return {0, "{\"login\":\"" + active + "\",\"id\":42,\"name\":\"Artist\"}"};
        if (args == Args{"fixture-gh", "auth", "login", "--hostname", "github.com", "--git-protocol",
                         "https", "--web", "--clipboard"}) return {0, {}};
        if (args == login_call) return {0, active + "\r\n"};
        if (args == Args{"fixture-gh", "auth", "status", "--help"}) return {0, "--no-refresh"};
        if (args.size() > 5 && args[1] == "auth" && args[2] == "status" &&
            args[3] == "--hostname" && args[4] == "github.com") {
          return {0, R"([{"login":"artist-a","state":"success","active":true},{"login":"artist-b","state":"success","active":false}])"};
        }
        if (api_read(args, "users/artist-a/events?") || review_read(args)) {
          if (!active_after_read.empty()) active = active_after_read;
          if (cancel_read) cancel.store(true);
          return review_read(args) ? review_reply : event_reply;
        }
        if (api_read(args, "user/repos?")) {
          return {0, R"([{"full_name":"Studio/Room","visibility":"public","pull":true,"push":false}])"};
        }
        unexpected = true;
        return {1, diagnostic};
      }
    };
  }

  account::AccountActivity activity(const std::string &preferred = {}) {
    const auto fixture = commands();
    return account::account_activity(account::Cli(&fixture), "artist-a", preferred, &cancel);
  }

  account::PullReview review() {
    const auto fixture = commands();
    return account::pull_review(account::Cli(&fixture), {"Studio", "Room"}, 12, "artist-a", &cancel);
  }
};

void check_no_activity(const account::AccountActivity &reply, github::State state) {
  CHECK(reply.state == state);
  CHECK(reply.events.empty());
  CHECK(reply.message.find(diagnostic) == std::string::npos);
}

#ifndef A126_ACCOUNTS_SERVICE_ONLY
struct AccountsPanel {
  ActivityFixture cli;
  std::vector<github::Request> github_calls;
  std::vector<project_git::Operation> git_calls;
  const std::string commit = std::string(40, 'a');
  Editor editor;

  AccountsPanel() {
    editor.init_headless(1150, 950);
    editor.record_buttons_for_test(true);
    account::set_commands_for_test(state(), cli.commands());
    state().git_execute = [this](const project_git::Request &request, const std::atomic<bool> *) {
      git_calls.push_back(request.operation);
      project_git::Result result;
      result.ok = result.has_repository = true;
      result.initial_publish_safe = true;
      result.branch = "topic";
      result.snapshot = "fixture-index";
      result.head_oid = commit;
      result.origin_url = repository;
      return result;
    };
    state().github_execute = [this](const github::Request &request, const std::atomic<bool> *) {
      github_calls.push_back(request);
      github::Result result;
      result.state = github::State::Ok;
      result.account = cli.active;
      if (request.op == github::Op::PreparePublish) {
        result.commit = commit;
        result.files = {"Assets/Room.scene"};
      }
      if (request.op == github::Op::List || request.op == github::Op::View) {
        github::Pull pull;
        pull.number = 12;
        pull.title = "Lighting";
        pull.base = "main";
        pull.head = "topic";
        pull.files = {{"Assets/Room.scene", 3, 2}};
        pull.checks = {{"Windows", "SUCCESS"}};
        result.pulls = {std::move(pull)};
      }
      return result;
    };
    editor.command(strprintf("layout L(%d:0)", static_cast<int>(WindowKind::VersionControl)));
    settle();
  }

  VersionControlState &state() { return editor.version_control_for_test(); }

  void settle() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    do {
      editor.step_frame_headless();
      if (!state().busy()) {
        editor.step_frame_headless();
        return;
      }
      std::this_thread::yield();
    } while (std::chrono::steady_clock::now() < deadline);
    CHECK(!state().busy());
  }

  bool shows(const std::string &label) {
    Recti rect;
    return editor.button_rect_for_test(label, rect);
  }

  bool click(const std::string &label) {
    Recti rect;
    const bool found = editor.button_rect_for_test(label, rect);
    if (!found) std::printf("    missing button: %s\n", label.c_str());
    CHECK(found);
    if (!found) return false;
    r34_click(editor, rect.x + rect.w / 2, rect.y + rect.h / 2);
    settle();
    return true;
  }

  bool type_at_end(const std::string &label, const std::string &ascii) {
    Recti rect{};
    for (const auto &control : editor.ui_for_test().controls)
      if (control.label == label && std::string(control.kind) == "text") rect = control.r.intersect(control.clip);
    CHECK(rect.w > 0 && rect.h > 0);
    if (rect.w <= 0 || rect.h <= 0) return false;
    r34_click(editor, rect.x + 2, rect.y + rect.h / 2);
    send_key(platform::KEY_END);
    std::vector<platform::Event> text;
    for (unsigned char ch : ascii) {
      platform::Event event;
      event.type = R34ET::Text;
      event.codepoint = ch;
      text.push_back(event);
    }
    editor.step_frame_headless(text);
    send_key(platform::KEY_ENTER);
    return true;
  }

  void send_key(int key) {
    platform::Event event;
    event.type = R34ET::KeyDown;
    event.key = key;
    editor.step_frame_headless({event});
    event.type = R34ET::KeyUp;
    editor.step_frame_headless({event});
  }

  size_t requests(github::Op op) const {
    return std::count_if(github_calls.begin(), github_calls.end(), [op](const auto &request) { return request.op == op; });
  }
};
#endif
}  // namespace

void test_a126_accounts_activity() {
  test("GitHub activity shows recent repository events for the verified account", [] {
    ActivityFixture fixture;
    const auto reply = fixture.activity("Artist-A");
    CHECK(reply.state == github::State::Ok && reply.account == "artist-a");
    CHECK(reply.events.size() == 2);
    if (reply.events.size() == 2) {
      CHECK(reply.events[0].type == "PushEvent" && reply.events[0].repository.url() == repository);
      CHECK(reply.events[0].created_at == "2026-10-01T12:34:56Z");
      CHECK(reply.events[1].type == "PullRequestEvent");
      CHECK(reply.events[1].repository.url() == "https://github.com/Studio/Desk");
    }
    CHECK(!fixture.unexpected && fixture.calls.size() == 3);
    if (fixture.calls.size() == 3) {
      CHECK(fixture.calls.front() == login_call && fixture.calls.back() == login_call);
      CHECK(api_read(fixture.calls[1], "users/artist-a/events?") &&
            fixture.calls[1][4] == "users/artist-a/events?per_page=" + std::to_string(account::activity_limit));
    }
    fixture.event_reply.out = "[]";
    const auto empty = fixture.activity();
    CHECK(empty.state == github::State::Ok && empty.events.empty());
  });

  test("GitHub activity includes display-only repository names beside other events", [] {
    ActivityFixture fixture;
    fixture.event_reply.out.replace(fixture.event_reply.out.find("Studio/Desk"), 11, "Studio/-exports");
    const auto reply = fixture.activity();
    CHECK(reply.state == github::State::Ok && reply.events.size() == 2);
    if (reply.events.size() != 2) return;
    CHECK(reply.events[0].repository.url() == repository);
    CHECK(reply.events[1].repository.url() == "https://github.com/Studio/-exports");
    CHECK(!github::parse_repo(reply.events[1].repository.url()));
  });

  test("GitHub activity withholds stale, cancelled and inaccessible account data", [] {
    ActivityFixture fixture;
    check_no_activity(fixture.activity("artist-b"), github::State::Invalid);
    CHECK(fixture.calls == std::vector<Args>{login_call});
    fixture.active_after_read = "artist-b";
    check_no_activity(fixture.activity(), github::State::Invalid);
    fixture.active_after_read.clear();
    fixture.calls.clear();
    check_no_activity(fixture.activity(), github::State::Invalid);
    CHECK(fixture.calls == std::vector<Args>{login_call});
    fixture.active = "artist-a";
    fixture.cancel_read = true;
    fixture.calls.clear();
    check_no_activity(fixture.activity(), github::State::Cancelled);
    CHECK(fixture.calls.size() == 2);
    fixture.cancel.store(false);
    fixture.cancel_read = false;
    fixture.event_reply = {403, diagnostic};
    check_no_activity(fixture.activity(), github::State::Denied);
    fixture.event_reply.code = 401;
    check_no_activity(fixture.activity(), github::State::SignIn);
    fixture.event_reply.code = 1;
    check_no_activity(fixture.activity(), github::State::Failed);
  });

  test("GitHub activity discards incomplete or malformed event pages", [] {
    ActivityFixture fixture;
    for (const auto *body : {
        R"([{"type":"PushEvent","repository":"Studio/Room","created_at":"2026-10-01T12:34:56Z"},)",
        R"([{"type":"PushEvent","repository":"Studio/Room?token=fixture","created_at":"2026-10-01T12:34:56Z"}])",
        R"([{"type":"PushEvent","repository":"Studio/Room","created_at":"yesterday"}])"}) {
      fixture.event_reply = {0, body};
      check_no_activity(fixture.activity(), github::State::Failed);
    }
    fixture.event_reply = {0, events, true};
    check_no_activity(fixture.activity(), github::State::Failed);
  });

  test("GitHub pull review displays decisions and handles unavailable status", [] {
    struct Case {
      const char *reply;
      account::ReviewDecision decision;
      const char *label;
    };
    ActivityFixture fixture;
    for (const auto &item : {
        Case{R"(["APPROVED"])", account::ReviewDecision::Approved, "Approved"},
        Case{R"(["CHANGES_REQUESTED"])", account::ReviewDecision::ChangesRequested, "Changes requested"},
        Case{R"(["REVIEW_REQUIRED"])", account::ReviewDecision::ReviewRequired, "Review required"},
        Case{R"([""])", account::ReviewDecision::None, "No review decision"},
        Case{"[null]", account::ReviewDecision::None, "No review decision"}}) {
      fixture.review_reply = {0, item.reply};
      fixture.calls.clear();
      const auto result = fixture.review();
      CHECK(result.state == github::State::Ok && result.account == "artist-a");
      CHECK(result.decision == item.decision && std::string(account::review_label(result)) == item.label);
      CHECK(fixture.calls.size() == 3 && review_read(fixture.calls[1]));
    }
    fixture.review_reply = {0, R"(["UNKNOWN"])"};
    CHECK(fixture.review().state == github::State::Failed);
    fixture.review_reply = {403, diagnostic};
    const auto denied = fixture.review();
    CHECK(denied.state == github::State::Denied);
    CHECK(std::string(account::review_label(denied)) == "Review status unavailable");
    CHECK(denied.message.find(diagnostic) == std::string::npos);
    fixture.review_reply = {1, diagnostic};
    CHECK(fixture.review().state == github::State::Failed);
    fixture.review_reply = {0, R"(["APPROVED"])"};
    fixture.active_after_read = "artist-b";
    const auto stale = fixture.review();
    CHECK(stale.state == github::State::Invalid && stale.decision == account::ReviewDecision::None);
    CHECK(std::string(account::review_label(stale)) == "Review status unavailable");
  });

#ifndef A126_ACCOUNTS_SERVICE_ONLY
  test("Browser sign-in supplies the verified author without sending project files", [] {
    AccountsPanel panel;
    auto commands = panel.cli.commands();
    std::vector<std::string> pages;
    commands.open_browser = [&](const std::string &url) { pages.push_back(url); };
    account::set_commands_for_test(panel.state(), std::move(commands));
    if (!panel.click("GitHub") || !panel.click("Sign in and copy device code")) return;
    CHECK(pages == std::vector<std::string>{"https://github.com/login/device"});
    const auto &profile = panel.state().verified_account;
    CHECK(profile && profile->login == "artist-a" && profile->id == 42);
    CHECK(!panel.cli.unexpected && panel.github_calls.empty());
  });

  test("Version Control closes browser sign-in instructions without running GitHub CLI", [] {
    AccountsPanel panel;
    if (!panel.click("GitHub") || !panel.click("Sign in with GitHub CLI")) return;
    CHECK(panel.shows("Open GitHub device sign-in"));
    if (!panel.click("Cancel sign-in")) return;
    CHECK(!panel.shows("Open GitHub device sign-in"));
    CHECK(panel.shows("Sign in with GitHub CLI"));
    CHECK(panel.state().notice.find("Stop the sign-in command from your terminal") != std::string::npos);
    CHECK(panel.github_calls.empty() && panel.cli.calls.empty());
  });

  test("Version Control verifies the expected login before closing browser sign-in", [] {
    AccountsPanel panel;
    if (!panel.click("GitHub") || !panel.click("Check GitHub account") ||
        !panel.click("Sign in with GitHub CLI") || !panel.type_at_end("Expected GitHub login", "artist-b")) return;
    if (!panel.click("Check GitHub account")) return;
    CHECK(panel.shows("Open GitHub device sign-in") && panel.shows("Cancel sign-in"));
    if (!panel.click("Verify completed sign-in")) return;
    CHECK(panel.state().notice.find("active as artist-a") != std::string::npos);
    CHECK(panel.state().notice.find("signing in as artist-b") != std::string::npos);
    CHECK(panel.shows("Open GitHub device sign-in") && panel.shows("Cancel sign-in"));

    panel.cli.active = "artist-b";
    if (!panel.click("Verify completed sign-in")) return;
    CHECK(panel.state().notice == "Signed in as artist-b.");
    CHECK(panel.state().verified_account && panel.state().verified_account->login == "artist-b");
    CHECK(!panel.shows("Open GitHub device sign-in") && !panel.shows("Cancel sign-in"));
    CHECK(panel.shows("Sign in with GitHub CLI"));
    CHECK(panel.github_calls.empty() && !panel.cli.unexpected);
  });

  test("Version Control opens a read-only repository and reviews private creation from Repositories", [] {
    AccountsPanel panel;
    if (!panel.click("Refresh status") || !panel.click("GitHub") || !panel.click("Check GitHub account") ||
        !panel.click("Repositories") || !panel.click("Refresh Repositories") || !panel.click("Open Studio/Room")) return;
    if (!panel.click("Review clone")) return;
    CHECK(panel.state().notice.find("absolute destination") != std::string::npos);
    CHECK(!panel.shows("Confirm GitHub action"));
    const auto destination = std::filesystem::absolute(std::filesystem::u8path(test_dir()) / "accounts-clone").generic_u8string();
    if (!panel.type_at_end("New or empty destination folder", destination) || !panel.click("Review clone")) return;
    CHECK(panel.requests(github::Op::Clone) == 0);
    if (!panel.click("Confirm GitHub action")) return;
    CHECK(panel.requests(github::Op::Clone) == 1);
    if (panel.github_calls.empty()) return;
    const auto &clone = panel.github_calls.back();
    CHECK(clone.op == github::Op::Clone && clone.confirmed && clone.repo_url == repository);
    CHECK(clone.account == "artist-a" && clone.project == std::filesystem::u8path(destination));
    CHECK(panel.shows("Open cloned project in new editor"));
    if (!panel.type_at_end("GitHub repository HTTPS URL", "-other")) return;
    CHECK(panel.shows("Use project origin"));
    CHECK(!panel.shows("Open cloned project in new editor"));
    CHECK(panel.requests(github::Op::Clone) == 1);

    if (!panel.click("Repositories") || !panel.click("Create Private Repository") ||
        !panel.type_at_end("GitHub repository HTTPS URL", "lighting") ||
        !panel.click("Review files for private repository")) return;
    const auto &preview = panel.github_calls.back();
    CHECK(preview.op == github::Op::PreparePublish && preview.account == "artist-a");
    CHECK(preview.repo_url == "https://github.com/artist-a/lighting");
    CHECK(panel.requests(github::Op::CreatePrivate) == 0);
    CHECK(panel.shows("Confirm GitHub action"));
    if (!panel.click("Back to editing")) return;
    CHECK(panel.requests(github::Op::CreatePrivate) == 0);
    CHECK(std::find(panel.git_calls.begin(), panel.git_calls.end(), project_git::Operation::Manifest) != panel.git_calls.end());
    CHECK(std::find(panel.git_calls.begin(), panel.git_calls.end(), project_git::Operation::AttachRemote) == panel.git_calls.end());
    CHECK(std::find(panel.git_calls.begin(), panel.git_calls.end(), project_git::Operation::Push) == panel.git_calls.end());
  });

  test("Version Control refreshes Activity and pull details and keeps Project Git usable offline", [] {
    AccountsPanel panel;
    if (!panel.click("Refresh status") || !panel.click("GitHub") || !panel.click("Check GitHub account")) return;
    panel.cli.calls.clear();
    if (!panel.click("Activity") || !panel.click("Refresh Account Activity")) return;
    CHECK(panel.state().notice == "Account activity refreshed.");
    CHECK(panel.cli.calls.size() == 3);
    if (!panel.click("Pull requests") || !panel.click("Refresh pull requests") || !panel.click("#12  Lighting")) return;
    CHECK(panel.requests(github::Op::List) == 1 && panel.requests(github::Op::View) == 1);
    CHECK(!panel.cli.unexpected && std::any_of(panel.cli.calls.begin(), panel.cli.calls.end(), review_read));
    CHECK(panel.shows("Back to pull requests"));
    if (!panel.click("Back to pull requests")) return;
    panel.cli.active_after_read = "artist-b";
    if (!panel.click("#12  Lighting")) return;
    CHECK(!panel.shows("Back to pull requests") && !panel.shows("#12  Lighting"));
    CHECK(panel.state().notice.find("active GitHub account changed") != std::string::npos);

    panel.cli.active = "artist-a";
    panel.cli.active_after_read.clear();
    panel.cli.event_reply = {1, diagnostic};
    if (!panel.click("Check GitHub account") || !panel.click("Activity") || !panel.click("Refresh Account Activity")) return;
    CHECK(panel.state().notice.find("connectivity") != std::string::npos);
    CHECK(panel.state().notice.find(diagnostic) == std::string::npos);
    if (!panel.click("Project Git") || !panel.click("Refresh status")) return;
    CHECK(panel.state().repository && panel.state().branch == "topic");
    CHECK(panel.git_calls.size() >= 2 && panel.git_calls.back() == project_git::Operation::Status);
  });
#endif
}
