// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/physics.h"
#include "../../src/scene/ac123/save.h"
#include "../../src/scene/ac123/sweep.h"

namespace {
using namespace bl::ac123;

// Analytic obstacles for the two paths in 0933. Keep the oracle independent
// of the fitter. The arch uses its central clearance and the table its top.
// Walking supports are represented by foot stations, never by swept solids.
Compound route_obstacles(int width, int padding) {
  Compound set;
  set.owner = 37;
  set.source = width;
  set.padding = padding * .001f;
  auto add = [&](Vec3 center, Vec3 size) -> Part & {
    Part part;
    part.id = ++set.high_water;
    part.center = center;
    part.size = size;
    set.parts.push_back(part);
    return set.parts.back();
  };
  const float edge = (width * .5f - padding) * .001f;
  for (float sign : {-1.f, 1.f}) {
    add({sign * (.75f + edge * .5f), 1.5f, 0}, {1.5f - edge, 3, .2f});
    auto &pier = add({sign * 1.05f, .8f, 3}, {.9f, 1.6f, .2f});
    pier.manual = pier.locked = sign < 0;
    for (float z : {1.2f, 4.4f}) add({sign * 3, .77f, z}, {1.8f, .06f, 1});
  }
  add({0, 2.55f, 0}, {3, .9f, .2f});
  add({0, 2.6f, 3}, {3, .8f, .2f});
  add({0, 1, 4}, {1, 2, .1f}).trigger = true;
  return set;
}

std::vector<Vec3> stations() {
  std::vector<Vec3> feet = {{0, 0, -1.2f}, {0, 0, 3}};
  for (int i = 0; i < 8; ++i) {
    float z = 6 + .4f * i;
    feet.push_back({0, .18f * i, z});
    feet.push_back({0, .18f * (i + 1), z});
  }
  feet.insert(feet.end(), {{0, 1.44f, 10}, {3, 1.44f, 10}, {3, 1.44f, 9.2f},
                           {3, 0, 6}, {3, 0, 5.5f}});
  return feet;
}

void replay_building(int width, int padding, SweepState expected) {
  const auto set = route_obstacles(width, padding);
  std::string data;
  Compound restored;
  CHECK(encode_compound(set, data));
  CHECK(decode_compound(data, set.owner, restored));
  CHECK(restored.parts.size() == set.parts.size());
  if (restored.parts.size() != set.parts.size()) return;
  CHECK(restored.parts[1].id == 2 && restored.parts[1].manual && restored.parts[1].locked);
  const auto plan = physics_plan(restored, Mat4::identity(), false);
  CHECK(plan.status == Status::Ready);
  std::vector<Part> obstacles;
  for (const auto &group : plan.groups) {
    for (const auto &part : group.parts) {
      CHECK(group.trigger == (part.id == set.high_water));
      obstacles.push_back(part);
    }
  }
  CHECK(obstacles.size() == set.parts.size());
  auto route = sweep_route(obstacles, stations());
  CHECK(route.state == expected);
  CHECK(!route.penetration);
  SweepProfile player;
  player.margin = 0;
  auto raw = sweep_route(obstacles, stations(), player);
  CHECK(raw.state == SweepState::Clear);
  CHECK(raw.triggers == std::vector<uint64_t>{set.high_water});
  auto branch = sweep_route(obstacles, {{-3, 0, .1f}, {-3, 0, 2.3f}}, player);
  CHECK(branch.state == SweepState::Blocked && branch.penetration);
}
}  // namespace

void run_ac123_qa_tests() {
  test("0967: reopened building preserves the arch lock, sensor and table across door edits", [] {
    replay_building(650, 0, SweepState::Clear);
    replay_building(650, 10, SweepState::Blocked);
    replay_building(900, 10, SweepState::Clear);
  });
  test("0967: one millimetre changes the safety class without touching the player", [] {
    for (int padding : {0, 10}) {
      int width = 640 + 2 * padding;
      replay_building(width - 1, padding, SweepState::Blocked);
      replay_building(width, padding, SweepState::Caution);
      replay_building(width + 1, padding, SweepState::Clear);
    }
  });
}
