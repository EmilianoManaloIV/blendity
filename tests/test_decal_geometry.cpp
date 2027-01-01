// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/decal_projection.h"

namespace {

Mesh wall(float half, float z = 0, float slope = 0) {
  Mesh m;
  m.positions = {{-half, -half, z - slope * half}, {half, -half, z + slope * half},
                 {half, half, z + slope * half}, {-half, half, z - slope * half}};
  const uint32_t indices[] = {0, 1, 2, 3};
  const Vec2 uv[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  m.add_face(indices, 4, uv, 2);
  return m;
}

double projected_area(const Mesh &mesh) {
  double total = 0;
  for (size_t f = 0; f < mesh.face_count(); ++f) {
    const uint32_t *v = mesh.face_verts(f);
    const Vec3 a = mesh.positions[v[0]], b = mesh.positions[v[1]], c = mesh.positions[v[2]];
    total += std::fabs(cross(b - a, c - a).z) * 0.5;
  }
  return total;
}

void check_patch(const decal::Patch &patch) {
  const Mesh &mesh = patch.mesh;
  CHECK(mesh.face_count() > 0 && mesh.has_uvs() && mesh.custom_normals_fit());
  CHECK(mesh.corner_count() == mesh.face_count() * 3);
  CHECK(patch.host_uv.empty() || patch.host_uv.size() == mesh.corner_count());
  for (size_t i = 0; i < mesh.corner_count(); ++i) {
    const uint32_t v = mesh.corner_verts[i];
    CHECK(v < mesh.vert_count());
    if (v >= mesh.vert_count()) return;
    const Vec3 point = mesh.positions[v];
    CHECK(finite_bits(point.x) && finite_bits(point.y) && finite_bits(point.z));
    CHECK_NEAR(length(mesh.custom_normals[v]), 1, 1e-4);
    const Vec2 uv = mesh.uvs[i];
    CHECK(uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1);
  }
}

}  // namespace

void run_decal_geometry_tests() {
  test("1649 a small projector finds a crossing sheet and ignores distant faces", [] {
    Mesh sheet = wall(10), distant = wall(10, 3);
    for (int mode : {0, 1}) {
      decal::Projector projector;
      projector.mode = mode;
      projector.width = projector.height = .2f;
      auto hit = decal::project(projector, {{&distant, {}, 1}, {&sheet, {}, 2}});
      CHECK(hit.size() == 1 && hit.front().id == 2);
      if (!hit.empty()) CHECK_NEAR(projected_area(hit.front().mesh), .04, .0001);
    }
  });
  test("1637 A planar decal clips to the image and interpolates the host UV and material slot", [] {
    Mesh m = wall(2);
    const auto positions = m.positions;
    const auto uvs = m.uvs;
    decal::Projector p;
    auto results = decal::project(p, {{&m, {}, 8}});
    CHECK(results.size() == 1);
    if (results.empty()) return;
    const auto &patch = results[0];
    check_patch(patch);
    CHECK(patch.id == 8 && patch.host_uv.size() == patch.mesh.corner_count());
    CHECK_NEAR(projected_area(patch.mesh), 1, 1e-5);
    for (size_t i = 0; i < patch.mesh.corner_count(); ++i) {
      const auto v = patch.mesh.positions[patch.mesh.corner_verts[i]];
      CHECK_NEAR(v.z, p.offset, 1e-6);
      CHECK_NEAR(patch.mesh.uvs[i].x, v.x + 0.5f, 1e-6);
      CHECK_NEAR(patch.host_uv[i].x, v.x / 4 + 0.5f, 1e-6);
      CHECK_NEAR(patch.host_uv[i].y, v.y / 4 + 0.5f, 1e-6);
    }
    for (size_t f = 0; f < patch.mesh.face_count(); ++f) CHECK(patch.mesh.material_of(f) == 2);
    CHECK(m.positions == positions && m.uvs.size() == uvs.size());
    for (size_t i = 0; i < uvs.size(); ++i) CHECK(length(m.uvs[i] - uvs[i]) == 0);
    CHECK(decal::recommend({&m, {}, 8}) == 0);
  });

  test("1637 A foreground patch hides only the part of the rear wall directly behind it", [] {
    Mesh rear = wall(2), front = wall(0.25f, 0.2f);
    decal::Projector p;
    std::vector<decal::Target> targets{{&rear, {}, 1}, {&front, {}, 2}};
    auto results = decal::project(p, targets);
    CHECK(results.size() == 2);
    if (results.size() != 2) return;
    CHECK_NEAR(projected_area(results[0].mesh), 0.75, 1e-5);
    CHECK_NEAR(projected_area(results[1].mesh), 0.25, 1e-5);
    p.first = false;
    results = decal::project(p, targets);
    CHECK(results.size() == 2);
    if (results.size() != 2) return;
    CHECK_NEAR(projected_area(results[0].mesh), 1, 1e-5);
    p.first = true;
    targets[1].world = Mat4::scale({4, 4, 1});
    results = decal::project(p, targets);
    CHECK(results.size() == 1 && results[0].id == 2);
    p.depth = 0.2f;
    results = decal::project(p, targets);
    CHECK(results.size() == 1 && results[0].id == 1);
  });

  test("1637 Conforming placement changes the image scale on a slope and respects angle and backface limits", [] {
    Mesh incline = wall(1, 0, 0.75f);
    decal::Projector p;
    p.depth = 2;
    p.angle = 30;
    CHECK(decal::project(p, {{&incline, {}, 1}}).empty());
    p.angle = 70;
    auto flat = decal::project(p, {{&incline, {}, 1}});
    p.mode = 1;
    auto wrapped = decal::project(p, {{&incline, {}, 1}});
    CHECK(flat.size() == 1 && wrapped.size() == 1);
    if (flat.empty() || wrapped.empty()) return;
    CHECK(projected_area(wrapped[0].mesh) < projected_area(flat[0].mesh));
    std::reverse(incline.corner_verts.begin(), incline.corner_verts.end());
    incline.touch();
    CHECK(decal::project(p, {{&incline, {}, 1}}).empty());
    p.backfaces = true;
    CHECK(decal::project(p, {{&incline, {}, 1}}).size() == 1);
  });

  test("1637 Mirrored nonuniform transforms preserve placement, winding and the world normal", [] {
    Mesh m = wall(2);
    decal::Projector p;
    p.world = Mat4::translate({4, 2, 3}) * Mat4::rotate(Quat::axis_angle({0, 1, 0}, kPi * 0.5f));
    const Mat4 target = p.world * Mat4::scale({-2, 0.5f, 3});
    auto results = decal::project(p, {{&m, target, 9}});
    CHECK(results.size() == 1);
    if (results.empty()) return;
    const Mesh &out = results[0].mesh;
    check_patch(results[0]);
    for (size_t i = 0; i < out.vert_count(); ++i) {
      CHECK_NEAR(out.positions[i].x, 4 + p.offset, 1e-5);
      CHECK_NEAR(out.custom_normals[i].x, 1, 1e-5);
    }
    for (size_t i = 0; i < out.face_count(); ++i) CHECK(out.face_normal(i).x > 0.99f);
  });

  test("1637 Cylinder and sphere decals split at the rear seam without a long UV edge or a polar NaN", [] {
    const auto cylinder = primitives::cylinder(1, 2, 24);
    const auto sphere = primitives::uv_sphere(1, 24, 12);
    for (int mode : {2, 3}) {
      const auto &host = mode == 2 ? cylinder : sphere;
      decal::Target target{host.get(), {}, 1};
      CHECK(decal::recommend(target) == mode);
      decal::Projector p;
      p.mode = mode;
      p.width = 2 * kPi;
      p.height = mode == 2 ? 2 : kPi;
      auto result = decal::project(p, {target});
      CHECK(result.size() == 1);
      if (result.empty()) return;
      check_patch(result[0]);
      const Mesh &out = result[0].mesh;
      bool left = false, right = false, front = false;
      for (size_t i = 0; i < out.face_count(); ++i) {
        const uint32_t start = out.face_offsets[i];
        float lo = 1, hi = 0;
        for (int j = 0; j < 3; ++j) {
          Vec2 uv = out.uvs[start + j];
          lo = std::min(lo, uv.x);
          hi = std::max(hi, uv.x);
          if (mode == 2) CHECK(out.material_of(i) == 0 && std::fabs(out.face_normal(i).y) < 0.1f);
        }
        CHECK(hi - lo < 0.1f);
        left |= lo < 1e-5f;
        right |= hi > 1 - 1e-5f;
        front |= lo < 0.51f && hi > 0.49f;
      }
      CHECK(left && right && front);
      p.width = 0.9f;
      auto partial = decal::project(p, {target});
      CHECK(partial.size() == 1);
      if (!partial.empty())
        for (Vec3 v : partial[0].mesh.positions) CHECK(v.z >= -1e-5f);
    }
  });

  test("1637 Hidden and degenerate faces, missing UVs and invalid transforms stay safe", [] {
    Mesh m = wall(1);
    m.uvs[0].x = std::numeric_limits<float>::quiet_NaN();
    auto behind = wall(1);
    for (auto &v : behind.positions) v.z -= .1f;
    auto occluded = decal::project({}, {{&m, {}, 1}, {&behind, {}, 2}});
    CHECK(occluded.size() == 1 && occluded[0].id == 1 && occluded[0].host_uv.empty());
    m.uvs.clear();
    m.add_face({0, 0, 1});
    decal::Projector p;
    auto results = decal::project(p, {{&m, {}, 1}, {&m, {}, 1}});
    CHECK(results.size() == 1);
    if (!results.empty()) CHECK(results[0].host_uv.empty());
    m.set_face_hidden(0, true);
    CHECK(decal::project(p, {{&m, {}, 1}}).empty());
    m.set_face_hidden(0, false);
    CHECK(decal::project(p, {{&m, Mat4::scale({1, 0, 1}), 1}}).empty());
    m.positions[0].x = std::numeric_limits<float>::quiet_NaN();
    CHECK(decal::project(p, {{&m, {}, 1}}).empty());
    p.depth = 0;
    CHECK(decal::project(p, {{&m, {}, 1}}).empty());
  });
}
