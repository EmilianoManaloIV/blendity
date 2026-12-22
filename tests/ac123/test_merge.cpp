// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/merge.h"

namespace {
using bl::ac123::Part;
using bl::ac123::simplify_parts;

Part block(uint64_t id, float x, float width = 2) {
  Part p;
  p.id = id;
  p.center = {x, 0, 0};
  p.size = {width, 2, 2};
  return p;
}

void expect_refusal(const std::vector<Part> &parts, int limit) {
  const auto result = simplify_parts(parts, limit);
  CHECK(!result.ok && result.parts.empty() && !result.reason.empty());
}
}  // namespace

void run_ac123_merge_tests() {
  test("Auto Colliders removes hidden pieces before joining a wall regardless of input order", [] {
    std::vector<Part> parts{block(1, 0, 1), block(2, 0), block(3, 0), block(4, 2), block(5, 3)};
    parts[0].size.y = 1;
    do {
      const auto r = simplify_parts(parts, 1);
      CHECK(r.ok && r.parts.size() == 1);
      if (r.parts.size() != 1) continue;
      const Part &p = r.parts.front();
      CHECK(p.id == 2 && p.center.x == 1.5f && p.center.y == 0 && p.center.z == 0);
      CHECK(p.size.x == 5 && p.size.y == 2 && p.size.z == 2);
    } while (std::next_permutation(parts.begin(), parts.end(),
                                   [](const Part &a, const Part &b) { return a.id < b.id; }));
  });

  test("Auto Colliders preserves locked and manual pieces and distinct collision settings", [] {
    std::vector<Part> parts;
    for (int i = 1; i <= 7; ++i) parts.push_back(block(i, 0));
    parts[1].manual = true;
    parts[2].locked = true;
    parts[3].material = "Stone";
    parts[4].trigger = true;
    parts[5].layer = 0;
    parts[6].mask = 0;
    const auto r = simplify_parts(parts, 6);
    CHECK(r.ok && r.parts.size() == 6);
    if (r.parts.size() == 6) {
      CHECK(r.parts[0].id == 2 && r.parts[0].manual);
      CHECK(r.parts[1].id == 3 && r.parts[1].locked);
      CHECK(r.parts[2].material == "Stone" && r.parts[3].trigger);
      CHECK(r.parts[4].layer == 0 && r.parts[5].mask == 0u);
    }
    expect_refusal(parts, 5);
    for (int i : {1, 2}) expect_refusal({parts[i], block(8, 2)}, 1);
  });

  test("Auto Colliders keeps narrow gaps, steps and uncertain boundaries open", [] {
    const auto a = block(1, 0);
    const auto b = block(2, 2);
    expect_refusal({a, block(2, std::nextafter(2.f, 3.f))}, 1);
    // The left face of b is 1. The other face lies just below 1 even though
    // adding the half width in double precision rounds it up to 1.
    expect_refusal({block(1, -1e-20f), b}, 1);
    // Overlap, but the union width is halfway between two floats.
    expect_refusal({a, block(2, std::nextafter(1.f, 2.f))}, 1);
    auto step = b;
    step.size.y = 1;
    expect_refusal({a, step}, 1);
    auto rotated = b;
    rotated.rotation = {0, 0.6f, 0, 0.8f};
    expect_refusal({a, rotated}, 1);
    auto opposite = rotated;
    opposite.id = 3;
    opposite.rotation = {0, -0.6f, 0, -0.8f};
    const auto duplicate = simplify_parts({opposite, rotated}, 1);
    CHECK(duplicate.ok && duplicate.parts.size() == 1 && duplicate.parts.front().id == 2);
    auto lintel = block(3, 0, 6);
    lintel.center.y = 2;
    const std::vector<Part> doorway{block(1, -2), block(2, 2), lintel};
    expect_refusal(doorway, 2);
    const auto r = simplify_parts(doorway, 3);
    CHECK(r.ok && r.parts.size() == 3 && r.parts[0].center.x == -2 &&
          r.parts[1].center.x == 2 && r.parts[2].center.y == 2);
  });

  test("Auto Colliders simplifies concentric spheres without moving the outside surface", [] {
    Part sphere;
    sphere.shape = bl::ac123::Shape::Sphere;
    sphere.id = 1;
    sphere.radius = 1;
    auto outer = sphere;
    outer.id = 2;
    outer.radius = 2;
    const auto r = simplify_parts({sphere, outer}, 1);
    CHECK(r.ok && r.parts.size() == 1 && r.parts[0].id == 2 && r.parts[0].radius == 2);
  });

  test("Auto Colliders respects explicit and automatic budgets after reducing the proposal", [] {
    std::vector<Part> parts;
    for (int i = 1; i <= 65; ++i) parts.push_back(block(i, float(i * 4)));
    const auto automatic = simplify_parts(parts, bl::ac123::kMaxParts);
    CHECK(automatic.ok && automatic.parts.size() == 65);
    expect_refusal(parts, 64);
    parts.back().center.x = 258;
    const auto r = simplify_parts(parts, 64);
    CHECK(r.ok && r.parts.size() == 64 && r.parts.back().size.x == 4 &&
          r.parts.back().center.x == 257);
    expect_refusal(parts, 63);
    CHECK(simplify_parts(parts, 65).ok);
  });

  test("Auto Colliders rejects invalid parts even when a duplicate would disappear", [] {
    const auto a = block(1, 0);
    expect_refusal({}, 1);
    expect_refusal({a}, 0);
    expect_refusal({a, a}, 1);
    expect_refusal({a, block(0, 0)}, 1);
    auto bad = block(2, 0);
    bad.layer = 32;
    expect_refusal({a, bad}, 1);
    expect_refusal({a, block(2, 0, 0)}, 1);
  });
}
