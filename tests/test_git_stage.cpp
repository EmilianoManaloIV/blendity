// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/git_stage.h"
#include "../src/core/command_capture.h"
#include <algorithm>

namespace {
namespace pg = bl::project_git;
namespace disk = std::filesystem;
using Op = pg::Operation;

struct StageProject {
  disk::path root = disk::absolute(disk::u8path(test_dir())) /
                    ("stage-" + std::to_string(test_run_stamp()));

  bool init() const {
    disk::create_directories(root);
    auto result = pg::execute(request(Op::Init));
    CHECK(result.ok);
    return result.ok;
  }
  pg::Request request(Op op) const {
    pg::Request q;
    q.operation = op;
    q.root = root;
    return q;
  }
  void put(const std::string &name, const std::string &bytes) const {
    auto path = root / disk::u8path(name);
    disk::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << bytes;
    CHECK(out.good());
  }
  pg::Result status() const {
    auto result = pg::execute(request(Op::Status));
    CHECK(result.ok && result.has_repository);
    return result;
  }
  pg::Result change(Op op, const pg::Result &review, std::vector<std::string> paths) const {
    auto q = request(op);
    q.snapshot = review.snapshot;
    q.paths = std::move(paths);
    return pg::execute_stage(q);
  }
};

bool has_change(const pg::Result &status, const std::string &path, char index, char work) {
  for (const auto &entry : status.entries)
    if (entry.path == path && entry.index == index && entry.working_tree == work) return true;
  return false;
}
}  // namespace

void run_git_stage_tests() {
  test("A folder and a literal file leave sibling folders and prior staged bytes alone", [] {
    StageProject p;
    if (!p.init()) return;
    p.put("lighting", "reviewed");
    CHECK(p.change(Op::Stage, p.status(), {"lighting"}).ok);
    p.put("lighting", "later");
    p.put("Art/room/wall", "wall");
    p.put("Art/floor", "floor");
    p.put("Artwork/floor", "other");
    p.put("-mesh[1]", "mesh");
    p.put("-mesh1", "other mesh");
    CHECK(p.change(Op::Stage, p.status(), {"Art/", "Art/room/wall", "-mesh[1]"}).ok);
    auto staged = p.status();
    CHECK(has_change(staged, "Art/room/wall", 'A', ' '));
    CHECK(has_change(staged, "Art/floor", 'A', ' '));
    CHECK(has_change(staged, "Artwork/floor", '?', '?'));
    CHECK(has_change(staged, "-mesh[1]", 'A', ' '));
    CHECK(has_change(staged, "-mesh1", '?', '?'));
    CHECK(p.change(Op::Unstage, staged, {"Art/"}).ok);
    auto changed = p.status();
    CHECK(has_change(changed, "Art/room/wall", '?', '?'));
    CHECK(has_change(changed, "Art/floor", '?', '?'));
    CHECK(has_change(changed, "-mesh[1]", 'A', ' '));
    CHECK(p.change(Op::Unstage, changed, {"-mesh[1]"}).ok);
    CHECK(has_change(p.status(), "-mesh[1]", '?', '?'));
    auto diff = p.request(Op::Diff);
    diff.path = "lighting";
    diff.paths = {diff.path};
    auto versions = pg::execute(diff);
    CHECK(versions.ok && versions.local.bytes == "reviewed" && versions.incoming.bytes == "later");
  });

  test("Project staging includes deletions and skips ignored files even when previously tracked", [] {
    StageProject p;
    if (!p.init()) return;
    p.put("old", "old");
    p.put("tracked.tmp", "base");
    CHECK(p.change(Op::Stage, p.status(), {"."}).ok);
    auto commit = p.request(Op::Commit);
    commit.snapshot = p.status().snapshot;
    commit.author_name = "Fixture Artist";
    commit.author_email = "fixture@example.invalid";
    commit.message = "Start";
    CHECK(pg::execute(commit).ok);
    CHECK(disk::remove(p.root / "old"));
    p.put(".gitignore", "*.tmp\n");
    p.put("tracked.tmp", "changed");
    p.put("new.tmp", "cache");
    p.put("new", "new");
    auto review = p.status();
    CHECK(!p.change(Op::Stage, review, {"new", "new.tmp"}).ok);
    CHECK(p.change(Op::Stage, review, {"."}).ok);
    auto staged = p.status();
    CHECK(staged.entries.size() == 4);
    CHECK(has_change(staged, "old", 'D', ' '));
    CHECK(has_change(staged, "tracked.tmp", ' ', 'M'));
    CHECK(has_change(staged, "new", 'A', ' '));
    CHECK(has_change(staged, ".gitignore", 'A', ' '));
    CHECK(p.change(Op::Unstage, staged, {"."}).ok);
    auto after = p.status();
    CHECK(has_change(after, "old", ' ', 'D'));
    CHECK(has_change(after, "new", '?', '?'));
    CHECK(has_change(after, ".gitignore", '?', '?'));
    CHECK(!p.change(Op::Unstage, after, {"."}).ok);
  });

  test("Unstaging a mixed selection is atomic and keeps later working edits", [] {
    StageProject p;
    if (!p.init()) return;
    p.put("Art/item", "first");
    p.put("Art2/item", "second");
    CHECK(p.change(Op::Stage, p.status(), {"."}).ok);
    p.put("Art/item", "later");
    const auto review = p.status();
    CHECK(!p.change(Op::Unstage, review, {"Art/", "missing"}).ok);
    CHECK(p.status().snapshot == review.snapshot);
    // Refuse publication if the only staged copy cannot be preserved.
    auto blocked = p.request(Op::Unstage);
    blocked.snapshot = review.snapshot;
    blocked.paths = {"Art/"};
    std::string git;
    pg::Environment environment;
    bool attempted = false;
    auto failed = pg::execute_stage(blocked, nullptr, [&](const auto &args, const auto &env, const auto *cancel) {
      git = args.front();
      environment = env;
      if (std::find(args.begin(), args.end(), "update-ref") != args.end()) {
        attempted = true;
        return pg::CommandResult{1, {}, "Recovery ref unavailable", false};
      }
      auto command = bl::sys::run_captured(args, env, cancel);
      return pg::CommandResult{command.exit_code, command.stdout_bytes, command.stderr_bytes, command.truncated};
    });
    CHECK(attempted && !failed.ok);
    CHECK(p.status().snapshot == review.snapshot);
    CHECK(!disk::exists(p.root / ".git/index.lock"));
    const auto result = p.change(Op::Unstage, review, {"Art/item", "Art/"});
    CHECK(result.ok);
    if (!result.ok) {
      CHECK(p.status().snapshot == review.snapshot);
      CHECK(p.change(Op::Unstage, review, {"Art2/item", "Art2/"}).ok);
      const auto remaining = p.status();
      CHECK(has_change(remaining, "Art/item", 'A', 'M'));
      CHECK(has_change(remaining, "Art2/item", '?', '?'));
      return;
    }
    const auto after = p.status();
    CHECK(has_change(after, "Art/item", '?', '?'));
    CHECK(has_change(after, "Art2/item", 'A', ' '));
    std::ifstream file(p.root / "Art/item", std::ios::binary);
    std::string text;
    std::getline(file, text);
    CHECK(text == "later");
    const auto offset = result.text.find("refs/blendity/unstaged/");
    CHECK(offset != std::string::npos);
    if (offset == std::string::npos || git.empty()) return;
    const auto saved = bl::sys::run_captured(
        {git, "-C", p.root.u8string(), "cat-file", "blob", result.text.substr(offset) + ":Art/item"}, environment);
    CHECK(saved.exit_code == 0 && saved.stdout_bytes == "first");
  });

  test("Missing, outside and stale selections never stage the remaining files", [] {
    StageProject p;
    if (!p.init()) return;
    p.put("scene", "start");
    auto review = p.status();
    CHECK(!p.change(Op::Stage, review, {}).ok);
    CHECK(!p.change(Op::Stage, review, {"scene", "../other"}).ok);
    CHECK(!p.change(Op::Stage, review, {"scene", "missing/"}).ok);
    CHECK(!p.change(Op::Stage, review, {".git/"}).ok);
    CHECK(!p.change(Op::Stage, review, {".", "scene"}).ok);
    CHECK(p.status().snapshot == review.snapshot);
    p.put("scene", "new work");
    CHECK(p.change(Op::Stage, review, {"."}).stale);
    CHECK(has_change(p.status(), "scene", '?', '?'));
    auto child = p.request(Op::Stage);
    child.root /= "child";
    disk::create_directories(child.root);
    child.snapshot = p.status().snapshot;
    child.paths = {"."};
    CHECK(!pg::execute_stage(child).ok);
    CHECK(has_change(p.status(), "scene", '?', '?'));
  });
}
