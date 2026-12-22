// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/sheets.h"

namespace {
using namespace bl::ac123;

FitInput sheet(std::vector<Vec3> vertices, const std::vector<std::vector<uint32_t>> &faces) {
  FitInput in;
  in.positions = std::move(vertices);
  in.face_offsets = {0};
  for (const auto &face : faces) {
    in.corner_verts.insert(in.corner_verts.end(), face.begin(), face.end());
    in.face_offsets.push_back(uint32_t(in.corner_verts.size()));
    in.face_ids.push_back(101 + in.face_ids.size());
  }
  in.token.scene = 1;
  in.token.owner = 2;
  in.token.incarnation = 3;
  in.token.request = 4;
  in.world = Mat4::identity();
  in.work_limit = 1'000'000;
  in.byte_limit = 1'000'000;
  in.token.source = geometry_source(in);
  return in;
}

FitInput wall() {
  return sheet({{0,0,0}, {2,0,0}, {2,3,0}, {0,3,0}}, {{0,1,2,3}});
}

FitInput fence() {
  return sheet({{-3,0,0}, {-1,0,0}, {-1,2,0}, {-3,2,0},
                {1,0,0}, {3,0,0}, {3,2,0}, {1,2,0}}, {{0,1,2,3}, {4,5,6,7}});
}

FitInput ring(uint32_t corners) {
  std::vector<Vec3> vertices;
  std::vector<uint32_t> face;
  for (uint32_t i = 0; i < corners; ++i) {
    const double angle = i * 6.283185307179586 / corners;
    vertices.emplace_back(float(std::cos(angle)), float(std::sin(angle)), 0);
    face.push_back(i);
  }
  return sheet(std::move(vertices), {face});
}

Part opening(Vec3 center) {
  Part p;
  p.id = 19;
  p.shape = Shape::Box;
  p.center = center;
  p.size = {1, 1, 0.125f};
  return p;
}

void check_refused(const FitResult &fit) {
  CHECK(fit.status != Status::Ready);
  CHECK(fit.compound.parts.empty());
  CHECK(!fit.diagnostics.empty());
}

void check_nonmanifold(const FitInput &in) {
  const FitResult fit = fit_sheets(in, 0.5f, SheetSide::Positive);
  check_refused(fit);
  CHECK(std::any_of(fit.diagnostics.begin(), fit.diagnostics.end(), [](const Diagnostic &d) {
    return d.severity == Severity::Warning && !d.repair.empty();
  }));
}

void check_outward_prism(const Part &p, const std::vector<Vec3> &corners,
                         Vec3 normal, float low, float high) {
  CHECK(p.shape == Shape::Hull);
  CHECK(p.hull.vertices.size() == corners.size() * 2);
  CHECK(p.hull.triangles.size() == corners.size() * 4 - 4);
  std::vector<Vec3> vertices;
  for (Vec3 v : p.hull.vertices) vertices.push_back(p.center + p.rotation.rotate(v));
  if (vertices.empty()) return;

  constexpr float eps = 1e-5f;
  Vec3 interior;
  for (Vec3 c : corners) {
    interior += c / float(corners.size());
    for (float offset : {low, high}) {
      const Vec3 expected = c + normal * offset;
      CHECK(std::any_of(vertices.begin(), vertices.end(), [&](Vec3 v) {
        return length(v - expected) <= eps;
      }));
    }
  }
  interior += normal * ((low + high) * 0.5f);

  std::map<std::pair<uint32_t, uint32_t>, int> edges;
  for (const auto &t : p.hull.triangles) {
    const bool indexed = std::all_of(t.begin(), t.end(), [&](uint32_t i) { return i < vertices.size(); });
    CHECK(indexed);
    if (!indexed) continue;
    const Vec3 a = vertices[t[0]];
    const Vec3 facing = normalize(cross(vertices[t[1]] - a, vertices[t[2]] - a));
    CHECK(dot(facing, interior - a) < -eps);
    CHECK(std::all_of(vertices.begin(), vertices.end(), [&](Vec3 v) {
      return dot(facing, v - a) <= eps;
    }));
    for (int i = 0; i < 3; ++i) ++edges[{t[i], t[(i+1)%3]}];
  }
  CHECK(std::all_of(edges.begin(), edges.end(), [&](const auto &edge) {
    return edge.second == 1 && edges.count({edge.first.second, edge.first.first}) == 1;
  }));
}

}  // namespace

void run_ac123_sheets_tests() {
  test("ac123 sheets: chosen side and thickness leave the evaluated wall unchanged", [] {
    FitInput in = wall();
    in.world = Mat4::trs({7, -5, 3}, Quat::axis_angle({0, 1, 0}, 1.0f), {2, 3, 4});
    const FitInput before = in;
    const std::array<SheetSide, 3> sides{SheetSide::Positive, SheetSide::Negative, SheetSide::Centered};
    const std::array<float, 3> offsets{0, -0.5f, -0.25f};
    for (size_t i = 0; i < sides.size(); ++i) {
      const FitResult fit = fit_sheets(in, 0.5f, sides[i]);
      CHECK(fit.status == Status::Ready);
      CHECK(check_apply(in, fit, before.token) == Status::Ready);
      CHECK(fit.compound.parts.size() == 1);
      if (fit.compound.parts.size() == 1)
        check_outward_prism(fit.compound.parts.front(), before.positions, {0,0,1}, offsets[i], offsets[i]+0.5f);
      CHECK(in.positions == before.positions);
      CHECK(in.corner_verts == before.corner_verts);
      CHECK(in.face_offsets == before.face_offsets);
      CHECK(in.face_ids == before.face_ids);
      CHECK(in.token == before.token);
    }
  });

  test("ac123 sheets: reversed winding exchanges the positive and negative sides", [] {
    const auto wall_vertices = wall().positions;
    const FitInput in = sheet(wall_vertices, {{3,2,1,0}});
    for (const SheetSide side : {SheetSide::Positive, SheetSide::Negative}) {
      const FitResult fit = fit_sheets(in, 0.5f, side);
      CHECK(fit.status == Status::Ready);
      CHECK(fit.compound.parts.size() == 1);
      const float low = side == SheetSide::Positive ? -0.5f : 0;
      if (fit.compound.parts.size() == 1)
        check_outward_prism(fit.compound.parts.front(), wall_vertices, {0,0,1}, low, low+0.5f);
    }
  });

  test("ac123 sheets: adjacent floor and wall follow their own normals", [] {
    const FitInput in = sheet({{0,0,0}, {2,0,0}, {2,2,0}, {0,2,0}, {0,0,-2}, {2,0,-2}},
                              {{0,1,2,3}, {1,0,4,5}});
    const FitResult fit = fit_sheets(in, 0.5f, SheetSide::Positive);
    CHECK(fit.status == Status::Ready);
    CHECK(fit.compound.parts.size() == 2);
    if (fit.compound.parts.size() != 2) return;
    const auto &v = in.positions;
    check_outward_prism(fit.compound.parts[0], {v[0], v[1], v[2], v[3]}, {0,0,1}, 0, 0.5f);
    check_outward_prism(fit.compound.parts[1], {v[1], v[0], v[4], v[5]}, {0,-1,0}, 0, 0.5f);
  });

  test("ac123 sheets: nonmanifold edges and vertex fans warn and produce no fit", [] {
    check_nonmanifold(sheet({{0,0,0}, {1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}},
                            {{0,1,2}, {1,0,3}, {0,1,4}}));
    check_nonmanifold(sheet({{0,0,0}, {1,0,0}, {0,1,0}, {-1,0,0}, {0,-1,0}},
                            {{0,1,2}, {0,3,4}}));
  });

  test("ac123 sheets: an ambiguous winding or a closed component refuses the entire fit", [] {
    const FitInput ambiguous = sheet({{0,0,0}, {1,0,0}, {0,1,0}, {0,-1,0}},
                                     {{0,1,2}, {0,1,3}});
    check_refused(fit_sheets(ambiguous, 0.5f, SheetSide::Positive));

    const std::vector<Vec3> tetra = {{0,0,0}, {1,0,0}, {0,1,0}, {0,0,1}};
    const std::vector<std::vector<uint32_t>> closed = {{0,2,1}, {0,1,3}, {1,2,3}, {2,0,3}};
    check_refused(fit_sheets(sheet(tetra, closed), 0.5f, SheetSide::Positive));
    auto vertices = wall().positions;
    vertices.insert(vertices.end(), tetra.begin(), tetra.end());
    check_refused(fit_sheets(sheet(vertices, {{0,1,2,3}, {4,6,5}, {4,5,7}, {5,6,7}, {6,4,7}}),
                             0.5f, SheetSide::Positive));
  });

  test("ac123 sheets: invalid panels refuse without exposing an earlier panel", [] {
    check_refused(fit_sheets(sheet({}, {}), 0.5f, SheetSide::Positive));
    check_refused(fit_sheets(sheet({{0,0,0}, {1,0,0}, {0,kNaN,0}}, {{0,1,2}}),
                             0.5f, SheetSide::Positive));
    check_refused(fit_sheets(sheet({{0,0,0}, {1,0,0}, {2,0,0}}, {{0,1,2}}),
                             0.5f, SheetSide::Positive));
    check_refused(fit_sheets(sheet({{0,0,0}, {1e-8f,0,0}, {0,1e-8f,0}}, {{0,1,2}}),
                             0.5f, SheetSide::Positive));

    auto bent = fence();
    bent.positions.back().z = 0.125f;
    bent.token.source = geometry_source(bent);
    check_refused(fit_sheets(bent, 0.5f, SheetSide::Positive));

    const FitInput concave = sheet({{0,0,0}, {2,0,0}, {2,2,0}, {1,1,0}, {0,2,0}},
                                   {{0,1,2,3,4}});
    check_refused(fit_sheets(concave, 0.5f, SheetSide::Positive));
  });

  test("ac123 sheets: explicit depth, corner and fit limits are enforced atomically", [] {
    FitInput in = wall();
    for (float invalid_depth : {0.0f, -0.5f, kNaN, kInf})
      check_refused(fit_sheets(in, invalid_depth, SheetSide::Positive));
    in.padding = 0.1f;
    check_refused(fit_sheets(in, 0.5f, SheetSide::Positive));

    const FitResult at_corner_limit = fit_sheets(ring(32), 0.5f, SheetSide::Positive);
    CHECK(at_corner_limit.status == Status::Ready);
    CHECK(at_corner_limit.compound.parts.size() == 1);
    check_refused(fit_sheets(ring(33), 0.5f, SheetSide::Positive));

    in = fence();
    in.limit = 2;
    CHECK(fit_sheets(in, 0.5f, SheetSide::Positive).status == Status::Ready);
    in.limit = 1;
    const FitResult part_budget = fit_sheets(in, 0.5f, SheetSide::Positive);
    check_refused(part_budget);
    CHECK(part_budget.status == Status::BudgetExceeded);

    in = wall();
    in.work_limit = 1;
    check_refused(fit_sheets(in, 0.5f, SheetSide::Positive));
    in = wall();
    in.byte_limit = 1;
    check_refused(fit_sheets(in, 0.5f, SheetSide::Positive));
  });

  test("ac123 sheets: a protected opening on the chosen side refuses both fence panels", [] {
    FitInput in = fence();
    // The opening intersects only the second panel, strictly beyond the render plane.
    in.protected_volumes = {opening({2, 1, 0.25f})};
    const FitResult blocked = fit_sheets(in, 0.5f, SheetSide::Positive);
    check_refused(blocked);
    if (!blocked.diagnostics.empty()) {
      const Diagnostic &d = blocked.diagnostics.front();
      CHECK(d.feature == in.face_ids[1]);
      CHECK(d.position && !d.world_space);
      if (d.position) CHECK_NEAR(d.position->z, 0.25f, 1e-6f);
    }
    CHECK(check_apply(in, blocked, in.token) != Status::Ready);
    const FitResult clear = fit_sheets(in, 0.5f, SheetSide::Negative);
    CHECK(clear.status == Status::Ready);
    CHECK(clear.compound.parts.size() == 2);
  });

  test("ac123 sheets: separate panels keep an opening clear between them", [] {
    FitInput in = fence();
    in.protected_volumes = {opening({0, 1, 0.25f})};
    const FitResult fit = fit_sheets(in, 0.5f, SheetSide::Positive);
    CHECK(fit.status == Status::Ready);
    CHECK(fit.compound.parts.size() == 2);
    CHECK(fit.protected_volumes.size() == 1);
    if (fit.compound.parts.size() != 2) return;
    const auto &v = in.positions;
    check_outward_prism(fit.compound.parts[0], {v[0], v[1], v[2], v[3]}, {0,0,1}, 0, 0.5f);
    check_outward_prism(fit.compound.parts[1], {v[4], v[5], v[6], v[7]}, {0,0,1}, 0, 0.5f);
  });

  test("ac123 sheets: a distant capsule touching the floor stays protected", [] {
    constexpr float y = 524288.0625f;
    FitInput in = sheet({{-1,y,-1}, {-1,y,1}, {1,y,1}, {1,y,-1}}, {{0,1,2,3}});
    CHECK(fit_sheets(in, 0.5f, SheetSide::Positive).status == Status::Ready);
    Part capsule;
    capsule.id = 5;
    capsule.shape = Shape::Capsule;
    capsule.center = {0, 524288, 0};
    capsule.height = 0.125f;
    capsule.radius = 0.03125f;
    in.protected_volumes = {capsule};
    check_refused(fit_sheets(in, 0.5f, SheetSide::Positive));
    in.protected_volumes.front().center.y -= 0.125f;
    CHECK(fit_sheets(in, 0.5f, SheetSide::Positive).status == Status::Ready);
  });

  test("ac123 sheets: float rotation uncertainty protects a long narrow box", [] {
    FitInput in = sheet({{0.025f,499999,-1}, {0.025f,500001,-1},
                         {0.025f,500001,1}, {0.025f,499999,1}}, {{0,1,2,3}});
    CHECK(fit_sheets(in, 0.5f, SheetSide::Positive).status == Status::Ready);
    Part box = opening({0,0,0});
    box.size = {1000000,0.002f,1};
    box.rotation = {0,0,0.70710677f,0.70710677f};
    in.protected_volumes = {box};
    check_refused(fit_sheets(in, 0.5f, SheetSide::Positive));
  });

  test("ac123 sheets: a cancelled request leaves no applicable collision", [] {
    const FitInput in = fence();
    Cancellation cancel;
    cancel.cancel();
    const FitResult fit = fit_sheets(in, 0.5f, SheetSide::Positive, cancel);
    check_refused(fit);
    CHECK(fit.status == Status::Cancelled);
    CHECK(check_apply(in, fit, in.token, cancel) != Status::Ready);
  });
}
