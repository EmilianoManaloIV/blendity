// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../src/scene/ac123/sweep.h"
#include "../test_common.h"

namespace {
using namespace bl::ac123;
Part obstacle(uint64_t id, Vec3 center, Vec3 size) {
  Part p;
  p.id = id;
  p.center = center;
  p.size = size;
  return p;
}
} // namespace

void run_ac123_sweep_tests() {
  using namespace bl::ac123;
  test("Auto Colliders sweep distinguishes reserve from penetration at fitted doors", [] {
    for (int padding : {0, 10})
      for (int offset : {-1, 0, 1}) {
        int width = 640 + 2 * padding + offset;
        float jamb = width * .0005f - padding * .001f + .1f;
        auto r = sweep_route(
            {obstacle(1, {-jamb, 1, 0}, {.2f, 2, .1f}), obstacle(2, {jamb, 1, 0}, {.2f, 2, .1f})},
            {{0, 0, -2}, {0, 0, 2}});
        CHECK(r.state == (offset < 0    ? SweepState::Blocked
                          : offset == 0 ? SweepState::Caution
                                        : SweepState::Clear));
        CHECK(!r.penetration);
        CHECK_NEAR(r.reserved, offset * .0005, 1e-6);
      }
  });
  test("Auto Colliders sweep catches the first thin beam and separates triggers", [] {
    Part beam = obstacle(9, {0, 1.85f, 0}, {2, .2f, .08f});
    Part sensor = obstacle(2, {0, 1, -1}, {1, 2, .1f});
    sensor.trigger = true;
    Part wall = obstacle(1, {0, 1, 1}, {2, 2, .1f});
    auto r = sweep_route({wall, sensor, beam}, {{0, 0, -2}, {0, 0, 2}});
    CHECK(r.state == SweepState::Blocked && r.blocker == 9 && r.penetration);
    CHECK_NEAR(r.ceiling, -.05, 1e-6);
    CHECK_NEAR(r.snag.z, -.04 - std::sqrt(.32 * .32 - .25 * .25), 1e-5);
    CHECK(r.triggers == std::vector<uint64_t>{2});
    SweepProfile crouch;
    crouch.height = 1.6f;
    auto low = sweep_route({sensor, beam}, {{0, 0, -2}, {0, 0, 2}}, crouch);
    CHECK(low.state == SweepState::Clear);
    CHECK_NEAR(low.ceiling, .15, 1e-6);
    beam.center.y = 1.5f;
    CHECK_NEAR(sweep_route({beam}, {{}}).ceiling, -.4, 1e-6);
    CHECK_NEAR(sweep_route({beam}, {{}, {0, .1f, 0}}).ceiling, -.5, 1e-6);
  });
  test("Auto Colliders sweep checks a narrow turn beyond clear waypoints", [] {
    Part post = obstacle(3, {.5f, .9f, .31f}, {});
    post.shape = Shape::Capsule;
    post.radius = .02f;
    post.height = 1;
    std::vector<Vec3> turn = {{0, 0, -1}, {0, 0, 0}, {1, 0, 0}};
    for (Vec3 point : turn)
      CHECK(sweep_route({post}, {point}).state == SweepState::Clear);
    auto r = sweep_route({post}, turn);
    CHECK(r.state == SweepState::Blocked && r.penetration);
    CHECK_NEAR(r.clearance, -.01, 1e-6);
    CHECK_NEAR(r.snag.x, .5 - std::sqrt(.34 * .34 - .31 * .31), 1e-5);
    post.shape = Shape::Sphere;
    post.center.z = .341f;
    CHECK(sweep_route({post}, turn).state == SweepState::Clear);
  });
  test("Auto Colliders sweep accepts step drop and slope limits and rejects excess", [] {
    auto r = sweep_route({}, {{}, {0, .2f, 0}, {1, .2f, 0}, {1, 0, 0}, {2, .57735027f, 0}});
    CHECK(r.state == SweepState::Clear);
    CHECK_NEAR(r.step, .2, 1e-6);
    CHECK_NEAR(r.drop, .2, 1e-6);
    CHECK_NEAR(r.slope, 30, 1e-5);
    for (Vec3 v : {Vec3(0, .201f, 0), Vec3(0, -.201f, 0), Vec3(1, .578f, 0)})
      CHECK(sweep_route({}, {{}, v}).state == SweepState::Blocked);
    CHECK(sweep_route({}, {}).state == SweepState::Unknown);
    CHECK(sweep_route({}, {{NAN, 0, 0}}).state == SweepState::Unknown);
    CHECK(sweep_route({Part{}}, {{}}).state == SweepState::Unknown);
  });
  test("Auto Colliders sweep handles rotated boxes and convex hull faces", [] {
    Part p = obstacle(6, {.6f, 1, 0}, {2, 2, .2f});
    p.rotation = Quat::axis_angle({0, 1, 0}, 1.57079633f);
    CHECK_NEAR(sweep_route({p}, {{}}).clearance, .2, 1e-6);
    Part h;
    h.id = 7;
    h.shape = Shape::Hull;
    h.center = {.31f, 0, 0};
    h.hull.vertices = {{}, {2, 0, 0}, {0, 2, 0}, {0, 0, 2}};
    h.hull.triangles = {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
    auto r = sweep_route({h}, {{0, 0, .2f}});
    CHECK(r.state == SweepState::Blocked && !r.penetration);
    CHECK_NEAR(r.clearance, .01, 1e-6);
  });
  test("Auto Colliders sweep ignores reserve-only trigger proximity and rejects ambiguous IDs", [] {
    Part sensor = obstacle(4, {.41f, 1, 0}, {.2f, 2, .1f});
    sensor.trigger = true;
    auto r = sweep_route({sensor}, {{}, {}, {}});
    CHECK(r.state == SweepState::Clear && r.triggers.empty());
    sensor.center.x = .39f;
    r = sweep_route({sensor}, {{}, {}, {}});
    CHECK(r.state == SweepState::Clear && !r.penetration);
    CHECK(r.triggers == std::vector<uint64_t>{4});
    CHECK(sweep_route({sensor, sensor}, {{}}).state == SweepState::Unknown);
    SweepProfile bad;
    bad.height = .5f;
    CHECK(sweep_route({}, {{}}, bad).state == SweepState::Unknown);
  });
}
