// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/blockout_object.h"
#include "../src/scene/blockout_union.h"
#include "../src/scene/raycast.h"

namespace {

GameObject *union_box(Scene &scene, const char *name, Vec3 position) {
  GameObject *root = scene.create(name);
  root->set_local_position(position);
  root->add<Blockout>();
  scene.create("Solid", root)->add<BlockoutPiece>()->size = Vec3(2);
  return root;
}

}  // namespace

void tests_blockout_union() {
  test("blockout union: an intersecting mirrored box adds only its outside volume and keeps both materials and backups", [] {
    Editor ed;
    ed.init_headless(900, 600);
    Scene &scene = ed.scene();
    GameObject *a = union_box(scene, "Left", {8, 3, 0});
    GameObject *b = union_box(scene, "Right", {9, 3, 0});
    ed.command("blockout wait");
    b->set_local_scale({-1, 1, 1});
    auto left = make_material("Left", {1, 0, 0}), right = make_material("Right", {0, 1, 0});
    a->mesh_renderer()->materials = {left};
    b->mesh_renderer()->materials = {right};
    const auto ma = a->mesh_filter()->mesh, mb = b->mesh_filter()->mesh;
    const size_t before = scene.object_count();
    std::string error;
    auto job = blockout_union_prepare(scene, {a->id, b->id}, error);
    if (!meshops::boolean_available()) {
      CHECK(!job && error.find("Manifold") != std::string::npos);
      CHECK(a->active && b->active && scene.object_count() == before);
      return;
    }
    CHECK(job && blockout_union_build(*job, error));
    if (!job) return;
    CHECK(a->active && b->active && scene.object_count() == before);
    GameObject *out = blockout_union_apply(scene, *job, "Combined", error);
    CHECK(out && error.empty() && scene.object_count() == before + 1);
    if (!out) return;
    CHECK(!a->active && !b->active && a->children.front()->active && b->children.front()->active);
    CHECK(a->mesh_filter()->mesh == ma && b->mesh_filter()->mesh == mb);
    CHECK_NEAR(signed_volume(*ma), 8, 1e-4);
    CHECK_NEAR(signed_volume(*mb), 8, 1e-4);
    CHECK_NEAR(out->world_position().x, 8, 1e-5);
    const Mesh &m = *out->mesh_filter()->mesh;
    CHECK(structurally_valid(m) && closed_manifold(m) && normals_outward(m, {0.5f, 0, 0}) && m.has_uvs());
    CHECK_NEAR(signed_volume(m), 12, 1e-4);
    const size_t l = face_facing(m, {-1, 0, 0}), r = face_facing(m, {1, 0, 0});
    CHECK(l < m.face_count() && out->mesh_renderer()->material(m.material_of(l)) == left);
    CHECK(r < m.face_count() && out->mesh_renderer()->material(m.material_of(r)) == right);
    CHECK(!blockout_union_apply(scene, *job, "Again", error) && scene.object_count() == before + 1);
    CHECK(!blockout_union_prepare(scene, {a->id, b->id}, error));
  });

  test("blockout union: the cut through a wall stays clear beside the overlap", [] {
    if (!meshops::boolean_available()) return;
    Editor ed;
    ed.init_headless(900, 600);
    Scene &scene = ed.scene();
    GameObject *a = union_box(scene, "Wall", {0, 0, 0});
    BlockoutPiece *cut = scene.create("Opening", a)->add<BlockoutPiece>();
    cut->size = {1, 1, 4};
    cut->operation = 1;
    GameObject *b = union_box(scene, "Extension", {1.75f, 0, 0});
    ed.command("blockout wait");
    std::string error;
    auto job = blockout_union_prepare(scene, {a->id, b->id}, error);
    CHECK(job && blockout_union_build(*job, error));
    if (!job) return;
    auto *out = blockout_union_apply(scene, *job, "Wall", error);
    CHECK(out);
    if (!out) return;
    const Mesh &mesh = *out->mesh_filter()->mesh;
    CHECK(closed_manifold(mesh) && structurally_valid(mesh));
    CHECK_NEAR(signed_volume(mesh), 13, 1e-4);
    SceneHit hit;
    auto skip = [out](const GameObject &g) { return &g != out; };
    CHECK(!scene_raycast(scene, {0, 0, -3}, {0, 0, 1}, 6, hit, skip));
    CHECK(scene_raycast(scene, {-0.75f, 0, -3}, {0, 0, 1}, 6, hit, skip));
  });

  test("blockout union: refusing an external mesh piece keeps its source hidden", [] {
    if (!meshops::boolean_available()) return;
    Editor ed;
    ed.init_headless(900, 600);
    Scene &scene = ed.scene();
    GameObject *a = union_box(scene, "Left", {0, 0, 0});
    GameObject *b = union_box(scene, "Right", {1, 0, 0});
    GameObject *source = scene.create("Union source");
    source->add<MeshFilter>()->mesh = primitives::cube(2);
    source->add<MeshRenderer>();
    auto *piece = a->children.front()->get<BlockoutPiece>();
    piece->shape = (int)blockout::Shape::Mesh;
    piece->mesh_object = source->name;
    ed.command("blockout wait");
    CHECK(blockout_uses_as_piece(*source));
    std::string error;
    CHECK(!blockout_union_prepare(scene, {a->id, b->id}, error));
    CHECK(a->active && b->active && source->active && blockout_uses_as_piece(*source));
  });

  test("blockout union: a changed piece, stale selection or invalid final operand leaves every original active", [] {
    Editor ed;
    ed.init_headless(900, 600);
    Scene &scene = ed.scene();
    GameObject *a = union_box(scene, "Left", {0, 0, 0});
    GameObject *b = union_box(scene, "Middle", {1, 0, 0});
    GameObject *c = union_box(scene, "Right", {2, 0, 0});
    ed.command("blockout wait");
    const size_t before = scene.object_count();
    std::string error;
    CHECK(!blockout_union_prepare(scene, {a->id, UINT64_MAX}, error) && !error.empty());
    if (!meshops::boolean_available()) return;
    auto job = blockout_union_prepare(scene, {a->id, b->id}, error);
    CHECK(job && blockout_union_build(*job, error));
    if (!job) return;
    auto *piece = b->children.front()->get<BlockoutPiece>();
    piece->size.x = 3;
    CHECK(!blockout_union_apply(scene, *job, "Stale", error) && !error.empty());
    piece->size.x = 2;
    // Simulate malformed landed geometry at the solver boundary, without editing shared mesh data.
    MeshPtr inside_out = primitives::cube(), nonfinite = primitives::cube();
    meshops::flip_normals(*inside_out);
    nonfinite->positions[0].x = kNaN;
    for (MeshPtr bad : {primitives::quad(), inside_out, nonfinite}) {
      c->mesh_filter()->mesh = bad;
      auto &state = c->get<Blockout>()->state;
      state.faces_mesh = bad.get();
      state.faces_version = bad->version;
      auto invalid = blockout_union_prepare(scene, {a->id, b->id, c->id}, error);
      CHECK(invalid && !blockout_union_build(*invalid, error) && !error.empty());
      CHECK(invalid && !blockout_union_apply(scene, *invalid, "Invalid", error));
      CHECK(scene.object_count() == before && a->active && b->active && c->active);
    }
  });

  test("blockout union: moving or replacing a finish during the job discards the result atomically", [] {
    if (!meshops::boolean_available()) return;
    Editor ed;
    ed.init_headless(900, 600);
    Scene &scene = ed.scene();
    auto *a = union_box(scene, "Left", {}), *b = union_box(scene, "Right", {1, 0, 0});
    ed.command("blockout wait");
    const auto count = scene.object_count();
    std::string error;
    for (bool replace : {false, true}) {
      auto job = blockout_union_prepare(scene, {a->id, b->id}, error);
      CHECK(job && blockout_union_build(*job, error));
      if (!job) return;
      if (replace) b->mesh_renderer()->materials = {make_material("Changed", {0, 0, 1})};
      else b->set_local_position({1.5f, 0, 0});
      CHECK(!blockout_union_apply(scene, *job, "Stale", error) && !error.empty());
      CHECK(scene.object_count() == count && a->active && b->active);
    }
  });
}
