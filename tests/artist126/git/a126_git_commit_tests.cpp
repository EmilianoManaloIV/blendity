// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_git_fixture.h"
#include "../../../src/editor/artist126/git/a126_git_commit.h"

void test_a126_git_commit() {
  namespace pg = bl::project_git;
  namespace git = bl::artist126::git;
  namespace fs = std::filesystem;
  test("Artist Commit keeps excluded files and retries a rejected push without a second commit", [] {
    const auto root = fs::absolute(fs::u8path(test_dir())) /
                      ("a126-git-commit-" + std::to_string(test_run_stamp()));
    fs::create_directories(root);
    int pushes = 0;
    bool reject = true;
    const pg::Runner runner = [&](const auto& argv, const pg::Environment& env, const auto* cancel) {
      if (std::find(argv.begin(), argv.end(), "push") != argv.end()) {
        ++pushes;
        return pg::CommandResult{reject ? 1 : 0, {}, reject ? "fixture push rejected" : "", false};
      }
      auto command = bl::sys::run_captured(argv, env, cancel);
      return pg::CommandResult{command.exit_code, command.stdout_bytes, command.stderr_bytes, command.truncated};
    };
    pg::Request request;
    request.root = root;
    request.confirmed = true;
    request.author_name = "Fixture Artist";
    request.author_email = "fixture@example.invalid";
    request.message = "first mesh";
    if (!a126_git_test::ScratchRepository::init(root, runner)) return;
    std::ofstream(root / ".gitignore") << "*.cache\n";
    std::ofstream(root / "door.mesh") << "mesh\n";
    std::ofstream(root / "local.cache") << "cache\n";
    std::ofstream(root / "excluded.png") << "untouched\n";
    auto before = git::inspect_repository(root, nullptr, runner).status;
    CHECK(before.ok);
    if (!before.ok) return;
    auto selection = git::select_changes(before, {"excluded.png"});
    request.snapshot = before.snapshot;
    std::ofstream(root / "door.mesh", std::ios::app) << "new data\n";
    CHECK(!git::commit(request, selection, false, nullptr, runner).committed);
    before = git::inspect_repository(root, nullptr, runner).status;
    selection = git::select_changes(before, {"excluded.png"});
    request.snapshot = before.snapshot;
    const auto local = git::commit(request, selection, false, nullptr, runner);
    CHECK(local.committed && !local.pushed && !local.head.empty() && pushes == 0);
    if (!local.committed || local.head.empty()) return;
    request.operation = pg::Operation::Manifest;
    auto manifest = pg::execute(request, nullptr, runner);
    const std::vector<std::string> files{".gitignore", "door.mesh"};
    CHECK(manifest.tracked_paths == files);
    request.operation = pg::Operation::AttachRemote;
    request.snapshot = local.snapshot;
    request.expected_head = local.head;
    request.origin_url = "https://github.com/fixture/artist126.git";
    const auto attached = pg::execute(request, nullptr, runner);
    CHECK(attached.ok);
    if (!attached.ok) return;

    std::ofstream(root / "door.mesh", std::ios::app) << "second commit\n";
    before = git::inspect_repository(root, nullptr, runner).status;
    selection = git::select_changes(before, {"excluded.png"});
    request.snapshot = before.snapshot;
    request.branch = before.branch;
    request.message = "second mesh";
    const auto failed = git::commit(request, selection, true, nullptr, runner);
    CHECK(failed.committed && !failed.pushed && !failed.error.empty() && pushes == 1);
    CHECK(failed.head != local.head && !failed.head.empty());
    reject = false;
    const auto retried = git::retry_push(request, failed, nullptr, runner);
    CHECK(retried.committed && retried.pushed && retried.error.empty() && pushes == 2);
    CHECK(retried.head == failed.head);
    CHECK(git::retry_push(request, retried, nullptr, runner).pushed && pushes == 2);
    CHECK(fs::exists(root / "excluded.png") && fs::exists(root / "local.cache"));
  });
  test("Artist Commit writes only the selected staged hunk and keeps other staged work", [] {
    using a126_git_test::Op;
    a126_git_test::ScratchRepository repo("partial");
    if (!repo.init()) return;

    repo.put("door.mesh", "base\n");
    if (!repo.stage({"door.mesh"}) || !repo.commit("base mesh")) return;
    repo.put("door.mesh", "base\nselected hunk\n");
    repo.put("brass.png", "staged for a different commit\n");
    if (!repo.stage({"door.mesh", "brass.png"})) return;
    repo.put("door.mesh", "base\nselected hunk\nworking hunk\n");
    repo.put("new.mesh", "untracked\n");

    const auto before = repo.run(repo.request(Op::Inventory));
    const auto selection = git::select_changes(before, {"brass.png"});
    CHECK(selection.manual && selection.paths == std::vector<std::string>{"door.mesh"});
    auto request = repo.request(Op::Commit);
    request.message = "selected door edit";
    const auto result = git::commit(request, selection, false, nullptr, repo.runner());
    CHECK(result.committed && !result.pushed && result.head != before.head_oid);
    if (!result.committed) return;

    const auto tree = repo.inspect_git({"show", "HEAD:door.mesh"});
    CHECK(tree.exit_code == 0 && tree.stdout_bytes == "base\nselected hunk\n");
    const auto omitted = repo.inspect_git({"ls-tree", "--name-only", "HEAD", "--", "brass.png", "new.mesh"});
    CHECK(omitted.exit_code == 0 && omitted.stdout_bytes.empty());
    const auto index = repo.inspect_git({"show", ":brass.png"});
    CHECK(index.exit_code == 0 && index.stdout_bytes == "staged for a different commit\n");
    const auto work = repo.inspect_git({"diff", "--no-ext-diff", "--", "door.mesh"});
    CHECK(work.exit_code == 0 && work.stdout_bytes.find("+working hunk\n") != std::string::npos);
    const auto fresh = repo.run(repo.request(Op::Status));
    CHECK(fresh.ok && fresh.head_oid == result.head && fresh.entries.size() == 3);
  });
  test("Artist Commit locks the full index and never pushes a concurrently advanced HEAD", [] {
    using a126_git_test::Op;
    a126_git_test::ScratchRepository repo("commit-races");
    if (!repo.init()) return;

    repo.put("door.mesh", "base room\n");
    if (!repo.stage({"door.mesh"}) || !repo.commit("base room")) return;
    const auto base = repo.run(repo.request(Op::Status));
    auto attach = repo.request(Op::AttachRemote);
    attach.expected_head = base.head_oid;
    attach.origin_url = "https://github.com/fixture/artist126.git";
    const auto attached = repo.run(attach);
    CHECK(attached.ok);
    if (!attached.ok) return;

    repo.put("door.mesh", "selected door update\n");
    repo.put("excluded.png", "must stay untracked\n");
    if (!repo.stage({"door.mesh"})) return;
    const auto preview = repo.run(repo.request(Op::Inventory));
    const auto selection = git::select_changes(preview);
    CHECK(selection.manual && selection.paths == std::vector<std::string>{"door.mesh"});
    auto request = repo.request(Op::Commit);
    request.branch = preview.branch;
    request.origin_url = preview.origin_url;
    request.message = "selected door update";

    int pushes = 0;
    bool advanced = false;
    std::string artist_head;
    const auto local_git = repo.runner();
    const pg::Runner race_git = [&](const auto& argv, const pg::Environment& env, const auto* cancel) {
      if (std::find(argv.begin(), argv.end(), "push") != argv.end()) {
        ++pushes;
        return pg::CommandResult{0, {}, {}, false};
      }
      if (!artist_head.empty() && !advanced) {
        advanced = true;
        CHECK(!fs::exists(repo.root / ".git" / "index.lock"));
        const auto other_commit = repo.inspect_git({"-c", "user.name=Other Artist", "-c",
            "user.email=other@example.invalid", "commit", "--allow-empty", "--no-gpg-sign",
            "--no-verify", "-m", "concurrent branch advance"});
        CHECK(other_commit.exit_code == 0);
      }
      const bool artist_commit = std::find(argv.begin(), argv.end(), request.message) != argv.end();
      if (artist_commit) {
        // The independent process uses the real index, with no temporary-index override.
        const auto other_stage = repo.inspect_git({"add", "--", "excluded.png"});
        CHECK(other_stage.exit_code > 0 && other_stage.stderr_bytes.find("index.lock") != std::string::npos);
      }
      auto result = local_git(argv, env, cancel);
      if (artist_commit && result.exit_code == 0) {
        const auto head = repo.inspect_git({"rev-parse", "HEAD"});
        CHECK(head.exit_code == 0 && !head.stdout_bytes.empty());
        artist_head = head.stdout_bytes;
      }
      return result;
    };

    const auto result = git::commit(request, selection, true, nullptr, race_git);
    CHECK(advanced && result.committed && !result.pushed && result.head.empty() && !result.error.empty());
    CHECK(pushes == 0);
    const auto parent = repo.inspect_git({"rev-parse", "HEAD^"});
    CHECK(parent.exit_code == 0 && parent.stdout_bytes == artist_head);
    const auto tree = repo.inspect_git({"show", "HEAD^:door.mesh"});
    CHECK(tree.exit_code == 0 && tree.stdout_bytes == "selected door update\n");
    const auto fresh = repo.run(repo.request(Op::Status));
    CHECK(fresh.ok && fresh.entries.size() == 1);
    CHECK(std::any_of(fresh.entries.begin(), fresh.entries.end(), [](const pg::StatusEntry& entry) {
      return entry.path == "excluded.png" && entry.index == '?' && entry.working_tree == '?';
    }));
  });
}
