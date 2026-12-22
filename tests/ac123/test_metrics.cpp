// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include <limits>
#include "../../src/scene/ac123/metrics.h"

namespace {
namespace ac = bl::ac123;

ac::Part box_part(uint64_t id, Vec3 center, Vec3 size) {
  ac::Part p;
  p.id = id;
  p.center = center;
  p.size = size;
  return p;
}

// Extrude a U outline. Each cap uses three convex quads meeting along
// diagonals from the opening to the upper corners, without internal faces.
ac::FitInput doorway() {
  ac::FitInput in;
  in.work_limit = 1000000;
  for (float z : {0.f, 1.f})
    in.positions.insert(in.positions.end(), {{0, 0, z}, {1, 0, z}, {1, 2, z}, {3, 2, z},
                                             {3, 0, z}, {4, 0, z}, {4, 3, z}, {0, 3, z}});
  in.face_offsets = {0};
  auto quad = [&](uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    in.corner_verts.insert(in.corner_verts.end(), {a, b, c, d});
    in.face_offsets.push_back(uint32_t(in.corner_verts.size()));
    in.face_ids.push_back(in.face_offsets.size() - 1);
  };
  quad(7, 2, 1, 0);
  quad(7, 6, 3, 2);
  quad(6, 5, 4, 3);
  quad(8, 9, 10, 15);
  quad(10, 11, 14, 15);
  quad(11, 12, 13, 14);
  for (uint32_t i = 0; i < 8; ++i) {
    uint32_t j = (i + 1) % 8;
    quad(i, j, j + 8, i + 8);
  }
  in.protected_volumes = {box_part(10, {2, 1, .5f}, {1, 1, 1})};
  return in;
}

std::vector<ac::Part> frame_parts() {
  return {box_part(1, {.5f, 1, .5f}, {1, 2, 1}),
          box_part(2, {3.5f, 1, .5f}, {1, 2, 1}),
          box_part(3, {2, 2.5f, .5f}, {4, 1, 1})};
}
}  // namespace

void run_ac123_metrics_tests() {
  test("0944: complete surface coverage can still close the doorway", [] {
    auto in = doorway();
    auto span = box_part(4, {2, 1.5f, .5f}, {4, 3, 1});
    auto full = measure_fit(in, {span}, true, 12);
    CHECK(full.status == ac::Status::Ready);
    CHECK(full.missed == 0);
    CHECK_NEAR(full.excess, 4, 1e-9);
    CHECK(full.blocked && full.observation == ac::Observation::Blocked);

    auto parts = frame_parts();
    auto fit = measure_fit(in, parts, true, 12);
    CHECK(fit.status == ac::Status::Ready);
    CHECK(!fit.blocked && fit.observation == ac::Observation::Caution);
    CHECK(fit.missed == 0 && fit.excess == 0 && fit.overlap == 0);
    CHECK_NEAR(fit.uncertainty, std::sqrt(26.) / 24, 1e-9);
    CHECK(fit.face_radius > 0 && std::isfinite(fit.face_radius));

    // With six cells, grid centers at x=1 and x=3 land on the jambs.
    auto aligned = measure_fit(in, parts, true, 6);
    CHECK(aligned.status == ac::Status::Ready);
    CHECK(aligned.excess == 0 && aligned.overlap == 0);

    span.trigger = true;
    parts.push_back(span);
    auto trigger = measure_fit(in, parts, true);
    CHECK(trigger.status == ac::Status::Ready && !trigger.blocked);
    CHECK(trigger.overlap == 0 && trigger.excess == 0);
    parts.erase(parts.begin());
    auto missing = measure_fit(in, parts, true);
    CHECK(missing.status == ac::Status::Ready && missing.missed > 0 && missing.missed < 1);
  });

  test("0944: a matching cube has no excess along a shared face diagonal", [] {
    ac::FitInput in;
    in.work_limit = 10000;
    in.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                    {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};
    in.face_offsets = {0, 4, 8, 12, 16, 20, 23, 26};
    in.face_ids = {1, 2, 3, 4, 5, 6, 7};
    in.corner_verts = {0, 3, 2, 1, 4, 5, 6, 7, 0, 1, 5, 4, 3, 7, 6, 2, 0, 4, 7, 3,
                       1, 2, 6, 1, 6, 5};
    // Rays with y == z exit on edge 1-6, including non-binary fractions like 1/12.
    auto cube = box_part(1, Vec3(.5f), Vec3(1.f));
    for (int order = 0; order < 2; ++order) {
      if (order == 1)
        for (int i = 20; i < 23; ++i) std::swap(in.corner_verts[i], in.corner_verts[i + 3]);
      auto fit = measure_fit(in, {cube}, true, 6);
      CHECK(fit.status == ac::Status::Ready);
      CHECK(fit.missed == 0 && fit.excess == 0 && fit.overlap == 0);
    }
  });

  test("0944: overlapping copies count the same pillar volume only once", [] {
    auto parts = frame_parts();
    auto copy = parts.front();
    for (uint64_t id : {4, 5}) {
      copy.id = id;
      parts.push_back(copy);
      auto fit = measure_fit(doorway(), parts, true);
      CHECK(fit.status == ac::Status::Ready);
      CHECK_NEAR(fit.overlap, 2, 1e-9);
      CHECK(fit.excess == 0);
    }
  });

  test("0944: protected points detect obstructions between grid samples", [] {
    auto in = doorway();
    auto parts = frame_parts();
    parts.push_back(box_part(5, {2, 1, .5f}, Vec3(.01f)));
    auto center = measure_fit(in, parts, true, 12);
    CHECK(center.status == ac::Status::Ready && center.excess == 0);
    CHECK(center.blocked && center.observation == ac::Observation::Blocked);
    in.protected_volumes.clear();
    in.routes = {{{2, 1, -1}, {2, 1, .5f}, {2, 1, 2}}};
    auto route = measure_fit(in, parts, true);
    CHECK(route.blocked && route.observation == ac::Observation::Blocked);
    in.routes = {{{2, 3, .5f}}};
    auto floor = measure_fit(in, parts, true);
    CHECK(floor.status == ac::Status::Ready && !floor.blocked);
  });

  test("0944: missed surface is area weighted even without a known interior", [] {
    ac::FitInput in;
    in.work_limit = 10000;
    in.positions = {{0, 0, 0}, {2, 0, 0}, {0, 2, 0}, {5, 0, 0}, {6, 0, 0}, {5, 1, 0}};
    in.face_offsets = {0, 3, 6};
    in.corner_verts = {0, 1, 2, 3, 4, 5};
    in.face_ids = {1, 2};
    auto fit = measure_fit(in, {box_part(1, {1, 1, 0}, {2, 2, 1})}, false);
    CHECK(fit.status == ac::Status::Unresolved);
    CHECK(fit.observation == ac::Observation::Unknown);
    CHECK_NEAR(fit.missed, .2, 1e-9);
    CHECK(fit.face_radius > 0);
  });

  test("0944: invalid geometry and interrupted measurements leave no clearance verdict", [] {
    auto parts = frame_parts();
    auto refused = [](ac::FitMetrics fit, ac::Status expected) {
      CHECK(fit.status == expected && fit.observation == ac::Observation::Unknown);
    };
    refused(measure_fit(ac::FitInput{}, parts, true), ac::Status::Invalid);
    auto in = doorway();
    in.corner_verts[0] = 99;
    refused(measure_fit(in, parts, true), ac::Status::Invalid);
    in = doorway();
    in.positions[0] = in.positions[1];
    refused(measure_fit(in, parts, true), ac::Status::Invalid);
    in = doorway();
    in.positions[0].x = std::numeric_limits<float>::quiet_NaN();
    refused(measure_fit(in, parts, true), ac::Status::Invalid);
    in = doorway();
    ac::Cancellation stop;
    stop.cancel();
    refused(measure_fit(in, parts, true, 12, stop), ac::Status::Cancelled);
    in.work_limit = 1000;
    refused(measure_fit(in, parts, true), ac::Status::BudgetExceeded);
    parts.front().size.x = -1;
    refused(measure_fit(doorway(), parts, true), ac::Status::Invalid);
  });
}
