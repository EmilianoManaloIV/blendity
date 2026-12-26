// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_test_fixture.h"
#include "../../../src/core/json.h"
#include "../../../src/editor/artist126/mesh/a126_mesh_channels.h"
#include "../../../src/scene/export.h"

namespace mesh126 = bl::artist126::mesh;

namespace {

uint32_t word(const std::string &bytes, size_t offset) {
  uint32_t n = 0;
  if (offset + sizeof(n) <= bytes.size()) std::memcpy(&n, bytes.data() + offset, sizeof(n));
  return n;
}

struct Glb {
  const std::string &bytes;
  Json json;
  size_t bin_offset = 0;

  explicit Glb(const std::string &data) : bytes(data) {
    if (word(bytes, 0) != 0x46546C67 || word(bytes, 4) != 2 || word(bytes, 8) != bytes.size() ||
        word(bytes, 16) != 0x4E4F534A) return;
    const size_t end = 20 + size_t(word(bytes, 12));
    if (end + 8 > bytes.size() || word(bytes, end + 4) != 0x004E4942 || word(bytes, end) != bytes.size() - end - 8)
      return;
    JsonParser parser{bytes.data() + 20, bytes.data() + end};
    json = parser.value();
    if (parser.ok) bin_offset = end + 8;
  }

  template<class T> std::vector<T> attribute(const Json &attrs, const char *name, const char *type) const {
    const Json &accessor = json["accessors"][attrs[name].integer()];
    if (!bin_offset || accessor["componentType"].integer() != 5126 || accessor["type"].str != type) return {};
    const Json &view = json["bufferViews"][accessor["bufferView"].integer()];
    const size_t offset = bin_offset + size_t(view["byteOffset"].integer(0)) + size_t(accessor["byteOffset"].integer(0));
    const size_t count = size_t(accessor["count"].integer(0));
    if (offset > bytes.size() || count > (bytes.size() - offset) / sizeof(T)) return {};
    std::vector<T> result(count);
    if (count) std::memcpy(result.data(), bytes.data() + offset, count * sizeof(T));
    return result;
  }
};

std::string baked_glb(const Mesh &m, const std::vector<Vec2> &uv1, bool tangents = true) {
  ExportItem item;
  item.name = "Checker Wall";
  item.mesh = &m;
  item.baked_uv = &uv1;
  if (tangents) item.link_tangents = mesh126::triangle_tangents;
  ExportOptions options = export_defaults((int)ExportFormat::GLB);
  options.vertex_ids = true;  // Live Link deforms address exported split vertices by source index.
  return export_gltf({item}, options, true, "", nullptr);
}

}  // namespace

void test_a126_mesh_glb() {
  test("Live Link GLB keeps checker UVs, independent lightmap UVs, split normals and tangent signs (1174)", [] {
    const Mesh m = a126_mesh_tests::checker_wall(true);
    const auto uv1 = a126_mesh_tests::lightmap_chart();
    const auto &source = m.render_mesh();
    std::vector<Vec2> baked;
    for (uint32_t c : source.tri_corner) baked.push_back(uv1[c]);
    CHECK(mesh126::valid_baked_uv(m, source, baked));
    const std::string bytes = baked_glb(m, baked);
    const Glb glb(bytes);
    const Json &prims = glb.json["meshes"][0]["primitives"];
    CHECK(prims.size() == 2);
    for (size_t f = 0; f < prims.size(); ++f) {
      const Json &prim = prims[f];
      CHECK(prim["extras"]["slot"].integer() == int(f));
      const Json &attrs = prim["attributes"];
      const auto ids = glb.attribute<float>(attrs, "_VERT", "SCALAR");
      const auto positions = glb.attribute<Vec3>(attrs, "POSITION", "VEC3");
      const auto normals = glb.attribute<Vec3>(attrs, "NORMAL", "VEC3");
      const auto tangents = glb.attribute<Vec4>(attrs, "TANGENT", "VEC4");
      const auto uv = glb.attribute<Vec2>(attrs, "TEXCOORD_0", "VEC2");
      const auto chart = glb.attribute<Vec2>(attrs, "TEXCOORD_1", "VEC2");
      const bool all_present = ids.size() == 3 && positions.size() == 3 && normals.size() == 3 &&
                               tangents.size() == 3 && uv.size() == 3 && chart.size() == 3;
      CHECK(all_present);
      if (!all_present || f >= m.face_count()) continue;
      const Vec3 source_normal = m.face_normal(f);
      const Vec3 expected_normal{-source_normal.x, source_normal.y, source_normal.z};
      for (size_t i = 0; i < 3; ++i) {
        size_t c = m.face_offsets[f];
        while (c < m.face_offsets[f + 1] && float(m.corner_verts[c]) != ids[i]) ++c;
        CHECK(c < m.face_offsets[f + 1]);
        if (c >= m.face_offsets[f + 1]) continue;
        const Vec3 p = m.positions[m.corner_verts[c]];
        CHECK_NEAR(length(positions[i] - Vec3(-p.x, p.y, p.z)), 0.0, 0.00001);
        CHECK_NEAR(length(normals[i] - expected_normal), 0.0, 0.00001);
        CHECK_NEAR(uv[i].x, m.uvs[c].x, 0.00001);
        CHECK_NEAR(uv[i].y, 1.0 - m.uvs[c].y, 0.00001);
        CHECK_NEAR(chart[i].x, uv1[c].x, 0.00001);
        CHECK_NEAR(chart[i].y, 1.0 - uv1[c].y, 0.00001);
        CHECK_NEAR(length(tangents[i].xyz()), 1.0, 0.00001);
        CHECK_NEAR(dot(normals[i], tangents[i].xyz()), 0.0, 0.00001);
        // The X mirror and the V flip each reverse tangent handedness once.
        CHECK(tangents[i].w == (f == 0 ? 1.0f : -1.0f));
      }
    }

    const std::string ordinary = baked_glb(m, baked, false);
    const Glb without_callback(ordinary);
    CHECK(without_callback.json["meshes"][0]["primitives"][0]["attributes"]["TANGENT"].type == Json::Null);
  });

  test("Live Link GLB keeps a continuous tangent frame across a coplanar material boundary (1174)", [] {
    Mesh m = a126_mesh_tests::checker_wall();
    m.set_seam(1, 2, false);
    m.uvs[3] = {1, 0};
    m.uvs[4] = {1, 2};
    m.uvs[5] = {0, 1};
    // The UV gradients of the two triangles differ, but their normals and shared edge UVs agree.
    const auto &source = m.render_mesh();
    const auto uv1 = a126_mesh_tests::lightmap_chart();
    std::vector<Vec2> baked;
    for (uint32_t c : source.tri_corner) baked.push_back(uv1[c]);
    const std::string bytes = baked_glb(m, baked);
    const Glb glb(bytes);
    const Json &prims = glb.json["meshes"][0]["primitives"];
    CHECK(prims.size() == 2);
    const Json &left = prims[0]["attributes"];
    const Json &right = prims[1]["attributes"];
    const auto left_ids = glb.attribute<float>(left, "_VERT", "SCALAR");
    const auto right_ids = glb.attribute<float>(right, "_VERT", "SCALAR");
    const auto left_tangents = glb.attribute<Vec4>(left, "TANGENT", "VEC4");
    const auto right_tangents = glb.attribute<Vec4>(right, "TANGENT", "VEC4");
    CHECK(left_tangents.size() == 3 && right_tangents.size() == 3);
    if (left_tangents.size() != left_ids.size() || right_tangents.size() != right_ids.size()) return;
    for (float shared : {1.0f, 2.0f}) {
      const auto left_corner = std::find(left_ids.begin(), left_ids.end(), shared);
      const auto right_corner = std::find(right_ids.begin(), right_ids.end(), shared);
      CHECK(left_corner != left_ids.end() && right_corner != right_ids.end());
      if (left_corner == left_ids.end() || right_corner == right_ids.end()) continue;
      const Vec4 a = left_tangents[size_t(left_corner - left_ids.begin())];
      const Vec4 b = right_tangents[size_t(right_corner - right_ids.begin())];
      CHECK_NEAR(length(a.xyz() - b.xyz()), 0.0, 0.00001);
      CHECK(a.w == b.w);
      CHECK(std::fabs(a.y) > 0.02f);
    }
  });

  test("Live Link GLB preserves a bake split where two triangles reuse a polygon corner (1174)", [] {
    Mesh m;
    m.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    m.add_face({0, 1, 2, 3});
    m.uvs = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const auto &source = m.render_mesh();
    const std::vector<Vec2> baked = a126_mesh_tests::lightmap_chart();
    CHECK(mesh126::valid_baked_uv(m, source, baked));
    const std::string bytes = baked_glb(m, baked);
    const Glb glb(bytes);
    const Json &attrs = glb.json["meshes"][0]["primitives"][0]["attributes"];
    const auto ids = glb.attribute<float>(attrs, "_VERT", "SCALAR");
    const auto chart = glb.attribute<Vec2>(attrs, "TEXCOORD_1", "VEC2");
    CHECK(ids.size() == 6 && chart.size() == 6);
    if (ids.size() != baked.size() || chart.size() != baked.size() || source.tri_corner.size() != baked.size())
      return;
    for (size_t i = 0; i < baked.size(); ++i) {
      const float src_id = float(m.corner_verts[source.tri_corner[i]]);
      CHECK(std::any_of(chart.begin(), chart.end(), [&](const Vec2 &uv) {
        const size_t row = size_t(&uv - chart.data());
        return ids[row] == src_id && uv.x == baked[i].x && uv.y == 1.0f - baked[i].y;
      }));
    }
  });
}
