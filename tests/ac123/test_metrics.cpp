// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include <algorithm>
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
  in.work_limit = in.byte_limit = 1000000;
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

  test("0944: distance bounds distinguish a closed doorway from a narrow missing seam", [] {
    auto in = doorway();
    auto parts = frame_parts();
    auto span = box_part(4, {2, 1.5f, .5f}, {4, 3, 1});
    auto filled = fit_distance_bounds(in, {span}, true);
    CHECK(filled.status == ac::Status::Ready && filled.missed == 0);
    CHECK(filled.excess >= 1);  // The opening center is a metre from the frame.
    span.trigger = true;
    parts.push_back(span);
    auto exact = fit_distance_bounds(in, parts, true);
    CHECK(exact.status == ac::Status::Ready && exact.missed == 0 && exact.excess == 0);

    // Every original vertex remains covered, but at mid-height the left
    // jamb is 1/1024 m away from both physical halves.
    constexpr float gap = 1.f / 1024;
    parts[0] = box_part(1, {.5f, .5f - gap / 2, .5f}, {1, 1 - gap, 1});
    parts.push_back(box_part(5, {.5f, 1.5f + gap / 2, .5f}, {1, 1 - gap, 1}));
    auto split = fit_distance_bounds(in, parts, true);
    CHECK(split.status == ac::Status::Ready && split.excess == 0);
    CHECK(split.missed >= gap);
  });

  test("0944: ten millimetres of floor padding counts once regardless of footprint", [] {
    for (float width : {1.f, 16.f}) {
      ac::FitInput in;
      in.work_limit = in.byte_limit = 10000;
      in.positions = {{0, 0, 0}, {0, 0, 2}, {width, 0, 2}, {width, 0, 0}};
      in.face_offsets = {0, 3, 6};
      in.corner_verts = {0, 1, 2, 0, 2, 3};
      in.face_ids = {1, 2};
      auto floor = box_part(1, {width / 2, 0, 1}, {width, .02f, 2});
      auto normal = fit_distance_bounds(in, {floor}, false);
      CHECK(normal.status == ac::Status::Ready && normal.missed == 0);
      CHECK_NEAR(normal.excess, .01, 1e-9);
      floor.size.x += .02f;
      floor.size.z += .02f;
      auto corner = fit_distance_bounds(in, {floor}, false);
      CHECK(corner.status == ac::Status::Ready && corner.missed == 0);
      // Account for the float representation of the padded dimensions.
      double dx = (double(floor.size.x) - width) / 2;
      double dy = double(floor.size.y) / 2;
      double dz = (double(floor.size.z) - 2) / 2;
      CHECK_NEAR(corner.excess, std::sqrt(dx * dx + dy * dy + dz * dz), 1e-9);
    }
  });

  test("0944: a sloping solid distinguishes its hull from its bounding box", [] {
    ac::FitInput in;
    in.work_limit = in.byte_limit = 10000;
    in.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    in.corner_verts = {0, 2, 1, 0, 1, 3, 0, 3, 2, 1, 2, 3};
    in.face_offsets = {0, 3, 6, 9, 12};
    ac::Part hull;
    hull.id = 1;
    hull.shape = ac::Shape::Hull;
    hull.hull.vertices = in.positions;
    hull.hull.triangles = {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
    auto exact = fit_distance_bounds(in, {hull}, true);
    CHECK(exact.status == ac::Status::Ready && exact.missed == 0 && exact.excess == 0);
    auto box = fit_distance_bounds(in, {box_part(1, Vec3(.5f), Vec3(1.f))}, true);
    CHECK(box.status == ac::Status::Ready && box.missed == 0);
    CHECK_NEAR(box.excess, 2.0 / std::sqrt(3.0), 1e-9);
  });

  test("0944: ramp plane incidence survives axis permutations but rejects a twisted slope", [] {
    ac::FitInput in;
    in.work_limit = in.byte_limit = 100000;
    in.positions = {{2.2f, 0, 10.4f}, {2.2f, 0, 6}, {2.2f, 1.44f, 9.2f}, {2.2f, 1.44f, 10.4f},
                    {3.8f, 0, 10.4f}, {3.8f, 0, 6}, {3.8f, 1.44f, 9.2f}, {3.8f, 1.44f, 10.4f}};
    in.corner_verts = {1, 0, 3, 3, 2, 1, 0, 1, 5, 0, 5, 4, 1, 2, 6, 1, 6, 5,
                       2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7, 7, 4, 5, 5, 6, 7};
    for (uint32_t i = 0; i <= in.corner_verts.size(); i += 3) in.face_offsets.push_back(i);
    // The second width also leaves a residual without fused operations.
    for (float front : {2.2f, .000003f}) {
      auto ramp = in;
      for (auto &v : ramp.positions)
        if (v.x == 2.2f) v.x = front;
      auto bent = ramp;
      // Lower the shared diagonal. The fourth corner really is outside.
      bent.positions[6].y -= .001f;
      auto box = box_part(1, {0, 0, 0}, Vec3(24));
      for (int axis = 0; axis < 3; ++axis) {
        for (int start = 0; start < 3; ++start) {
          CHECK(fit_distance_bounds(ramp, {box}, true).status == ac::Status::Ready);
          CHECK(fit_distance_bounds(bent, {box}, true).status == ac::Status::Unresolved);
          for (auto *mesh : {&ramp, &bent}) {
            auto &v = mesh->corner_verts;
            for (size_t i = 0; i < v.size(); i += 3)
              std::rotate(v.begin() + i, v.begin() + i + 1, v.begin() + i + 3);
          }
        }
        for (auto *mesh : {&ramp, &bent})
          for (auto &v : mesh->positions) v = {v.z, v.x, v.y};
      }
    }
  });

  test("0944: an arch needs both piers and a clear opening under its sloping crown", [] {
    ac::FitInput in;
    in.work_limit = in.byte_limit = 1000000;
    for (float z : {0.f, 1.f})
      in.positions.insert(in.positions.end(), {{0, 0, z}, {1, 0, z}, {1, 2, z}, {2, 2.5f, z},
                                               {3, 2, z}, {3, 0, z}, {4, 0, z}, {4, 3, z}, {0, 3, z}});
    in.face_offsets = {0};
    auto triangle = [&](uint32_t a, uint32_t b, uint32_t c) {
      in.corner_verts.insert(in.corner_verts.end(), {a, b, c});
      in.face_offsets.push_back(uint32_t(in.corner_verts.size()));
      in.face_ids.push_back(in.face_ids.size() + 1);
    };
    // Cap triangulation deliberately crosses the seams between parts.
    const uint32_t cap[][3] = {{0, 1, 2}, {0, 2, 8}, {2, 3, 8}, {8, 3, 7},
                               {3, 4, 7}, {4, 5, 6}, {4, 6, 7}};
    for (auto &t : cap) {
      triangle(t[2], t[1], t[0]);
      triangle(t[0] + 9, t[1] + 9, t[2] + 9);
    }
    for (uint32_t i = 0; i < 9; ++i) {
      uint32_t j = (i + 1) % 9;
      triangle(i, j, j + 9);
      triangle(i, j + 9, i + 9);
    }
    auto crown = [](uint64_t id, float x, float left, float right) {
      ac::Part p;
      p.id = id;
      p.shape = ac::Shape::Hull;
      for (float z : {0.f, 1.f})
        p.hull.vertices.insert(p.hull.vertices.end(), {{x, left, z}, {x + 1, right, z},
                                                       {x + 1, 3, z}, {x, 3, z}});
      p.hull.triangles = {{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7},
                          {0, 1, 5}, {0, 5, 4}, {1, 2, 6}, {1, 6, 5},
                          {2, 3, 7}, {2, 7, 6}, {3, 0, 4}, {3, 4, 7}};
      return p;
    };
    std::vector<ac::Part> parts = {box_part(1, {.5f, 1.5f, .5f}, {1, 3, 1}),
                                   box_part(2, {3.5f, 1.5f, .5f}, {1, 3, 1}),
                                   crown(3, 1, 2, 2.5f), crown(4, 2, 2.5f, 2)};
    auto exact = fit_distance_bounds(in, parts, true);
    CHECK(exact.status == ac::Status::Ready && exact.missed == 0 && exact.excess == 0);
    auto filled = fit_distance_bounds(in, {box_part(5, {2, 1.5f, .5f}, {4, 3, 1})}, true);
    CHECK(filled.status == ac::Status::Ready && filled.missed == 0 && filled.excess >= 1);
    auto missing = parts;
    missing.erase(missing.begin());
    auto gap = fit_distance_bounds(in, missing, true);
    CHECK(gap.status == ac::Status::Ready && gap.missed >= 1 && gap.excess == 0);

    ac::Cancellation stop;
    stop.cancel();
    CHECK(fit_distance_bounds(in, parts, true, stop).status == ac::Status::Cancelled);
    auto limited = in;
    // 1,728 work units reach the concave side, then 256 per strip.
    // Stop in the second strip, after the first one produced a bound.
    limited.work_limit = 2100;
    CHECK(fit_distance_bounds(limited, parts, true).status == ac::Status::BudgetExceeded);
    in.positions[12].y -= .25f;  // Rear crown differs from front.
    CHECK(fit_distance_bounds(in, parts, true).status == ac::Status::Unresolved);
  });

  test("0944: interrupted distance checks cannot authorize a fit", [] {
    auto in = doorway();
    auto parts = frame_parts();
    ac::Cancellation stop;
    stop.cancel();
    CHECK(fit_distance_bounds(in, parts, true, stop).status == ac::Status::Cancelled);
    in.work_limit = 1;
    CHECK(fit_distance_bounds(in, parts, true).status == ac::Status::BudgetExceeded);
    in = doorway();
    in.positions[0].x = 1000001.f;
    CHECK(fit_distance_bounds(in, parts, true).status == ac::Status::Invalid);
    in = doorway();
    in.byte_limit = 1;
    CHECK(fit_distance_bounds(in, parts, true).status == ac::Status::BudgetExceeded);
  });
}
