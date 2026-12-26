// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_git_fixture.h"
#include "../../../src/editor/artist126/git/a126_git_defaults.h"
#include "../../../src/editor/artist126/git/a126_git_workspace.h"

void test_a126_git_workspace() {
  namespace pg = bl::project_git;
  namespace git = bl::artist126::git;
  namespace fs = std::filesystem;
  test("Branch Workspace restores staged portions, working edits and new files on the original branch", [] {
    const auto root = fs::absolute(fs::u8path(test_dir())) /
                      ("a126-git-workspace-" + std::to_string(test_run_stamp()));
    fs::create_directories(root);
    pg::Request request;
    request.root = root;
    auto status = [&] {
      pg::Request refresh;
      refresh.root = root;
      return pg::execute(refresh);
    };
    auto run = [&](pg::Operation operation) {
      request.operation = operation;
      request.snapshot = status().snapshot;
      const auto result = pg::execute(request);
      CHECK(result.ok);
      return result.ok;
    };
    if (!a126_git_test::ScratchRepository::init(root)) return;
    request.author_name = "Fixture Artist";
    request.author_email = "fixture@example.invalid";
    request.message = "base scene";
    const auto scene = root / "room.scene";
    const auto added = root / "untracked.mesh";
    std::ofstream(scene, std::ios::binary) << "base room\n";
    request.paths = {"room.scene"};
    if (!run(pg::Operation::Stage)) return;
    request.paths.clear();
    if (!run(pg::Operation::Commit)) return;
    request.branch = "alternate";
    if (!run(pg::Operation::CreateBranch)) return;
    request.branch.clear();

    std::ofstream(scene, std::ios::app | std::ios::binary) << "staged door\n";
    request.paths = {"room.scene"};
    if (!run(pg::Operation::Stage)) return;
    request.paths.clear();
    std::ofstream(scene, std::ios::app | std::ios::binary) << "unsaved to index\n";
    std::ofstream(added, std::ios::binary) << "new mesh\n";
    request.snapshot = status().snapshot;
    request.confirmed = true;
    CHECK(!git::save_workspace(request).ok);
    CHECK(fs::exists(added) && status().snapshot == request.snapshot);
    request.editor_ready = true;
    const auto saved = git::save_workspace(request);
    CHECK(saved.ok);
    if (!saved.ok) return;
    CHECK(!fs::exists(added) && status().entries.empty());

    request.branch = "alternate";
    if (!run(pg::Operation::SwitchBranch)) return;
    request.branch.clear();
    request.snapshot = status().snapshot;
    CHECK(!git::restore_workspace(request).ok);
    CHECK(!fs::exists(added) && status().entries.empty());
    request.branch = "main";
    if (!run(pg::Operation::SwitchBranch)) return;
    request.branch.clear();
    request.snapshot = status().snapshot;
    const auto restored = git::restore_workspace(request);
    CHECK(restored.ok);
    if (!restored.ok) return;
    const auto changes = status();
    CHECK(changes.entries.size() == 2);
    CHECK(std::any_of(changes.entries.begin(), changes.entries.end(), [](const pg::StatusEntry& entry) {
      return entry.path == "room.scene" && entry.index == 'M' && entry.working_tree == 'M';
    }));
    CHECK(fs::exists(added));
    auto contents = [](const fs::path& path) {
      std::ifstream file(path, std::ios::binary);
      return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    };
    CHECK(contents(scene) == "base room\nstaged door\nunsaved to index\n");
    CHECK(contents(added) == "new mesh\n");
  });
  test("Branch Workspace keeps its recovery snapshot when returning work conflicts", [] {
    using a126_git_test::Op;
    a126_git_test::ScratchRepository repo("workspace-conflict");
    if (!repo.init()) return;

    repo.put("room.scene", "base room\n");
    if (!repo.stage({"room.scene"}) || !repo.commit("base room")) return;
    repo.put("room.scene", "saved room edit\n");
    repo.put("new.mesh", "saved mesh\n");
    const auto saved = git::save_workspace(repo.request(Op::SaveWorkspace), nullptr, repo.runner());
    CHECK(saved.ok);
    if (!saved.ok) return;
    const std::vector<std::string> refs{"for-each-ref", "--format=%(objectname)",
                                        "refs/blendity/workspaces"};
    const auto snapshot = repo.inspect_git(refs);
    CHECK(snapshot.exit_code == 0 && !snapshot.stdout_bytes.empty());
    CHECK(repo.run(repo.request(Op::Status)).entries.empty());

    repo.put("room.scene", "new branch edit\n");
    if (!repo.stage({"room.scene"}) || !repo.commit("move the branch forward")) return;
    const auto failed = git::restore_workspace(repo.request(Op::RestoreWorkspace), nullptr, repo.runner());
    CHECK(!failed.ok && failed.error.find("Snapshot retained") != std::string::npos);
    const auto retained = repo.inspect_git(refs);
    CHECK(retained.exit_code == 0 && retained.stdout_bytes == snapshot.stdout_bytes);
    const auto main = repo.inspect_git({"show", "HEAD:room.scene"});
    CHECK(main.exit_code == 0 && main.stdout_bytes == "new branch edit\n");
    const auto saved_room = repo.inspect_git({"show", "refs/stash:room.scene"});
    const auto saved_mesh = repo.inspect_git({"show", "refs/stash^3:new.mesh"});
    CHECK(saved_room.exit_code == 0 && saved_room.stdout_bytes == "saved room edit\n");
    CHECK(saved_mesh.exit_code == 0 && saved_mesh.stdout_bytes == "saved mesh\n");

    const auto git_status = repo.inspect_git({"status", "--porcelain=v1", "--", "room.scene"});
    CHECK(git_status.exit_code == 0 && git_status.stdout_bytes == "UU room.scene\n");
    const auto inventory = git::inspect_repository(repo.root, nullptr, repo.runner());
    CHECK(inventory.status.ok);
    CHECK(std::any_of(inventory.status.entries.begin(), inventory.status.entries.end(),
                      [](const pg::StatusEntry& entry) {
      return entry.path == "room.scene" && entry.index == 'U' && entry.working_tree == 'U';
    }));
    CHECK(!git::select_changes(inventory.status).error.empty());
    CHECK(!git::restore_workspace(repo.request(Op::RestoreWorkspace), nullptr, repo.runner()).ok);
    CHECK(repo.inspect_git(refs).stdout_bytes == snapshot.stdout_bytes);
  });
}
