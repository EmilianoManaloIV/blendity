// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/command_capture.h"
#include "../src/core/project_git.h"
#include "../src/editor/artist126/accounts/a126_accounts_auth.h"

namespace {
namespace pg = bl::project_git;
using Output = bl::project_github::Output;
using Access = pg::PushAccess;

std::string permission(const std::string &level) {
  return R"({"data":{"viewer":{"login":"Artist"},"repository":{"nameWithOwner":"Studio/Room",)"
         R"("isArchived":false,"isDisabled":false,"viewerPermission":")" + level + R"("}}})";
}

struct AuthorFixture {
  std::filesystem::path root = std::filesystem::absolute(std::filesystem::u8path(test_dir())) /
                               ("author-" + std::to_string(test_run_stamp()));
  std::string git;
  pg::Environment env;
  pg::Environment push_env;
  std::vector<std::string> push_args;

  pg::Result run(pg::Request q) {
    q.root = root;
    return pg::execute(q, nullptr, [&](const auto &args, pg::Environment child, const auto *cancel) {
      CHECK(child.at("GIT_CONFIG_GLOBAL") == "NUL" || child.at("GIT_CONFIG_GLOBAL") == "/dev/null");
      child["GIT_ALLOW_PROTOCOL"] = "";
      if (std::find(args.begin(), args.end(), "push") != args.end()) {
        push_env = child;
        push_args = args;
        return pg::CommandResult{1, {}, "rejected", false};
      }
      if (git.empty()) {
        git = args.front();
        env = child;
      }
      auto r = bl::sys::run_captured(args, child, cancel);
      return pg::CommandResult{r.exit_code, r.stdout_bytes, r.stderr_bytes, r.truncated};
    });
  }

  std::string config() const {
    std::ifstream f(root / ".git" / "config", std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
  }

  void check_commit(pg::Request q, const std::string &expected) {
    const auto before = config();
    auto status = run({});
    q.snapshot = status.snapshot;
    if (q.author_name.empty()) {
      auto preview = pg::resolve_author(status.repository_author, q.verified_account);
      CHECK(preview.name + " <" + preview.email + ">" == expected);
    }
    auto result = run(q);
    CHECK(result.ok);
    CHECK(before == config());
    if (!result.ok) return;
    auto log = bl::sys::run_captured({git, "-C", root.u8string(), "log", "-1",
                                     "--format=format:%an <%ae>|%cn <%ce>"}, env);
    CHECK(log.exit_code == 0);
    CHECK(log.stdout_bytes == expected + "|" + expected);
  }
};
}  // namespace

void run_git_author_tests() {
  test("GitHub login, switching, review and push use one account directory", [] {
    namespace gh = bl::project_github;
    // Simulate a parent with GH_CONFIG_DIR pointing at Alice and a default store for Artist.
    auto selected = [](const gh::Env &env) -> std::string {
      const auto dir = env.find("GH_CONFIG_DIR");
      return dir != env.end() && !dir->second ? "Artist" : "Alice";
    };
    gh::Commands commands;
    commands.find = [](const auto &) { return std::string("fixture-gh"); };
    commands.open_browser = [](const auto &) {};
    commands.run = [&](const auto &args, const gh::Env &env, const auto *) -> Output {
      auto user = selected(env);
      CHECK(user == "Artist");
      if (args[1] == "auth") return {0, {}};
      if (args.back() == ".login") return {0, user};
      if (args.back() == "{login,id,name}") return {0, "{\"login\":\"" + user + "\",\"id\":42}"};
      return {0, permission(user == "Artist" ? "WRITE" : "READ")};
    };
    gh::Request login;
    login.op = gh::Op::BrowserLogin;
    CHECK(gh::execute(login, nullptr, &commands).account == "Artist");
    login.op = gh::Op::Account;
    CHECK(gh::execute(login, nullptr, &commands).account == "Artist");
    bl::artist126::accounts::Cli cli(&commands);
    CHECK(cli.switch_account("Artist").active == "Artist");
    auto query = [&](const auto &args) { return cli.run(args); };
    auto profile = pg::verify_author("Artist", query);
    CHECK(profile.has_value());
    if (!profile) return;
    const std::string origin = "https://github.com/studio/room.git";
    CHECK(pg::check_push_access(origin, profile->login, query) == Access::Allowed);
    CHECK(pg::check_push_access(origin, "Alice", query) == Access::AccountChanged);

    AuthorFixture f;
    CHECK(std::filesystem::create_directories(f.root));
    pg::Request q;
    q.operation = pg::Operation::Init;
    CHECK(f.run(q).ok);
    std::ofstream(f.root / "room.txt") << "review\n";
    q.operation = pg::Operation::Commit;
    q.message = "Room";
    q.editor_ready = q.auto_stage = true;
    q.paths = {"room.txt"};
    q.verified_account = profile;
    f.check_commit(q, "Artist <42+Artist@users.noreply.github.com>");
    auto state = f.run({});
    pg::Request push;
    push.operation = pg::Operation::AttachRemote;
    push.origin_url = origin;
    push.confirmed = push.editor_ready = true;
    push.snapshot = state.snapshot;
    push.expected_head = state.head_oid;
    CHECK(f.run(push).ok);
    state = f.run({});
    push.snapshot = state.snapshot;
    push.branch = state.branch;
    push.operation = pg::Operation::Push;
    push.verified_account = pg::VerifiedAccount{"bad\nlogin", 42, {}};
    CHECK(!f.run(push).ok && f.push_args.empty());
    push.verified_account = profile;
    const auto rejected = f.run(push);
    CHECK(!rejected.ok && rejected.error.find("selected account") != std::string::npos);
    CHECK(selected(f.push_env) == profile->login);
    CHECK(std::find(f.push_args.begin(), f.push_args.end(), "credential.username=Artist") != f.push_args.end());
    CHECK(f.run({}).head_oid == state.head_oid);
  });

  test("Only the signed-in artist can supply the private commit address", [] {
    Output reply{0, R"({"login":"Artist","id":42,"name":"Studio Artist","email":"personal@example.invalid"})"};
    auto query = [&](const auto &args) {
      CHECK(args.back() == "{login,id,name}");
      return reply;
    };
    auto profile = pg::verify_author("artist", query);
    CHECK(profile && profile->name == "Studio Artist" && profile->id == 42);
    auto author = pg::resolve_author({}, profile);
    CHECK(author.email == "42+Artist@users.noreply.github.com");
    pg::RepositoryAuthor local;
    local.email = "custom@example.invalid";
    auto fallback = pg::resolve_author(local, pg::VerifiedAccount{"Next", 99, "Bad\nName"});
    CHECK(fallback.name == "Next" && fallback.email == "custom@example.invalid");
    CHECK(!pg::verify_author("Other", query));
    reply.truncated = true;
    CHECK(!pg::verify_author("artist", query));
    reply = {0, R"({"login":"Artist","id":0})"};
    CHECK(!pg::verify_author("artist", query));
    reply = {-1, {}};
    CHECK(!pg::verify_author("artist", query));
  });

  test("Push requires fresh write access for the reviewed repository and active viewer", [] {
    const std::string origin = "https://github.com/studio/room.git";
    Output reply{0, permission("WRITE")};
    auto query = [&](const auto &args) {
      CHECK(std::find(args.begin(), args.end(), "graphql") != args.end());
      CHECK(std::find(args.begin(), args.end(), "owner=studio") != args.end());
      return reply;
    };
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Allowed);
    CHECK(pg::check_push_access(origin, "other", query) == Access::AccountChanged);
    CHECK(pg::check_push_access("https://github.com/studio/new", "artist", query) == Access::Unavailable);
    reply.out = permission("WRITE");
    reply.out.insert(1, R"("errors":[{"message":"Partial response"}],)");
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Unavailable);
    reply.out = permission("ADMIN");
    reply.out.replace(reply.out.rfind("false"), 5, "true");
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Denied);
    reply.out = permission("READ");
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Denied);
    reply.out = permission("MAINTAIN");
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Allowed);
    reply.out.replace(reply.out.find("false"), 5, "true");
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Denied);
    reply.out = permission("UNKNOWN");
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Unavailable);
    reply = {0, permission("ADMIN"), true};
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Unavailable);
    reply = {-1, permission("WRITE")};
    CHECK(pg::check_push_access(origin, "artist", query) == Access::Unavailable);
  });

  test("Offline commits preserve each repository override across account switches", [] {
    AuthorFixture f;
    CHECK(std::filesystem::create_directories(f.root));
    pg::Request q;
    q.operation = pg::Operation::Init;
    const auto init = f.run(q);
    CHECK(init.ok);
    if (!init.ok) return;
    q.operation = pg::Operation::Commit;
    q.message = "Review room";
    q.paths = {"room.txt"};
    q.editor_ready = q.auto_stage = true;
    std::ofstream(f.root / "room.txt") << "base\n";
    q.snapshot = f.run({}).snapshot;
    q.verified_account = pg::VerifiedAccount{"broken\nlogin", 42, {}};
    CHECK(!f.run(q).ok);
    q.verified_account = pg::VerifiedAccount{"Artist", 42, "Studio Artist"};
    f.check_commit(q, "Studio Artist <42+Artist@users.noreply.github.com>");

    std::ofstream(f.root / "room.txt") << "walls\n";
    q.snapshot = f.run({}).snapshot;
    std::ofstream(f.root / ".git" / "config", std::ios::app) << "\n[user]\n name = Local Artist\n";
    CHECK(f.run(q).stale);
    f.check_commit(q, "Local Artist <42+Artist@users.noreply.github.com>");

    std::ofstream(f.root / "room.txt") << "new account\n";
    q.verified_account = pg::VerifiedAccount{"Next", 99, "New Artist"};
    f.check_commit(q, "Local Artist <99+Next@users.noreply.github.com>");
    std::ofstream(f.root / "room.txt") << "windows\n";
    std::ofstream(f.root / ".git" / "config", std::ios::app) << " email = local@example.invalid\n";
    q.verified_account = pg::VerifiedAccount{"Next", 99, {}};
    f.check_commit(q, "Local Artist <local@example.invalid>");
    std::ofstream(f.root / "room.txt") << "doors\n";
    q.verified_account.reset();
    f.check_commit(q, "Local Artist <local@example.invalid>");
    std::ofstream(f.root / "room.txt") << "floor\n";
    q.author_name = "Manual";
    q.author_email = "manual@example.invalid";
    f.check_commit(q, "Manual <manual@example.invalid>");
  });
}
