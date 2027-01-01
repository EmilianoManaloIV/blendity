// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/blockout_join_guard.h"
#include "../src/scene/blockout_intersections.h"
#include "../src/scene/blockout_object.h"

#include "../src/scene/raycast.h"

#include <limits>

using namespace bl;

namespace {
GameObject *smart_room(Scene &scene, Vec3 at) {
  auto *owner = scene.create("Room");
  owner->add<Blockout>();
  owner->set_local_position(at);
  auto *p = scene.create("Shell", owner)->add<BlockoutPiece>();
  p->room = true;
  p->walls = 1;
  p->size = {4, 3, 4};
  return owner;
}

bool build_room(GameObject &owner) {
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  blockout_snapshot(owner, pieces, settings);
  auto *filter = owner.get<MeshFilter>();
  if (!filter) filter = owner.add<MeshFilter>();
  filter->mesh = std::make_shared<Mesh>();
  if (!owner.get<MeshRenderer>()) owner.add<MeshRenderer>();
  blockout::Report report;
  return blockout::build(pieces, settings, *filter->mesh, nullptr, &report) && report.skipped.empty();
}
}  // namespace

void tests_blockout_intersections() {
  test("Smart Combine keeps a deliberate partition while opening only the next wall", [] {
    Scene scene;
    auto *a = smart_room(scene, {}), *b = smart_room(scene, {4, 0, 0}), *c = smart_room(scene, {8, 0, 0});
    BlockoutJoinPreview plan;
    std::string error;
    CHECK(blockout_preview_intersections(scene, {a->id, b->id, c->id}, plan, error));
    CHECK(plan.walls.size() == 2);
    if (plan.walls.size() != 2) return;
    CHECK(plan.walls[0].choice == BlockoutJoinChoice::Keep);
    plan.walls[1].choice = BlockoutJoinChoice::Remove;
    auto *group = blockout_smart_combine(scene, plan, error);
    CHECK(group && a->parent == group && b->parent == group && c->parent == group);
    CHECK(a->children.size() == 1 && a->children.front()->get<BlockoutPiece>()->walls == 1);
    CHECK(b->children.size() == 2 && c->children.size() == 2);
    CHECK(b->children.back()->get<BlockoutPiece>()->operation == int(blockout::Op::Subtract));
    CHECK(b->children.back()->world_position().x > 6 && c->children.back()->world_position().x < 6);
    CHECK(!blockout_smart_combine(scene, plan, error));
    CHECK(b->children.size() == 2);
    CHECK(build_room(*a) && build_room(*b) && build_room(*c));
    SceneHit hit;
    CHECK(scene_raycast(scene, {0, 0, 0}, {1, 0, 0}, 4, hit));
    CHECK(!scene_raycast(scene, {4, 0, 0}, {1, 0, 0}, 4, hit));
  });

  test("Smart Combine consolidates a shared wall with separate finishes facing each room", [] {
    Scene scene;
    auto *a = smart_room(scene, {}), *b = smart_room(scene, {0, 0, 4.4f});
    a->get<Blockout>()->material[kClassWalls] = "Brick.mat";
    b->children.front()->get<BlockoutPiece>()->set_face_surface(4, "Tile.mat", 0);
    BlockoutJoinPreview plan;
    std::string error;
    CHECK(blockout_preview_intersections(scene, {b->id, a->id}, plan, error));
    CHECK(plan.walls.size() == 1 && plan.walls.front().axis == 2);
    if (plan.walls.empty()) return;
    plan.walls.front().choice = BlockoutJoinChoice::Consolidate;
    auto *group = blockout_smart_combine(scene, plan, error);
    CHECK(group && group->children.size() == 3);
    if (!group || group->children.size() != 3) return;
    auto *wall = group->children.back();
    CHECK(wall->get<Blockout>() && wall->children.size() == 1);
    auto *p = wall->children.front()->get<BlockoutPiece>();
    CHECK(p && p->face_surface(4) && p->face_surface(4)->material == "Brick.mat");
    CHECK(p->face_surface(5) && p->face_surface(5)->material == "Tile.mat");
    CHECK(a->children.size() == 2 && b->children.size() == 2);
    CHECK(build_room(*a) && build_room(*b) && build_room(*wall));
    SceneHit hit;
    CHECK(scene_raycast(scene, {0, 0, 0}, {0, 0, 1}, 4, hit) && hit.object == wall);
    CHECK(scene_raycast(scene, {0, 0, 4.4f}, {0, 0, -1}, 4, hit) && hit.object == wall);
  });

  test("Smart Combine cuts matching offset doors and archways without adding leaves", [] {
    for (auto choice : {BlockoutJoinChoice::Doorway, BlockoutJoinChoice::Arch}) {
      Scene scene;
      auto *a = smart_room(scene, {}), *b = smart_room(scene, {4, 0, 0});
      BlockoutJoinPreview plan;
      std::string error;
      CHECK(blockout_preview_intersections(scene, {a->id, b->id}, plan, error));
      if (plan.walls.empty()) return;
      auto &w = plan.walls.front();
      w.choice = choice;
      w.width = 1.4f;
      w.offset = 0.5f;
      w.head = 2.4f;
      w.rise = 0.6f;
      CHECK(blockout_smart_combine(scene, plan, error));
      for (auto *owner : {a, b}) {
        CHECK(owner->children.size() == 2);
        auto *g = owner->children.back();
        CHECK(g->world_position().z == 0.5f && g->world_position().y == -1.5f);
        auto *p = g->get<BlockoutPiece>();
        CHECK(p->operation == int(blockout::Op::Subtract));
        if (choice == BlockoutJoinChoice::Doorway)
          CHECK(p->opening == 1 && p->style == 0 && p->width == w.width && p->head == w.head);
        else
          CHECK(p->shape == int(blockout::Shape::Outline) && p->outline.size() == 19);
        CHECK(build_room(*owner));
      }
      SceneHit hit;
      CHECK(!scene_raycast(scene, {0, 0, 0.5f}, {1, 0, 0}, 4, hit));
      CHECK(scene_raycast(scene, {0, 0, 1.6f}, {1, 0, 0}, 4, hit));
    }
  });

  test("Smart Combine refuses ambiguous, invalid and stale edits before moving rooms", [] {
    Scene scene;
    auto *a = smart_room(scene, {}), *b = smart_room(scene, {3, 0, 0});
    BlockoutJoinPreview plan;
    std::string error;
    CHECK(blockout_preview_intersections(scene, {a->id, b->id}, plan, error));
    CHECK(!plan.walls.empty() && !plan.walls.front().warning.empty());
    if (plan.walls.empty()) return;
    plan.walls.front().choice = BlockoutJoinChoice::Remove;
    CHECK(!blockout_smart_combine(scene, plan, error));
    b->set_local_position({4, 0, 0});
    CHECK(blockout_preview_intersections(scene, {a->id, b->id}, plan, error));
    if (plan.walls.empty()) return;
    plan.walls.front().choice = BlockoutJoinChoice::Doorway;
    plan.walls.front().width = std::numeric_limits<float>::quiet_NaN();
    CHECK(!blockout_smart_combine(scene, plan, error));
    plan.walls.front().width = 1;
    auto *window = scene.create("Window", a);
    window->set_local_position({2, 0, 0});
    window->add<BlockoutPiece>()->opening = 2;
    CHECK(!blockout_smart_combine(scene, plan, error));
    CHECK(!a->parent && !b->parent && window->parent == a && b->children.size() == 1);
    CHECK(!blockout_preview_intersections(scene, {a->id, 0}, plan, error));
    CHECK(plan.walls.empty());
  });

  test("Smart Combine rejects the entire plan when the second opening cannot fit", [] {
    Scene scene;
    auto *a = smart_room(scene, {}), *b = smart_room(scene, {4, 0, 0}), *c = smart_room(scene, {4, 0, 4});
    BlockoutJoinPreview plan;
    std::string error;
    CHECK(blockout_preview_intersections(scene, {a->id, b->id, c->id}, plan, error));
    CHECK(plan.walls.size() == 2);
    if (plan.walls.size() != 2) return;
    const auto count = scene.object_count();
    plan.walls[0].choice = BlockoutJoinChoice::Remove;
    auto &w = plan.walls[1];
    w.choice = BlockoutJoinChoice::Arch;
    for (int invalid = 0; invalid < 4; ++invalid) {
      w.rise = invalid == 0 ? 2 : 0.5f;
      w.offset = invalid == 1 ? w.span : 0;
      w.head = invalid == 2 ? w.clearance + 1 : 2;
      w.width = invalid == 3 ? 0 : 1;
      CHECK(!blockout_smart_combine(scene, plan, error) && !error.empty());
      CHECK(scene.object_count() == count && !a->parent && !b->parent && !c->parent);
      CHECK(a->children.size() == 1 && b->children.size() == 1 && c->children.size() == 1);
    }
    w.width = 1;
    CHECK(blockout_smart_combine(scene, plan, error));
  });

  test("Smart Combine ignores 200 distant rotated rooms and retains nearby ambiguous contacts", [] {
    Scene scene;
    std::vector<uint64_t> ids;
    for (int i = 0; i < 200; ++i) {
      auto *owner = smart_room(scene, {12.f * i, 0, 0});
      owner->set_local_euler({0, 35, 0});
      ids.push_back(owner->id);
    }
    BlockoutJoinPreview plan;
    std::string error;
    CHECK(!blockout_preview_intersections(scene, ids, plan, error));
    CHECK(plan.walls.empty() && error.find("No shared") != std::string::npos);
    scene.find(ids[1])->set_local_position({4, 0, 0});
    CHECK(blockout_preview_intersections(scene, ids, plan, error));
    CHECK(plan.walls.size() == 1 && !plan.walls.front().warning.empty());
    for (auto id : ids) scene.find(id)->set_local_position({});
    CHECK(!blockout_preview_intersections(scene, ids, plan, error));
    CHECK(plan.walls.empty() && error.find("256") != std::string::npos);
    CHECK(!blockout_smart_combine(scene, plan, error));
  });

  test("Smart Combine flags only competing claims on the same side", [] {
    Scene scene;
    auto *a = smart_room(scene, {}), *b = smart_room(scene, {4, 0, 0});
    auto *c = smart_room(scene, {4, 0, 1}), *d = smart_room(scene, {-4, 0, 0});
    BlockoutJoinPreview plan;
    std::string error;
    CHECK(blockout_preview_intersections(scene, {a->id, b->id, c->id, d->id}, plan, error));
    CHECK(plan.walls.size() == 4);
    int competing = 0, clear = 0;
    for (const auto &row : plan.walls) {
      if (row.warning.find("Multiple") != std::string::npos) ++competing;
      if (row.warning.empty() && row.first == d->children.front()->id) ++clear;
    }
    CHECK(competing == 2 && clear == 1);
  });

  test("1554: joining nested pieces keeps the owner, opening and original material assignments", [] {
    Scene scene;
    auto *owner = smart_room(scene, {});
    auto *room = owner->children.front();
    auto *door = scene.create("Door", room);
    door->set_local_position({2, -1.5f, 0});
    door->add<BlockoutPiece>()->opening = 1;
    room->get<BlockoutPiece>()->set_face_surface(4, "Tile.mat", 1.0f);
    std::string error;
    std::vector<std::string> details;
    std::vector<uint64_t> conflicts;
    auto preview = scene.clone();
    auto *candidate = preview->find(owner->id);
    auto *group = preview->create("Joined", candidate);
    preview->set_parent(preview->find(room->id), group, -1, false);
    CHECK(rebuild_blockout_preview(*candidate, error));
    CHECK(guard_joined_pieces(*owner, *candidate, details, conflicts, error));
    CHECK(!owner->mesh_filter() && !owner->mesh_renderer());
    CHECK(door->parent == room && preview->find(door->id)->parent == preview->find(room->id));
    CHECK(conflicts.empty());

    // An unselected opening must not be silently moved out of the wall.
    preview->find(door->id)->set_local_position({3, -1.5f, 0});
    CHECK(!guard_joined_pieces(*owner, *candidate, details, conflicts, error));
    CHECK(std::find(conflicts.begin(), conflicts.end(), door->id) != conflicts.end());
    CHECK(!error.empty());
  });

  test("1554: grouping across an intervening cutter identifies the affected pieces", [] {
    Scene scene;
    auto *owner = smart_room(scene, {});
    auto *cut = scene.create("Opening", owner);
    cut->add<BlockoutPiece>()->opening = 1;
    auto *base = scene.create("Stair Base", owner);
    base->add<BlockoutPiece>();
    auto preview = scene.clone();
    auto *candidate = preview->find(owner->id);
    auto *group = preview->create("Joined", candidate);
    preview->set_parent(group, candidate, 0, false);
    preview->set_parent(preview->find(owner->children.front()->id), group, -1, false);
    preview->set_parent(preview->find(base->id), group, -1, false);
    std::string error;
    std::vector<std::string> details;
    std::vector<uint64_t> conflicts;
    CHECK(!guard_joined_pieces(*owner, *candidate, details, conflicts, error));
    CHECK(std::find(conflicts.begin(), conflicts.end(), cut->id) != conflicts.end());
    CHECK(std::find(conflicts.begin(), conflicts.end(), base->id) != conflicts.end());
    CHECK(owner->children[1] == cut && owner->children[2] == base);
  });

  test("1554: a preview cannot silently replace UVs, shading, seams, face owners or slots", [] {
    Scene scene;
    auto *owner = smart_room(scene, {});
    std::string error;
    CHECK(rebuild_blockout_preview(*owner, error));
    auto preview = scene.clone();
    auto *candidate = preview->find(owner->id);
    CHECK(rebuild_blockout_preview(*candidate, error));
    auto check = [&] {
      std::vector<std::string> details;
      std::vector<uint64_t> conflicts;
      return guard_joined_pieces(*owner, *candidate, details, conflicts, error);
    };
    CHECK(check());
    auto &mesh = *candidate->mesh_filter()->mesh;
    CHECK(!mesh.uvs.empty() && !mesh.face_material.empty() && !mesh.face_smooth.empty());
    if (mesh.uvs.empty() || mesh.face_material.empty() || mesh.face_smooth.empty()) return;
    mesh.uvs.front().x += 0.5f;
    CHECK(!check());
    mesh.uvs.front() = owner->mesh_filter()->mesh->uvs.front();
    mesh.face_material.front() += 1;
    CHECK(!check());
    mesh.face_material.front() -= 1;
    mesh.face_smooth.front() ^= 1;
    CHECK(!check());
    mesh.face_smooth.front() ^= 1;
    mesh.seams.push_back(1);
    CHECK(!check());
    mesh.seams.pop_back();
    auto &faces = candidate->get<Blockout>()->state.faces;
    CHECK(!faces.piece.empty());
    if (faces.piece.empty()) return;
    faces.piece.front() = owner->id;
    CHECK(!check());
    faces.piece.front() = owner->get<Blockout>()->state.faces.piece.front();
    candidate->mesh_renderer()->materials.push_back(nullptr);
    CHECK(!check());
  });

  test("1554: pivot rounding stays within tolerance in both the Blockout and world frames", [] {
    Scene scene;
    auto *owner = smart_room(scene, {});
    auto *piece = owner->children.front();
    auto preview = scene.clone();
    auto *candidate = preview->find(owner->id);
    std::string error;
    std::vector<uint64_t> conflicts;
    std::vector<std::string> details;
    CHECK(rebuild_blockout_preview(*candidate, error));
    auto *copy = preview->find(piece->id);
    copy->set_local_position({1e-6f, 0, 0});
    CHECK(rebuild_blockout_preview(*candidate, error));
    CHECK(guard_joined_pieces(*owner, *candidate, details, conflicts, error));
    owner->set_local_scale({100, 1, 1});
    candidate->set_local_scale({100, 1, 1});
    CHECK(!guard_joined_pieces(*owner, *candidate, details, conflicts, error));
    copy->set_local_position({std::numeric_limits<float>::quiet_NaN(), 0, 0});
    CHECK(!guard_joined_pieces(*owner, *candidate, details, conflicts, error));
  });

  test("1554: all Blockout shapes keep the same inputs in a mixed group", [] {
    Scene scene;
    auto *owner = smart_room(scene, {});
    auto *asset = scene.create("Source mesh");
    asset->add<MeshFilter>()->mesh = primitives::cube();
    asset->add<MeshRenderer>();
    for (int shape = 0; shape <= int(blockout::Shape::Mesh); ++shape) {
      auto *object = scene.create(kBlockoutShapeNames[shape], owner);
      object->set_local_position({float(shape + 1) * 5, 0, 0});
      auto *p = object->add<BlockoutPiece>();
      p->shape = shape;
      p->outline = {{0, 0}, {1, 0}, {0, 1}};
      p->mesh_object = asset->name;
    }
    for (int opening : {1, 2}) {
      auto *piece = scene.create(opening == 1 ? "Door" : "Window", owner);
      piece->add<BlockoutPiece>()->opening = opening;
      piece->set_local_position({2, -1.5f, float(opening - 1)});
    }
    std::string error;
    std::vector<std::string> details;
    std::vector<uint64_t> conflicts;
    CHECK(rebuild_blockout_preview(*owner, error));
    auto preview = scene.clone();
    auto *candidate = preview->find(owner->id);
    auto *group = preview->create("Mixed", candidate);
    for (auto *child : owner->children)
      preview->set_parent(preview->find(child->id), group, -1, false);
    CHECK(rebuild_blockout_preview(*candidate, error));
    CHECK(guard_joined_pieces(*owner, *candidate, details, conflicts, error));
    CHECK(conflicts.empty());
    auto *cutter = preview->find(owner->children.back()->id)->get<BlockoutPiece>();
    cutter->width += 0.5f;
    CHECK(!guard_joined_pieces(*owner, *candidate, details, conflicts, error));
  });
}
