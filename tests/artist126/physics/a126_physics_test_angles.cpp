// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/physics/a126_physics_angles.h"
#include "../../../src/scene/ac123/fit.h"
#include "../../../src/scene/ac123/sweep.h"

namespace {
using namespace bl::ac123;
using bl::artist126::physics::fit_angled;

constexpr float kFitEps = 2e-5f;

// Corner indices encode the three local signs. Each quad winds outwards.
constexpr uint32_t kFaces[][4] = {
    {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4},
    {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6},
};

FitInput angles_input() {
  FitInput input;
  input.token = {1, 18, 2, 4, 8, 12, 1, 0};
  input.world = Mat4::identity();
  input.face_offsets = {0};
  input.work_limit = 1u << 21;
  input.byte_limit = 1u << 21;
  return input;
}

void append_prism(FitInput &input, Vec3 center, Vec3 size, Quat rotation, bool triangles = false) {
  const auto start = uint32_t(input.positions.size());
  for (unsigned corner = 0; corner < 8; ++corner) {
    Vec3 local;
    for (int axis = 0; axis < 3; ++axis)
      local[axis] = size[axis] * ((corner & (1u << axis)) ? 0.5f : -0.5f);
    input.positions.push_back(center + rotation.rotate(local));
  }
  auto face = [&](std::initializer_list<uint32_t> indices) {
    for (auto corner : indices) input.corner_verts.push_back(start + corner);
    input.face_offsets.push_back(uint32_t(input.corner_verts.size()));
    input.face_ids.push_back(input.face_ids.size() + 1);
  };
  for (const auto &quad : kFaces) {
    if (triangles) {
      face({quad[0], quad[1], quad[2]});
      face({quad[0], quad[2], quad[3]});
    } else {
      face({quad[0], quad[1], quad[2], quad[3]});
    }
  }
}

void seal(FitInput &input) { input.token.source = geometry_source(input); }

float outside_box(const Part &box, Vec3 point) {
  const Vec3 local = box.rotation.conjugate().rotate(point - box.center);
  return std::max({std::abs(local.x) - box.size.x / 2,
                   std::abs(local.y) - box.size.y / 2,
                   std::abs(local.z) - box.size.z / 2});
}

void check_refusal(const FitInput &input, Status expected, const Cancellation &cancel = {}) {
  const auto result = fit_angled(input, cancel);
  if (result.status != expected)
    std::printf("    expected status %d, got %d\n", int(expected), int(result.status));
  CHECK(result.status == expected);
  CHECK(result.token == input.token);
  CHECK(result.compound.parts.empty());
}

void check_ramp(bool reflected, bool triangles, float pitch) {
  auto input = angles_input();
  const Vec3 center{0.5f, -0.25f, 0.75f};
  const Vec3 size{2, 0.2f, 4};
  const Quat ramp = Quat::axis_angle({1, 0, 0}, pitch);
  const Quat turn = Quat::axis_angle({0, 1, 0}, kPi / 6);
  input.world = Mat4::trs({3, 1, -2}, turn, {reflected ? -1.0f : 1.0f, 1, 1});
  input.padding = 0.02f;
  append_prism(input, center, size, ramp, triangles);
  seal(input);
  const auto result = fit_angled(input);
  CHECK(result.status == Status::Ready);
  CHECK(result.token == input.token);
  CHECK(result.compound.parts.size() == 1);
  if (result.compound.parts.size() != 1) return;

  const auto &box = result.compound.parts.front();
  CHECK(box.shape == Shape::Box);
  CHECK(valid_compound(result.compound));
  CHECK(result.compound.owner == input.token.owner);
  CHECK(result.compound.source == input.token.source);
  CHECK_NEAR(length(box.center - center), 0, kFitEps);
  Part in_world;
  const bool converted = world_part(input.world, box, in_world);
  CHECK(converted);
  if (!converted) return;
  for (Vec3 point : input.positions) {
    CHECK_NEAR(outside_box(box, point), -input.padding, kFitEps);
    CHECK_NEAR(outside_box(in_world, input.world.point(point)), -input.padding, kFitEps);
  }

  // Match all six face planes, including empty space just above the ramp.
  for (int axis = 0; axis < 3; ++axis) {
    for (float side : {-1.0f, 1.0f}) {
      Vec3 offset{};
      offset[axis] = side * (size[axis] / 2 + input.padding + 0.01f);
      const Vec3 point = center + ramp.rotate(offset);
      CHECK_NEAR(outside_box(box, point), 0.01f, kFitEps);
      CHECK_NEAR(outside_box(in_world, input.world.point(point)), 0.01f, kFitEps);
    }
  }
}
}  // namespace

void test_a126_physics_stairs();
void test_a126_physics_timing();
void test_a126_physics_walk();

void test_a126_physics() {
  test_a126_physics_stairs();
  test_a126_physics_timing();
  test_a126_physics_walk();

  test("angled fits: pitched ramp clearance survives mirrored objects and triangulation", [] {
    check_ramp(false, false, kPi / 6);
    check_ramp(true, false, kPi / 6);
    check_ramp(false, true, -kPi / 4);
    check_ramp(true, true, -kPi / 4);
  });

  test("angled fits: separate pitched roof panels keep the opening traversable", [] {
    auto input = angles_input();
    input.padding = 0.025f;
    const Vec3 right{1.7f, 3.1f, 0};
    append_prism(input, {-1.7f, 3.1f, 0}, {2, 0.2f, 4}, Quat::axis_angle({0, 0, 1}, kPi / 6));
    append_prism(input, right, {2, 0.2f, 4}, Quat::axis_angle({0, 0, 1}, -kPi / 6), true);
    seal(input);
    Part opening;
    opening.id = 1;
    opening.center = {0, 2.8f, 0};
    opening.size = {0.9f, 2.1f, 4};
    input.protected_volumes = {opening};

    const auto result = fit_angled(input);
    CHECK(result.status == Status::Ready);
    CHECK(result.compound.parts.size() == 2);
    if (result.compound.parts.size() == 2) {
      const auto &parts = result.compound.parts;
      for (Vec3 point : input.positions)
        CHECK_NEAR(std::min(outside_box(parts[0], point), outside_box(parts[1], point)),
                   -input.padding, kFitEps);
      const auto pass = sweep_route(parts, {{0, 1.7f, -3}, {0, 1.7f, 3}});
      CHECK(pass.state == SweepState::Clear);
      CHECK(pass.clearance > 0.2f);
      CHECK(sweep_route(parts, {{right.x, 1.7f, -3}, {right.x, 1.7f, 3}}).state == SweepState::Blocked);
    }

    // A protected volume now overlaps the second panel. Reject the whole candidate.
    input.protected_volumes.front().center = right;
    check_refusal(input, Status::Unresolved);
    input.protected_volumes = {opening};
    input.limit = 1;
    check_refusal(input, Status::BudgetExceeded);
  });

  test("angled fits: Architecture chooses a box for the reflected ramp and enforces the excess limit", [] {
    auto input = angles_input();
    input.world = Mat4::scale({-1, 1, 1});
    append_prism(input, {}, {2, 0.2f, 4}, Quat::axis_angle({1, 0, 0}, kPi / 6));
    seal(input);
    const auto result = bl::ac123::fit(input);
    CHECK(result.status == Status::Ready);
    CHECK(result.compound.parts.size() == 1);
    if (result.compound.parts.size() == 1) {
      const auto &box = result.compound.parts.front();
      CHECK(box.shape == Shape::Box);
      Part reflected;
      const bool converted = world_part(input.world, box, reflected);
      CHECK(converted);
      if (converted)
        for (Vec3 point : input.positions)
          CHECK_NEAR(outside_box(reflected, input.world.point(point)), 0, kFitEps);
    }

    // A box corner moves by the diagonal of its per-axis padding.
    // Seven millimetres across all three axes exceeds Architecture's 10 mm limit.
    input.padding = 0.007f;
    const auto rejected = bl::ac123::fit(input);
    CHECK(rejected.status == Status::Unresolved);
    CHECK(rejected.compound.parts.empty());
    CHECK(std::any_of(rejected.diagnostics.begin(), rejected.diagnostics.end(), [](const Diagnostic &d) {
      return d.code == "error" && d.units == "m" && d.limit && d.observed &&
             *d.limit == 0.01 && *d.observed > *d.limit;
    }));
  });

  test("angled fits: Architecture keeps tilted roof panels as two boxes around a required route", [] {
    auto input = angles_input();
    append_prism(input, {-1.7f, 3.1f, 0}, {2, 0.2f, 4}, Quat::axis_angle({0, 0, 1}, kPi / 6));
    append_prism(input, {1.7f, 3.1f, 0}, {2, 0.2f, 4}, Quat::axis_angle({0, 0, 1}, -kPi / 6), true);
    seal(input);
    Part opening;
    opening.id = 1;
    opening.center = {0, 2.8f, 0};
    opening.size = {0.9f, 2.1f, 4};
    input.protected_volumes = {opening};
    input.routes = {{{0, 1.7f, -3}, {0, 1.7f, 3}}};

    FitOptions options;
    PartFaces faces;
    options.result_faces = &faces;
    options.check_route = [](const FitInput &snapshot, const Compound &compound, size_t route,
                             const Cancellation &) {
      const auto result = sweep_route(compound.parts, snapshot.routes[route]);
      return result.state == SweepState::Clear ? Observation::Pass : Observation::Blocked;
    };
    const auto result = bl::ac123::fit(input, {}, options);
    if (result.status != Status::Ready) {
      std::printf("    roof fit status %d\n", int(result.status));
      for (const auto &d : result.diagnostics) {
        std::printf("    %s: %s\n", d.code.c_str(), d.repair.c_str());
        if (d.observed && d.limit)
          std::printf("    observed %.9g %s, limit %.9g %s\n", *d.observed, d.units.c_str(), *d.limit, d.units.c_str());
      }
    }
    CHECK(result.status == Status::Ready);
    CHECK(result.route_checks == std::vector<Observation>{Observation::Pass});
    CHECK(result.compound.parts.size() == 2);
    if (result.compound.parts.size() == 2) {
      const auto &parts = result.compound.parts;
      CHECK(parts[0].shape == Shape::Box);
      CHECK(parts[1].shape == Shape::Box);
      for (Vec3 point : input.positions)
        CHECK_NEAR(std::min(outside_box(parts[0], point), outside_box(parts[1], point)), 0, kFitEps);
      CHECK(sweep_route(parts, input.routes.front()).clearance > 0.2f);
      input.previous = result.compound;
      input.allocation_floor = result.compound.high_water;
      ++input.token.request;
      options.previous_faces = faces;
      const auto refit = bl::ac123::fit(input, {}, options);
      CHECK(refit.status == Status::Ready);
      CHECK(refit.route_checks == result.route_checks);
      CHECK(refit.compound.parts.size() == 2);
      if (refit.compound.parts.size() == 2) {
        CHECK(refit.compound.parts[0].id == parts[0].id);
        CHECK(refit.compound.parts[1].id == parts[1].id);
      }
    }
  });

  test("angled fits: cancelled request leaves an existing locked collider usable", [] {
    auto input = angles_input();
    append_prism(input, {}, {2, 0.2f, 4}, Quat::axis_angle({1, 0, 0}, kPi / 6));
    seal(input);
    Part saved;
    saved.id = 43;
    saved.size = {2, 0.2f, 4};
    saved.locked = true;
    Compound previous;
    previous.owner = input.token.owner;
    previous.source = input.token.source;
    previous.high_water = saved.id;
    previous.parts = {saved};
    input.previous = previous;

    const auto first = fit_angled(input);
    Cancellation cancel;
    cancel.cancel();
    check_refusal(input, Status::Cancelled, cancel);
    CHECK(input.previous.has_value());
    if (input.previous) {
      CHECK(validate_compound(*input.previous) == Status::Ready);
      CHECK(input.previous->parts.size() == 1);
      if (input.previous->parts.size() == 1) {
        const auto &retained = input.previous->parts.front();
        CHECK(retained.id == saved.id);
        CHECK(retained.size == saved.size);
        CHECK(retained.locked);
      }
    }
    CHECK(geometry_source(input) == input.token.source);
    const auto retry = fit_angled(input);
    CHECK(first.status == Status::Ready);
    CHECK(retry.status == Status::Ready);
    CHECK(retry.compound.parts.size() == 1);
    if (first.compound.parts.size() == 1 && retry.compound.parts.size() == 1) {
      const auto &a = first.compound.parts.front();
      const auto &b = retry.compound.parts.front();
      CHECK(a.size == b.size);
      CHECK(a.center == b.center);
      CHECK_NEAR(length(a.rotation.rotate({1, 2, 3}) - b.rotation.rotate({1, 2, 3})), 0, kFitEps);
    }
    input.positions.front().y -= 0.1f;
    check_refusal(input, Status::Stale);
  });

  test("angled fits: incomplete, degenerate and sheared shells fall through", [] {
    auto input = angles_input();
    append_prism(input, {}, {2, 0.2f, 4}, Quat{});
    seal(input);
    auto partial = input;
    partial.selected_faces = {1};
    check_refusal(partial, Status::Unsupported);

    auto open = input;
    open.face_offsets.pop_back();
    open.corner_verts.resize(open.face_offsets.back());
    open.face_ids.pop_back();
    seal(open);
    check_refusal(open, Status::Unsupported);

    auto thin = input;
    for (auto &point : thin.positions) point.y = 0;
    seal(thin);
    check_refusal(thin, Status::Unsupported);

    auto shear = input;
    for (auto &point : shear.positions) point.y += 0.3f * point.z;
    seal(shear);
    check_refusal(shear, Status::Unsupported);

    auto nan = input;
    nan.positions.front().x = kNaN;
    check_refusal(nan, Status::Invalid);
  });
}
