// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/interior.h"

#include <limits>

namespace {
using namespace bl::vg124;

bool covers(const InteriorFit &fit, Vec3 p) {
  for (const auto &b : fit.boxes)
    if (b.min.x <= p.x && p.x <= b.max.x && b.min.y <= p.y && p.y <= b.max.y &&
        b.min.z <= p.z && p.z <= b.max.z)
      return true;
  return false;
}

double fitted_volume(const InteriorFit &fit) {
  double sum = 0;
  for (const auto &b : fit.boxes) {
    const Vec3 d = b.max - b.min;
    CHECK(d.x > 0 && d.y > 0 && d.z > 0);
    sum += double(d.x) * d.y * d.z;
  }
  return sum;
}

void thin_separators_and_overlapping_air() {
  const AABB left{{0, 0, 0}, {3, 4, 4}}, right{{2, 0, 0}, {4, 4, 4}};
  constexpr float t = 1.0f / 4096;
  const AABB wall{{2, 0, 0}, {2 + t, 4, 4}}, floor{{0, 1, 0}, {4, 1 + t, 4}};
  const auto fit = fit_interior({left, right, left}, {wall, floor});
  CHECK(!fit.review && fit.omitted_m3 == 0);
  CHECK_NEAR(fitted_volume(fit), 4.0 * (4.0 - t) * (4.0 - t), 1e-9);
  for (size_t i = 0; i < fit.boxes.size(); ++i) {
    const auto &b = fit.boxes[i];
    CHECK(b.max.x <= 2 || b.min.x >= 2 + t);
    CHECK(b.max.y <= 1 || b.min.y >= 1 + t);
    for (size_t j = 0; j < i; ++j) {
      const auto &a = fit.boxes[j];
      CHECK(a.max.x <= b.min.x || a.min.x >= b.max.x || a.max.y <= b.min.y ||
            a.min.y >= b.max.y || a.max.z <= b.min.z || a.min.z >= b.max.z);
    }
  }
}

SourcePiece source_piece(Id id, bool room) {
  SourcePiece s;
  s.owner = 17;
  s.source = s.piece.id = id;
  s.path = {17, id};
  s.revision = 1;
  s.piece.room = room;
  s.piece.size = {4, 4, 4};
  return s;
}

// 1009 floors.json: both seeds remain in air, the actor exits inside the slab.
void floors_fixture_separates_storeys() {
  const AABB air{{0, 0, 0}, {4, 8.25f, 4}}, slab{{0, 4, 0}, {4, 4.25f, 4}};
  const auto fit = fit_interior({air}, {slab});
  CHECK(fit.boxes.size() == 2);
  CHECK(covers(fit, {2, 2, 2}));
  CHECK(!covers(fit, {2, 4.125f, 2}));
  CHECK(covers(fit, {2, 6, 2}));
  for (const auto &b : fit.boxes) {
    CHECK(b.min.x == 0 && b.max.x == 4 && b.min.z == 0 && b.max.z == 4);
    CHECK((b.min.y == 0 && b.max.y == 4) || (b.min.y == 4.25f && b.max.y == 8.25f));
  }
}

void distant_curved_solid_needs_no_review() {
  const auto room = source_piece(31, true);
  auto solid = source_piece(32, false);
  solid.piece.shape = blockout::Shape::Cylinder;
  solid.piece.to_blockout = Mat4::translate({10, 0, 0});
  const auto fit = fit_room({room, solid}, 31);
  CHECK(!fit.review && fit.omitted_m3 == 0);
  CHECK_NEAR(fitted_volume(fit), 64, 1e-5);
}

void atrium_keeps_air_around_column() {
  auto room = source_piece(31, true);
  room.world = Mat4::translate({100, 0, 0});
  room.piece.to_blockout = Mat4::translate({5, 0, 0});
  room.piece.open_top = true;
  room.piece.wall = 0.5f;
  auto column = source_piece(32, false);
  column.world = room.world;
  column.piece.to_blockout = room.piece.to_blockout;
  column.piece.size = {1, 7, 1};
  const auto fit = fit_room({room, column}, 31);
  CHECK_NEAR(fitted_volume(fit), 60, 1e-5);
  CHECK(!covers(fit, {5, 0, 0}));
  CHECK(covers(fit, {3.01f, -1.99f, 1.99f}));
  CHECK(covers(fit, {6.99f, 1.99f, 0}));
  CHECK(!covers(fit, {6, -2.01f, 0}));
}

void keep_excludes_only_the_shell() {
  const auto room = source_piece(31, true);
  auto keep = source_piece(32, true);
  keep.piece.keep_walls = true;
  keep.piece.wall = keep.piece.floor = keep.piece.ceiling = 0;
  CHECK_NEAR(fitted_volume(fit_room({room, keep}, 31)), 64, 1e-5);
  keep.piece.size = {2, 2, 2};
  keep.piece.wall = 0.25f;
  auto fit = fit_room({room, keep}, 31);
  CHECK(covers(fit, {0, 0, 0}));
  CHECK(!covers(fit, {1.1f, 0, 0}));
  CHECK_NEAR(fitted_volume(fit), 64 - (2.5 * 2.5 - 4) * 2, 1e-5);
}

void stairs_and_arch_leave_clearance() {
  const auto room = source_piece(31, true);
  auto solid = source_piece(32, false);
  solid.piece.shape = blockout::Shape::Stairs;
  solid.piece.size = {2, 2, 2};
  solid.piece.steps = 2;
  auto fit = fit_room({room, solid}, 31);
  CHECK_NEAR(fitted_volume(fit), 58, 1e-5);
  CHECK(covers(fit, {0, 0.5f, -0.5f}));
  CHECK(!covers(fit, {0, 0.5f, 0.5f}));

  solid.piece.shape = blockout::Shape::Arch;
  solid.piece.radius = 1.8f;
  solid.piece.inner_radius = 1;
  fit = fit_room({room, solid}, 31);
  CHECK(covers(fit, {0, 0.4f, 0}));
  CHECK(!covers(fit, {0, 1.4f, 0}));
}

void concave_outline_and_sloping_roof() {
  auto room = source_piece(31, true);
  room.piece.shape = blockout::Shape::Outline;
  room.piece.outline = {{0, 0}, {3, 0}, {3, 1}, {1, 1}, {1, 3}, {0, 3}};
  room.piece.height = 2;
  auto fit = fit_room({room}, 31);
  CHECK(covers(fit, {2.5f, 0, 0.5f}));
  CHECK(covers(fit, {0.5f, 0, 2.5f}));
  CHECK(!covers(fit, {2, 0, 2}));
  CHECK_NEAR(fitted_volume(fit), 10, fit.omitted_m3 + 1e-5);

  room.piece.shape = blockout::Shape::Wedge;
  fit = fit_room({room}, 31);
  CHECK(fit.review && !fit.diagnostic.empty());
  CHECK(covers(fit, {0, -1, -1}));
  for (const auto &b : fit.boxes) {
    CHECK(b.max.y + b.max.z <= 1e-5f);
    CHECK(b.min.y >= -2 && b.min.z >= -2 && b.min.x >= -2 && b.max.x <= 2);
  }
  const double missing = 32 - fitted_volume(fit);
  CHECK(missing >= -1e-5 && missing <= fit.omitted_m3 + 1e-5);
  CHECK(std::isfinite(fit.omitted_m3));
}

void invalid_or_cancelled_fit_has_no_partial_result() {
  const auto room = source_piece(31, true);
  const AABB air{{0, 0, 0}, {1, 1, 1}};
  AABB invalid = air;
  invalid.max.y = std::numeric_limits<float>::quiet_NaN();
  const std::atomic<bool> cancel{true};
  for (const auto &fit : {fit_interior({}, {}), fit_interior({air}, {invalid}),
                          fit_interior({air}, {}, &cancel), fit_room({room}, 99),
                          fit_room({room, room}, 31), fit_room({room}, 31, &cancel)}) {
    CHECK(fit.boxes.empty());
    CHECK(!fit.diagnostic.empty());
  }
}
}  // namespace

void run_vg124_1028_tests() {
  thin_separators_and_overlapping_air();
  floors_fixture_separates_storeys();
  distant_curved_solid_needs_no_review();
  atrium_keeps_air_around_column();
  keep_excludes_only_the_shell();
  stairs_and_arch_leave_clearance();
  concave_outline_and_sloping_roof();
  invalid_or_cancelled_fit_has_no_partial_result();
}
