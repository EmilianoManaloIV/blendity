// SPDX-License-Identifier: GPL-2.0-or-later
// Run with branch_checks/room.py using its disposable local room.
#include "editor/artist126/branch/a126_branch_actions.h"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace br = bl::artist126::branch;
namespace git = bl::project_git;
using Op = git::Operation;

static void check(bool ok, const std::string &why) {
  if (!ok) throw std::runtime_error(why);
}

int main(int argc, char **argv) try {
  if (argc != 2) return 2;
  git::Request q;
  q.root = std::filesystem::u8path(argv[1]);
  check(std::filesystem::exists(q.root.parent_path() / "room-fixture-only"), "Use room.py");
  q.author_name = "Room";
  q.author_email = "room@example.invalid";
  q.confirmed = q.editor_ready = true;
  const br::Execute run = [](const git::Request &r, const std::atomic<bool> *cancel) {
    return git::execute(r, cancel);
  };
  auto status = [&] {
    git::Request read;
    read.root = q.root;
    auto result = run(read, nullptr);
    check(result.ok, result.error);
    q.snapshot = result.snapshot;
    return result;
  };
  auto apply = [&](Op op) {
    q.operation = op;
    auto result = run(q, nullptr);
    check(result.ok, result.error);
  };
  auto change = [&](const char *branch) {
    q.operation = Op::SwitchBranch;
    q.branch = branch;
    q.expected_branch_tip.clear();
    auto preview = br::preview_action(q, run, nullptr);
    check(preview.ok, preview.error);
    q.expected_branch_tip = preview.target;
    apply(Op::SwitchBranch);
    const auto current = status();
    check(current.branch == branch && current.entries.empty(), "Unexpected checkout");
  };
  const auto before = status();
  check(before.entries.empty() && before.branch == "main", "Expected initial room");
  std::ofstream(q.root / "ceiling") << "blue";
  std::ofstream(q.root / "lamp") << "gold";
  q.operation = Op::SaveWorkspace;
  check(run(q, nullptr).stale, "Stale workspace request accepted");
  const auto edited = status();
  check(edited.entries.size() == 2, "Expected tracked and new edits");
  apply(Op::SaveWorkspace);
  check(status().checkout_snapshot == before.checkout_snapshot, "Workspace was not cleared");
  change("old");
  q.operation = Op::RestoreWorkspace;
  check(!run(q, nullptr).ok && status().entries.empty(), "Restored another branch's work");
  change("main");
  apply(Op::RestoreWorkspace);
  check(status().checkout_snapshot == edited.checkout_snapshot, "Restored work differs from saved work");
  std::cout << "PASS workspace stale guard, save, branch isolation and exact restore\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
