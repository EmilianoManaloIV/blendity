// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_test_fixture.h"
#include "../../../src/editor/artist126/mesh/a126_mesh_updates.h"

namespace mesh126 = bl::artist126::mesh;
using mesh126::Event;
using mesh126::Update;

void test_a126_mesh_changes() {
  test("Live Link sends positions while indexed geometry and its shading layout stay stable (1173)", [] {
    Mesh m = a126_mesh_tests::checker_wall();
    const Mat4 world;
    mesh126::State sent;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::None);
    m.positions[3].z = 0.25f;
    ++m.deform_version;
    CHECK(!mesh126::matches_revision(sent, 17, m, world));
    Mesh detached = m;  // A copy-on-write edit retains the established wire topology token.
    detached.positions[3].z = 0.5f;
    ++detached.deform_version;
    CHECK(mesh126::update(sent, 17, detached, world, Event::Edit) == Update::Positions);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Positions);
    CHECK(mesh126::matches_revision(sent, 17, m, world));
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::None);

    const Mat4 reflected = Mat4::scale({-1, 1, 1});
    CHECK(mesh126::update(sent, 17, m, reflected, Event::Edit) == Update::Full);
    CHECK(mesh126::update(sent, 18, m, reflected, Event::Edit) == Update::Full);
  });

  test("Live Link replaces faces, seams and material slots even when array sizes stay the same (1173)", [] {
    Mesh m = a126_mesh_tests::checker_wall();
    const Mat4 world;
    mesh126::State sent;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);

    // Swap the diagonal of the two triangles. All vertex, face and corner counts agree.
    m.corner_verts = {0, 1, 3, 0, 3, 2};
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
    m.seams[0] = Mesh::edge_key(0, 3);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
    std::swap(m.face_material[0], m.face_material[1]);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
    m.uvs[0].x = 0.125f;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::None);

    Mesh clean = a126_mesh_tests::checker_wall();
    clean.corner_verts = {0, 1, 3, 0, 3, 2};
    clean.seams = {Mesh::edge_key(0, 3)};
    clean.face_material = {1, 0};
    clean.uvs[0] = {0.125f, 0};
    // An independently-built mesh has a new wire topology token even with identical arrays.
    CHECK(mesh126::update(sent, 17, clean, world, Event::Edit) == Update::Full);
    CHECK(mesh126::update(sent, 17, clean, world, Event::Edit) == Update::None);
  });

  test("Live Link keeps the last good mesh when preview geometry is invalid (1173)", [] {
    Mesh m = a126_mesh_tests::checker_wall();
    const Mat4 world;
    mesh126::State sent;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Full);

    Mesh invalid = m;
    invalid.corner_verts[0] = uint32_t(invalid.vert_count());
    CHECK(mesh126::update(sent, 17, invalid, world, Event::Edit) == Update::Invalid);
    invalid = m;
    invalid.face_offsets[1] = 2;
    CHECK(mesh126::update(sent, 17, invalid, world, Event::Edit) == Update::Invalid);
    invalid = m;
    invalid.positions[0].x = kNaN;
    CHECK(mesh126::update(sent, 17, invalid, world, Event::Edit) == Update::Invalid);
    invalid = m;
    invalid.face_material[0] = -1;
    CHECK(mesh126::update(sent, 17, invalid, world, Event::Edit) == Update::Invalid);
    CHECK(mesh126::matches_revision(sent, 17, m, world));
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::None);

    m.positions[0].x += 0.25f;
    ++m.deform_version;
    CHECK(mesh126::update(sent, 17, m, world, Event::Edit) == Update::Positions);
  });
}
