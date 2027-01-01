// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/blockout_join_inplace.h"
#include "../src/editor/blockout_join_guard.h"
#include "../src/scene/blockout_extract.h"
#include "../src/scene/blockout_selection.h"
#include "../src/scene/blockout_compound.h"
#include "../src/scene/blockout_intersections.h"
#include "../src/scene/blockout_object.h"

using namespace bl;

namespace {
GameObject *selection_owner(Scene &scene, GameObject *parent = nullptr) {
  auto *owner = scene.create("House", parent);
  owner->add<Blockout>()->material[kClassWalls] = "Brick";
  owner->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  owner->add<MeshRenderer>();
  return owner;
}

GameObject *selection_room(Scene &scene, GameObject *owner, float x = 0) {
  auto *room = scene.create("Room", owner);
  auto *p = room->add<BlockoutPiece>();
  p->room = true;
  p->walls = 1;
  p->size = Vec3(4, 3, 4);
  room->set_local_position({x, 0, 0});
  return room;
}
}  // namespace

void tests_blockout_selection() {
  test("1542: two pieces of the same Blockout can preview a shared wall without moving their sibling", [] {
    Scene scene;
    auto *house = selection_owner(scene);
    auto *a = selection_room(scene, house), *b = selection_room(scene, house, 4);
    auto *other = selection_room(scene, house, 12);
    auto selection = prepare_blockout_selection(scene, {b->id, a->id, b->id}, false, false, false);
    CHECK(selection.conflicts.empty() && selection.owners.size() == 2);
    if (selection.owners.size() != 2) return;
    CHECK(scene.find(selection.owners.front()) == blockout_of_piece(*b));
    CHECK(scene.find(selection.owners.back()) == blockout_of_piece(*a));
    CHECK(other->parent == house && other->world_position().x == 12);
    CHECK(a->parent->get<Blockout>()->material[kClassWalls] == "Brick");
    BlockoutJoinPreview plan;
    std::string error;
    CHECK(blockout_preview_intersections(scene, selection.owners, plan, error));
    CHECK(plan.walls.size() == 1);
    CHECK(blockout_smart_combine(scene, plan, error));
    CHECK(other->parent == house && b->world_position().x == 4);
  });

  test("1542: picking a piece and its parent once preserves nested transforms and inactive siblings", [] {
    Scene scene;
    auto *floor = scene.create("Floor");
    floor->set_local_scale({2, 1, -3});
    auto *outer = selection_owner(scene, floor);
    outer->set_local_euler({0, 27, 0});
    auto *room = selection_room(scene, outer, 4);
    auto *inner = selection_owner(scene, room);
    auto *second = selection_room(scene, inner, 2);
    auto *unselected = selection_owner(scene, outer);
    auto *third = selection_room(scene, unselected, 8);
    auto *hidden = selection_room(scene, outer, 44);
    hidden->active = false;
    const Vec3 corner{1, 2, 3};
    const auto before = second->world_matrix().point(corner);
    const auto untouched = third->world_matrix().point(corner);
    auto plan = prepare_blockout_selection(scene, {room->id, outer->id, inner->id}, false, false, false);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 2);
    std::string error;
    CHECK(blockout_compound(scene, plan.owners, "Combined", error));
    CHECK(second->world_matrix().point(corner) == before);
    CHECK(third->world_matrix().point(corner) == untouched);
    CHECK(!hidden->active && hidden->parent == outer);
    CHECK(!blockout_of_piece(*unselected));
  });

  test("1542: whole selection keeps unrelated lights and collider children visible when hiding sources", [] {
    Scene scene;
    auto *group = scene.create("Group");
    auto *house = selection_owner(scene, group);
    auto *main = selection_room(scene, house, 4);
    auto *light = scene.create("Lamp", main);
    light->add<Light>();
    auto *collider = scene.create("Trigger", house);
    collider->add<ColliderComponent>();
    auto *other = selection_owner(scene, group);
    selection_room(scene, other, 8);
    auto plan = prepare_blockout_selection(scene, {group->id, house->id}, false, false, true);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 2);
    for (auto id : plan.owners) scene.find(id)->active = false;
    CHECK(!main->active_in_hierarchy());
    CHECK(light->active_in_hierarchy() && light->world_position().x == 4);
    CHECK(collider->active_in_hierarchy() && collider->get<ColliderComponent>());
  });

  test("1542: grouped hosts remain before their cuts when hiding a whole Blockout", [] {
    Scene scene;
    auto *house = selection_owner(scene);
    auto *group = scene.create("Group", house);
    auto *host = selection_room(scene, group);
    auto *door = scene.create("Door", house);
    door->add<BlockoutPiece>()->opening = 1;
    auto plan = prepare_blockout_selection(scene, {house->id}, true, true, true);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 1);
    std::vector<const GameObject *> parts;
    blockout_piece_objects(*house, parts);
    CHECK(parts.size() == 2 && parts[0] == host && parts[1] == door);
  });

  test("1542: including a door brings its host without absorbing a separate room", [] {
    Scene scene;
    auto *house = selection_owner(scene);
    auto *host = selection_room(scene, house);
    auto *other = selection_room(scene, house, 12);
    auto *door = scene.create("Door", house);
    door->add<BlockoutPiece>()->opening = 1;
    door->set_local_position({0, 0, 2});
    const auto count = scene.object_count();
    auto refused = prepare_blockout_selection(scene, {door->id}, false, false, true);
    CHECK(!refused.conflicts.empty() && refused.owners.empty() && scene.object_count() == count);
    CHECK(host->parent == house && door->parent == house);
    auto orphan = prepare_blockout_selection(scene, {host->id}, false, false, false);
    CHECK(!orphan.conflicts.empty() && orphan.owners.empty() && scene.object_count() == count);
    auto plan = prepare_blockout_selection(scene, {door->id}, false, true, true);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 1);
    if (plan.owners.empty()) return;
    CHECK(plan.remaining.size() == 1 && plan.remaining[0] == house->id);
    CHECK(scene.find(plan.owners[0]) == blockout_of_piece(*door));
    CHECK(blockout_of_piece(*host) == blockout_of_piece(*door));
    CHECK(other->parent == house && other->active_in_hierarchy());
  });

  test("1542: interleaving two owners preserves picking order and prevents hiding linked sources", [] {
    Scene scene;
    auto *a = selection_owner(scene), *b = selection_owner(scene);
    auto *a1 = selection_room(scene, a), *a2 = selection_room(scene, a, 6);
    auto *b1 = selection_room(scene, b);
    auto *linked = selection_room(scene, a, 12);
    linked->active = false;
    linked->blockout_peer = 250;
    auto refused = prepare_blockout_selection(scene, {a->id}, false, false, true);
    CHECK(!refused.conflicts.empty() && linked->parent == a);
    auto plan = prepare_blockout_selection(scene, {a1->id, b1->id, a2->id}, false, false, false);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 3);
    if (plan.owners.size() != 3) return;
    CHECK(scene.find(plan.owners[0]) == blockout_of_piece(*a1));
    CHECK(scene.find(plan.owners[1]) == blockout_of_piece(*b1));
    CHECK(scene.find(plan.owners[2]) == blockout_of_piece(*a2));
  });

  test("1542: conflicts identify linked, invalid and non-Blockout selections before edits", [] {
    Scene scene;
    auto *linked = selection_owner(scene);
    linked->blockout_peer = 700;
    auto *invalid = selection_owner(scene);
    invalid->set_local_scale({1, 0, 1});
    auto *plain = scene.create("Plain");
    plain->add<MeshFilter>();
    const auto count = scene.object_count();
    auto plan = prepare_blockout_selection(scene, {linked->id, invalid->id, plain->id}, false, false, false);
    CHECK(plan.conflicts.size() == 3 && plan.conflict_ids.size() == 3);
    CHECK(plan.conflicts.back().find("Plain") != std::string::npos);
    CHECK(plan.owners.empty() && scene.object_count() == count);
  });

  test("1554: joining nested or sibling stair bases centers only the selected cubes", [] {
    for (bool nested : {false, true}) {
      Scene scene;
      auto *floor = scene.create("Basement");
      floor->set_local_scale({-2, 1, 3});
      auto *house = selection_owner(scene, floor);
      house->set_local_euler({0, 90, 0});
      auto *stairs = scene.create("Stairs", house);
      stairs->add<BlockoutPiece>()->shape = int(blockout::Shape::Stairs);
      stairs->set_local_position({40, 0, 0});
      auto *first = scene.create("Stair Base", house);
      first->add<BlockoutPiece>()->size = {2, 1, 2};
      first->set_local_position({2, 0, 0});
      auto *second = scene.create("Base", nested ? first : house);
      second->add<BlockoutPiece>()->size = {1, 1, 2};
      second->set_local_position({nested ? 4.f : 6.f, 0, 0});
      const auto a = first->world_position(), b = second->world_position();
      const auto outside = stairs->world_position();
      const auto count = scene.object_count();
      std::vector<std::string> details;
      std::string error;
      CHECK(rebuild_blockout_preview(*house, error));
      auto *group = join_pieces_inplace(scene, *house, {second->id, first->id, second->id},
                                        "Joined Stair Base", false, details, error);
      CHECK(group && error.empty());
      if (!group) return;
      CHECK(group->parent == house && group->components.empty());
      CHECK(first->parent == group && second->parent == (nested ? first : group));
      CHECK(scene.object_count() == count + 1);
      CHECK(blockout_of_piece(*first) == house && blockout_of_piece(*second) == house);
      CHECK(stairs->parent == house && stairs->world_position() == outside);
      CHECK(length(group->world_position() - house->world_matrix().point({3.75f, 0, 0})) < 1e-4f);
      CHECK(length(first->world_position() - a) < 1e-5f && length(second->world_position() - b) < 1e-5f);
      const auto old = group->world_position();
      group->set_local_position(group->local().position + Vec3(1, 0, 0));
      const auto delta = group->world_position() - old;
      CHECK(length(first->world_position() - a - delta) < 1e-5f);
      CHECK(length(second->world_position() - b - delta) < 1e-5f);
      CHECK(stairs->world_position() == outside);
    }
  });

  test("1554: a neighboring cut cannot move the origin of two joined cubes", [] {
    Scene scene;
    auto *house = selection_owner(scene);
    auto *a = scene.create("Stair Base", house), *b = scene.create("Base", house);
    a->add<BlockoutPiece>()->size = Vec3(2);
    b->add<BlockoutPiece>()->size = Vec3(2);
    b->set_local_position({4, 0, 0});
    auto *cutter = scene.create("Unselected cut", house);
    auto *cut = cutter->add<BlockoutPiece>();
    cut->operation = 1;
    cut->size = {2, 4, 4};
    cutter->set_local_position({-1, 0, 0});
    std::string error;
    std::vector<std::string> details;
    CHECK(rebuild_blockout_preview(*house, error));
    CHECK(house->mesh_filter()->mesh->bounds().min.x > -.1f);
    auto *group = join_pieces_inplace(scene, *house, {a->id, b->id}, "Joined", false, details, error);
    CHECK(group && error.empty());
    if (!group) return;
    CHECK(length(group->world_position() - Vec3(2, 0, 0)) < 1e-5f);
    CHECK(cutter->parent == house && cutter->world_position() == Vec3(-1, 0, 0));
  });

  test("1554: occupied volume weights selected solids and excludes a distant sibling", [] {
    Scene scene;
    auto *house = selection_owner(scene);
    auto *a = scene.create("Small", house), *b = scene.create("Large", house);
    a->add<BlockoutPiece>()->size = Vec3(1);
    b->add<BlockoutPiece>()->size = Vec3(2);
    b->set_local_position({9, 0, 0});
    auto *other = scene.create("Other", house);
    other->add<BlockoutPiece>();
    other->set_local_position({30, 0, 0});
    std::string error;
    std::vector<std::string> details;
    CHECK(rebuild_blockout_preview(*house, error));
    auto *group = join_pieces_inplace(scene, *house, {a->id, b->id}, "Joined", true, details, error);
    CHECK(group && error.empty());
    if (!group) return;
    CHECK(length(group->world_position() - Vec3(8, 0, 0)) < .001f);
    CHECK(other->parent == house && other->world_position().x == 30);
  });

  test("1554: two cutters can join without moving their host or creating a new owner", [] {
    Scene scene;
    auto *house = selection_owner(scene);
    auto *host = scene.create("Wall", house);
    host->add<BlockoutPiece>()->size = {8, 3, 1};
    auto *a = scene.create("Door", house), *b = scene.create("Window", house);
    for (auto *cut : {a, b}) {
      auto *piece = cut->add<BlockoutPiece>();
      piece->operation = 1;
      piece->size = {1, 1, 2};
    }
    a->set_local_position({-2, 0, 0});
    b->set_local_position({2, 0, 0});
    std::string error;
    std::vector<std::string> details;
    CHECK(rebuild_blockout_preview(*house, error));
    auto *group = join_pieces_inplace(scene, *house, {b->id, a->id}, "Cuts", false, details, error);
    CHECK(group && error.empty());
    if (!group) return;
    CHECK(host->parent == house && a->parent == group && b->parent == group);
    CHECK(group->children.front() == a && group->components.empty());
    CHECK(a->get<BlockoutPiece>()->operation == 1 && b->get<BlockoutPiece>()->operation == 1);
    CHECK(length(group->world_position()) < 1e-4f);
  });

  test("1554: joining across two folders keeps the preceding and following pieces in order", [] {
    Scene scene;
    auto *house = selection_owner(scene);
    auto *a = scene.create("A", house), *b = scene.create("B", house);
    auto *x = selection_room(scene, a, 0), *y = selection_room(scene, a, 8);
    auto *z = selection_room(scene, b, 16), *w = selection_room(scene, b, 24);
    std::string error;
    std::vector<std::string> details;
    std::vector<uint64_t> conflicts;
    CHECK(rebuild_blockout_preview(*house, error));
    auto copy = scene.clone();
    auto *owner = copy->find(house->id);
    CHECK(rebuild_blockout_preview(*owner, error));
    auto *group = join_pieces_inplace(*copy, *owner, {z->id, y->id}, "Joined", false, details, error);
    CHECK(group && error.empty());
    if (!group) return;
    CHECK(owner->children == std::vector<GameObject *>({copy->find(a->id), group, copy->find(b->id)}));
    CHECK(group->children == std::vector<GameObject *>({copy->find(y->id), copy->find(z->id)}));
    CHECK(copy->find(x->id)->parent == copy->find(a->id) && copy->find(w->id)->parent == copy->find(b->id));
    CHECK(rebuild_blockout_preview(*owner, error));
    CHECK(guard_joined_pieces(*house, *owner, details, conflicts, error));
  });

  test("1554: another owner and a collapsed frame refuse the whole selection before moving pieces", [] {
    Scene scene;
    auto *house = selection_owner(scene), *hall = selection_owner(scene);
    auto *a = selection_room(scene, house), *b = selection_room(scene, hall);
    auto *c = selection_room(scene, house, 6);
    const auto count = scene.object_count();
    std::vector<std::string> details;
    std::string error;
    CHECK(!join_pieces_inplace(scene, *house, {a->id, b->id}, "Joined", false, details, error));
    CHECK(!error.empty() && a->parent == house && b->parent == hall && scene.object_count() == count);
    c->set_local_scale({0, 1, 1});
    CHECK(!join_pieces_inplace(scene, *house, {a->id, c->id}, "Joined", false, details, error));
    CHECK(!error.empty() && a->parent == house && c->parent == house && scene.object_count() == count);
  });

}
