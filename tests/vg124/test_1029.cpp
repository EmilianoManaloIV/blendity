// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/portals.h"
#include "../../src/scene/vg124/sources.h"
#include <limits>

namespace {
using namespace bl::vg124;
using Groups = std::vector<std::vector<bl::vg124::Id>>;
const PortalRoom west{1, 1, 10, {{0, 0, 0}, {4, 4, 4}}};
const PortalRoom east{2, 1, 10, {{4.25f, 0, 0}, {8, 4, 4}}};
const RoomPortal door{1, 2, {{3.9f, 0, 1}, {4.5f, 2, 2}}};

bool rejected(const PortalPlan &plan) {
  return !plan.diagnostic.empty() && plan.groups.empty() && plan.edges.empty();
}
}  // namespace

void run_vg124_1029_tests() {
  using namespace bl::vg124;
  test("room suites require a clear opening through both walls at floor level", [] {
    const Groups separate{{1}, {2}};
    auto suite = [](const RoomPortal &link) { return group_rooms({west, east}, {link}, PortalMode::Suite); };
    CHECK(group_rooms({west, east}, {}, PortalMode::Suite).groups == separate);
    CHECK((suite(door).groups == Groups{{1, 2}}));
    RoomPortal link = door;
    link.kind = PortalKind::Window;
    CHECK(suite(link).groups == separate);
    link.kind = PortalKind::Closed;
    CHECK(suite(link).groups == separate);
    link = door;
    link.blocked = true;
    CHECK(suite(link).groups == separate);
    link = door;
    link.clearance.min.y = 1;
    CHECK(suite(link).groups == separate);
    link = door;
    link.clearance.max.x = 4.125f;
    CHECK(suite(link).groups == separate);
    link = door;
    link.clearance.min.z = 4;
    link.clearance.max.z = 5;
    CHECK(suite(link).groups == separate);
    PortalRoom adjacent = east;
    adjacent.air.min.x = 4;
    link = door;
    link.clearance.max.x = 4;
    CHECK(group_rooms({west, adjacent}, {link}, PortalMode::Suite).groups == separate);
    PortalRoom yard = east;
    yard.exterior = true;
    CHECK((group_rooms({west, yard}, {door}, PortalMode::Suite).groups == Groups{{1}}));
  });

  test("hallways chain suites and manual edits leave physical edges intact", [] {
    const PortalRoom north{3, 1, 10, {{4.25f, 0, 4.25f}, {8, 4, 8}}};
    const RoomPortal hall{3, 2, {{5, 0, 4}, {7, 3, 4.25f}}, PortalKind::Hall};
    const std::vector<PortalRoom> rooms{north, east, west};
    const std::vector<RoomPortal> links{hall, door, {2, 1, door.clearance}};
    const auto plan = group_rooms(rooms, links, PortalMode::Suite);
    CHECK((plan.groups == Groups{{1, 2, 3}}));
    CHECK((plan.edges == decltype(plan.edges){{1, 2}, {2, 3}}));
    PortalEdits edits;
    edits.split = {2};
    edits.include = {{1, 3}};
    const auto manual = group_rooms(rooms, links, PortalMode::Suite, edits);
    CHECK((manual.groups == Groups{{1, 3}, {2}}));
    CHECK(manual.edges == plan.edges);
    CHECK((group_rooms(rooms, links, PortalMode::Suite, {{2}, {}, {}}).groups == Groups{{1}, {3}}));
    CHECK((group_rooms(rooms, links, PortalMode::Room).groups == Groups{{1}, {2}, {3}}));
  });

  test("stacked floors need explicit stairs and floor names are local to each building", [] {
    // Task 1009 floors.json, with a 0.25 m slab between two rooms.
    const PortalRoom upper{2, 2, 10, {{0, 4.25f, 0}, {4, 8.25f, 4}}};
    RoomPortal stairs{1, 2, {{1, 3, 1}, {3, 5, 3}}};
    CHECK((group_rooms({west, upper}, {stairs}, PortalMode::Suite).groups == Groups{{1}, {2}}));
    stairs.kind = PortalKind::Vertical;
    CHECK((group_rooms({west, upper}, {stairs}, PortalMode::Suite).groups == Groups{{1, 2}}));
    stairs.clearance.max.y = 4.125f;
    CHECK((group_rooms({west, upper}, {stairs}, PortalMode::Suite).groups == Groups{{1}, {2}}));
    const std::vector<PortalRoom> rooms{west, upper, {3, 1, 10, east.air}, {4, 1, 11, west.air},
                                        {5, 0, 10, west.air}, {6, 0, 10, east.air}};
    CHECK((group_rooms(rooms, {}, PortalMode::Floor).groups == Groups{{1, 3}, {2}, {4}, {5}, {6}}));
    CHECK((group_rooms(rooms, {}, PortalMode::Building).groups == Groups{{1, 2, 3, 5, 6}, {4}}));
  });

  test("invalid and cancelled room proposals never return partial results", [] {
    constexpr auto mode = PortalMode::Suite;
    const auto empty = group_rooms({}, {}, mode);
    CHECK(empty.groups.empty() && empty.diagnostic.empty());
    CHECK(rejected(group_rooms({west, west}, {}, mode)));
    CHECK(rejected(group_rooms({west}, {door}, mode)));
    CHECK(rejected(group_rooms({west, east}, {door}, mode, {{}, {}, {{1, 9}}})));
    auto invalid = east;
    invalid.air.max.z = std::numeric_limits<float>::quiet_NaN();
    CHECK(rejected(group_rooms({west, invalid}, {door}, mode)));
    std::atomic<bool> cancel{true};
    CHECK(rejected(group_rooms({west, east}, {door}, mode, {}, &cancel)));
    CHECK(rejected(group_source_rooms({}, mode)));
  });

  test("Blockout suites use room source IDs and respect solid obstructions and owner boundaries", [] {
    SourceSnapshot snapshot;
    snapshot.revision = 1;
    auto add = [&](bl::vg124::Id id, Vec3 center, Vec3 size, bool room) {
      auto &s = snapshot.pieces.emplace_back();
      s.source = id;
      s.owner = 10;
      s.piece.room = room;
      s.piece.size = size;
      for (int i = 0; i < 3; ++i) s.piece.to_blockout.at(i, 3) = center[i];
    };
    add(7, {2, 2, 2}, {4, 4, 4}, true);
    add(8, {6.25f, 2, 2}, {4, 4, 4}, true);
    add(9, {4.125f, 1, 2}, {1, 2, 1}, false);
    snapshot.pieces[2].piece.op = blockout::Op::Subtract;
    auto suite = [&] { return group_source_rooms(snapshot, PortalMode::Suite).groups; };
    const Groups together{{7, 8}}, separate{{7}, {8}};
    CHECK(suite() == together);
    snapshot.pieces[2].opening = 2;
    CHECK(suite() == separate);
    snapshot.pieces[2].opening = 1;
    CHECK(suite() == together);
    snapshot.pieces[2].style = 1;
    CHECK(suite() == separate);
    snapshot.pieces[2].door_open = 1;
    CHECK(suite() == together);
    auto &cut = snapshot.pieces[2].piece;
    const auto pose = cut.to_blockout;
    cut.size = {1, 2, 0.5f};
    cut.to_blockout = pose * Mat4::rotate(Quat::euler({0, 90, 0}));
    CHECK(suite() == together);
    cut.to_blockout = pose * Mat4::rotate(Quat::euler({0, 45, 0}));
    CHECK(rejected(group_source_rooms(snapshot, PortalMode::Suite)));
    cut.to_blockout = pose;
    cut.size = {1, 2, 1};
    snapshot.pieces[2].door_open = 0;
    snapshot.pieces[2].style = 0;
    add(11, {4.125f, 1, 2}, {0.25f, 2, 1}, false);
    CHECK(suite() == separate);
    snapshot.pieces.back().owner = 20;
    CHECK(suite() == together);
    snapshot.pieces[1].owner = 20;
    CHECK(suite() == separate);
    snapshot.pieces[1].owner = 10;
    add(12, {6.25f, 2, 2}, {4, 4, 4}, true);
    CHECK(rejected(group_source_rooms(snapshot, PortalMode::Suite)));
  });
}
