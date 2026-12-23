// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/adaptive.h"

namespace {
using namespace bl::ac123;

// Extrude a counterclockwise outline into one closed shell with polygon caps.
FitInput prism(const std::vector<Vec2> &outline, float depth = 1.f) {
  FitInput in;
  in.token = {1, 2, 3, 4, 5, 6, 7, 0};
  in.work_limit = 1000000;
  in.byte_limit = 1024 * 1024;
  in.limit = kMaxParts;
  const auto n = uint32_t(outline.size());
  for (float z : {0.f, depth})
    for (auto p : outline) in.positions.push_back({p.x, p.y, z});
  in.face_offsets.push_back(0);
  auto end_face = [&] { in.face_offsets.push_back(uint32_t(in.corner_verts.size())); };
  for (uint32_t i = n; i; --i) in.corner_verts.push_back(i - 1);
  end_face();
  for (uint32_t i = 0; i < n; ++i) in.corner_verts.push_back(n + i);
  end_face();
  for (uint32_t i = 0; i < n; ++i) {
    uint32_t j = (i + 1) % n;
    in.corner_verts.insert(in.corner_verts.end(), {i, j, j + n, i + n});
    end_face();
  }
  in.token.source = geometry_source(in);
  return in;
}

FitInput bevel() {
  return prism({{0, 0}, {1, 0}, {1, .5f}, {.5f, 1}, {0, 1}});
}

void refused(const FitResult &result, Status expected) {
  CHECK(result.status == expected);
  CHECK(result.compound.parts.empty());
  CHECK(result.compound.high_water == 0);
}
}  // namespace

void run_ac123_adaptive_tests() {
  using namespace bl::ac123;
  test("Adaptive fit preserves a narrow opening in a detailed wall", [] {
    // More than 129 distinct X cuts. None of the eight uniform centres hits the opening.
    std::vector<Vec2> outline;
    for (int i = 0; i <= 160; ++i) outline.push_back({i / 160.f, 0});
    outline.insert(outline.end(), {{1, 1}, {.51f, 1}, {.51f, .25f}, {.49f, .25f}, {.49f, 1}, {0, 1}});
    auto in = prism(outline);
    CHECK(validate_input(in) == Status::Ready);
    auto result = adaptive_fit(in);
    CHECK(result.status == Status::Ready);
    CHECK(!result.compound.sampled && result.uncertainty == 0);
    float left = 0, right = 1, volume = 0;
    for (const auto &box : result.compound.parts) {
      CHECK(box.shape == Shape::Box);
      volume += box.size.x * box.size.y * box.size.z;
      if (box.center.y + box.size.y / 2 <= .25f) continue;
      if (box.center.x < .5f) left = std::max(left, box.center.x + box.size.x / 2);
      else right = std::min(right, box.center.x - box.size.x / 2);
    }
    CHECK_NEAR(left, .49, 1e-6);
    CHECK_NEAR(right, .51, 1e-6);
    CHECK_NEAR(volume, .985, 1e-6);
  });

  test("Automatic fit budgets output as it grows beyond 64 boxes", [] {
    // A continuous top beam above 66 separate pillars with 65 open gaps.
    std::vector<Vec2> outline{{0, 0}};
    for (int i = 1; i < 131; i += 2) {
      const float x = float(i);
      outline.insert(outline.end(), {{x, 0}, {x, 1}, {x + 1, 1}, {x + 1, 0}});
    }
    outline.insert(outline.end(), {{131, 0}, {131, 2}, {0, 2}});
    auto in = prism(outline);
    in.work_limit = 10000000;
    const auto result = adaptive_fit(in);
    CHECK(result.status == Status::Ready && result.compound.parts.size() > 64);
    float volume = 0;
    for (const auto &box : result.compound.parts)
      volume += box.size.x * box.size.y * box.size.z;
    CHECK_NEAR(volume, 197, 1e-6);
    in.limit = 64;
    refused(adaptive_fit(in), Status::BudgetExceeded);
    in.limit = kMaxParts;
    in.byte_limit = 64 * sizeof(Part);
    refused(adaptive_fit(in), Status::BudgetExceeded);
  });

  test("Adaptive fit refines a bevel while retaining coarse interior boxes", [] {
    auto in = bevel();
    auto coarse = adaptive_fit(in, {}, .5f);
    auto fine = adaptive_fit(in, {}, .25f);
    CHECK(coarse.status == Status::Ready && fine.status == Status::Ready);
    CHECK(fine.compound.sampled && fine.observation == Observation::Unknown);
    CHECK(fine.uncertainty > 0 && fine.uncertainty < coarse.uncertainty);
    CHECK(fine.uncertainty <= std::sqrt(3.) * .25);
    bool interior = false, boundary = false;
    for (const auto &box : fine.compound.parts) {
      float edge = std::max({box.size.x, box.size.y, box.size.z});
      if (box.center.x > .5f && box.center.y > .5f) {
        CHECK(edge <= .25f);
        boundary = true;
      } else if (edge > .25f) interior = true;
    }
    CHECK(interior && boundary);
    CHECK(std::any_of(fine.diagnostics.begin(), fine.diagnostics.end(), [&](const Diagnostic &d) {
      return d.code == "adaptive.insufficient_resolution" && d.units == "m" && d.uncertainty == fine.uncertainty;
    }));
  });

  test("Adaptive fit keeps coarse boxes behind a full-width diagonal wall", [] {
    // The sloping quad spans the entire prism bounds. Only cells reaching x+y=1
    // need the finest scale. A uniform grid would leave no coarse boxes.
    auto in = prism({{0, 0}, {1, 0}, {0, 1}}, .125f);
    auto result = adaptive_fit(in, {}, .125f);
    CHECK(result.status == Status::Ready && result.compound.sampled);
    bool coarse_inside = false, fine_at_wall = false;
    for (const auto &box : result.compound.parts) {
      float far_corner = box.center.x + box.center.y + (box.size.x + box.size.y) / 2;
      float edge = std::max(box.size.x, box.size.y);
      if (far_corner < 1) {
        if (edge > .125f) coarse_inside = true;
      } else {
        CHECK(edge <= .125f);
        fine_at_wall = true;
      }
    }
    CHECK(coarse_inside && fine_at_wall);
  });

  test("Adaptive fit reports a thin diagonal strip missed by cell centres", [] {
    // 0 <= x-y <= .01. Four columns across 1.01 m and two rows across 1 m miss it.
    auto in = prism({{0, 0}, {.01f, 0}, {1.01f, 1}, {1, 1}});
    auto result = adaptive_fit(in, {}, .5f);
    refused(result, Status::Unresolved);
    CHECK(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const Diagnostic &d) {
      return d.code == "adaptive.insufficient_resolution" && !d.repair.empty();
    }));
  });

  test("Adaptive fit drops partial colliders on budget exhaustion or cancellation", [] {
    auto in = bevel();
    auto baseline = adaptive_fit(in, {}, .25f);
    CHECK(baseline.status == Status::Ready && baseline.cost > 1 && baseline.compound.parts.size() > 1);
    auto limited = in;
    limited.work_limit = baseline.cost - 1;
    auto exhausted = adaptive_fit(limited, {}, .25f);
    refused(exhausted, Status::BudgetExceeded);
    CHECK(exhausted.cost <= limited.work_limit);
    limited = in;
    limited.byte_limit = 1;
    refused(adaptive_fit(limited), Status::BudgetExceeded);
    limited = in;
    limited.limit = 1;
    refused(adaptive_fit(limited, {}, .25f), Status::BudgetExceeded);
    Cancellation cancel;
    cancel.cancel();
    refused(adaptive_fit(in, cancel), Status::Cancelled);
  });

  test("Adaptive fit repeats candidate order and pads each side once", [] {
    auto in = bevel();
    auto plain = adaptive_fit(in, {}, .25f);
    in.padding = .02f;
    auto a = adaptive_fit(in, {}, .25f), b = adaptive_fit(in, {}, .25f);
    CHECK(plain.status == Status::Ready && a.status == Status::Ready && b.status == Status::Ready);
    CHECK(a.token == in.token && a.compound.padding == in.padding);
    CHECK(a.cost == b.cost && a.uncertainty == b.uncertainty);
    const size_t n = plain.compound.parts.size();
    CHECK(n && a.compound.parts.size() == n && b.compound.parts.size() == n);
    if (a.compound.parts.size() != n || b.compound.parts.size() != n) return;
    for (size_t i = 0; i < n; ++i) {
      const auto &p = plain.compound.parts[i], &x = a.compound.parts[i], &y = b.compound.parts[i];
      CHECK(x.id == y.id);
      for (int axis = 0; axis < 3; ++axis) {
        CHECK(x.center[axis] == p.center[axis] && x.center[axis] == y.center[axis]);
        CHECK(x.size[axis] == y.size[axis]);
        CHECK_NEAR(x.size[axis], p.size[axis] + .04f, 1e-6);
      }
    }
  });

  test("Adaptive fit refuses an exact wall when the stored centre would move it", [] {
    // At X=65536 the float spacing is 1/128 m. The centre falls halfway between floats.
    constexpr float x = 65536.f, end = x + 1.f + 1.f / 128;
    auto in = prism({{x, 0}, {end, 0}, {end, 1}, {x, 1}});
    refused(adaptive_fit(in), Status::Unresolved);
  });

  test("Adaptive fit refuses malformed input and invalid sampling scales", [] {
    auto in = bevel();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    refused(adaptive_fit(in, {}, 0), Status::Invalid);
    refused(adaptive_fit(in, {}, nan), Status::Invalid);
    in.positions[0].x = nan;
    refused(adaptive_fit(in), Status::Invalid);
    in = bevel();
    in.corner_verts.back() = uint32_t(in.positions.size());
    refused(adaptive_fit(in), Status::Invalid);
    in = bevel();
    in.face_offsets.clear();
    refused(adaptive_fit(in), Status::Invalid);
  });
}
