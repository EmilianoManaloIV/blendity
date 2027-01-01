// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/command_capture.h"
#include "../src/editor/git_workflow.h"
#include "../src/editor/version_control.h"

#include <algorithm>
#include <fstream>

namespace {
namespace flow = bl::git_workflow;
namespace git = bl::project_git;
namespace disk = std::filesystem;
using Op = git::Operation;

flow::Controls click(std::string target) {
  return {[target](const char *title, bool enabled, const char *) { return enabled && target == title; },
          [](const char *, std::string &, const char *) {}, [](const std::string &) {}};
}

void load_status(bl::VersionControlState &s, const git::Result &status) {
  s.repository = status.ok && status.has_repository;
  s.snapshot = status.snapshot;
  s.branch = status.branch;
  s.origin_url = status.origin_url;
  s.head_oid = status.head_oid;
  s.entries = status.entries;
  s.staged.clear();
  s.eligible.clear();
  for (size_t i = 0; i < s.entries.size(); ++i) {
    s.eligible.insert(s.entries[i].path);
    if (s.entries[i].index == 'A' || s.entries[i].index == 'M') s.staged.push_back(i);
  }
}

struct LocalGit {
  disk::path base = disk::absolute(disk::u8path(test_dir())) /
      ("git-workflow-" + std::to_string(test_run_stamp()));
  disk::path root = base / "work", remote = base / "remote.git";
  std::string executable;
  git::Environment environment;
  int pushes = 0;

  git::Result run(const git::Request &q) {
    return git::execute(q, nullptr, [&](auto args, git::Environment env, const auto *cancel) {
      // Only this fixture substitutes a scratch bare repository for the reviewed HTTPS URL.
      env["GIT_ALLOW_PROTOCOL"] = "file";
      if (executable.empty()) {
        executable = args.front();
        environment = env;
      }
      if (std::find(args.begin(), args.end(), "push") != args.end()) {
        ++pushes;
        CHECK(args.size() >= 3 && args[args.size() - 2] == q.origin_url);
        CHECK(args.back() == q.expected_head + ":refs/heads/" + q.branch);
        CHECK(std::find(args.begin(), args.end(), "--force") == args.end());
        args[args.size() - 2] = remote.u8string();
      }
      auto out = bl::sys::run_captured(args, env, cancel);
      return git::CommandResult{out.exit_code, out.stdout_bytes, out.stderr_bytes, out.truncated};
    });
  }

  git::Request request(Op op) {
    git::Request q;
    q.root = root;
    q.operation = op;
    if (op != Op::Status && op != Op::Init) q.snapshot = run(request(Op::Status)).snapshot;
    return q;
  }
};
}  // namespace

void run_git_workflow_tests() {
  test("1522: review binds staged versions, author and account and refuses a changed branch", [] {
    bl::VersionControlState s;
    s.root = test_dir();
    s.repository = true;
    s.snapshot = "status";
    s.branch = "art";
    s.delta_ticket = 17;
    s.branch_preview.ok = true;
    s.message = "Collider";
    s.entries = {{'M', 'M', "room.scene"}, {'A', ' ', "extra.txt"}, {' ', 'M', "working.txt"}};
    s.staged = {0, 1};
    s.eligible = {"room.scene", "extra.txt"};
    s.excluded = {"extra.txt"};
    flow::Identity id{"Artist", "artist@example.invalid", "artist", "Offline"};
    flow::draw_commit(s, id, click("Commit staged"));
    CHECK(s.pending && s.commit_files == std::vector<std::string>{"M  room.scene"});
    if (!s.pending) return;
    auto q = *s.pending;
    CHECK(!q.auto_stage && !q.confirmed && q.paths == std::vector<std::string>{"room.scene"});
    CHECK(s.confirmation.find("Artist <artist@example.invalid>") != std::string::npos);
    CHECK(flow::confirmation_error(s, q, id).empty());
    id.account = "other";
    CHECK(!flow::confirmation_error(s, q, id).empty());
    id.account = "artist";
    s.branch = "lighting";
    CHECK(!flow::confirmation_error(s, q, id).empty());
    s.pending.reset();
    s.excluded.insert("room.scene");
    flow::draw_commit(s, id, click("Commit staged"));
    CHECK(!s.pending);
    s.merge_pending = true;
    flow::draw_commit(s, id, click("Finish merge"));
    CHECK(s.pending && s.pending->paths.empty() && s.commit_files.size() == 2);
    CHECK(s.delta_ticket == 17 && s.branch_preview.ok);
  });

  test("1522: reviewed working files exclude unchecked paths and require the same author", [] {
    bl::VersionControlState s;
    s.root = test_dir();
    s.repository = true;
    s.snapshot = "review";
    s.branch = "work";
    s.message = "Save selected files";
    s.entries = {{' ', 'M', "room.scene"}, {'?', '?', "notes.txt"}};
    s.eligible = {"room.scene", "notes.txt"};
    s.excluded = {"notes.txt"};
    flow::Identity id{"Local", "first@example.invalid", "", "Offline"};
    flow::draw_commit(s, id, click("Review commit"));
    CHECK(s.pending && s.pending->auto_stage && !s.pending->confirmed);
    if (!s.pending) return;
    CHECK(s.pending->paths == std::vector<std::string>{"room.scene"});
    CHECK(s.commit_files == std::vector<std::string>{"M  room.scene"});
    CHECK(s.confirmation.find("work") != std::string::npos);
    CHECK(flow::confirmation_error(s, *s.pending, id).empty());
    id.email = "second@example.invalid";
    CHECK(!flow::confirmation_error(s, *s.pending, id).empty());
  });

  test("1522: offline local commit survives failed push and a newly confirmed retry sends only its tip", [] {
    LocalGit git;
    disk::create_directories(git.root);
    auto init = git.run(git.request(Op::Init));
    CHECK(init.ok);
    if (!init.ok) return;
    std::ofstream(git.root / "room.txt", std::ios::binary) << "reviewed\n";
    auto stage = git.request(Op::Stage);
    stage.paths = {"room.txt"};
    stage.editor_ready = stage.confirmed = true;
    CHECK(git.run(stage).ok);
    std::ofstream(git.root / "room.txt", std::ios::binary) << "unrelated working changes\n";
    bl::VersionControlState s;
    s.root = git.root.u8string();
    load_status(s, git.run(git.request(Op::Status)));
    s.message = "Room";
    s.author_name = "Local Artist";
    s.author_email = "artist@example.invalid";
    flow::Identity id;
    flow::draw_commit(s, id, click("Commit staged"));
    CHECK(s.pending && flow::confirmation_error(s, *s.pending, id).empty());
    if (!s.pending) return;
    auto commit = *s.pending;
    s.pending.reset();
    commit.confirmed = true;
    auto saved = git.run(commit);
    CHECK(saved.ok && !saved.head_oid.empty() && git.pushes == 0);
    if (!saved.ok || saved.head_oid.empty()) return;
    auto bind = git.request(Op::AttachRemote);
    bind.origin_url = "https://github.com/fixture/room.git";
    bind.expected_head = saved.head_oid;
    bind.confirmed = true;
    CHECK(git.run(bind).ok);
    load_status(s, git.run(git.request(Op::Status)));
    flow::draw_push(s, id, click("Push branch"));
    CHECK(!s.pending);
    id.account = "artist";
    flow::draw_push(s, id, click("Push branch"));
    CHECK(s.pending && !s.pending->confirmed);
    if (!s.pending) return;
    auto push = *s.pending;
    s.pending.reset();
    id.account = "another";
    CHECK(!flow::confirmation_error(s, push, id).empty());
    id.account = "artist";
    CHECK(flow::confirmation_error(s, push, id).empty());
    s.head_oid = std::string(40, '0');
    CHECK(!flow::confirmation_error(s, push, id).empty());
    s.head_oid = push.expected_head;
    s.origin_url = "https://github.com/fixture/other.git";
    CHECK(!flow::confirmation_error(s, push, id).empty());
    s.origin_url = push.origin_url;
    CHECK(flow::confirmation_error(s, push, id).empty());
    push.confirmed = true;
    auto failed = git.run(push);  // No bare repository yet.
    load_status(s, git.run(git.request(Op::Status)));
    flow::record_result(s, push, failed);
    CHECK(!failed.ok && git.pushes == 1 && s.head_oid == saved.head_oid);
    CHECK(s.failed_push && !s.failed_push->confirmed && s.notice.find("retained") != std::string::npos);
    // An external switch can leave the panel displaying the original review.
    const auto switch_branch = [&](const std::string &name, bool create) {
      std::vector<std::string> args{git.executable, "-C", git.root.u8string(),
          "-c", "core.hooksPath=/dev/null", "switch"};
      if (create) args.push_back("-c");
      args.push_back(name);
      return bl::sys::run_captured(args, git.environment).exit_code == 0;
    };
    CHECK(switch_branch("different", true));
    auto stale = git.run(push);
    CHECK(!stale.ok && git.pushes == 1);
    load_status(s, git.run(git.request(Op::Status)));
    flow::draw_push(s, id, click("Retry push"));
    CHECK(!s.pending);
    CHECK(switch_branch(push.branch, false));
    load_status(s, git.run(git.request(Op::Status)));
    auto bare = bl::sys::run_captured({git.executable, "init", "--template=", "--bare", git.remote.u8string()}, git.environment);
    CHECK(bare.exit_code == 0);
    flow::draw_push(s, id, click("Retry push"));
    CHECK(s.pending && !s.pending->confirmed && flow::confirmation_error(s, *s.pending, id).empty());
    if (!s.pending) return;
    auto retry = *s.pending;
    retry.confirmed = true;
    auto sent = git.run(retry);
    flow::record_result(s, retry, sent);
    CHECK(sent.ok && !s.failed_push && git.pushes == 2);
    auto bytes = bl::sys::run_captured({git.executable, "-C", git.remote.u8string(), "show",
                                        "refs/heads/" + s.branch + ":room.txt"}, git.environment);
    CHECK(bytes.exit_code == 0 && bytes.stdout_bytes == "reviewed\n");
    std::ifstream working(git.root / "room.txt");
    std::string line;
    std::getline(working, line);
    CHECK(line == "unrelated working changes");
  });
}
