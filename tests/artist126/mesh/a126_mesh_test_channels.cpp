// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_test_fixture.h"
#include "../../../src/editor/artist126/mesh/a126_mesh_channels.h"

namespace mesh126 = bl::artist126::mesh;

void test_a126_mesh_channels() {
  test("Live Link keeps opposite tangent handedness across a mirrored checker seam (1174)", [] {
    Mesh m = a126_mesh_tests::checker_wall(true);
    const std::vector<uint32_t> corners{0, 1, 2, 3, 4, 5};
    const std::vector<Vec3> split{
        m.face_normal(0), m.face_normal(0), m.face_normal(0), m.face_normal(1), m.face_normal(1), m.face_normal(1)};
    CHECK(m.corner_verts[1] == m.corner_verts[3]);
    CHECK(dot(split[1], split[3]) < 0.9f);
    const auto tangents = mesh126::triangle_tangents(m, split, corners);
    CHECK(tangents.size() == corners.size());
    if (tangents.size() != corners.size()) return;
    for (size_t i = 0; i < corners.size(); ++i) {
      const Vec4 tangent = tangents[i];
      CHECK_NEAR(length(tangent.xyz()), 1.0, 0.00001);
      CHECK_NEAR(dot(split[i], tangent.xyz()), 0.0, 0.00001);
      CHECK(tangent.w == (i < 3 ? 1.0f : -1.0f));
      CHECK(i < 3 ? tangent.x > 0.99f : tangent.x < -0.8f);
    }

    auto wrong = corners;
    wrong[2] = uint32_t(m.corner_count());
    CHECK(mesh126::triangle_tangents(m, split, wrong).empty());
    m.uvs[1].y = kNaN;
    CHECK(mesh126::triangle_tangents(m, split, corners).empty());
  });

  test("Live Link preserves a valid tangent frame when a triangle's checker UVs collapse (1174)", [] {
    Mesh m;
    m.positions = {{0, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    m.add_face({0, 1, 2});
    m.uvs.assign(3, Vec2(0.25f, 0.5f));
    const std::vector<uint32_t> corners{0, 1, 2};
    for (float sign : {1.0f, -1.0f}) {
      const Vec3 normal{sign, 0, 0};
      const std::vector<Vec3> normals(3, normal);
      const auto tangents = mesh126::triangle_tangents(m, normals, corners);
      CHECK(tangents.size() == corners.size());
      for (Vec4 tangent : tangents) {
        CHECK(finite_bits(tangent.x) && finite_bits(tangent.y) && finite_bits(tangent.z));
        CHECK_NEAR(length(tangent.xyz()), 1.0, 0.00001);
        CHECK_NEAR(dot(normal, tangent.xyz()), 0.0, 0.00001);
        CHECK(tangent.w == 1.0f || tangent.w == -1.0f);
      }
    }
  });

  test("Live Link keeps independent lightmap UVs and rejects broken channels (1174)", [] {
    Mesh m = a126_mesh_tests::checker_wall();
    auto uv1 = a126_mesh_tests::lightmap_chart();
    for (size_t i = 0; i < uv1.size(); ++i)
      CHECK(uv1[i].x != m.uvs[i].x || uv1[i].y != m.uvs[i].y);
    CHECK(mesh126::valid_corner_uv(m, &uv1));
    auto invalid = uv1;
    invalid.pop_back();
    CHECK(!mesh126::valid_corner_uv(m, &invalid));
    invalid = uv1;
    invalid[1].y = kInf;
    CHECK(!mesh126::valid_corner_uv(m, &invalid));
    CHECK(mesh126::valid_corner_uv(m, &uv1));

    m.uvs.pop_back();
    CHECK(!mesh126::valid_corner_uv(m, &uv1));
    m.uvs.clear();
    CHECK(mesh126::valid_corner_uv(m, &uv1));
  });

  test("Live Link validates baked lightmap corners without welding repeated polygon addresses (1174)", [] {
    Mesh m;
    m.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {2, 1, 0}};
    m.add_face({0, 1, 2, 3});
    m.add_face({1, 4, 2});
    RenderMesh rm;
    rm.tri_corner = {0, 1, 2, 0, 2, 3, 4, 5, 6};
    rm.tri_face = {0, 0, 1};
    auto uv1 = a126_mesh_tests::lightmap_chart();
    uv1.insert(uv1.end(), {{0.125f, 0.625f}, {0.375f, 0.625f}, {0.125f, 0.875f}});
    CHECK(rm.tri_corner[0] == rm.tri_corner[3] && uv1[0].x != uv1[3].x);
    CHECK(mesh126::valid_baked_uv(m, rm, uv1));

    RenderMesh wrong = rm;
    wrong.tri_corner[3] = 4;  // in range globally, but outside triangle 1's polygon
    CHECK(!mesh126::valid_baked_uv(m, wrong, uv1));
    wrong = rm;
    wrong.tri_face[2] = uint32_t(m.face_count());
    CHECK(!mesh126::valid_baked_uv(m, wrong, uv1));
    uv1[0].x = kNaN;
    CHECK(!mesh126::valid_baked_uv(m, rm, uv1));
  });
}
