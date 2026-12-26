// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_test_fixture.h"
#include "../../../src/editor/artist126/mesh/a126_mesh_changes.h"

namespace mesh126 = bl::artist126::mesh;

void test_a126_mesh_layout() {
  test("Live Link recognizes position-only edits and detects equal-size layout changes (1173)", [] {
    const Mesh wall = a126_mesh_tests::checker_wall();
    mesh126::Layout sent;
    sent.capture(wall);
    Mesh m = wall;
    m.positions[0].z = 0.25f;
    CHECK(sent.matches(m));

    m.corner_verts = {0, 1, 3, 0, 3, 2};
    CHECK(!sent.matches(m));
    m = wall;
    m.seams[0] = Mesh::edge_key(0, 3);
    CHECK(!sent.matches(m));
    m = wall;
    std::swap(m.face_material[0], m.face_material[1]);
    CHECK(!sent.matches(m));
    m = wall;
    m.uvs[0].x = 0.125f;
    CHECK(!sent.matches(m));
    CHECK(sent.matches(wall));
    CHECK(sent.matches(a126_mesh_tests::checker_wall()));
  });

  test("Live Link validates corner addresses and leaves usable meshes eligible (1173)", [] {
    const Mesh wall = a126_mesh_tests::checker_wall();
    CHECK(mesh126::valid_geometry(wall));
    CHECK(mesh126::valid_geometry(Mesh{}));
    Mesh zero_area = wall;
    zero_area.positions[0] = zero_area.positions[1];
    CHECK(mesh126::valid_geometry(zero_area));

    Mesh invalid = wall;
    invalid.face_offsets[1] = 2;
    CHECK(!mesh126::valid_geometry(invalid));
    invalid = wall;
    invalid.corner_verts[0] = uint32_t(invalid.vert_count());
    CHECK(!mesh126::valid_geometry(invalid));
    invalid = wall;
    invalid.positions[0].x = kNaN;
    CHECK(!mesh126::valid_geometry(invalid));
    invalid = wall;
    invalid.face_material[0] = -1;
    CHECK(!mesh126::valid_geometry(invalid));
    CHECK(mesh126::valid_geometry(wall));
  });
}
