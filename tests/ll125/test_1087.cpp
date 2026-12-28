// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_monitor.h"

#include <algorithm>
#include <limits>

namespace {
namespace transfer = bl::ll125::monitor;

bool has_row(const std::vector<std::string> &rows, const std::string &line)
{
  return std::find(rows.begin(), rows.end(), line) != rows.end();
}
}  // namespace

void run_ll125_1087_tests()
{
  test("Live Link transfer shows session averages and ignores stale progress", [] {
    const ll125::Binding peer{"unity-a", "room", "s1"};
    transfer::Monitor monitor(peer);
    CHECK(monitor.observe(peer, {0, 32, 7, 0, false}));
    CHECK(has_row(monitor.rows(), "Average unavailable"));
    CHECK(monitor.observe(peer, {1500, 600, 3, 2, false}));
    const auto rows = monitor.rows();
    CHECK(has_row(rows, "Duration 1500 ms"));
    CHECK(has_row(rows, "Average 400 B/s"));
    CHECK(has_row(rows, "Queue 3"));
    CHECK(has_row(rows, "Dropped changes 2"));
    CHECK(!monitor.observe(peer, {1499, 610, 0, 2, true}));
    CHECK(!monitor.observe(peer, {1500, 610, 0, 2, true}));
    CHECK(!monitor.observe(peer, {1501, 599, 0, 2, true}));
    CHECK(!monitor.observe(peer, {1501, 610, 0, 1, true}));
    CHECK(!monitor.observe({"unity-a", "yard", "s1"}, {1501, 610, 0, 2, true}));
    CHECK(monitor.rows() == rows);
    const ll125::Binding invalid{"", "room", "s1"};
    transfer::Monitor unavailable(invalid);
    CHECK(!unavailable.observe(invalid, {}));
    CHECK(!unavailable.can_pump(invalid));
    CHECK(!unavailable.pause(invalid));
  });

  test("Live Link pauses one queue and accepts one retry per failure", [] {
    const ll125::Binding a{"unity-a", "room", "s1"}, b{"godot", "room", "s1"};
    transfer::Monitor first(a), second(b);
    int calls = 0;
    auto accept = [&] { ++calls; return true; };
    CHECK(!first.retry(a, accept));
    CHECK(first.observe(a, {10, 0, 1, 0, true}));
    CHECK(first.pause(a));
    CHECK(!first.can_pump(a));
    CHECK(!first.can_retry());
    CHECK(has_row(first.rows(), "Resume to retry"));
    CHECK(second.can_pump(b));
    CHECK(!first.resume(b));
    CHECK(!first.retry(a, accept));
    CHECK(first.resume(a));
    CHECK(first.can_pump(a));
    CHECK(!first.retry(b, accept));
    CHECK(!first.retry(a, {}));
    CHECK(calls == 0);
    CHECK(!first.retry(a, [&] { ++calls; return false; }));
    CHECK(first.can_retry());
    CHECK(has_row(first.rows(), "Transfer failed"));
    CHECK(first.retry(a, accept));
    CHECK(!first.retry(a, accept));
    CHECK(first.observe(a, {11, 0, 1, 0, true}));
    CHECK(!first.retry(a, accept));
    CHECK(calls == 2);
    CHECK(has_row(first.rows(), "Retry queued"));
    CHECK(!first.observe(a, {10, 0, 1, 0, false}));
    CHECK(first.observe(a, {12, 0, 1, 0, true}));
    CHECK(!first.retry(a, accept));
    CHECK(first.observe(a, {13, 0, 1, 0, false}));
    CHECK(first.observe(a, {14, 0, 1, 0, true}));
    CHECK(first.retry(a, accept));
    CHECK(calls == 3);

    CHECK(first.pause(a));
    const ll125::Binding fresh{"unity-a", "room", "s2"};
    transfer::Monitor next(fresh);
    CHECK(next.can_pump(fresh));
    CHECK(!next.observe(a, {14, 0, 1, 0, true}));
    CHECK(!next.pause(a));
    CHECK(!next.retry(fresh, accept));
    CHECK(next.observe(fresh, {}));
    CHECK(next.observe(fresh, {1, 0, 1, 0, true}));
    CHECK(!next.retry(a, accept));
    CHECK(calls == 3);
    CHECK(next.retry(fresh, accept));
    CHECK(calls == 4);
  });

  test("Live Link cleanup protects offline references, edits and uncertain ownership", [] {
    const std::vector<transfer::Asset> inventory{
        {"p", "orphan", 64, true, true, true, true},
        {"p", "offline", 1, true, true, true, true, false, true},
        {"p", "live", 1, true, true, true, true, true, false},
        {"p", "edited", 1, true, false, true, true},
        {"p", "offline unknown", 1, true, true, true, false},
        {"p", "live unknown", 1, true, true, false, true},
        {"p", "unowned", 10, false, true, true, true},
        {"p", "duplicate", 10, true, true, true, true},
        {"p", "duplicate", 10, false, true, true, true},
        {"p", "", 10, true, true, true, true},
        {"other", "foreign", 10, true, true, true, true}};
    const auto result = transfer::preview("p", inventory);
    CHECK(result.candidates == std::vector<std::string>{"orphan"});
    CHECK(result.generated_bytes == 69);
    CHECK(result.reclaimable_bytes == 64);
    CHECK(!result.overflow);
    CHECK(transfer::preview("", inventory).candidates.empty());
    CHECK(transfer::preview("p", inventory).candidates == result.candidates);
    transfer::Monitor monitor({"unity-a", "room", "s1"});
    CHECK(has_row(monitor.rows(result), "Verified generated 69 B"));
    CHECK(has_row(monitor.rows(result), "Cleanup preview 1 asset, 64 B"));
    CHECK(has_row(monitor.rows(), "Generated storage unknown"));
  });

  test("Live Link cleanup keeps duplicate IDs and scopes ownership to each project", [] {
    const transfer::Asset copy{"p", "same", 32, true, true, true, true};
    const auto result = transfer::preview("p", {
        copy, copy,
        {"p", "safe", 16, true, true, true, true},
        {"other", "safe", 8, false},
        {"p", "missing evidence", 4, true}});
    CHECK(result.candidates == std::vector<std::string>{"safe"});
    CHECK(result.generated_bytes == 20);
    CHECK(result.reclaimable_bytes == 16);
  });

  test("Live Link cleanup discards partial estimates on byte overflow", [] {
    const auto limit = (std::numeric_limits<std::uint64_t>::max)();
    const transfer::Asset huge{"p", "a", limit, true, true, true, true};
    CHECK(transfer::preview("p", {huge}).reclaimable_bytes == limit);
    const auto result = transfer::preview("p", {huge, {"p", "b", 1, true, true, true, true}});
    CHECK(result.overflow);
    CHECK(result.candidates.empty());
    CHECK(result.reclaimable_bytes == 0);
    CHECK(result.generated_bytes == 0);
    transfer::Monitor monitor({"unity-a", "room", "s1"});
    CHECK(has_row(monitor.rows(result), "Generated storage unknown"));
  });
}
