// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/branch/a126_branch_barrier.h"

namespace branch = bl::artist126::branch;

void test_a126_branch_picker();
void test_a126_branch_actions();
void test_a126_branch_history();

void test_a126_branch() {
  test("Branch sync waits for sender drain, checkout and explicit Sync", [] {
    branch::Barrier barrier;
    const auto old = barrier.epoch();
    CHECK(barrier.allows(old));

    const auto change = barrier.begin();
    CHECK(change != 0);
    CHECK(change != old);
    CHECK(barrier.state() == branch::State::Draining);
    CHECK(!barrier.allows(old));
    CHECK(!barrier.allows(change));
    CHECK(barrier.begin() == 0);
    CHECK(!barrier.drained(old));
    CHECK(!barrier.ready(change, {}));
    CHECK(!barrier.sync(change));

    CHECK(barrier.drained(change));
    CHECK(barrier.state() == branch::State::Checkout);
    CHECK(!barrier.drained(change));
    CHECK(!barrier.ready(old, {}));
    CHECK(!barrier.sync(change));
    CHECK(barrier.ready(change, {{"Assets/floor.blend"}, {"Assets/ceiling.blend"}, {"Assets/stairs.blend"}}));
    CHECK(barrier.state() == branch::State::AwaitingSync);
    CHECK(!barrier.ready(change, {}));
    const auto delta = barrier.preview();
    CHECK(delta.additions == std::vector<std::string>{"Assets/floor.blend"});
    CHECK(delta.changes == std::vector<std::string>{"Assets/ceiling.blend"});
    CHECK(delta.deletions == std::vector<std::string>{"Assets/stairs.blend"});
    CHECK(!barrier.allows(old));
    CHECK(!barrier.allows(change));
    CHECK(!barrier.sync(old));

    CHECK(barrier.sync(change));
    CHECK(barrier.state() == branch::State::Live);
    CHECK(barrier.allows(barrier.epoch()));
    CHECK(!barrier.allows(old));
    CHECK(!barrier.allows(change));
    CHECK(!barrier.sync(change));
    const auto cleared = barrier.preview();
    CHECK(cleared.additions.empty() && cleared.changes.empty() && cleared.deletions.empty());
  });

  test("Captured branch preview survives Sync as an immutable snapshot", [] {
    branch::Barrier barrier;
    const auto change = barrier.begin();
    CHECK(barrier.drained(change));
    CHECK(barrier.ready(change, {{"Assets/floor.blend"}, {"Assets/ceiling.blend"}, {"Assets/stairs.blend"}}));
    const auto captured = barrier.preview_view();
    CHECK(captured != nullptr);
    CHECK(barrier.sync(change));
    CHECK(!barrier.preview_view());
    if (!captured) return;
    CHECK(captured->additions == std::vector<std::string>{"Assets/floor.blend"});
    CHECK(captured->changes == std::vector<std::string>{"Assets/ceiling.blend"});
    CHECK(captured->deletions == std::vector<std::string>{"Assets/stairs.blend"});
  });

  test("Failed branch checkout stays paused until original state is verified", [] {
    branch::Barrier barrier;
    const auto old = barrier.epoch();
    const auto change = barrier.begin();
    CHECK(barrier.drained(change));
    CHECK(!barrier.fail(old));
    CHECK(barrier.fail(change));
    CHECK(barrier.state() == branch::State::Paused);
    CHECK(!barrier.ready(change, {{"partial"}, {}, {}}));
    CHECK(!barrier.allows(old));
    CHECK(!barrier.allows(change));
    CHECK(barrier.preview().additions.empty());
    CHECK(!barrier.sync(change));
    CHECK(!barrier.rollback(old, true));
    CHECK(!barrier.rollback(change, false));
    CHECK(barrier.state() == branch::State::Paused);
    CHECK(barrier.rollback(change, true));
    CHECK(barrier.state() == branch::State::Live);
    CHECK(!barrier.allows(change));
    CHECK(barrier.allows(barrier.epoch()));
  });

  test("Simultaneous branch requests admit a single checkout", [] {
    branch::Barrier barrier;
    std::array<branch::Ticket, 2> tickets{};
    std::thread first([&] { tickets[0] = barrier.begin(); });
    std::thread second([&] { tickets[1] = barrier.begin(); });
    first.join();
    second.join();
    CHECK((tickets[0] == 0) != (tickets[1] == 0));
    const auto admitted = std::max(tickets[0], tickets[1]);
    CHECK(barrier.drained(admitted));
    CHECK(barrier.ready(admitted, {}));
    CHECK(barrier.sync(admitted));
  });

  test_a126_branch_picker();
  test_a126_branch_actions();
  test_a126_branch_history();
}
