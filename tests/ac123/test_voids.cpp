// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/voids.h"

namespace {
bl::ac123::Part wall_box(uint64_t id, Vec3 center, Vec3 size, Quat rotation = {}) {
  bl::ac123::Part p;
  p.id = id;
  p.center = rotation.rotate(center);
  p.size = size;
  p.rotation = rotation;
  return p;
}
}  // namespace

void run_ac123_voids_tests() {
  using namespace bl::ac123;
  test("Doorway accepts touching jambs but blocks padding and a merged wall", [] {
    auto left = wall_box(1, {-2, 2, 0}, {2, 4, 1});
    auto right = wall_box(2, {2, 2, 0}, {2, 4, 1});
    auto lintel = wall_box(3, {0, 3.5f, 0}, {2, 1, 1});
    auto door = detect_openings({right, lintel, left});
    CHECK(door.complete);
    CHECK(preserves_openings(door, left));
    CHECK(preserves_openings(door, right));
    CHECK(preserves_openings(door, lintel));
    // An unrelated edge 0.5 mm above the floor must not split this opening.
    auto extension = wall_box(6, {-4, 1.0005f, 0}, {2, 2, 1});
    auto extended = detect_openings({right, lintel, left, extension});
    CHECK(extended.complete);
    CHECK(extended.openings.size() == 1);
    CHECK(preserves_openings(extended, left));
    left.size.x += 0.01f;
    CHECK(!preserves_openings(extended, left));
    CHECK(!preserves_openings(door, left));
    CHECK(!preserves_openings(door, wall_box(4, {0, 2, 0}, {6, 4, 1})));
    CHECK(preserves_openings(door, wall_box(5, {0, 2, 1}, {6, 4, 0.5f})));
  });

  test("0990: the same floor rounded through two box heights does not invent a passage", [] {
    const auto left = wall_box(1, {-2,1.3f,0}, {2,3,1});
    const auto right = wall_box(2, {2,1.3f,0}, {2,3,1});
    auto floor = wall_box(3, {0,-0.1f,0}, {2,0.2f,1});
    // The outer edges round apart by 4.47e-8 m. The actual gap above the floor stays protected.
    auto map = detect_openings({left,right,floor});
    CHECK(map.complete && map.openings.size() == 1);
    CHECK(!preserves_openings(map,wall_box(4,{0,1,0},{1,1,1})));
    floor.center.y += 0.0005f;
    CHECK(!detect_openings({left,right,floor}).complete);  // real gap too thin to represent
    floor.center.y += 0.0095f;
    map = detect_openings({left,right,floor});
    CHECK(map.complete && map.openings.size() == 2);
    CHECK(!preserves_openings(map,wall_box(4,{0,-0.195f,0},{1,0.005f,1})));
  });

  test("A rear panel turns a raised window into a fillable recess", [] {
    std::vector<Part> wall{wall_box(1, {-2, 2, 0}, {2, 4, 1}), wall_box(2, {2, 2, 0}, {2, 4, 1}),
                           wall_box(3, {0, 0.5f, 0}, {2, 1, 1}), wall_box(4, {0, 3.5f, 0}, {2, 1, 1})};
    auto fill = wall_box(5, {0, 2, -0.25f}, {1, 1, 0.25f});
    auto window = detect_openings(wall);
    CHECK(window.complete);
    CHECK(preserves_openings(window, wall[2]));
    CHECK(!preserves_openings(window, fill));
    wall.push_back(wall_box(6, {0, 2, 0.375f}, {2, 2, 0.25f}));
    auto recess = detect_openings(wall);
    CHECK(recess.complete);
    CHECK(recess.openings.empty());
    CHECK(preserves_openings(recess, fill));
  });

  test("Stepped arch protects the wider passage below its shoulders and the narrow crown", [] {
    auto arch = detect_openings({wall_box(1, {-2, 1, 0}, {2, 2, 1}), wall_box(2, {2, 1, 0}, {2, 2, 1}),
                                 wall_box(3, {-1.75f, 2.5f, 0}, {2.5f, 1, 1}),
                                 wall_box(4, {1.75f, 2.5f, 0}, {2.5f, 1, 1}),
                                 wall_box(5, {0, 3.5f, 0}, {6, 1, 1})});
    CHECK(arch.complete);
    auto probe = wall_box(6, {0.75f, 1, 0}, {0.25f, 0.25f, 0.25f});
    CHECK(!preserves_openings(arch, probe));
    probe.center.y = 2.5f;
    CHECK(preserves_openings(arch, probe));
    probe.center.x = 0;
    CHECK(!preserves_openings(arch, probe));
  });

  test("A diagonal tunnel stays clear at both ends of a two centimetre gap", [] {
    Quat turn = Quat::euler({0, 45, 0});
    auto left = wall_box(1, {-1.01f, 0, 0}, {2, 3, 20}, turn);
    auto right = wall_box(2, {1.01f, 0, 0}, {2, 3, 20}, turn);
    auto gap = detect_openings({left, right});
    CHECK(gap.complete);
    CHECK(preserves_openings(gap, left));
    CHECK(preserves_openings(gap, right));
    for (float z : {-9.9f, 9.9f}) {
      CHECK(!preserves_openings(gap, wall_box(3, {0, 0, z}, {0.005f, 1, 0.05f}, turn)));
      CHECK(preserves_openings(gap, wall_box(4, {0.1f, 0, z}, {0.005f, 1, 0.05f}, turn)));
    }
  });

  test("Manual exclusions keep a rotated corridor and a sphere clear without a wall", [] {
    Quat turn = Quat::euler({0, 45, 0});
    auto corridor = wall_box(1, {}, {1, 2, 10}, turn);
    Part sphere;
    sphere.id = 2;
    sphere.shape = Shape::Sphere;
    sphere.radius = 1;
    sphere.center = {10, 0, 0};
    auto map = detect_openings({}, {corridor, sphere});
    CHECK(map.complete);
    CHECK(map.openings.empty());
    CHECK(map.exclusions.size() == 2);
    CHECK(!preserves_openings(map, wall_box(3, {0, 0, 4}, {1, 1, 1}, turn)));
    CHECK(preserves_openings(map, wall_box(4, {2, 0, 0}, {1, 1, 1}, turn)));
    CHECK(!preserves_openings(map, wall_box(5, {11, 0, 0}, {1, 1, 1})));
    sphere.center = {0, 0, 0};
    CHECK(!preserves_openings(map, sphere));
    sphere.center = {20, 0, 0};
    CHECK(preserves_openings(map, sphere));
  });

  test("Rounding cannot let a padded jamb close part of a remote or millimetre-wide opening", [] {
    auto left = wall_box(1, {500000, 0, 0}, {2, 2, 1});
    auto right = wall_box(2, {500004.03125f, 0, 0}, {2, 2, 1});
    auto remote = detect_openings({left, right});
    // The gap midpoint rounds down to 500002 in float, losing 1/64 m on the right.
    right.size.x += 0.03125f;
    CHECK(!preserves_openings(remote, right));

    left.center.x = -1.0005f;
    right.center.x = 1.0005f;
    right.size.x = 2;
    auto narrow = detect_openings({left, right});
    CHECK(!preserves_openings(narrow, wall_box(3, {}, {0.005f, 1, 1})));

    left.center.x = 1e30f;
    CHECK(!detect_openings({left}).complete);
    CHECK(!detect_openings({}, {left}).complete);
  });

  test("Invalid geometry, mixed wall frames and excessive part counts refuse fitting", [] {
    auto box = wall_box(1, {}, {1, 1, 1});
    auto bad = box;
    bad.size.z = 0;
    CHECK(!detect_openings({bad}).complete);
    CHECK(!preserves_openings(detect_openings({box}), bad));
    bad = box;
    bad.center.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!detect_openings({}, {bad}).complete);
    CHECK(!detect_openings({bad}).complete);
    auto tilted = wall_box(2, {2, 0, 0}, {1, 1, 1}, Quat::euler({0, 15, 0}));
    auto mixed = detect_openings({box, tilted});
    CHECK(!mixed.complete);
    CHECK(!preserves_openings(mixed, box));
    std::vector<Part> row;
    for (int i = 0; i < 64; ++i) row.push_back(wall_box(i + 1, {float(i), 0, 0}, {1, 1, 1}));
    CHECK(detect_openings(row).complete);
    CHECK(detect_openings({}, row).complete);
    row.push_back(wall_box(65, {64, 0, 0}, {1, 1, 1}));
    CHECK(!detect_openings(row).complete);
    CHECK(!detect_openings({}, row).complete);
  });
}
