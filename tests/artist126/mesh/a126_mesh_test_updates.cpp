// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_test_fixture.h"
#include "../../../src/editor/artist126/mesh/a126_mesh_updates.h"

namespace mesh126 = bl::artist126::mesh;
using mesh126::Event;
using mesh126::Update;

namespace {

Mesh concave_wall() {
  Mesh m;
  m.positions = {{0, 0, 0}, {3, 0, 0}, {3, 2, 0}, {1, 1, 0}, {0, 2, 0}, {1.5f, -0.5f, 0}};
  m.add_face({0, 1, 2, 3, 4});
  m.add_face({0, 5, 1});
  m.face_material = {1, 0};
  m.uvs = {{0, 0}, {1, 0}, {1, 1}, {0.25f, 0.5f}, {0, 1}, {0.2f, 0.2f}, {0.5f, 0}, {0.8f, 0.2f}};
  return m;
}

}  // namespace

void test_a126_mesh_updates() {
  test("Live Link sends complete release, cancel, undo, redo and reconnect even after an idle revision (1178)", [] {
    const Mesh m = a126_mesh_tests::checker_wall();
    const auto uv1 = a126_mesh_tests::lightmap_chart();
    const Mat4 world;
    mesh126::State sent, sibling;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit, &uv1) == Update::Full);
    CHECK(mesh126::update(sibling, 18, m, world, Event::Edit, &uv1) == Update::Full);

    for (Event event : {Event::Release, Event::Cancel, Event::Undo, Event::Redo, Event::Reconnect}) {
      CHECK(mesh126::matches_revision(sent, 17, m, world));
      CHECK(mesh126::update(sent, 17, m, world, event, &uv1) == Update::Full);
      CHECK(mesh126::update(sent, 17, m, world, Event::Edit, &uv1) == Update::None);
      CHECK(mesh126::update(sibling, 18, m, world, Event::Edit, &uv1) == Update::None);
    }
  });

  test("Live Link cancel restores an n-gon and its UV and material assignments to the clean snapshot (1178)", [] {
    Mesh m = concave_wall();
    const Mesh clean = concave_wall();
    const Mat4 world;
    const auto clean_triangles = clean.tessellation();
    CHECK(clean_triangles.size() == 16);  // Three wall triangles and one trim triangle, each with its face.
    auto uv1 = a126_mesh_tests::lightmap_chart();
    uv1.insert(uv1.end(), {{0.75f, 0.125f}, {0.875f, 0.25f}});
    mesh126::State sent;
    CHECK(mesh126::update(sent, 17, m, world, Event::Reconnect, &uv1) == Update::Full);

    m.positions[3].y = 2.5f;
    ++m.deform_version;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit, &uv1) == Update::Positions);
    CHECK(m.tessellation() != clean_triangles);

    // A recalculation also changes the preview's checker corner and material assignment.
    m.uvs[3] = {0.75f, 0.75f};
    m.face_material[0] = 0;
    m.touch();
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit, &uv1) == Update::Full);

    m.positions[3] = {1, 1, 0};
    m.uvs[3] = {0.25f, 0.5f};
    m.face_material[0] = 1;
    m.touch();
    CHECK(mesh126::update(sent, 17, m, world, Event::Cancel, &uv1) == Update::Full);
    CHECK(m.tessellation() == clean_triangles);
    CHECK(m.positions == clean.positions);
    CHECK(m.corner_verts == clean.corner_verts);
    CHECK(m.face_material == clean.face_material);
    for (size_t i = 0; i < m.uvs.size(); ++i) {
      CHECK(m.uvs[i].x == clean.uvs[i].x);
      CHECK(m.uvs[i].y == clean.uvs[i].y);
    }
    CHECK(mesh126::update(sent, 17, m, world, Event::Reconnect, &uv1) == Update::Full);
  });

  test("Live Link replaces a mesh when its independent lightmap channel changes (1178)", [] {
    const Mesh m = a126_mesh_tests::checker_wall();
    const Mat4 world;
    auto uv1 = a126_mesh_tests::lightmap_chart();
    mesh126::State sent;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit, &uv1) == Update::Full);
    auto invalid = uv1;
    invalid[1].y = kInf;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit, &invalid) == Update::Invalid);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit, &uv1) == Update::None);
    uv1[3].y -= 0.125f;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit, &uv1) == Update::Full);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::None);
  });

  test("Live Link can retry a failed final without losing the last accepted preview (1178)", [] {
    Mesh m = a126_mesh_tests::checker_wall();
    const Mat4 world;
    mesh126::State sent;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
    m.positions[3].z = 0.5f;
    ++m.deform_version;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Positions);

    Mat4 invalid = world;
    invalid.at(1, 1) = kNaN;
    CHECK(mesh126::update(sent, 17, m, invalid, Event::Release) == Update::Invalid);
    CHECK(mesh126::matches_revision(sent, 17, m, world));
    CHECK(mesh126::update(sent, 17, m, world, Event::Release) == Update::Full);

    mesh126::invalidate(sent);
    CHECK(!mesh126::matches_revision(sent, 17, m, world));
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
  });
}
