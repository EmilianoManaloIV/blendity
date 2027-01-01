// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_github.h"

namespace {
using namespace bl::project_github;
using Args = std::vector<std::string>;
namespace disk = std::filesystem;

bool has(const Args &args, const std::string &word) {
  return std::find(args.begin(), args.end(), word) != args.end();
}

std::string git_commit(const std::string &parents = {}, size_t oid_size = 40) {
  return "tree " + std::string(oid_size, 'b') + "\n" + parents +
         "author Artist <artist@example.test> 1 +0000\ncommitter Artist <artist@example.test> 1 +0000\n\n"
         "Initial scene\nparent appears in the commit message\n";
}

std::string git_entry(const std::string &mode_and_type, const std::string &path, size_t oid_size = 40) {
  return mode_and_type + " " + std::string(oid_size, 'c') + '\t' + path + '\0';
}

struct GithubFixture {
  disk::path root;
  std::string actor = "artist";
  std::string head = std::string(40, 'a');
  Output commit_object{0, git_commit()};
  Output manifest{0, git_entry("100644 blob", "Scenes/first.scene")};
  std::string remote;
  std::string origin = "https://github.com/artist/scene.git\n";
  std::string repo_identity = R"({"full_name":"artist/scene","node_id":"R_abc"})";
  bool installed = true;
  std::vector<Args> calls;
  std::vector<Env> environments;
  std::function<Output(const Args &)> respond;
  Commands cli;

  explicit GithubFixture(const char *folder)
      : root(disk::absolute(disk::u8path(test_dir())) / "github-service" / folder) {
    disk::create_directories(root);
    root = disk::canonical(root);
    cli.find = [this](const std::string &name) {
      return !installed && name == "gh" ? std::string{} : (root / name).u8string();
    };
    cli.run = [this](const Args &args, const Env &env, const std::atomic<bool> *) -> Output {
      calls.push_back(args);
      environments.push_back(env);
      if (has(args, "user") && has(args, ".login"))
        return actor.empty() ? Output{1, "FAKE_PRIVATE_DIAGNOSTIC"} : Output{0, actor + "\n"};
      if (has(args, "--show-toplevel")) return {0, root.u8string() + "\n"};
      if (has(args, "rev-parse") && has(args, "HEAD^{commit}")) return {0, head + "\n"};
      if (has(args, "cat-file") && has(args, "commit") && has(args, head)) return commit_object;
      if (has(args, "ls-tree") && has(args, "-r") && has(args, "-z") && has(args, head) &&
          !has(args, "--name-only")) return manifest;
      if (has(args, "get-url")) return origin.empty() ? Output{2, {}} : Output{0, origin};
      if (has(args, "remote")) return {0, remote};
      if (has(args, "repos/artist/scene"))
        return {0, repo_identity};
      return respond ? respond(args) : Output{1, "FAKE_PRIVATE_DIAGNOSTIC"};
    };
  }

  Request request(Op op) const {
    Request req;
    req.op = op;
    req.account = "artist";
    req.repo_url = "https://github.com/artist/scene";
    req.project = root;
    req.base = "main";
    req.branch = "scene/work";
    req.title = "Draft scene";
    req.body = "Review this scene.";
    req.commit = std::string(40, 'a');
    req.confirmed = true;
    req.number = 7;
    return req;
  }

  Result run(const Request &q) { return execute(q, nullptr, &cli); }
  int count(const std::string &word) const {
    return (int)std::count_if(calls.begin(), calls.end(), [&](const Args &a) { return has(a, word); });
  }
};
} // namespace

void run_project_github_tests() {
  using namespace bl::project_github;

  test("GitHub repository links accept only a single HTTPS owner and project", [] {
    auto repo = parse_repo("https://github.com/artist/my-scene.git");
    CHECK(repo && repo->owner == "artist" && repo->name == "my-scene");
    CHECK(repo && repo->url() == "https://github.com/artist/my-scene");
    for (auto url : {"", "file:///tmp/artist/scene", "git@github.com:artist/scene",
                     "https://token@github.com/artist/scene", "https://github.com.evil/artist/scene",
                     "https://github.com/artist/scene/pull/1", "https://github.com/artist/..",
                     "https://github.com/artist/repo?ref=foo", "https://github.com/artist/repo#main",
                     "https://github.com/artist/a%2fb", "https://github.com/artist/a\\b"}) {
      CHECK(!parse_repo(url));
    }
  });

  test("GitHub account refresh reports missing tools and signed out accounts privately", [] {
    GithubFixture f("account");
    auto q = f.request(Op::Account);
    f.installed = false;
    CHECK(f.run(q).state == State::MissingTool);
    CHECK(f.calls.empty());
    f.installed = true;
    f.actor.clear();
    auto result = f.run(q);
    CHECK(result.state == State::SignIn);
    CHECK(result.message.find("FAKE_PRIVATE_DIAGNOSTIC") == std::string::npos);
    f.actor = "Artist";
    result = f.run(q);
    CHECK(result.state == State::Ok && result.account == "Artist");
    CHECK(f.count("token") == 0);
    if (f.environments.empty()) { CHECK(false); return; }
    const auto &env = f.environments.back();
    CHECK(env.count("SSLKEYLOGFILE") && !env.at("SSLKEYLOGFILE"));
    CHECK(env.count("GH_TOKEN") && !env.at("GH_TOKEN") && env.count("GITHUB_TOKEN") && !env.at("GITHUB_TOKEN"));
    CHECK(std::string(browser_login).find("--web") != std::string::npos);
  });

  test("GitHub publishing rechecks the approved account commit and project before creating", [] {
    GithubFixture f("publish");
    auto q = f.request(Op::CreatePrivate);
    f.respond = [](const Args &args) -> Output {
      if (has(args, "create") && has(args, "--private")) return {0, "https://github.com/artist/scene\n"};
      return {1, "FAKE_PRIVATE_DIAGNOSTIC"};
    };
    q.confirmed = false;
    CHECK(f.run(q).state != State::PushRequired);
    q.confirmed = true;
    f.actor = "other-person";
    CHECK(f.run(q).state != State::PushRequired);
    f.actor = "artist";
    f.remote = "origin\n";
    CHECK(f.run(q).state != State::PushRequired);
    f.remote.clear();
    f.head.assign(40, 'b');
    CHECK(f.run(q).state != State::PushRequired);
    f.head = q.commit;
    auto child = q;
    child.project /= "nested";
    disk::create_directories(child.project);
    CHECK(f.run(child).state != State::PushRequired);
    CHECK(f.count("create") == 0);
    auto result = f.run(q);
    CHECK(result.state == State::PushRequired && result.repo_url == q.repo_url);
    CHECK(f.count("create") == 1 && f.count("--private") == 1);
    CHECK(f.count("--push") == 0 && f.count("push") == 0);
    q.commit = f.head = std::string(64, 'c');
    f.commit_object.out = git_commit({}, 64);
    f.manifest.out = git_entry("100644 blob", "scene", 64);
    CHECK(f.run(f.request(Op::PreparePublish)).state == State::Ok);
    CHECK(f.run(q).state == State::Invalid);
    CHECK(f.count("create") == 1);
    q.commit = f.head = std::string(40, 'a');
    f.commit_object.out = git_commit();
    f.manifest.out = git_entry("100644 blob", "scene");
    f.respond = [](const Args &) -> Output { return {0, "https://github.com/other/scene\n"}; };
    CHECK(f.run(q).state == State::VerifyRemote);
    f.respond = [](const Args &) -> Output { return {403, "FAKE_PRIVATE_DIAGNOSTIC"}; };
    result = f.run(q);
    CHECK(result.state == State::Denied && result.message.find("FAKE_PRIVATE_DIAGNOSTIC") == std::string::npos);
    f.respond = [](const Args &) -> Output { return {1, "FAKE_PRIVATE_DIAGNOSTIC"}; };
    result = f.run(q);
    CHECK(result.state == State::VerifyRemote && result.repo_url == q.repo_url);
    CHECK(result.message.find("FAKE_PRIVATE_DIAGNOSTIC") == std::string::npos);
  });

  test("GitHub cloning preserves an occupied folder and handles cancellation", [] {
    GithubFixture f("clone-occupied");
    auto q = f.request(Op::Clone);
    const auto keep = f.root / "keep.txt";
    std::ofstream(keep) << "keep this";
    auto result = f.run(q);
    CHECK(result.state != State::Ok && f.count("clone") == 0);
    std::string line;
    std::ifstream saved(keep);
    std::getline(saved, line);
    CHECK(line == "keep this");
    std::atomic<bool> cancelled{true};
    f.calls.clear();
    CHECK(execute(q, &cancelled, &f.cli).state == State::Cancelled);
    CHECK(f.calls.empty());
  });
  test("GitHub publishing previews every tracked path in the selected commit", [] {
    GithubFixture f("preview");
    auto q = f.request(Op::PreparePublish);
    f.installed = false; // Local preview remains available without GitHub CLI.
    q.confirmed = false;
    q.commit.clear();
    f.manifest.out += git_entry("100755 blob", "Scenes/second scene.scene");
    auto result = f.run(q);
    CHECK(result.state == State::Ok && result.commit == f.head);
    CHECK(result.files == Args({"Scenes/first.scene", "Scenes/second scene.scene"}));
    CHECK(f.count("create") == 0 && f.count("push") == 0);
    f.manifest.truncated = true;
    CHECK(f.run(q).state != State::Ok);
  });

  test("GitHub publishing requires a root commit even at a shallow history boundary", [] {
    GithubFixture f("shallow-publish");
    f.commit_object.out = git_commit("parent " + std::string(40, 'd') + "\n");
    f.respond = [&](const Args &args) -> Output {
      // A shallow boundary hides the parent from a revision walk. Its raw commit still records it.
      if (has(args, "rev-list")) return {0, f.head + "\n"};
      if (has(args, "create")) return {0, "https://github.com/artist/scene\n"};
      return {1, {}};
    };
    for (const auto op : {Op::PreparePublish, Op::CreatePrivate}) {
      auto result = f.run(f.request(op));
      CHECK(result.state == State::Invalid || result.state == State::Failed);
      CHECK(result.files.empty());
    }
    CHECK(f.count("create") == 0);
  });

  test("GitHub publish preview and creation both require a complete regular file manifest", [] {
    using namespace std::string_literals;
    GithubFixture f("publish-files");
    const auto regular = git_entry("100644 blob", "valid.scene");
    const std::vector<Output> unsupported = {
        {0, regular + git_entry("120000 blob", "linked.scene")},
        {0, regular + git_entry("160000 commit", "subproject")},
        {0, {}}, {0, regular + "broken record\0"s},
        {0, regular + git_entry("100644 blob", "")},
        {0, regular + "100644 blob invalid\tpath\0"s},
        {0, regular.substr(0, regular.size() - 1)}, {0, regular, true}};
    for (const auto &manifest : unsupported) {
      f.manifest = manifest;
      for (const auto op : {Op::PreparePublish, Op::CreatePrivate}) {
        auto result = f.run(f.request(op));
        CHECK(result.state == State::Invalid || result.state == State::Failed);
        CHECK(result.files.empty());
      }
    }
    CHECK(f.count("create") == 0);
  });

  test("GitHub clones into an empty destination with isolated HTTPS credentials", [] {
    GithubFixture f("clone-empty");
    auto q = f.request(Op::Clone);
    q.project = f.root / "Folder With Spaces";
    disk::create_directories(q.project);
    f.respond = [](const Args &args) -> Output { return {has(args, "clone") ? 0 : 1, {}}; };
    auto result = f.run(q);
    CHECK(result.state == State::Ok && f.count("clone") == 1);
    for (size_t i = 0; i < f.calls.size(); ++i) {
      if (!has(f.calls[i], "clone")) continue;
      CHECK(has(f.calls[i], "--no-recurse-submodules") && has(f.calls[i], "--template="));
      CHECK(has(f.calls[i], "http.followRedirects=false"));
      CHECK(has(f.calls[i], q.repo_url));
      const auto &env = f.environments[i];
      const auto is = [&](const char *k, const char *value) {
        auto it = env.find(k);
        return it != env.end() && it->second && *it->second == value;
      };
      CHECK(is("GIT_ALLOW_PROTOCOL", "https") && is("GIT_TERMINAL_PROMPT", "0"));
      CHECK(is("GIT_CONFIG_NOSYSTEM", "1"));
    }
  });

  test("GitHub pull requests show descriptions files commits and both check formats", [] {
    GithubFixture f("inspect-pr");
    const std::string fields = R"("number":7,"url":"https://github.com/artist/scene/pull/7","title":"Scene","baseRefName":"main","headRefName":"scene/work","isDraft":true)";
    const std::string details = R"("body":"<scene>","commits":[{"oid":"beef","messageHeadline":"Work"}],)"
        R"("files":[{"path":"Scenes/one.scene","additions":2,"deletions":3}],)"
        R"("statusCheckRollup":[{"__typename":"CheckRun","name":"build","status":"COMPLETED","conclusion":"SUCCESS"},)"
        R"({"__typename":"StatusContext","context":"preview","state":"PENDING"}])";
    f.respond = [&](const Args &args) -> Output {
      if (!has(args, "github.com/artist/scene")) return {1, {}};
      if (has(args, "list")) return {0, "[{" + fields + "}]"};
      if (has(args, "view") && has(args, "7")) return {0, "{" + fields + "," + details + "}"};
      return {1, {}};
    };
    auto result = f.run(f.request(Op::List));
    CHECK(result.state == State::Ok && result.pulls.size() == 1);
    result = f.run(f.request(Op::View));
    CHECK(result.state == State::Ok && result.pulls.size() == 1);
    if (result.pulls.size() != 1) return;
    const auto &p = result.pulls.front();
    CHECK(p.number == 7 && p.draft && p.title == "Scene" && p.body == "<scene>");
    CHECK(p.url == "https://github.com/artist/scene/pull/7");
    CHECK(p.commits.size() == 1 && p.commits[0].title == "Work");
    CHECK(p.files.size() == 1 && p.files[0].path == "Scenes/one.scene" && p.files[0].deletions == 3);
    CHECK(p.checks.size() == 2 && p.checks[0].state == "SUCCESS" && p.checks[1].state == "PENDING");
    CHECK(f.count("graphql") == 0);
    f.respond = [&](const Args &) -> Output {
      return {0, "{" + fields + R"(,"body":"","commits":[],"files":[],"statusCheckRollup":null})"};
    };
    result = f.run(f.request(Op::View));
    CHECK(result.state == State::Ok && result.pulls.size() == 1 && result.pulls[0].checks.empty());
    f.repo_identity = R"({"full_name":"renamed/scene","node_id":"R_abc"})";
    CHECK(f.run(f.request(Op::View)).state != State::Ok);
    f.repo_identity = R"({"full_name":"artist/scene","node_id":"R_abc"})";
    f.respond = [](const Args &) -> Output { return {1, "FAKE_PRIVATE_DIAGNOSTIC"}; };
    result = f.run(f.request(Op::List));
    CHECK(result.state != State::Ok && result.message.find("FAKE_PRIVATE_DIAGNOSTIC") == std::string::npos);
  });

  test("GitHub draft recovery identifies the pushed branch without duplicating requests", [] {
    GithubFixture f("draft");
    auto q = f.request(Op::Draft);
    q.body = "@local-file";
    const std::string pr = R"("number":7,"url":"https://github.com/artist/scene/pull/7","title":"Scene","baseRefName":"main","headRefName":"scene/work","isDraft":true,"headRepository":{"id":"R_abc"},"isCrossRepository":)";
    bool pushed = false, created = false;
    f.respond = [&](const Args &args) -> Output {
      if (has(args, "list") && has(args, "--head") && has(args, "--base"))
        return {0, "[{" + pr + (created ? "false" : "true") + "}]"};
      if (has(args, "repos/artist/scene/git/ref/heads/scene/work") && pushed)
        return {0, R"({"ref":"refs/heads/scene/work","object":{"type":"commit"}})"};
      if (has(args, "graphql") && has(args, "repositoryId=R_abc") && has(args, "body=@local-file")) {
        created = true;
        return {1, "FAKE_PRIVATE_DIAGNOSTIC"};
      }
      return {1, {}};
    };
    q.confirmed = false;
    CHECK(f.run(q).state != State::Ok);
    q.confirmed = true;
    pushed = true;
    auto other_root = q;
    other_root.project /= "different";
    disk::create_directories(other_root.project);
    CHECK(f.run(other_root).state != State::Ok && f.count("graphql") == 0);
    f.origin.clear();
    CHECK(f.run(q).state != State::Ok && f.count("graphql") == 0);
    f.origin = "https://github.com/other/scene\n";
    CHECK(f.run(q).state != State::Ok && f.count("graphql") == 0);
    f.origin = q.repo_url + ".git\n";
    pushed = false;
    CHECK(f.run(q).state != State::Ok && f.count("graphql") == 0);
    pushed = true;
    auto result = f.run(q);
    CHECK(result.state == State::Ok && result.pulls.size() == 1 && result.pulls[0].number == 7);
    CHECK(created && f.count("graphql") == 1);
    CHECK(f.run(q).state == State::Ok && f.count("graphql") == 1);
    created = false;
    f.respond = [](const Args &args) -> Output {
      if (has(args, "list")) return {0, "[]"};
      if (has(args, "repos/artist/scene/git/ref/heads/scene/work"))
        return {0, R"({"ref":"refs/heads/scene/work","object":{"type":"commit"}})"};
      return {1, "FAKE_PRIVATE_DIAGNOSTIC"};
    };
    result = f.run(q);
    CHECK(result.state == State::VerifyRemote && f.count("graphql") == 2);
    CHECK(result.message.find("FAKE_PRIVATE_DIAGNOSTIC") == std::string::npos);
    f.respond = [](const Args &args) -> Output {
      if (has(args, "list")) return {0, "[]"};
      if (has(args, "repos/artist/scene/git/ref/heads/scene/work"))
        return {0, R"({"ref":"refs/heads/scene/work","object":{"type":"commit"}})"};
      if (has(args, "graphql"))
        return {0, R"({"data":{"createPullRequest":{"pullRequest":{"number":8,"title":"Scene","isDraft":true,"baseRefName":"main","headRefName":"scene/work","url":"https://github.com/artist/scene/pull/8","repository":{"id":"R_abc"},"headRepository":{"id":"R_abc"}}}}})"};
      return {1, {}};
    };
    result = f.run(q);
    CHECK(result.state == State::Ok && result.pulls.size() == 1 && result.pulls[0].draft);
    CHECK(!result.pulls.empty() && result.pulls[0].url == q.repo_url + "/pull/8");
  });

  test("GitHub browser sign-in verifies the new account without sending project data", [] {
    GithubFixture f("browser");
    auto q = f.request(Op::BrowserLogin);
    q.repo_url = "https://example.invalid/untrusted";
    std::vector<std::string> pages;
    f.cli.open_browser = [&](const std::string &url) { pages.push_back(url); };
    f.installed = false;
    CHECK(f.run(q).state == State::MissingTool);
    CHECK(pages.empty() && f.calls.empty());
    f.installed = true;
    f.respond = [](const Args &) -> Output { return {0, "FAKE_PRIVATE_DIAGNOSTIC"}; };
    f.actor = "new-artist";
    const auto result = f.run(q);
    CHECK(result.state == State::Ok && result.account == "new-artist" && result.repo_url.empty());
    CHECK(result.message.find("FAKE_PRIVATE_DIAGNOSTIC") == std::string::npos);
    CHECK(pages.size() == 1 && pages.front() == "https://github.com/login/device");
    CHECK(f.calls.size() == 2);
    if (f.calls.size() != 2) return;
    const auto gh = (f.root / "gh").u8string();
    const Args login{gh, "auth", "login", "--hostname", "github.com", "--git-protocol", "https",
                     "--web", "--clipboard"};
    const Args verify{gh, "api", "--hostname", "github.com", "user", "--jq", ".login"};
    CHECK(f.calls[0] == login && f.calls[1] == verify);
    for (const auto &env : f.environments) {
      for (const auto *key : {"GH_TOKEN", "GITHUB_TOKEN", "GH_DEBUG", "GH_BROWSER", "GH_CONFIG_DIR", "SSLKEYLOGFILE"})
        CHECK(env.count(key) && !env.at(key));
      CHECK(env.count("GH_PROMPT_DISABLED") && env.at("GH_PROMPT_DISABLED") == "1");
    }
    CHECK(disk::is_empty(f.root));
    q.op = Op::List;
    q.repo_url = "https://github.com/artist/scene";
    CHECK(f.run(q).state == State::Invalid);
    CHECK(f.count("list") == 0 && pages.size() == 1);
  });

  test("GitHub browser cancellation never falls through to a previously active account", [] {
    GithubFixture f("browser-cancel");
    Request q;
    q.op = Op::BrowserLogin;
    int pages = 0;
    f.cli.open_browser = [&](const std::string &) { ++pages; };
    std::atomic<bool> cancel{true};
    CHECK(execute(q, &cancel, &f.cli).state == State::Cancelled);
    CHECK(pages == 0 && f.calls.empty());
    cancel = false;
    f.respond = [&](const Args &) -> Output { cancel = true; return {0, {}}; };
    const auto result = execute(q, &cancel, &f.cli);
    CHECK(result.state == State::Cancelled && result.account.empty());
    CHECK(pages == 1 && f.count("user") == 0);
    f.respond = [](const Args &) -> Output { return {2, "FAKE_PRIVATE_DIAGNOSTIC"}; };
    CHECK(f.run(q).state == State::Cancelled && f.count("user") == 0);
    f.respond = [](const Args &) -> Output { return {1, "FAKE_PRIVATE_DIAGNOSTIC"}; };
    CHECK(f.run(q).state == State::Failed && f.count("user") == 0);
  });

  test("GitHub browser cancellation during the account lookup discards a successful reply", [] {
    GithubFixture f("browser-late-cancel");
    auto q = f.request(Op::BrowserLogin);
    q.account = "previous";
    std::atomic<bool> cancel{false};
    f.cli.open_browser = [](const std::string &) {};
    f.cli.run = [&](const Args &args, const Env &, const std::atomic<bool> *) -> Output {
      if (has(args, "user")) {
        cancel = true;
        return {0, "replacement"};
      }
      return {0, {}};
    };
    const auto result = execute(q, &cancel, &f.cli);
    CHECK(cancel.load() && result.state == State::Cancelled && result.account.empty());
  });

  test("GitHub browser verification distinguishes offline, revoked and denied access privately", [] {
    GithubFixture f("browser-access");
    Request q;
    q.op = Op::BrowserLogin;
    f.cli.open_browser = [](const std::string &) {};
    Output reply{1, "FAKE_PRIVATE_DIAGNOSTIC", false, true};
    f.cli.run = [&](const Args &args, const Env &, const std::atomic<bool> *) -> Output {
      return has(args, "login") ? Output{0, {}} : reply;
    };
    auto check = [&](State expected) {
      const auto result = f.run(q);
      CHECK(result.state == expected && result.account.empty());
      CHECK(result.message.find("FAKE_PRIVATE_DIAGNOSTIC") == std::string::npos);
    };
    check(State::Failed);
    reply = {401, "FAKE_PRIVATE_DIAGNOSTIC"};
    check(State::SignIn);
    reply.code = 403;
    check(State::Denied);
    reply = {0, "old-artist", true};
    check(State::SignIn);
    reply = {0, "old-artist\nnew-artist"};
    check(State::SignIn);
    reply = {0, "new-artist\r\n"};
    CHECK(f.run(q).account == "new-artist");
  });
}
