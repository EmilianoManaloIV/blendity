// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/scene/ac123/fit.h"
#include "../../../src/scene/ac123/profiles.h"
#include "../../../src/scene/ac123/sweep.h"

namespace {
using namespace bl::ac123;

constexpr float rise = .16f, going = .30f, width = 1.5f, pitch = .025f;
const SweepProfile avatar{.30f, 1.80f, .02f, .20f, .20f, 30.f};

enum class Layout { Straight, L, U, Spiral };

struct Fixture {
  FitInput input;
  std::vector<Part> manual;
  std::vector<Vec3> waypoints;  // Shared plan-view centerline for both collider sets.
};

Part box(uint64_t id, Vec3 lo, Vec3 hi) {
  Part p;
  p.id = id;
  p.center = (lo + hi) * .5f;
  p.size = hi - lo;
  return p;
}

void add_tread(Fixture &f, Vec3 lo, Vec3 hi, Quat rotation = {}) {
  Part p = box(f.manual.size() + 1, lo, hi);
  p.manual = true;
  p.rotation = rotation;
  f.manual.push_back(p);
  f.waypoints.emplace_back(p.center.x, 0, p.center.z);

  auto &mesh = f.input;
  const uint32_t start = uint32_t(mesh.positions.size());
  const bool turned = rotation.y != 0;
  for (unsigned i = 0; i < 8; ++i) {
    Vec3 v{i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z};
    mesh.positions.push_back(turned ? p.center + rotation.rotate(v - p.center) : v);
  }
  constexpr unsigned sides[][4] = {
      {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4},
      {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6},
  };
  for (const auto &face : sides) {
    for (unsigned corner : face) mesh.corner_verts.push_back(start + corner);
    mesh.face_offsets.push_back(uint32_t(mesh.corner_verts.size()));
    mesh.face_ids.push_back(mesh.face_ids.size() + 1);
  }
}

Fixture stairs(Layout layout) {
  Fixture f;
  auto &in = f.input;
  in.token = {1, 23, 2, 4, 8, 12, 1, 0};
  in.world = Mat4::identity();
  in.face_offsets = {0};
  in.work_limit = in.byte_limit = 1u << 22;
  auto profile = profile_defaults(ProfileId::Stairs);
  // Permit smoothing of a single tread rise so the paired route also traverses fitted hulls.
  profile.max_missed = profile.max_excess = .22;
  in.limit = profile.limit;
  in.options = encode_profile(profile);

  if (layout == Layout::Spiral) {
    for (int i = 0; i < 10; ++i) {
      const float angle = i * 12.f * kDeg2Rad;
      const Vec3 center{2 * std::cos(angle), (i + 1) * rise, 2 * std::sin(angle)};
      add_tread(f, center + Vec3{-.75f, -.12f, -.24f}, center + Vec3{.75f, 0, .24f},
                Quat::axis_angle({0, 1, 0}, -angle));
    }
  } else {
    const int first_flight = layout == Layout::Straight ? 10 : 4;
    for (int i = 0; i < first_flight; ++i)
      add_tread(f, {-width / 2, 0, i * going}, {width / 2, (i + 1) * rise, (i + 1) * going});
  }

  const float turn = 4 * going, landing_top = 4 * rise;
  if (layout == Layout::L) {
    add_tread(f, {-width / 2, 0, turn}, {width / 2, landing_top, turn + width});
    for (int i = 0; i < 4; ++i)
      add_tread(f, {width / 2 + i * going, 0, turn},
                {width / 2 + (i + 1) * going, (i + 5) * rise, turn + width});
  }
  if (layout == Layout::U) {
    const float second_x = 1.8f;
    add_tread(f, {-width / 2, 0, turn}, {second_x + width / 2, landing_top, turn + width});
    f.waypoints.back().x = 0;
    f.waypoints.emplace_back(second_x, 0, turn + width / 2);
    for (int i = 0; i < 4; ++i)
      add_tread(f, {second_x - width / 2, 0, (3 - i) * going},
                {second_x + width / 2, (i + 5) * rise, (4 - i) * going});
  }
  in.token.source = geometry_source(in);
  return f;
}

// Intersect a vertical ray with the actual oriented box or convex hull. An
// outward plane constrains the upper or lower Y limit of the ray's solid segment.
std::optional<float> support_y(const Part &p, Vec3 point) {
  const Quat inverse = p.rotation.conjugate();
  const Vec3 origin = inverse.rotate(point - p.center), up = inverse.rotate({0, 1, 0});
  float lower = -INFINITY, upper = INFINITY;
  auto clip = [&](Vec3 normal, float offset) {
    const float delta = offset - dot(normal, origin), along = dot(normal, up);
    if (std::abs(along) < 1e-6f) return delta >= -1e-5f;
    if (along > 0) upper = std::min(upper, delta / along);
    else lower = std::max(lower, delta / along);
    return lower <= upper + 1e-5f;
  };
  if (p.shape == Shape::Box) {
    for (int axis = 0; axis < 3; ++axis) {
      Vec3 normal;
      normal[axis] = 1;
      if (!clip(normal, p.size[axis] * .5f) || !clip(-normal, p.size[axis] * .5f))
        return {};
    }
  } else if (p.shape == Shape::Hull) {
    const auto &v = p.hull.vertices;
    for (const auto &t : p.hull.triangles) {
      const Vec3 normal = normalize(cross(v[t[1]] - v[t[0]], v[t[2]] - v[t[0]]));
      if (!clip(normal, dot(normal, v[t[0]]))) return {};
    }
  } else {
    return {};
  }
  return upper;
}

struct Traverse {
  std::vector<Vec3> supported;
  double gap = 0;
  SweepResult sweep;
  double ms = 0;
};

Traverse traverse(const std::vector<Vec3> &waypoints, const std::vector<Part> &supports,
                  const std::vector<Part> &obstacles, bool descending) {
  ScopedTimer timer;
  Traverse out;
  std::vector<Vec3> feet;
  uint64_t last_support = 0;
  bool last_box = false;
  double gap = 0;
  auto sample = [&](Vec3 point, float distance) {
    uint64_t support = 0;
    bool on_box = false;
    point.y = -INFINITY;
    const Vec3 ray{point.x, 0, point.z};
    for (const auto &part : supports) {
      const auto top = support_y(part, ray);
      if (top && *top > point.y) {
        support = part.id;
        on_box = part.shape == Shape::Box;
        point.y = *top;
      }
    }
    if (!support || !last_support) gap += distance;
    if (support) {
      out.gap = std::max(out.gap, gap);
      gap = 0;
      // Flat treads change height discontinuously, even below the sampling
      // interval. Inclines can instead gain height continuously across a seam.
      const float threshold = last_box && on_box ? 1e-5f : pitch;
      if (!feet.empty() && support != last_support && std::abs(point.y - feet.back().y) > threshold) {
        // Lift before a going when ascending, and drop after it when descending.
        Vec3 lift = point.y > feet.back().y ? feet.back() : point;
        lift.y = std::max(point.y, feet.back().y);
        feet.push_back(lift);
      }
      feet.push_back(point);
      out.supported.push_back(point);
    }
    last_support = support;
    last_box = on_box;
  };
  auto at = [&](size_t i) { return waypoints[descending ? waypoints.size() - 1 - i : i]; };
  sample(at(0), 0);
  for (size_t i = 1; i < waypoints.size(); ++i) {
    const Vec3 start = at(i - 1), delta = at(i) - start;
    const float run = length(delta);
    const int count = int(std::ceil(run / pitch));
    for (int j = 1; j <= count; ++j) sample(start + delta * (float(j) / count), run / count);
  }
  out.gap = std::max(out.gap, gap);
  if (out.gap == 0) out.sweep = sweep_route(obstacles, feet, avatar);
  out.ms = timer.ms();
  return out;
}

void observed_fit(const FitInput &in, const FitResult &result) {
  if (result.status != Status::Ready)
    for (const auto &d : result.diagnostics)
      std::printf("    stair traversal fit status %d, %s: %s\n", int(result.status),
                  d.code.c_str(), d.repair.c_str());
  CHECK(result.status == Status::Ready);
  CHECK(result.token == in.token);
  CHECK(valid_compound(result.compound));
}

void report(const char *form, const char *direction, size_t parts, const Traverse &route) {
  std::printf("    %s %s: %zu parts, %zu support samples, gap %.3fm, step %.3fm, drop %.3fm,"
              " overhead reserve %.3fm, blocker %llu, CPU query wall time %.3fms\n",
              form, direction, parts, route.supported.size(), route.gap, route.sweep.step, route.sweep.drop,
              route.sweep.ceiling, static_cast<unsigned long long>(route.sweep.blocker), route.ms);
}
}  // namespace

void test_a126_physics_walk() {
  const std::pair<Layout, const char *> routes[] = {
      {Layout::Straight, "stair traversal: straight flight clears up and down"},
      {Layout::L, "stair traversal: L flight clears up and down"},
      {Layout::U, "stair traversal: U flight clears up and down"},
      {Layout::Spiral, "stair traversal: spiral flight clears up and down"},
  };
  for (const auto &route : routes) {
    const auto layout = route.first;
    test(route.second, [layout] {
      const auto fixture = stairs(layout);
      ScopedTimer fit_timer;
      const auto result = fit(fixture.input);
      std::printf("    automatic fit CPU wall time %.3fms, relative fit cost %llu\n", fit_timer.ms(),
                  static_cast<unsigned long long>(result.cost));
      observed_fit(fixture.input, result);
      if (result.status != Status::Ready) return;

      const auto &generated = result.compound.parts;
      if (layout == Layout::Straight)
        CHECK(std::any_of(generated.begin(), generated.end(), [](const Part &p) { return p.shape == Shape::Hull; }));
      if (layout == Layout::Spiral) CHECK(generated.size() == fixture.manual.size());
      const Part &last = fixture.manual.back();
      const Vec3 end = last.center + Vec3{0, last.size.y * .5f, 0};
      const Part beam = box(100, end + Vec3{-.25f, 2.05f, -.25f}, end + Vec3{.25f, 2.15f, .25f});
      const std::vector<Part> obstacles{beam};
      for (bool down : {false, true}) {
        const auto manual = traverse(fixture.waypoints, fixture.manual, obstacles, down);
        const auto fitted = traverse(fixture.waypoints, generated, obstacles, down);
        report("manual", down ? "down" : "up", fixture.manual.size(), manual);
        report("generated", down ? "down" : "up", generated.size(), fitted);
        CHECK(manual.gap == 0 && fitted.gap == 0);
        CHECK(manual.sweep.state == SweepState::Clear && fitted.sweep.state == SweepState::Clear);
        CHECK_NEAR(manual.sweep.ceiling, .25, .001);
        CHECK(fitted.sweep.ceiling >= .249 && fitted.sweep.ceiling <= .25 + rise);
        CHECK_NEAR(down ? manual.sweep.drop : manual.sweep.step, rise, .0001);
        CHECK(manual.supported.size() == fitted.supported.size());
        float height_difference = 0;
        for (size_t i = 0; i < std::min(manual.supported.size(), fitted.supported.size()); ++i)
          height_difference = std::max(height_difference, std::abs(manual.supported[i].y - fitted.supported[i].y));
        CHECK(height_difference <= (layout == Layout::Spiral ? .0001f : rise + .0001f));
      }
    });
  }

  test("stair traversal: landings distinguish clearance, a low ceiling, a snag and lost ground", [] {
    const auto fixture = stairs(Layout::L);
    const auto result = fit(fixture.input);
    observed_fit(fixture.input, result);
    if (result.status != Status::Ready) return;
    const Vec3 landing = fixture.waypoints[4] + Vec3{0, 4 * rise, 0};
    const Part high = box(100, landing + Vec3{-.25f, 2.05f, -.25f}, landing + Vec3{.25f, 2.15f, .25f});
    Part low = high;
    low.center.y -= .70f;
    const Part snag = box(101, landing + Vec3{-.15f, .1f, -.15f}, landing + Vec3{.15f, .6f, .15f});
    const auto &generated = result.compound.parts;
    for (const auto *supports : {&fixture.manual, &generated}) {
      for (bool down : {false, true}) {
        const auto pass = traverse(fixture.waypoints, *supports, {high}, down);
        CHECK(pass.sweep.state == SweepState::Clear);
        CHECK_NEAR(pass.sweep.ceiling, .25, .001);
        const auto over = traverse(fixture.waypoints, *supports, {low}, down);
        CHECK(over.sweep.state == SweepState::Blocked && over.sweep.blocker == low.id);
        CHECK(over.sweep.ceiling < 0);
        const auto side = traverse(fixture.waypoints, *supports, {snag}, down);
        CHECK(side.sweep.state == SweepState::Blocked && side.sweep.blocker == snag.id);

        auto broken = *supports;
        broken.erase(std::remove_if(broken.begin(), broken.end(), [&](const Part &p) {
          return support_y(p, fixture.waypoints[4]).has_value();
        }), broken.end());
        const auto cut = traverse(fixture.waypoints, broken, {}, down);
        CHECK(cut.gap > .25);
        CHECK(cut.sweep.state == SweepState::Unknown);
      }
    }
    auto tall = fixture.manual;
    tall[1].center.y += .12f;
    const auto up = traverse(fixture.waypoints, tall, {}, false);
    const auto down = traverse(fixture.waypoints, tall, {}, true);
    CHECK(up.sweep.state == SweepState::Blocked && up.sweep.step > avatar.max_step);
    CHECK(down.sweep.state == SweepState::Blocked && down.sweep.drop > avatar.max_drop);
  });

  test("stair traversal: a trigger and blocker beyond 64 shapes are still detected", [] {
    const auto fixture = stairs(Layout::L);
    const auto result = fit(fixture.input);
    observed_fit(fixture.input, result);
    if (result.status != Status::Ready) return;

    std::vector<Part> obstacles;
    for (uint64_t id = 1; id <= 64; ++id) {
      const float x = float(id) + 10;
      obstacles.push_back(box(id, {x, 0, 0}, {x + .3f, .6f, .3f}));
      obstacles.back().trigger = true;
    }
    const Vec3 landing = fixture.waypoints[4] + Vec3{0, 4 * rise, 0};
    const Part obstruction = box(65, landing + Vec3{-.15f, .1f, -.15f},
                                 landing + Vec3{.15f, .6f, .15f});
    obstacles.push_back(obstruction);
    obstacles.back().trigger = true;
    const std::vector<uint64_t> expected_triggers{obstruction.id};
    for (const auto *supports : {&fixture.manual, &result.compound.parts}) {
      const auto clear = traverse(fixture.waypoints, *supports, obstacles, false);
      CHECK(clear.sweep.state == SweepState::Clear && clear.sweep.blocker == 0);
      CHECK(clear.sweep.triggers == expected_triggers);

      obstacles.back().trigger = false;
      const auto blocked = traverse(fixture.waypoints, *supports, obstacles, false);
      CHECK(blocked.sweep.state == SweepState::Blocked && blocked.sweep.blocker == obstruction.id);
      CHECK(blocked.sweep.triggers.empty());
      obstacles.back().trigger = true;
    }
  });

  test("stair traversal: a shallow tread edge registers as a step in either direction", [] {
    const std::vector<Part> treads{box(1, {-1, 0, 0}, {1, .16f, .3f}),
                                   box(2, {-1, 0, .3f}, {1, .18f, .6f})};
    const std::vector<Vec3> path{{0, 0, .15f}, {0, 0, .45f}};
    for (bool down : {false, true}) {
      const auto route = traverse(path, treads, {}, down);
      CHECK(route.sweep.state == SweepState::Clear);
      CHECK_NEAR(down ? route.sweep.drop : route.sweep.step, .02, 1e-5);
    }
  });

  test("stair traversal: cancelled fitting preserves the installed candidate for retry", [] {
    auto fixture = stairs(Layout::Straight);
    PartFaces provenance;
    FitOptions initial;
    initial.result_faces = &provenance;
    const auto ready = fit(fixture.input, {}, initial);
    observed_fit(fixture.input, ready);
    if (ready.status != Status::Ready) return;
    fixture.input.previous = ready.compound;
    Cancellation cancel;
    cancel.cancel();
    FitOptions retry;
    retry.previous_faces = std::move(provenance);
    const auto stopped = fit(fixture.input, cancel, retry);
    CHECK(stopped.status == Status::Cancelled && stopped.compound.parts.empty());
    CHECK(stopped.token == fixture.input.token);
    CHECK(traverse(fixture.waypoints, fixture.input.previous->parts, {}, false).sweep.state == SweepState::Clear);
    observed_fit(fixture.input, fit(fixture.input, {}, retry));
  });
}
