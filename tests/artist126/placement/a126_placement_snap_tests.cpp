// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/placement/a126_placement_snap.h"
#include <limits>

void test_a126_placement_snap() {
  using namespace bl::artist126::placement;
  test("Draw Piece finds the jamb and corner of a cutter passing through a rotated wall", [] {
    const Vec3 right(0.6f, 0, 0.8f), up(0, 1, 0), normal = cross(right, up);
    const Vec3 anchor(1.13f, 0.77f, -2.21f);
    for (float width : {-1.8f, 0.51f, 3.2f}) {
      Vec3 box[8];
      for (int i = 0; i < 8; ++i)
        box[i] = anchor + right * ((i & 1) ? width : 0.0f) + up * ((i & 2) ? 2.4f : 0.0f)
                 + normal * ((i & 4) ? 0.33f : -0.19f);
      const Vec3 jamb = anchor + up * 1.07f;
      Targets edge{jamb + right * 0.03f, normal};
      edge.box(box);
      CHECK(length(edge.result(architectural_grid, right) - jamb) < 1e-5f);
      Targets corner{anchor + right * 0.02f + up * 0.04f, normal};
      corner.box(box);
      CHECK(length(corner.result(architectural_grid, right) - anchor) < 1e-5f);
      Targets far{jamb + right * 0.09f, normal};
      far.box(box);
      CHECK(!far.found);
    }
  });
  test("Draw Piece follows the floor perimeter and ignores invalid or off-plane targets", [] {
    const Vec3 x(1, 0, 0), y(0, 1, 0), p(1.16f, 0.43f, 0.03f);
    Vec3 room[8];
    for (int i = 0; i < 8; ++i) room[i] = Vec3((i & 1) ? 3 : 0, (i & 2) ? 3.43f : 0.43f, (i & 4) ? 4 : 0);
    Targets floor{p, y};
    floor.box(room);
    CHECK(length(floor.result(0, x) - Vec3(1.16f, 0.43f, 0)) < 1e-5f);
    room[7].x = std::numeric_limits<float>::quiet_NaN();
    Targets empty{p, y};
    empty.box(room);
    empty.edge(p, p);
    empty.consider(p + y * 0.01f, true);
    CHECK(!empty.found);
    CHECK(length(empty.result(0, x) - p) == 0);
    CHECK(length(empty.result(room[7].x, x) - p) == 0);
    CHECK(length(empty.result(0.5f, x) - Vec3(1, 0.43f, 0)) < 1e-5f);
    CHECK(length(empty.result(architectural_grid, x) - Vec3(1.25f, 0.43f, 0)) < 1e-5f);
  });
  test("Editor placement uses the edge crossing the plane and prefers a nearby point to an edge", [] {
    const Vec3 x(1, 0, 0), y(0, 1, 0), origin(0, 0, 0);
    Targets targets{Vec3(0.01f, 0, 0), y};
    targets.edge(Vec3(-1, -1, 0), Vec3(1, 1, 0));
    CHECK(length(targets.result(0, x) - origin) < 1e-5f);
    targets.consider(x * 0.05f, true);
    targets.edge(origin, x);
    CHECK(length(targets.result(1, x) - x * 0.05f) < 1e-5f);
  });
  test("Draw Piece height finds the nearest level in either direction before the architectural grid", [] {
    const Vec3 centre(2, 1, 4), axis(0, 1, 0);
    const std::vector<Vec3> levels = {centre, {2, 3.1f, 4}, {2, 3.17f, 4}, {2, -0.33f, 4}};
    CHECK_NEAR(snap_height(2.15f, centre, axis, levels), 2.17f, 1e-5f);
    CHECK_NEAR(snap_height(-1.31f, centre, axis, levels), -1.33f, 1e-5f);
    CHECK_NEAR(snap_height(3.19f, centre, axis, levels), 3.25f, 1e-5f);
  });
}
