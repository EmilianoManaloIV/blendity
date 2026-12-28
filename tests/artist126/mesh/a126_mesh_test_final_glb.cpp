// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_test_fixture.h"
#include "../../../src/editor/artist126/mesh/a126_mesh_channels.h"
#include "../../../src/editor/artist126/mesh/a126_mesh_updates.h"
#include "../../../src/scene/export.h"

namespace mesh126 = bl::artist126::mesh;

namespace {

std::string wall_snapshot(const Mesh &m, const std::vector<MaterialPtr> &materials, const std::vector<Vec2> &uv1) {
  const RenderMesh &render = m.render_mesh();
  std::vector<Vec2> baked;
  for (uint32_t c : render.tri_corner) baked.push_back(uv1[c]);
  CHECK(mesh126::valid_baked_uv(m, render, baked));
  ExportItem item;
  item.name = "Checker Wall";
  item.mesh = &m;
  item.materials = materials;
  item.baked_uv = &baked;
  item.link_tangents = mesh126::triangle_tangents;
  ExportOptions o = export_defaults((int)ExportFormat::GLB);
  o.vertex_ids = true;
  return export_gltf({item}, o, true, "", nullptr);
}

}  // namespace

void test_a126_mesh_final_glb() {
  test("Live Link cancel and reconnect produce the same GLB and slot bindings as a clean sync (1178)", [] {
    using mesh126::Event;
    using mesh126::Update;
    const Mesh clean = a126_mesh_tests::checker_wall(true);
    const auto charts = a126_mesh_tests::lightmap_chart();
    const std::vector<MaterialPtr> materials{make_material("Checker", {0.8f, 0.8f, 0.8f}),
                                             make_material("Wall trim", {0.2f, 0.4f, 0.8f})};
    const std::string expected = wall_snapshot(clean, materials, charts);
    CHECK(expected.size() > 20 && expected.compare(0, 4, "glTF") == 0);
    CHECK(expected.find("\"name\":\"Checker\"") != std::string::npos);
    CHECK(expected.find("\"name\":\"Wall trim\"") != std::string::npos);
    CHECK(expected.find("TEXCOORD_1") != std::string::npos);

    Mesh working = a126_mesh_tests::checker_wall(true);
    auto working_charts = charts;
    const Mat4 world;
    mesh126::State sent;
    CHECK(mesh126::update(sent, 17, working, world, Event::Reconnect, &working_charts) == Update::Full);
    working.positions[3].z = 0.5f;
    ++working.deform_version;
    CHECK(mesh126::update(sent, 17, working, world, Event::Edit, &working_charts) == Update::Positions);
    working.uvs[4].x = 0.5f;
    working_charts[4].x = 0.75f;
    std::swap(working.face_material[0], working.face_material[1]);
    working.touch();
    CHECK(mesh126::update(sent, 17, working, world, Event::Edit, &working_charts) == Update::Full);
    CHECK(wall_snapshot(working, materials, working_charts) != expected);

    working.positions[3].z = 1.0f;
    working.uvs[4].x = 0.75f;
    working_charts[4].x = 0.875f;
    std::swap(working.face_material[0], working.face_material[1]);
    working.touch();
    CHECK(mesh126::update(sent, 17, working, world, Event::Cancel, &working_charts) == Update::Full);
    CHECK(wall_snapshot(working, materials, working_charts) == expected);

    CHECK(mesh126::update(sent, 17, working, world, Event::Reconnect, &working_charts) == Update::Full);
    CHECK(wall_snapshot(working, materials, working_charts) == expected);
  });
}
