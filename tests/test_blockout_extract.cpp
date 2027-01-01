// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/blockout_extract.h"
#include "../src/scene/blockout_pair.h"
#include "../src/scene/raycast.h"

namespace {
struct OpeningFixture {
  Scene scene;
  GameObject *owner = scene.create("Room");
  GameObject *wall = scene.create("Wall", owner);
  GameObject *door = scene.create("Door", owner);
  std::vector<std::string> details;
  std::string error;

  OpeningFixture() {
    owner->add<Blockout>()->cell = 0.1f;
    owner->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
    owner->add<MeshRenderer>();
    wall->add<BlockoutPiece>()->size = Vec3(4, 3, 0.4f);
    auto *bp = door->add<BlockoutPiece>();
    bp->opening = 1;
    bp->depth = 1;
    door->set_local_position(Vec3(0, -1.5f, 0));
  }
  bool wall_at(float x) {
    SceneHit hit;
    return scene_raycast(scene, Vec3(x, -0.4f, -3), Vec3(0, 0, 1), 6, hit,
                         [&](const GameObject &g) { return &g != owner; });
  }
  GameObject *convert(bool live) {
    return extract_blockout_pieces(scene, {door->id, door->id}, false, live, details, error);
  }
};

uint64_t cut_key(GameObject &host, uint64_t expected) {
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(host, pieces, settings, &notes);
  CHECK(notes.refused.empty());
  if (expected) CHECK(notes.sources.size() == 1 && notes.sources[0] == expected);
  else CHECK(notes.sources.empty());
  for (const auto &p : pieces)
    if (p.op == blockout::Op::Subtract && p.shape == blockout::Shape::Mesh && p.mesh) return p.mesh_key;
  return 0;
}
}  // namespace

void tests_blockout_extract() {
  test("A selected wall and doorway stay open as a finished surface", [] {
    OpeningFixture f;
    auto *other = f.scene.create("Other",f.owner);
    other->add<BlockoutPiece>();
    other->set_local_position({8,0,0});
    auto *mesh = extract_blockout_pieces(f.scene,{f.wall->id,f.door->id},true,true,f.details,f.error);
    CHECK(mesh && f.door->active_in_hierarchy());
    if (!mesh) return;
    auto blocked = [&](float x) {
      SceneHit hit;
      return scene_raycast(f.scene,{x,-.4f,-3},{0,0,1},6,hit,[](const GameObject &){return false;});
    };
    CHECK(!blocked(0) && blocked(1.75f));
  });
  test("Blockout: Legacy conversion asks for review before hiding independent children", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("blockout new");
    ed.command("blockout wait");
    auto *part = ed.selected_object();
    auto *root = part ? blockout_of_piece(*part) : nullptr;
    CHECK(root);
    if (!root) return;
    auto *lamp = ed.scene().create("Desk Light", root);
    lamp->add<Light>();
    ed.command("blockout convert");
    CHECK(root->active && !root->blockout_peer && lamp->active_in_hierarchy());
  });
  test("Blockout: Keep cutting follows a renamed, edited mesh across switching and reopening", [] {
    OpeningFixture f;
    auto *mesh = f.convert(true);
    CHECK(mesh && f.error.empty());
    if (!mesh) return;
    CHECK(f.wall->active && !f.door->active);
    CHECK(blockout_pair::resolve(f.scene, *f.door).mesh == mesh);
    const auto key = cut_key(*f.owner, mesh->id);
    CHECK(key != 0);
    CHECK(!f.wall_at(0.03f) && f.wall_at(0.7f));
    mesh->name = "Wider passage";
    auto &edited = mesh_make_mutable(mesh->mesh_filter()->mesh);
    for (auto &p : edited->positions) p.x *= 2.2f;
    edited->touch();
    const auto edited_key = cut_key(*f.owner, mesh->id);
    CHECK(edited_key && key != edited_key);
    CHECK(rebuild_blockout_preview(*f.owner, f.error));
    CHECK(!f.wall_at(0.7f) && f.wall_at(1.5f));
    CHECK(blockout_pair::show(f.scene, *mesh, true));
    CHECK(!mesh->active && f.door->active && f.door->get<BlockoutPiece>()->enabled);
    CHECK(!cut_key(*f.owner, 0));
    CHECK(blockout_pair::show(f.scene, *f.door, false));
    CHECK(cut_key(*f.owner, mesh->id) == edited_key);
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(f.scene, true), reopened, f.error));
    auto *host = reopened.find(f.owner->id);
    auto *source = reopened.find(f.door->id);
    CHECK(host && source);
    if (!host || !source) return;
    CHECK(blockout_pair::resolve(reopened, *source).mesh == reopened.find(mesh->id));
    CHECK(cut_key(*host, mesh->id));
    reopened.destroy(source);
    CHECK(reopened.find(mesh->id) && !reopened.find(mesh->id)->blockout_peer);
    CHECK(cut_key(*host, mesh->id));
  });
  test("Blockout: Independent solid closes the opening and keeps one collider active", [] {
    OpeningFixture f;
    f.door->add<ColliderComponent>();
    auto *mesh = f.convert(false);
    CHECK(mesh && f.error.empty());
    if (!mesh) return;
    CHECK(mesh->children.empty() && mesh->get<ColliderComponent>());
    CHECK(mesh->mesh_filter()->mesh->face_count() > 0);
    CHECK(!f.door->active && mesh->active && !cut_key(*f.owner, 0));
    CHECK(f.owner->mesh_filter()->mesh->face_count() > 0);
    CHECK(f.wall_at(0.03f));
    CHECK(blockout_pair::show(f.scene, *mesh, true));
    CHECK(f.door->active && !mesh->active && f.wall->active);
  });
  test("Blockout: Switching a linked piece leaves attached lights and siblings in place", [] {
    OpeningFixture f;
    auto *light = f.scene.create("Lamp", f.door);
    light->add<Light>();
    auto *leaf = f.scene.create("Door leaf", f.door);
    leaf->add<BlockoutLeaf>()->made_by = std::to_string(f.door->id);
    auto *mesh = f.convert(false);
    CHECK(mesh && f.error.empty());
    if (!mesh) return;
    CHECK(light->active_in_hierarchy() && !leaf->active && !f.door->get<BlockoutPiece>()->enabled);
    CHECK(blockout_pair::show(f.scene, *mesh, true));
    CHECK(light->active_in_hierarchy() && leaf->active && !mesh->active && f.door->get<BlockoutPiece>()->enabled);
    CHECK(blockout_pair::show(f.scene, *mesh, false));
    CHECK(light->active_in_hierarchy() && mesh->active && f.wall->active);
  });
  test("Blockout: Finished doorway includes its wall and leaves a separate piece visible", [] {
    OpeningFixture f;
    auto *other = f.scene.create("Column", f.owner);
    other->add<BlockoutPiece>();
    other->set_local_position(Vec3(10, 0, 0));
    auto *mesh = extract_blockout_pieces(f.scene, {f.door->id}, true, false, f.details, f.error);
    CHECK(mesh && f.error.empty());
    if (!mesh) return;
    CHECK(mesh->mesh_filter()->mesh->face_count() > 0);
    CHECK(!f.wall->active_in_hierarchy() && !f.door->active_in_hierarchy());
    CHECK(other->active_in_hierarchy() && other->parent == f.owner);
    CHECK(f.owner->mesh_filter()->mesh->face_count() > 0);
  });
}
