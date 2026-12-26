// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_git_fixture.h"
#include "../../../src/editor/artist126/git/a126_git_inventory.h"

void test_a126_git_defaults();
void test_a126_git_scopes();
void test_a126_git_commit();
void test_a126_git_workspace();

void test_a126_git() {
  namespace pg = bl::project_git;
  namespace git = bl::artist126::git;
  namespace fs = std::filesystem;
  test("Version Control inventories changes from a nested project and lists ignored files", [] {
    const auto root = fs::absolute(fs::u8path(test_dir())) /
                      ("a126-git-inventory-" + std::to_string(test_run_stamp()));
    const auto project = root / "room" / "project";
    fs::create_directories(project);
    pg::Request request;
    request.root = root;
    if (!a126_git_test::ScratchRepository::init(root)) return;
    std::ofstream(root / ".gitignore") << "*.cache\n";
    std::ofstream(project / "door.mesh") << "staged\n";
    auto clean = git::inspect_repository(project);
    CHECK(clean.status.ok && clean.root == git::repository_root(root));
    if (!clean.status.ok) return;
    CHECK(clean.project_prefix == "room/project");
    request.operation = pg::Operation::Stage;
    request.snapshot = clean.status.snapshot;
    request.paths = {"room/project/door.mesh"};
    CHECK(pg::execute(request).ok);
    std::ofstream(project / "door.mesh", std::ios::app) << "unstaged\n";
    std::ofstream(project / "new.png") << "new\n";
    std::ofstream(project / "light.cache") << "ignored\n";

    auto inventory = git::inspect_repository(project);
    CHECK(inventory.status.ok && inventory.status.has_repository);
    auto has = [&](const char* path, char index, char work) {
      return std::any_of(inventory.status.entries.begin(), inventory.status.entries.end(),
                         [&](const pg::StatusEntry& e) {
        return e.path == path && e.index == index && e.working_tree == work;
      });
    };
    CHECK(has("room/project/door.mesh", 'A', 'M'));
    CHECK(has("room/project/new.png", '?', '?'));
    CHECK(inventory.status.ignored_paths == std::vector<std::string>{"room/project/light.cache"});
    std::atomic<bool> canceled{true};
    CHECK(!git::inspect_repository(project, &canceled).status.ok);
    CHECK(git::inspect_repository(project).status.snapshot == inventory.status.snapshot);
    CHECK(!git::inspect_repository(root / "missing").status.ok);

    const auto nested = project / "nested";
    fs::create_directories(nested / ".git");
    CHECK(git::repository_root(nested) == fs::canonical(nested));
    CHECK(!git::inspect_repository(nested).status.ok);
  });
  test("Visual Changes compares the exact binary versions in HEAD, index and working files", [] {
    using a126_git_test::Op;
    a126_git_test::ScratchRepository repo("diff");
    if (!repo.init()) return;

    const std::string path = "door mesh.bin";
    const std::string base("base\0mesh", 9);
    const std::string staged("index\0mesh", 10);
    const std::string working("work\0mesh", 9);
    repo.put(path, base);
    if (!repo.stage({path}) || !repo.commit("base mesh")) return;
    repo.put(path, staged);
    if (!repo.stage({path})) return;
    repo.put(path, working);

    auto diff = repo.request(Op::Diff);
    diff.path = path;
    diff.paths = {path};
    diff.staged = true;
    const auto index = repo.run(diff);
    CHECK(index.ok);
    CHECK(index.local.present && index.local.bytes == base && index.local.size == base.size());
    CHECK(index.incoming.present && index.incoming.bytes == staged && index.incoming.size == staged.size());
    CHECK(!index.local.metadata_only && !index.incoming.metadata_only);

    diff.staged = false;
    const auto work = repo.run(diff);
    CHECK(work.ok);
    CHECK(work.local.present && work.local.bytes == staged && work.local.oid == index.incoming.oid);
    CHECK(work.incoming.present && work.incoming.bytes == working && work.incoming.size == working.size());
    CHECK(repo.run(repo.request(Op::Status)).snapshot == diff.snapshot);

    const std::string large(8 * 1024 * 1024 + 1, '\0');
    repo.put(path, large);
    const auto bounded = repo.run(diff);
    CHECK(bounded.ok && bounded.local.bytes == staged);
    CHECK(bounded.incoming.present && bounded.incoming.metadata_only);
    CHECK(bounded.incoming.bytes.empty() && bounded.incoming.size == large.size());

    CHECK(fs::remove(repo.root / path));
    const auto deleted = repo.run(diff);
    CHECK(deleted.ok && deleted.local.present && deleted.local.bytes == staged);
    CHECK(!deleted.incoming.present && deleted.incoming.bytes.empty());
  });
  test_a126_git_defaults();
  test_a126_git_scopes();
  test_a126_git_commit();
  test_a126_git_workspace();
}
