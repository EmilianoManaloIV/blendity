// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_test_fixture.h"
#include "../../../src/editor/artist126/mesh/a126_mesh_identity.h"

namespace mesh126 = bl::artist126::mesh;

void test_a126_mesh_identity() {
  test("Live Link mesh identity separates shared instances and copy-on-write edits (1172)", [] {
    MeshPtr left = std::make_shared<Mesh>(a126_mesh_tests::checker_wall());
    const MeshPtr sibling = left;
    const Mat4 world;
    const auto left_before = mesh126::revision_of(41, *left, world);
    const auto sibling_before = mesh126::revision_of(42, *sibling, world);
    CHECK(left_before.mesh == sibling_before.mesh);
    CHECK(!mesh126::same_revision(left_before, sibling_before));

    const Vec3 original = sibling->positions[0];
    mesh_make_mutable(left)->positions[0].z = 0.75f;
    const auto left_after = mesh126::revision_of(41, *left, world);
    const auto sibling_after = mesh126::revision_of(42, *sibling, world);
    CHECK(left_after.object == left_before.object);
    CHECK(left_after.mesh != left_before.mesh);
    CHECK(!mesh126::same_revision(left_before, left_after));
    CHECK(mesh126::same_revision(sibling_before, sibling_after));
    CHECK(sibling->positions[0] == original);
    CHECK_NEAR(left->positions[0].z, 0.75, 0.00001);

    // Restoring the source after a canceled edit also restores its revision.
    left = sibling;
    CHECK(mesh126::same_revision(left_before, mesh126::revision_of(41, *left, world)));
  });

  test("Live Link mesh identity tracks evaluated modifier results and transform handedness (1172)", [] {
    const Mesh base = a126_mesh_tests::checker_wall();
    Mesh evaluated = base;
    meshops::mirror(evaluated, true, false, false, 0.0f);
    CHECK(evaluated.face_count() == 2 * base.face_count());
    CHECK(base.face_count() == 2);
    const Mat4 world;
    const auto initial = mesh126::revision_of(41, base, world);
    const auto mirrored_materialization = mesh126::revision_of(41, evaluated, world);
    CHECK(mirrored_materialization.object == initial.object);
    CHECK(!mesh126::same_revision(initial, mirrored_materialization));

    const Mat4 reflected = Mat4::scale({-2, 3, 4});
    CHECK(mesh126::parity_of(world) == mesh126::Parity::Regular);
    CHECK(mesh126::parity_of(reflected) == mesh126::Parity::Mirrored);
    CHECK(mesh126::parity_of(Mat4::scale({-2, -3, 4})) == mesh126::Parity::Regular);
    CHECK(mesh126::parity_of(Mat4::scale({0, 3, 4})) == mesh126::Parity::Singular);
    CHECK(mesh126::parity_of(Mat4::scale({-1e-25f, 1e-25f, 1e-25f})) == mesh126::Parity::Mirrored);
    CHECK(mesh126::parity_of(Mat4::scale({1e25f, 1e25f, 1e25f})) == mesh126::Parity::Regular);
    CHECK(!mesh126::same_revision(initial, mesh126::revision_of(41, base, reflected)));
    Mat4 bad = world;
    bad.at(0, 3) = kNaN;
    CHECK(mesh126::parity_of(bad) == mesh126::Parity::Invalid);
  });
}
