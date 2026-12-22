// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/walk.h"

namespace {
using namespace bl::ac123;

Part walk_box(Vec3 center, Vec3 size) {
  Part obstacle;
  obstacle.id = 12;
  obstacle.center = center;
  obstacle.size = size;
  return obstacle;
}

WalkGraph walkway() {
  return {{{0, 0, 0}, {4, 0, 0}}, {{0, 1}}, true};
}

void add_detour(WalkGraph &graph) {
  graph.feet.push_back({0, 0, 2});
  graph.feet.push_back({4, 0, 2});
  graph.links.insert(graph.links.end(), {{0, 2}, {2, 3}, {3, 1}});
}
}  // namespace

void run_ac123_walk_tests() {
  using namespace bl::ac123;
  test("Auto Colliders: a thin wall between samples forces a continuous detour", [] {
    auto graph = walkway();
    const auto wall = walk_box({1, 1, 0}, {.01f, 2, 1});
    auto cut = walk_route({wall}, graph, 0, 1);
    CHECK(cut.state == SweepState::Blocked);
    CHECK(cut.path.empty());
    CHECK(cut.reachable == std::vector<uint32_t>{0});

    add_detour(graph);
    graph.feet.push_back({4, 0, .01f});  // Nearby but unsupported across the gap.
    graph.feet.push_back({6, 0, 0});
    graph.links.push_back({1, 5});
    auto route = walk_route({wall}, graph, 0, 1);
    CHECK(route.state == SweepState::Clear);
    CHECK(route.sweep.state == SweepState::Clear);
    CHECK(route.path.size() == 4);
    if (route.path.size() == 4) {
      CHECK(route.path.front().x == 0 && route.path.front().z == 0);
      CHECK(route.path[1].x == 0 && route.path[1].z == 2);
      CHECK(route.path[2].x == 4 && route.path[2].z == 2);
      CHECK(route.path.back().x == 4 && route.path.back().z == 0);
    }
    std::sort(route.reachable.begin(), route.reachable.end());
    CHECK((route.reachable == std::vector<uint32_t>{0, 1, 2, 3, 5}));
  });

  test("Auto Colliders: prefer a clear detour to a shortcut at the clearance margin", [] {
    auto graph = walkway();
    SweepProfile profile;
    profile.radius = .25f;
    profile.margin = .125f;
    const auto rail = walk_box({2, 1, -.625f}, {1, 2, .5f});
    auto tight = walk_route({rail}, graph, 0, 1, profile);
    CHECK(tight.state == SweepState::Caution);
    CHECK(tight.sweep.state == SweepState::Caution);
    CHECK(!tight.path.empty());
    CHECK(tight.reachable.size() == 2);
    add_detour(graph);
    auto safe = walk_route({rail}, graph, 0, 1, profile);
    CHECK(safe.state == SweepState::Clear);
    CHECK(safe.path.size() == 4);
  });

  test("Auto Colliders: the low doorway fits a crouched avatar only", [] {
    const auto lintel = walk_box({2, 1.75f, 0}, {.5f, .5f, 2});
    CHECK(walk_route({lintel}, walkway(), 0, 1).state == SweepState::Blocked);
    SweepProfile crouched;
    crouched.height = 1.2f;
    CHECK(walk_route({lintel}, walkway(), 0, 1, crouched).state == SweepState::Clear);
  });

  test("Auto Colliders: stair ascent checks overhead clearance and descent has its own limit", [] {
    WalkGraph stair{{{0, 0, 0}, {1, .25f, 0}, {2, .5f, 0}}, {{0, 1, true}, {1, 2, true}}, true};
    SweepProfile profile;
    profile.max_step = .25f;
    profile.max_drop = .125f;
    auto climb = walk_route({}, stair, 0, 2, profile);
    CHECK(climb.state == SweepState::Clear);
    CHECK(climb.path.size() == 5);
    if (climb.path.size() == 5) {
      CHECK(climb.path[1].x == 0 && climb.path[1].y == .25f);
      CHECK(climb.path[3].x == 1 && climb.path[3].y == .5f);
    }
    CHECK(walk_route({}, stair, 2, 0, profile).state == SweepState::Blocked);
    // The lower landing has headroom until the avatar lifts.
    const auto beam = walk_box({0, 2, 0}, {.2f, .2f, 1});
    CHECK(walk_route({beam}, stair, 0, 0, profile).state == SweepState::Clear);
    CHECK(walk_route({beam}, stair, 0, 2, profile).state == SweepState::Blocked);
    profile.max_step = .125f;
    profile.max_drop = .25f;
    CHECK(walk_route({}, stair, 0, 2, profile).state == SweepState::Blocked);
    CHECK(walk_route({}, stair, 2, 0, profile).state == SweepState::Clear);
    CHECK(walk_route({beam}, stair, 2, 0, profile).state == SweepState::Blocked);
  });

  test("Auto Colliders: an obstructed endpoint rules out even a zero-length walk", [] {
    auto graph = walkway();
    graph.complete = false;
    const auto post = walk_box({4, 1, 0}, {1, 2, 1});
    CHECK(walk_route({post}, graph, 0, 1).state == SweepState::Blocked);
    CHECK(walk_route({post}, graph, 1, 0).state == SweepState::Blocked);
    auto stuck = walk_route({post}, graph, 1, 1);
    CHECK(stuck.state == SweepState::Blocked);
    CHECK(stuck.sweep.blocker == post.id);
    CHECK(stuck.path.empty());
    CHECK(walk_route({post}, graph, 0, 0).state == SweepState::Clear);
  });

  test("Auto Colliders: an unresolved connection matters only if it can reach the goal", [] {
    auto graph = walkway();
    graph.feet.push_back({1e8f, 0, 0});  // Beyond the sweep coordinate limit.
    graph.links = {{0, 2}};
    CHECK(walk_route({}, graph, 0, 1).state == SweepState::Blocked);
    graph.links.push_back({2, 1});
    auto uncertain = walk_route({}, graph, 0, 1);
    CHECK(uncertain.state == SweepState::Unknown);
    CHECK(uncertain.reachable == std::vector<uint32_t>{0});
    CHECK(uncertain.path.empty());
    graph.links.push_back({0, 1});
    CHECK(walk_route({}, graph, 0, 1).state == SweepState::Clear);
  });

  test("Auto Colliders: incomplete coverage and invalid walks cannot prove disconnection", [] {
    auto graph = walkway();
    graph.complete = false;
    CHECK(walk_route({}, graph, 0, 1).state == SweepState::Clear);
    graph.links.clear();
    CHECK(walk_route({}, graph, 0, 1).state == SweepState::Unknown);
    graph.complete = true;
    CHECK(walk_route({}, graph, 0, 1).state == SweepState::Blocked);
    graph.links.push_back({0, 9});
    CHECK(walk_route({}, graph, 0, 1).state == SweepState::Unknown);
    CHECK(walk_route({}, walkway(), 0, 9).state == SweepState::Unknown);
    CHECK(walk_route({}, {}, 0, 0).state == SweepState::Unknown);
    graph = walkway();
    graph.feet[1].y = std::numeric_limits<float>::quiet_NaN();
    CHECK(walk_route({}, graph, 0, 1).state == SweepState::Unknown);
    graph = walkway();
    graph.feet.resize(4097);
    CHECK(walk_route({}, graph, 0, 1).state == SweepState::Unknown);
    const auto invalid = walk_box({2, 1, 0}, {-1, 1, 1});
    CHECK(walk_route({invalid}, walkway(), 0, 1).state == SweepState::Unknown);
  });
}
