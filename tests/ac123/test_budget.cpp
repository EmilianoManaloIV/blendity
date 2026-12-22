// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <initializer_list>
#include "../test_common.h"
#include "../../src/scene/ac123/budget.h"

namespace {
namespace ac = bl::ac123;

ac::Compound preview(uint64_t owner, std::initializer_list<ac::Shape> shapes) {
  ac::Compound c;
  c.owner = owner;
  c.source = 7;
  c.padding = 0.125f;
  for (auto shape : shapes) {
    ac::Part p;
    p.id = ++c.high_water;
    p.shape = shape;
    if (shape == ac::Shape::Box) p.size = {2, 3, 4};
    if (shape == ac::Shape::Sphere || shape == ac::Shape::Capsule) p.radius = 0.5f;
    if (shape == ac::Shape::Capsule) p.height = 2;
    if (shape == ac::Shape::Hull) {
      // Different vertex and face counts expose charging twice for either one.
      p.hull.vertices = {{0,0,0}, {2,0,0}, {2,2,0}, {0,2,0}, {1,1,2}};
      p.hull.triangles = {{0,2,1}, {0,3,2}, {0,1,4}, {1,2,4}, {2,3,4}, {3,0,4}};
    }
    c.parts.push_back(p);
  }
  return c;
}

bool cost(ac::BudgetCost c, uint64_t shapes, uint64_t simulation) {
  return c.shapes == shapes && c.simulation == simulation;
}
}  // namespace

void run_ac123_budget_tests() {
  using S = ac::Shape;
  using ac::allocate_scene_budget;

  test("Auto Colliders counts trigger hulls and doubles only moving simulation work", [] {
    auto moving = preview(2, {S::Sphere, S::Hull});
    moving.moving = true;
    moving.parts[1].trigger = moving.parts[1].locked = true;
    const auto result = allocate_scene_budget({preview(1, {S::Box, S::Capsule}), moving}, {4, 37});
    CHECK(result.valid && result.fits);
    CHECK(cost(result.requested, 4, 37));
    CHECK(cost(result.reserved, 1, 30));
    CHECK(cost(result.overage, 0, 0));
    CHECK(result.owners.size() == 2);
    if (result.owners.size() != 2) return;
    CHECK(cost(result.owners[0].requested, 2, 5));
    CHECK(cost(result.owners[1].requested, 2, 32));
    CHECK(cost(result.owners[1].allocated, 2, 32));
  });

  test("Auto Colliders reserves later locks first and skips whole unaffordable groups in owner order", [] {
    auto mixed = preview(30, {S::Capsule, S::Sphere, S::Sphere});
    mixed.parts[0].locked = mixed.parts[1].locked = true;
    std::vector<ac::Compound> scene{preview(40, {S::Sphere}), mixed, preview(20, {S::Sphere}),
                                    preview(10, {S::Box, S::Box})};
    for (int pass = 0; pass < 2; ++pass) {
      const auto result = allocate_scene_budget(scene, {3, 6});
      CHECK(result.valid && !result.fits);
      CHECK(cost(result.requested, 7, 11));
      CHECK(cost(result.reserved, 2, 4));
      CHECK(cost(result.overage, 4, 5));
      CHECK(result.owners.size() == 4);
      if (result.owners.size() != 4) return;
      const auto &r = result.owners;
      CHECK(r[0].owner == 10 && cost(r[0].allocated, 0, 0));
      CHECK(r[1].owner == 20 && cost(r[1].allocated, 1, 1));
      CHECK(r[2].owner == 30 && cost(r[2].allocated, 2, 4));
      CHECK(cost(r[2].reserved, 2, 4) && cost(r[2].requested, 3, 5));
      CHECK(r[3].owner == 40 && cost(r[3].allocated, 0, 0));
      std::reverse(scene.begin(), scene.end());
    }
  });

  test("Auto Colliders reports each exhausted limit and preserves padded locked shapes", [] {
    std::vector<ac::Compound> scene{preview(1, {S::Box, S::Sphere}), preview(2, {S::Capsule})};
    for (auto &c : scene) c.parts[0].locked = true;
    for (ac::BudgetCost cap : {ac::BudgetCost{1, 99}, ac::BudgetCost{99, 4}}) {
      const auto result = allocate_scene_budget(scene, cap);
      CHECK(result.valid && !result.fits);
      CHECK(cost(result.reserved, 2, 5));
      CHECK(cost(result.requested, 3, 6));
      CHECK(cap.shapes == 1 ? cost(result.overage, 2, 0) : cost(result.overage, 0, 2));
      CHECK(result.owners.size() == 2);
      if (result.owners.size() != 2) return;
      CHECK(cost(result.owners[0].allocated, 1, 2));
      CHECK(cost(result.owners[1].allocated, 1, 3));
      CHECK(scene.size() == 2 && scene[0].parts.size() == 2 && scene[1].parts.size() == 1);
      if (scene.size() != 2 || scene[0].parts.size() != 2 || scene[1].parts.size() != 1) return;
      CHECK(scene[0].padding == 0.125f && scene[1].padding == 0.125f);
      CHECK(scene[0].parts[0].size.x == 2 && scene[0].parts[1].radius == 0.5f);
      CHECK(scene[1].parts[0].height == 2 && scene[1].parts[0].locked);
    }
  });

  test("Auto Colliders leaves room for a cheaper owner when only simulation work is scarce", [] {
    const auto result = allocate_scene_budget({preview(1, {S::Capsule}), preview(2, {S::Box})}, {2, 2});
    CHECK(result.valid && !result.fits && cost(result.overage, 0, 3));
    CHECK(result.owners.size() == 2);
    if (result.owners.size() != 2) return;
    CHECK(cost(result.owners[0].allocated, 0, 0));
    CHECK(cost(result.owners[1].allocated, 1, 2));
  });

  test("Auto Colliders retains every lock even when the scene cannot fit", [] {
    auto set = preview(1, {S::Sphere});
    set.parts[0].locked = true;
    const auto result = allocate_scene_budget({set}, {0, 0});
    CHECK(result.valid && !result.fits);
    CHECK(cost(result.overage, 1, 1));
    CHECK(result.owners.size() == 1 && cost(result.owners[0].allocated, 1, 1));
  });

  test("Auto Colliders admits empty scenes and supports maximum budgets", [] {
    const auto empty = allocate_scene_budget({}, {0, 0});
    CHECK(empty.valid && empty.fits && empty.owners.empty());
    CHECK(cost(empty.requested, 0, 0) && cost(empty.reserved, 0, 0) && cost(empty.overage, 0, 0));
    const auto full = allocate_scene_budget({preview(1, {S::Capsule})}, {UINT64_MAX, UINT64_MAX});
    CHECK(full.valid && full.fits && cost(full.requested, 1, 3));
    CHECK(cost(full.overage, 0, 0));
  });

  test("Auto Colliders refuses invalid previews and duplicate owners without partial totals", [] {
    auto first = preview(1, {S::Box});
    first.parts[0].locked = true;
    auto invalid = preview(2, {S::Sphere});
    invalid.parts[0].radius = 0;
    for (const auto &last : {invalid, preview(1, {S::Sphere})}) {
      const auto result = allocate_scene_budget({first, last}, {0, 0});
      CHECK(!result.valid && !result.fits && result.owners.empty());
      CHECK(cost(result.requested, 0, 0) && cost(result.reserved, 0, 0) && cost(result.overage, 0, 0));
    }
  });
}
