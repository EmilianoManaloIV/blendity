// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../src/scene/ac123/stairs.h"
#include "../test_common.h"

namespace {
using namespace bl::ac123;

FitInput request() {
  FitInput in;
  in.token.scene = in.token.owner = in.token.incarnation = in.token.request = 1;
  in.byte_limit = in.work_limit = 1000000;
  in.face_offsets.push_back(0);
  return in;
}

void face(FitInput &in, std::initializer_list<uint32_t> indices) {
  in.corner_verts.insert(in.corner_verts.end(), indices);
  in.face_offsets.push_back(uint32_t(in.corner_verts.size()));
}

void box(FitInput &in, Vec3 lo, Vec3 hi) {
  uint32_t i = uint32_t(in.positions.size());
  for (int j = 0; j < 8; ++j)
    in.positions.emplace_back(j & 1 ? hi.x : lo.x, j & 2 ? hi.y : lo.y, j & 4 ? hi.z : lo.z);
  face(in, {i, i + 2, i + 3, i + 1});
  face(in, {i + 4, i + 5, i + 7, i + 6});
  face(in, {i, i + 4, i + 6, i + 2});
  face(in, {i + 1, i + 3, i + 7, i + 5});
  face(in, {i, i + 1, i + 5, i + 4});
  face(in, {i + 2, i + 6, i + 7, i + 3});
}

// Extrude a counterclockwise YZ outline along X, sharing all seam indices.
FitInput loft(std::vector<Vec2> yz, std::vector<std::array<uint32_t, 3>> cap) {
  auto in = request();
  uint32_t n = uint32_t(yz.size());
  for (float x : {0.f, 1.f})
    for (auto p : yz)
      in.positions.emplace_back(x, p.x, p.y);
  for (auto t : cap) {
    face(in, {t[2], t[1], t[0]});
    face(in, {n + t[0], n + t[1], n + t[2]});
  }
  for (uint32_t i = 0; i < n; ++i) {
    auto j = (i + 1) % n;
    face(in, {i, j, j + n});
    face(in, {i, j + n, i + n});
  }
  in.token.source = geometry_source(in);
  return in;
}

bool occupied(const Compound &set, Vec3 p) {
  for (const auto &part : set.parts) {
    Vec3 q = p - part.center;
    if (part.shape == Shape::Box) {
      if (std::abs(q.x) * 2 <= part.size.x && std::abs(q.y) * 2 <= part.size.y && std::abs(q.z) * 2 <= part.size.z)
        return true;
      continue;
    }
    bool inside = true;
    const auto &v = part.hull.vertices;
    for (auto t : part.hull.triangles) {
      auto a = v[t[0]];
      if (dot(cross(v[t[1]] - a, v[t[2]] - a), q - a) > 0)
        inside = false;
    }
    if (inside)
      return true;
  }
  return false;
}

void support(const Compound &set, Vec3 top) {
  CHECK(occupied(set, top - Vec3(0, .001f, 0)));
  CHECK(!occupied(set, top + Vec3(0, .001f, 0)));
  CHECK(!occupied(set, top + Vec3(0, 1.8f, 0)));
}

FitInput stairs(int turns) {
  auto in = request();
  box(in, {0, 1, 0}, {1, 1.25f, .5f});
  box(in, {0, 1, .5f}, {1, 1.5f, 1});
  box(in, {0, 1, 1}, {turns == 2 ? 3.f : 1.f, 1.5f, 2});
  if (turns == 1) {
    // The turn has exactly the same footprint as both outgoing treads.
    box(in, {1, 1, 1}, {2, 1.75f, 2});
    box(in, {2, 1, 1}, {3, 2, 2});
  } else if (turns == 2) {
    box(in, {2, 1, .5f}, {3, 1.75f, 1});
    box(in, {2, 1, 0}, {3, 2, .5f});
  }
  in.token.source = geometry_source(in);
  return in;
}

void refused(const FitResult &r) {
  CHECK(r.status != Status::Ready);
  CHECK(r.compound.parts.empty());
  CHECK(!r.diagnostics.empty());
}
} // namespace

void run_ac123_stairs_tests() {
  using namespace bl::ac123;
  test("0942 stairs keep individual treads and level turns unless ramps are requested", [] {
    for (int turns : {0, 1, 2}) {
      auto in = stairs(turns);
      for (bool ramp : {false, true}) {
        auto r = ramp ? fit_stairs(in, {}, true) : fit_stairs(in);
        CHECK(r.status == Status::Ready);
        const auto &set = r.compound;
        CHECK(valid_compound(set));
        if (!valid_compound(set))
          continue;
        size_t flights = turns ? 2 : 1;
        CHECK(set.parts.size() == 1 + flights * (ramp ? 1 : 2));
        size_t hulls = 0;
        for (const auto &p : set.parts) {
          CHECK(p.shape == Shape::Box || p.shape == Shape::Hull);
          if (p.shape == Shape::Hull)
            ++hulls;
        }
        CHECK(hulls == (ramp ? flights : 0));
        support(set, {.5f, ramp ? 1.125f : 1.25f, .25f});
        support(set, {.5f, ramp ? 1.375f : 1.5f, .75f});
        support(set, {.5f, 1.5f, 1.75f});
        CHECK(!occupied(set, {.5f, .99f, .75f}));
        CHECK(!occupied(set, {1.5f, 1.1f, .5f}));
        if (turns == 1) {
          support(set, {.125f, 1.5f, 1.5f});
          support(set, {.875f, 1.5f, 1.5f});
          support(set, {1.5f, ramp ? 1.625f : 1.75f, 1.5f});
          support(set, {2.5f, ramp ? 1.875f : 2.f, 1.5f});
        }
        if (turns == 2) {
          support(set, {1.5f, 1.5f, 1.5f});
          support(set, {2.5f, ramp ? 1.625f : 1.75f, .75f});
          support(set, {2.5f, ramp ? 1.875f : 2.f, .25f});
        }
      }
    }
  });
  test("0942 stairs preserve a welded landing and an existing incline", [] {
    auto in = loft({{0, 1.5f}, {0, 0}, {.25f, 0}, {.25f, .5f}, {.5f, .5f}, {.5f, 1}, {.5f, 1.5f}},
                   {{1, 2, 3}, {0, 1, 3}, {0, 3, 6}, {3, 4, 5}, {3, 5, 6}});
    auto steps = fit_stairs(in);
    CHECK(steps.status == Status::Ready);
    CHECK(steps.compound.parts.size() == 3);
    auto ramp = fit_stairs(in, {}, true);
    CHECK(ramp.status == Status::Ready);
    CHECK(ramp.compound.parts.size() == 2);
    if (valid_compound(ramp.compound)) {
      support(ramp.compound, {.5f, .125f, .25f});
      support(ramp.compound, {.5f, .5f, 1.25f});
    }
    auto wedge = loft({{0, 1}, {0, 0}, {.5f, 1}}, {{0, 1, 2}});
    auto source = fit_stairs(wedge);
    CHECK(source.status == Status::Ready);
    CHECK(source.compound.parts.size() == 1 && source.compound.parts[0].shape == Shape::Hull);
    if (valid_compound(source.compound))
      support(source.compound, {.5f, .25f, .5f});
  });
  test("0942 stairs repeat the same ramp geometry and IDs", [] {
    auto in = stairs(2);
    auto a = fit_stairs(in, {}, true), b = fit_stairs(in, {}, true);
    CHECK(a.status == Status::Ready && b.status == Status::Ready);
    CHECK(a.compound.parts.size() == b.compound.parts.size());
    for (size_t i = 0; i < std::min(a.compound.parts.size(), b.compound.parts.size()); ++i) {
      auto &p = a.compound.parts[i], &q = b.compound.parts[i];
      CHECK(p.id == q.id && p.shape == q.shape);
      CHECK(length(p.center - q.center) == 0 && length(p.size - q.size) == 0);
      CHECK(p.hull.triangles == q.hull.triangles);
      CHECK(p.hull.vertices.size() == q.hull.vertices.size());
      for (size_t j = 0; j < std::min(p.hull.vertices.size(), q.hull.vertices.size()); ++j)
        CHECK(length(p.hull.vertices[j] - q.hull.vertices[j]) == 0);
    }
  });
  test("0942 stairs refuse ambiguous, open, nonfinite or interrupted fits atomically", [] {
    auto in = stairs(0);
    box(in, {0, 1, -.5f}, {1, 1.5f, 0});
    in.token.source = geometry_source(in);
    refused(fit_stairs(in, {}, true));
    in = stairs(0);
    in.face_offsets.pop_back();
    in.corner_verts.resize(in.face_offsets.back());
    in.token.source = geometry_source(in);
    refused(fit_stairs(in));
    in = stairs(0);
    in.positions[0].x = std::numeric_limits<float>::quiet_NaN();
    refused(fit_stairs(in));
    in = stairs(0);
    Cancellation stop;
    stop.cancel();
    auto cancelled = fit_stairs(in, stop);
    CHECK(cancelled.status == Status::Cancelled);
    refused(cancelled);
    in.limit = 2;
    auto limited = fit_stairs(in);
    CHECK(limited.status == Status::BudgetExceeded);
    refused(limited);
    in.work_limit = 1;
    refused(fit_stairs(in, {}, true));
  });
}
