// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/accounts/a126_accounts_repos.h"

namespace {
namespace account = bl::artist126::accounts;
namespace github = bl::project_github;
using Args = std::vector<std::string>;

constexpr char repository_rows[] = R"([
  {"full_name":"Studio/Commons","visibility":"public","pull":true,"push":false},
  {"full_name":"Studio/Dressing","visibility":"private","pull":true,"push":true},
  {"full_name":"Studio/Lighting","visibility":"internal","pull":null,"push":null},
  {"full_name":"Studio/Transfer","visibility":"public","pull":true,"push":null}
])";
constexpr char diagnostic[] = "fixture-private-diagnostic";

struct RepositoryFixture {
  std::string before = "Artist-A", after = "Artist-A";
  github::Output reply{0, repository_rows};
  std::atomic<bool> cancel{false};
  bool cancel_fetch = false;
  bool cancel_verification = false;
  bool fetched = false;
  std::vector<Args> calls;

  account::RepositoryPage load(int page = 1, const std::string &expected = "artist-a") {
    const github::Commands commands{
      [](const std::string &name) { return name == "gh" ? "fixture-gh" : ""; },
      [this](const Args &args, const github::Env &env, const std::atomic<bool> *token) -> github::Output {
        calls.push_back(args);
        CHECK(token == &cancel);
        CHECK(env.count("GH_HOST") && env.at("GH_HOST") == "github.com");
        CHECK(env.count("GH_TOKEN") && !env.at("GH_TOKEN"));
        if (args == Args{"fixture-gh", "api", "--hostname", "github.com", "user", "--jq", ".login"}) {
          if (fetched && cancel_verification) cancel.store(true);
          return {0, (fetched ? after : before) + "\r\n"};
        }
        if (args.size() == 7 && args[1] == "api" && args[2] == "--hostname" && args[3] == "github.com" &&
            args[4].find("user/repos?") == 0 && args[5] == "--jq") {
          fetched = true;
          if (cancel_fetch) cancel.store(true);
          return reply;
        }
        CHECK(false);
        return {1, diagnostic};
      }
    };
    return account::repositories(account::Cli(&commands), expected, page, &cancel);
  }

  std::vector<std::string> endpoints() const {
    std::vector<std::string> values;
    for (const auto &call : calls) values.push_back(call.size() > 4 ? call[4] : "");
    return values;
  }
};

std::string page_rows(int count) {
  std::string rows = "[";
  for (int i = 0; i < count; ++i) {
    if (i != 0) rows += ',';
    rows += R"({"full_name":"Studio/Scene)" + std::to_string(i) + R"(","visibility":"private","pull":true,"push":true})";
  }
  return rows + ']';
}

void check_empty(const account::RepositoryPage &page, github::State state) {
  CHECK(page.state == state);
  CHECK(page.rows.empty() && !page.has_next);
  CHECK(page.message.find(diagnostic) == std::string::npos);
}
}  // namespace

void test_a126_accounts_repos() {
  test("GitHub repositories show visibility and available access for the verified account", [] {
    RepositoryFixture fixture;
    const auto page = fixture.load(2);
    CHECK(page.state == github::State::Ok && page.account == "Artist-A" && page.page == 2 && !page.has_next);
    const auto endpoint = "user/repos?per_page=" + std::to_string(account::repository_page_size) +
                          "&page=2&sort=full_name&direction=asc";
    CHECK(fixture.endpoints() == Args({"user", endpoint, "user"}));
    CHECK(page.rows.size() == 4);
    if (page.rows.size() != 4) return;
    const auto &rows = page.rows;
    CHECK(rows[0].repo.url() == "https://github.com/Studio/Commons");
    CHECK(rows[1].repo.url() == "https://github.com/Studio/Dressing");
    CHECK(rows[2].repo.url() == "https://github.com/Studio/Lighting");
    CHECK(rows[0].visibility == account::RepoVisibility::Public && rows[0].access == account::RepoAccess::ReadOnly);
    CHECK(rows[1].visibility == account::RepoVisibility::Private && rows[1].access == account::RepoAccess::Write);
    CHECK(rows[2].visibility == account::RepoVisibility::Internal && rows[2].access == account::RepoAccess::Unknown);
    CHECK(rows[3].access == account::RepoAccess::Unknown);
    CHECK(std::string(account::visibility_label(rows[0].visibility)) == "Public");
    CHECK(std::string(account::visibility_label(rows[1].visibility)) == "Private");
    CHECK(std::string(account::visibility_label(rows[2].visibility)) == "Internal");
    CHECK(std::string(account::access_label(rows[0].access)) == "Read-only access");
    CHECK(std::string(account::access_label(rows[1].access)) == "Write access");
    CHECK(std::string(account::access_label(rows[2].access)) == "Access not verified");
  });

  test("GitHub repository pages stop at the response limit and allow an empty next page", [] {
    RepositoryFixture fixture;
    fixture.reply.out = page_rows(account::repository_page_size);
    const auto full = fixture.load();
    CHECK(full.state == github::State::Ok && full.has_next && full.rows.size() == account::repository_page_size);
    fixture.reply.out = "[]";
    const auto empty = fixture.load(2);
    CHECK(empty.state == github::State::Ok && !empty.has_next && empty.rows.empty());
    fixture.reply.out = page_rows(account::repository_page_size + 1);
    check_empty(fixture.load(2), github::State::Failed);
  });

  test("GitHub repository pages retain display-only names and paginate normally", [] {
    RepositoryFixture fixture;
    fixture.reply.out = page_rows(account::repository_page_size);
    fixture.reply.out.replace(fixture.reply.out.find("Scene0"), 6, "-exports");
    const auto page = fixture.load();
    CHECK(page.state == github::State::Ok && page.has_next && page.rows.size() == account::repository_page_size);
    if (page.rows.size() < 2) return;
    CHECK(page.rows[0].repo.url() == "https://github.com/Studio/-exports");
    CHECK(!github::parse_repo(page.rows[0].repo.url()));
    CHECK(github::parse_repo(page.rows[1].repo.url()).has_value());

    fixture.reply.out.replace(fixture.reply.out.find("Studio/Scene1"), 13, "studio/-EXPORTS");
    check_empty(fixture.load(), github::State::Failed);
  });

  test("GitHub repositories are withheld when the account changes before or during refresh", [] {
    RepositoryFixture fixture;
    fixture.before = "artist-b";
    const auto early = fixture.load();
    check_empty(early, github::State::Invalid);
    CHECK(early.account == "artist-b" && fixture.endpoints() == Args({"user"}));
    fixture.before = "artist-a";
    fixture.after = "artist-b";
    fixture.calls.clear();
    const auto late = fixture.load();
    check_empty(late, github::State::Invalid);
    CHECK(late.account == "artist-b" && fixture.fetched && fixture.calls.size() == 3);
  });

  test("GitHub repository refresh discards responses on cancellation or loss of access", [] {
    RepositoryFixture fixture;
    fixture.cancel.store(true);
    check_empty(fixture.load(), github::State::Cancelled);
    CHECK(fixture.calls.empty());
    fixture.cancel.store(false);
    fixture.cancel_fetch = true;
    check_empty(fixture.load(), github::State::Cancelled);
    CHECK(fixture.fetched && fixture.calls.size() == 2);

    RepositoryFixture later;
    later.cancel_verification = true;
    check_empty(later.load(), github::State::Cancelled);
    CHECK(later.fetched && later.calls.size() == 3);

    RepositoryFixture offline;
    offline.reply = {1, diagnostic};
    const auto failed = offline.load();
    check_empty(failed, github::State::Failed);
    CHECK(failed.message.find("connectivity") != std::string::npos);
    offline.reply.code = 401;
    check_empty(offline.load(), github::State::SignIn);
    offline.reply.code = 403;
    check_empty(offline.load(), github::State::Denied);
  });

  test("GitHub repository refresh rejects incomplete rows and unusable repository links", [] {
    RepositoryFixture fixture;
    check_empty(fixture.load(0), github::State::Invalid);
    check_empty(fixture.load(1, ""), github::State::Invalid);
    CHECK(fixture.calls.empty());
    for (const auto &body : {
        R"([{"full_name":"Studio/Scene","visibility":"public","pull":true,"push":false},)",
        R"([{"full_name":"Studio/Scene","visibility":"public","pull":true,"push":false}]trailing)",
        R"([{"full_name":"Studio/Scene","visibility":"other","pull":true,"push":false}])",
        R"([{"full_name":"Studio/Scene","visibility":"public","pull":true,"push":"false"}])",
        R"([{"full_name":"Studio/Scene?other","visibility":"public","pull":true,"push":false}])",
        R"([{"full_name":"Studio/Scene","visibility":"public"},{"full_name":"studio/scene","visibility":"public"}])"}) {
      fixture.reply.out = body;
      check_empty(fixture.load(), github::State::Failed);
    }
    fixture.reply = {0, repository_rows, true};
    check_empty(fixture.load(), github::State::Failed);
    fixture.reply = {0, std::string(17 * 1024, ' ') + "[]"};
    check_empty(fixture.load(), github::State::Failed);
  });
}
