// SPDX-License-Identifier: GPL-2.0-or-later
// Run only from room.py, which owns and removes the disposable repository.
#include "editor/artist126/branch/a126_branch_actions.h"
#include "editor/artist126/branch/a126_branch_history.h"

#include <algorithm>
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
  const br::Execute run = [](const git::Request &r, const std::atomic<bool> *cancel) {
    return git::execute(r, cancel);
  };
  auto status = [&] {
    git::Request read;
    read.root = q.root;
    auto r = run(read, nullptr);
    check(r.ok && r.entries.empty(), "Status " + r.error);
    q.snapshot = r.snapshot;
    return r;
  };
  auto initial = status();
  check(initial.branch == "main", "Expected main");
  const auto current = std::find_if(initial.branches.begin(), initial.branches.end(),
                                    [](const auto &b) { return b.current; });
  check(current != initial.branches.end() && current->tracking &&
        current->tracking->first == 1 && current->tracking->second == 0, "Tracking counts");
  q.operation = Op::HistoryGraph;
  auto page = run(q, nullptr);
  check(page.ok && page.history_more && page.history.size() == 60, "History first page " + page.error);
  br::HistoryGraph graph;
  graph.append(page.history);
  q.history_offset = page.history.size();
  q.history_anchor = page.history_anchor;
  auto older = run(q, nullptr);
  check(older.ok && !older.history_more && !older.history.empty(), "History next page " + older.error);
  graph.append(older.history);
  check(graph.rows().size() == 67, "Expected 67 commits");
  auto next = q;
  q.operation = Op::MergeBranch;
  q.branch = "old";
  check(!br::preview_action(q, run, nullptr).ok, "Protected branch");
  q.operation = Op::CreateBranch;
  q.branch = "new-art";
  auto create = br::preview_action(q, run, nullptr);
  check(create.ok && create.target == initial.head_oid, "Create preview " + create.error);
  q.confirmed = q.editor_ready = true;
  q.expected_branch_tip = create.target;
  auto created = run(q, nullptr);
  check(created.ok, "Create " + created.error);
  check(run(next, nullptr).stale, "Moved graph anchor");
  q.operation = Op::SwitchBranch;
  q.branch = "old";
  check(br::preview_action(q, run, nullptr).stale, "Stale snapshot");
  const auto after_create = status();
  check(after_create.branch == "main", "Create must stay on main");
  check(!initial.checkout_snapshot.empty() && initial.checkout_snapshot == after_create.checkout_snapshot &&
        initial.snapshot != after_create.snapshot, "Ref movement must block writes but permit recovery");
  q.expected_branch_tip.clear();
  auto review = br::preview_action(q, run, nullptr);
  check(review.ok, "Switch preview " + review.error);
  check(review.delta.additions == std::vector<std::string>{"floor"} &&
        review.delta.changes == std::vector<std::string>{"ceiling"} &&
        review.delta.deletions == std::vector<std::string>{"stairs"}, "Room delta");
  q.expected_branch_tip = initial.head_oid;
  check(run(q, nullptr).stale, "Wrong target");
  q.expected_branch_tip = review.target;
  std::atomic<bool> cancelled{true};
  check(!run(q, &cancelled).ok && status().branch == "main", "Cancelled checkout");
  br::Barrier barrier;
  const auto old = barrier.epoch();
  const auto ticket = barrier.begin();
  check(!barrier.allows(old) && barrier.drained(ticket), "Pause before checkout");
  auto switched = run(q, nullptr);
  check(switched.ok && status().branch == "old", "Switch " + switched.error);
  check(status().checkout_snapshot != initial.checkout_snapshot, "Different checkout cannot resume old links");
  auto actual = br::actual_delta(q, initial.head_oid, run, nullptr);
  check(actual.ok && actual.target == review.target && actual.delta.deletions == review.delta.deletions &&
        barrier.ready(ticket, actual.delta) && !barrier.allows(ticket), "Hold for review");
  check(barrier.sync(ticket) && !barrier.allows(old), "Explicit sync");
  q.operation = Op::MergeBranch;
  q.branch = "main";
  auto ff = br::preview_action(q, run, nullptr);
  check(ff.ok && ff.target == initial.head_oid, "Merge preview " + ff.error);
  q.expected_branch_tip = ff.target;
  auto merged = run(q, nullptr);
  check(merged.ok && status().head_oid == initial.head_oid, "Fast forward " + merged.error);
  q.branch = "side";
  check(!br::preview_action(q, run, nullptr).ok && status().head_oid == initial.head_oid, "Divergence");
  std::cout << "PASS room checkout, preview, cancel, stale, tracking, barrier, merge and 67 commits\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
