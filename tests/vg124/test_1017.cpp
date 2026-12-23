// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/query.h"

namespace {

using namespace bl::vg124;

Member box(MemberId id, OwnerId owner, Vec3 half_extents = {1, 1, 1}) {
  Member member;
  member.id = id;
  member.owner = owner;
  member.half_extents = half_extents;
  return member;
}

void check_hit(const std::vector<QueryHit> &hits, MemberId id, float depth) {
  CHECK(hits.size() == 1);
  if (hits.size() != 1) return;
  CHECK(hits.front().member == id);
  CHECK_NEAR(hits.front().depth, depth, 1e-5f);
}

} // namespace

void run_vg124_1017_tests() {
  using namespace bl::vg124;

  test("VG124 1017 camera samples rotated mirrored boxes in world metres", [] {
    SpatialIndex index;
    Member room = box(17, 91, {1, 1, 2});
    room.local = Mat4::translate({3, 1, -2}) * Mat4::scale({-2, 3, 0.5f});
    const Mat4 owner = Mat4::trs({-8, 0, 8}, Quat::axis_angle({0, 1, 0}, kPi / 4), {1, 1, 1});
    CHECK(index.upsert(room, owner));

    const Mat4 world = owner * room.local;
    const Point camera{51, world.point({0.875f, 0, 0}), Target::Camera, 0};
    check_hit(index.sample(camera), 17, 0.25f);
    const Point listener{52, world.point({0, 0.5f, 1}), Target::Listener, 0};
    check_hit(index.sample(listener), 17, 0.5f);

    Point outside = camera;
    outside.position = world.point({1.125f, 0, 0});
    CHECK(index.sample(outside).empty());
    CHECK(index.sample(outside, 0.5f).empty());
    outside.target = Target::Actor;
    CHECK(index.sample(outside).empty());
    check_hit(index.sample(outside, 0.5f), 17, 0.0f);

    Vec3 lo, hi;
    CHECK(!index.axis_box(room.id, lo, hi));
  });

  test("VG124 1017 reported box faces stay inclusive across float and grid boundaries", [] {
    SpatialIndex index;
    for (float x : {0.1f, std::nextafter(1.0f, 0.0f)}) {
      Mat4 world = Mat4::translate({x, 0, 0});
      CHECK(index.upsert(box(1, 10), world));
      Vec3 lo, hi;
      CHECK(index.axis_box(1, lo, hi));
      Point p{21, world.point({1, 0, 0}), Target::Camera, 0};
      CHECK(p.position.x == hi.x);
      check_hit(index.sample(p), 1, 0);
      p.position.x = std::nextafter(hi.x, 3.0f);
      CHECK(index.sample(p).empty());

      Mat4 rotated = world * Mat4::rotate(Quat::axis_angle({1, 0, 0}, 0.4f));
      CHECK(index.upsert(box(1, 10), rotated));
      CHECK(index.sample(p).empty());
      p.position = rotated.point({1, 0, 0});
      check_hit(index.sample(p), 1, 0);

      Member cube = box(1, 10);
      cube.shape = Shape::Convex;
      for (int i = 0; i < 8; ++i)
        cube.vertices.push_back({i & 1 ? 1.f : -1.f, i & 2 ? 1.f : -1.f, i & 4 ? 1.f : -1.f});
      CHECK(index.upsert(cube, world));
      check_hit(index.sample(p), 1, 0);
    }
  });

  test("VG124 1017 oblique boundary respects different world coordinate precision", [] {
    SpatialIndex index;
    Mat4 world = Mat4::translate({1024, 0, 0});
    world.at(0, 0) = world.at(1, 1) = 0.3f;
    world.at(1, 0) = 1;
    world.at(0, 1) = -1;
    CHECK(index.upsert(box(1, 10), world));
    Point p{21, world.point({1, 0, 0}), Target::Camera, 0};
    check_hit(index.sample(p), 1, 0);
    p.position.x = std::nextafter(p.position.x, 1025.f);
    CHECK(index.sample(p).empty());
  });

  test("VG124 1017 lobby seam stays queryable through movement and partial unload", [] {
    SpatialIndex index;
    const Member left = box(25, 91);
    const Member right = box(12, 92);
    CHECK(index.upsert(left, Mat4::translate({-1, 0, 0})));
    CHECK(index.upsert(right, Mat4::translate({1, 0, 0})));

    const Point actor{50, {-0.5f, 0, 0}, Target::Actor, 0};
    const Point seam{50, {0, 0, 0}, Target::Actor, 0};
    const Point other_room{50, {0.5f, 0, 0}, Target::Actor, 0};
    check_hit(index.sample(actor), 25, 0.5f);
    const auto seam_hits = index.sample(seam);
    CHECK(seam_hits.size() == 2);
    if (seam_hits.size() == 2) {
      CHECK(seam_hits[0].member == 12);
      CHECK(seam_hits[1].member == 25);
      CHECK_NEAR(seam_hits[0].depth, 0, 1e-5f);
      CHECK_NEAR(seam_hits[1].depth, 0, 1e-5f);
    }
    check_hit(index.sample(other_room), 12, 0.5f);

    CHECK(index.upsert(left, Mat4::translate({-512, 0, 0})));
    CHECK(index.sample(actor).empty());
    check_hit(index.sample(seam), 12, 0.0f);
    const Point moved{50, {-512, 0, 0}, Target::Actor, 0};
    check_hit(index.sample(moved), 25, 1.0f);

    Vec3 lo, hi;
    CHECK(index.axis_box(left.id, lo, hi));
    CHECK_NEAR(lo.x, -513, 1e-5f);
    CHECK_NEAR(hi.x, -511, 1e-5f);

    index.erase(right.id);
    CHECK(index.sample(seam).empty());
    CHECK(index.sample(other_room).empty());
    check_hit(index.sample(moved), 25, 1.0f);
  });

  test("VG124 1017 queries find the local chunk with distant regions loaded", [] {
    SpatialIndex index;
    bool all_loaded = true;
    for (MemberId id = 1; id <= 256; ++id) {
      const float x = static_cast<float>(id) * 64;
      all_loaded &= index.upsert(box(id, id), Mat4::translate({x, 0, 0}));
    }
    CHECK(all_loaded);
    CHECK(index.upsert(box(300, 300, {32, 32, 32}), Mat4::translate({-32, 0, 0})));
    const Point first{80, {64, 0, 0}, Target::Camera, 0};
    const Point last{81, {16384, 0, 0}, Target::Camera, 0};
    const Point large{82, {-64, 0, 0}, Target::Listener, 0};
    const Point gap{80, {96, 0, 0}, Target::Camera, 0};
    check_hit(index.sample(first), 1, 1.0f);
    check_hit(index.sample(last), 256, 1.0f);
    check_hit(index.sample(large), 300, 0.0f);
    CHECK(index.sample(gap).empty());
    Point sphere = first;
    sphere.target = Target::Actor;
    std::size_t candidates = 0;
    check_hit(index.sample(sphere, 12, &candidates), 1, 1.0f);
    CHECK(candidates < 4);
    sphere.position = {64, 128, 0};
    CHECK(index.sample(sphere, 12).empty());
    sphere.position = {64, 0, 128};
    CHECK(index.sample(sphere, 12).empty());
    index.erase(128);
    check_hit(index.sample(first), 1, 1.0f);
    check_hit(index.sample(last), 256, 1.0f);
    check_hit(index.sample(large), 300, 0.0f);
  });

  test("VG124 1017 convex regions reject empty AABB space and measure sphere contacts", [] {
    SpatialIndex index;
    Member hull = box(19, 91);
    hull.shape = Shape::Convex;
    hull.vertices = {{2, 0, 0}, {0, 0, 2}, {0, 0, 0}, {0, 2, 0}};
    CHECK(index.upsert(hull, Mat4::identity()));

    const Point camera{51, {0.5f, 0.5f, 0.5f}, Target::Camera, 0};
    check_hit(index.sample(camera), 19, 0.5f / std::sqrt(3.0f));
    const Point aabb_only{50, {1, 1, 1}, Target::Actor, 0};
    CHECK(index.sample(aabb_only).empty());
    CHECK(index.sample(aabb_only, 0.55f).empty());

    const Point face{50, {-0.4f, 0.5f, 0.5f}, Target::Actor, 0};
    check_hit(index.sample(face, 0.5f), 19, 0.0f);
    const Point edge{50, {-0.4f, -0.4f, 0.5f}, Target::Actor, 0};
    CHECK(index.sample(edge, 0.5f).empty());
    check_hit(index.sample(edge, 0.6f), 19, 0.0f);
    const Point corner{50, {-0.3f, -0.3f, -0.3f}, Target::Actor, 0};
    CHECK(index.sample(corner, 0.5f).empty());
    check_hit(index.sample(corner, 0.55f), 19, 0.0f);
  });

  test("VG124 1017 split-screen cameras and listeners respect explicit targets and layers", [] {
    SpatialIndex index;
    CHECK(index.upsert(box(17, 90), Mat4::identity()));
    Group group;
    group.id = 3;
    group.members = {17};
    group.layer_mask = std::uint32_t{1} << 31;
    group.actors = false;
    group.listeners = false;
    const Point left_camera{51, {0.5f, 0, 0}, Target::Camera, 31};
    Point right_camera{52, {3, 0, 0}, Target::Camera, 31};
    const Point character{51, {3, 0, 0}, Target::Actor, 31};
    const Point listener{53, {0.5f, 0, 0}, Target::Listener, 31};

    CHECK(accepts_target(group, left_camera));
    CHECK(accepts_target(group, right_camera));
    CHECK(!accepts_target(group, character));
    CHECK(!accepts_target(group, listener));
    check_hit(index.sample(left_camera), 17, 0.5f);
    CHECK(index.sample(right_camera).empty());
    CHECK(index.sample(character).empty());
    check_hit(index.sample(listener), 17, 0.5f);

    right_camera.position = {-0.75f, 0, 0};
    check_hit(index.sample(right_camera), 17, 0.25f);
    check_hit(index.sample(left_camera), 17, 0.5f);
    right_camera.layer = 30;
    CHECK(!accepts_target(group, right_camera));
    right_camera.layer = 32;
    CHECK(!accepts_target(group, right_camera));
    CHECK(index.sample(right_camera).empty());

    group.cameras = false;
    group.listeners = true;
    CHECK(!accepts_target(group, left_camera));
    CHECK(accepts_target(group, listener));
    group.enabled = false;
    CHECK(!accepts_target(group, listener));
  });

  test("VG124 1017 unresolved and legacy triggers create no implicit analytic volume", [] {
    SpatialIndex index;
    const Point point{51, {0, 0, 0}, Target::Camera, 0};
    CHECK(index.sample(point).empty());

    Member trigger = box(17, 90);
    trigger.shape = Shape::TriggerPart;
    trigger.part = 21;
    CHECK(!index.upsert(trigger, Mat4::identity()));
    trigger.shape = Shape::AllTriggers;
    trigger.part = 0;
    CHECK(!index.upsert(trigger, Mat4::identity()));
    Member partless = box(18, 90);
    partless.shape = Shape::TriggerPart;
    CHECK(!index.upsert(partless, Mat4::identity()));
    CHECK(index.sample(point).empty());
    CHECK(trigger.owner == 90);
    CHECK(trigger.shape == Shape::AllTriggers);
    CHECK(partless.part == 0);

    Group defaults;
    defaults.id = 3;
    CHECK(accepts_target(defaults, point));
    Point invalid = point;
    invalid.actor = 0;
    CHECK(!accepts_target(defaults, invalid));
  });

  test("VG124 1017 rejected replacements retire only their own stale region", [] {
    SpatialIndex index;
    Member changed = box(19, 90);
    const Member sibling = box(20, 90);
    const Point point{51, {0, 0, 0}, Target::Camera, 0};
    CHECK(index.upsert(changed, Mat4::identity()));
    CHECK(index.upsert(sibling, Mat4::identity()));
    CHECK(index.sample(point).size() == 2);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(!index.upsert(changed, Mat4::scale({nan, 1, 1})));
    check_hit(index.sample(point), 20, 1.0f);

    CHECK(index.upsert(changed, Mat4::identity()));
    changed.enabled = false;
    CHECK(!index.upsert(changed, Mat4::identity()));
    check_hit(index.sample(point), 20, 1.0f);

    changed.enabled = true;
    CHECK(index.upsert(changed, Mat4::identity()));
    changed.shape = Shape::Convex;
    changed.vertices = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}};
    CHECK(!index.upsert(changed, Mat4::identity()));
    check_hit(index.sample(point), 20, 1.0f);

    changed.shape = Shape::Box;
    changed.owner = 0;
    CHECK(!index.upsert(changed, Mat4::identity()));
    Point invalid = point;
    invalid.position.x = nan;
    CHECK(index.sample(invalid).empty());
    invalid = point;
    invalid.actor = 0;
    CHECK(index.sample(invalid).empty());
    check_hit(index.sample(point), 20, 1.0f);

    index.clear();
    CHECK(index.sample(point).empty());
    CHECK(index.upsert(sibling, Mat4::identity()));
    check_hit(index.sample(point), 20, 1.0f);
  });
}
