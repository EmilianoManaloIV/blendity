// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/blockout_compound.h"
#include "../src/scene/blockout_object.h"

using namespace bl;

namespace {

GameObject *compound_room(Scene &scene, GameObject *parent, const char *name, const char *walls) {
  GameObject *owner = scene.create(name, parent);
  owner->add<Blockout>()->material[kClassWalls] = walls;
  owner->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  owner->add<MeshRenderer>();
  auto *piece = scene.create("Shell", owner)->add<BlockoutPiece>();
  piece->room = true;
  piece->size = Vec3(4, 3, 4);
  return owner;
}

}  // namespace

void tests_blockout_compound() {
  test("Compound keeps two rooms and a hall editable with inherited walls and undoes in one step", [] {
    Editor ed;
    ed.init_headless(1600, 1000);
    Scene &scene = ed.scene();
    auto *floor = scene.create("Floor");
    floor->set_local_scale(Vec3(2, 1, 3));
    auto *a = compound_room(scene, floor, "West", "Brick");
    auto *b = compound_room(scene, floor, "East", "Stone");
    auto *hall = compound_room(scene, nullptr, "Hall", "Tile");
    auto *neighbor = compound_room(scene, nullptr, "Neighbor", "Wood");
    a->set_local_rotation(Quat::axis_angle(Vec3(0, 1, 0), 0.5f));
    b->set_local_position(Vec3(4, 0, 0));
    neighbor->set_local_position(Vec3(-4, 0, 0));
    GameObject *shell = a->children.front();
    const Vec3 corner(2, 1, 2);
    const Vec3 before = shell->world_matrix().point(corner);
    const uint64_t floor_id = floor->id, a_id = a->id, b_id = b->id, hall_id = hall->id, shell_id = shell->id;
    ed.mark_changed_for_test("Compound fixture");
    ed.select_object(a_id);
    ed.select_object_add(b_id);
    ed.select_object_add(hall_id);
    for (int i = 0; i < 3; ++i) ed.step_frame_headless();
    const size_t steps = ed.undo_depth_for_test();
    ed.command("blockout join --compound");
    for (int i = 0; i < 3; ++i) ed.step_frame_headless();
    auto *group = ed.active_object_for_test();
    CHECK(group && group->components.empty() && group->children.size() == 2);
    if (!group) return;
    CHECK(a->parent && a->parent == b->parent && a->parent->parent == group && hall->parent == group);
    CHECK(scene.find(shell_id) == shell && shell->parent == a && shell->get<BlockoutPiece>()->is_room());
    CHECK(length(shell->world_matrix().point(corner) - before) < 1e-5f);
    CHECK(shell->get<BlockoutPiece>()->material[kClassWalls].empty());
    CHECK(a->get<Blockout>()->material[kClassWalls] == "Brick");
    CHECK(b->get<Blockout>()->material[kClassWalls] == "Stone");
    CHECK(hall->get<Blockout>()->material[kClassWalls] == "Tile");
    CHECK(!neighbor->parent && neighbor->get<Blockout>()->material[kClassWalls] == "Wood");
    ed.command("blockout join --compound");
    ed.step_frame_headless();
    CHECK(ed.undo_depth_for_test() == steps + 1);
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.selected_objects_for_test().size() == 3);
    auto *restored = ed.scene().find(floor_id);
    CHECK(restored && restored->children.size() == 2);
    CHECK(ed.scene().find(a_id) && ed.scene().find(a_id)->parent == restored);
    CHECK(ed.scene().find(b_id) && ed.scene().find(b_id)->parent == restored);
    CHECK(ed.scene().find(hall_id) && !ed.scene().find(hall_id)->parent);
    CHECK(ed.scene().find(shell_id) && ed.scene().find(shell_id)->parent == ed.scene().find(a_id));
  });

  test("Compound refuses stale, duplicate, baked, nested and partial selections before moving anything", [] {
    Scene scene;
    auto *a = compound_room(scene, nullptr, "A", "Brick");
    auto *b = compound_room(scene, nullptr, "B", "Tile");
    auto *piece = a->children.front();
    auto *other = scene.create("Other", a);
    other->add<BlockoutPiece>();
    other->active = false;
    std::string error;
    CHECK(!blockout_compound(scene, {a->id, b->id, 0}, "Rejected", error) && !error.empty());
    CHECK(!blockout_compound(scene, {a->id, a->id}, "Rejected", error));
    CHECK(!blockout_compound(scene, {piece->id, b->id}, "Rejected", error));
    std::vector<GameObject *> owners;
    CHECK(blockout_combine_selection(scene, {piece->id, other->id, b->id, b->id}, owners, error));
    CHECK(owners.size() == 2 && owners[0] == a && owners[1] == b);
    auto *nested = compound_room(scene, b, "Nested", "Paint");
    CHECK(!blockout_compound(scene, {a->id, nested->id}, "Rejected", error));
    CHECK(!blockout_compound(scene, {a->id, b->id}, "Rejected", error));
    auto *baked = scene.create("Baked");
    baked->add<BlockoutBaked>();
    CHECK(!blockout_compound(scene, {a->id, baked->id}, "Rejected", error));
    CHECK(!a->parent && !b->parent && other->parent == a && !scene.find_by_name("Rejected"));
  });

  test("Complete piece selections keep their shared parent and original meshes", [] {
    Scene scene;
    auto *floor = scene.create("Floor");
    floor->set_local_scale(Vec3(-2, 1, 3));
    auto *a = compound_room(scene, floor, "A", "Brick");
    auto *b = compound_room(scene, floor, "B", "Tile");
    auto *nearby = compound_room(scene, floor, "Adjacent", "Stone");
    auto *extra = scene.create("Trim", a);
    extra->add<BlockoutPiece>();
    extra->active = false;
    const auto mesh = a->get<MeshFilter>()->mesh;
    const auto first = a->children.front()->id, second = b->children.front()->id;
    std::string error;
    CHECK(!blockout_compound(scene, {first, second}, "Partial", error));
    CHECK(a->parent == floor && b->parent == floor && floor->children.size() == 3);
    auto *group = blockout_compound(scene, {first, second, extra->id}, "Complete", error);
    CHECK(group && group->parent == floor && group->children.size() == 2);
    CHECK(a->parent == group && b->parent == group && nearby->parent == floor);
    CHECK(a->get<MeshFilter>()->mesh == mesh && !extra->active && extra->parent == a);
    CHECK(scene.find(first) == a->children.front() && scene.find(second) == b->children.front());
  });

  test("Ctrl+J previews Smart Combine without applying invalid openings or canceled changes", [] {
    Editor ed;
    ed.init_headless(1500, 1500);
    auto *a = compound_room(ed.scene(), nullptr, "Room A", "Brick");
    auto *b = compound_room(ed.scene(), nullptr, "Room B", "Stone");
    b->set_local_position(Vec3(4, 0, 0));
    a->children.front()->get<BlockoutPiece>()->walls = 1;
    b->children.front()->get<BlockoutPiece>()->walls = 1;
    const uint64_t left = a->id, right = b->id;
    ed.mark_changed_for_test("Shared wall");
    ed.select_object(left);
    ed.select_object_add(right);
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 3; ++i) ed.step_frame_headless();
    const size_t steps = ed.undo_depth_for_test(), count = ed.scene().object_count();
    Recti r;
    platform::Event join;
    join.type = platform::EventType::KeyDown;
    join.key = platform::KEY_J;
    join.mods = platform::MOD_CTRL;
    join.x = join.y = 600;
    ed.step_frame_headless({join});
    join.type = platform::EventType::KeyUp;
    ed.step_frame_headless({join});
    ed.step_frame_headless();
    CHECK(ed.button_rect_for_test("Compound", r));
    CHECK(ed.button_rect_for_test("Boolean Union", r));
    CHECK(ed.button_rect_for_test("Smart Combine", r));
    if (!ed.button_rect_for_test("Smart Combine", r)) return;
    platform::Event click;
    click.x = r.x + r.w / 2;
    click.y = r.y + r.h / 2;
    for (auto type : {platform::EventType::MouseMove, platform::EventType::MouseDown, platform::EventType::MouseUp}) {
      click.type = type;
      ed.step_frame_headless({click});
    }
    ed.command("blockout wait");
    ed.step_frame_headless();
    CHECK(ed.button_rect_for_test("Apply Smart Combine", r));
    if (!ed.button_rect_for_test("Cancel", r)) { CHECK(false); return; }
    click.x = r.x + r.w / 2;
    click.y = r.y + r.h / 2;
    for (auto type : {platform::EventType::MouseMove, platform::EventType::MouseDown, platform::EventType::MouseUp}) {
      click.type = type;
      ed.step_frame_headless({click});
    }
    ed.command("blockout join --smart");
    ed.command("blockout wait");
    ed.command("blockout join --smart 1 doorway 99 2 0");
    ed.command("blockout join --smart apply");
    ed.command("blockout join --smart cancel");
    ed.command("blockout join --smart apply");
    ed.step_frame_headless();
    CHECK(ed.scene().object_count() == count && !a->parent && !b->parent && ed.undo_depth_for_test() == steps);
    ed.command("blockout join --smart");
    ed.command("blockout join --smart cancel");
    ed.command("blockout wait");
    ed.command("blockout join --smart apply");
    CHECK(!a->parent && !b->parent && ed.undo_depth_for_test() == steps);
    ed.command("blockout join --smart");
    b->set_local_position({9, 0, 0});
    ed.command("blockout wait");
    b->set_local_position({4, 0, 0});
    ed.command("blockout join --smart apply");
    CHECK(!a->parent && !b->parent && ed.undo_depth_for_test() == steps);
    ed.command("blockout join --smart");
    ed.command("blockout wait");
    ed.command("blockout join --smart 1 remove");
    ed.command("blockout join --smart apply");
    ed.step_frame_headless();
    CHECK(a->parent && a->parent == b->parent && a->parent == ed.active_object_for_test());
    CHECK(ed.scene().object_count() == count + 3 && ed.undo_depth_for_test() == steps + 1);
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.scene().object_count() == count);
    CHECK(ed.scene().find(left) && !ed.scene().find(left)->parent);
    CHECK(ed.scene().find(right) && !ed.scene().find(right)->parent);
  });

  test("Boolean Union waits for its worker and undoes once or retains both sources when unavailable", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    auto *a = compound_room(ed.scene(), nullptr, "Left", "");
    auto *b = compound_room(ed.scene(), nullptr, "Right", "");
    for (auto *owner : {a, b}) {
      auto *piece = owner->children.front()->get<BlockoutPiece>();
      piece->room = false;
      piece->size = Vec3(2);
    }
    b->set_local_position(Vec3(1, 0, 0));
    const uint64_t left = a->id, right = b->id;
    ed.mark_changed_for_test("Union sources");
    ed.select_object(left);
    ed.select_object_add(right);
    ed.command("blockout wait");
    for (int i = 0; i < 3; ++i) ed.step_frame_headless();
    const size_t steps = ed.undo_depth_for_test(), count = ed.scene().object_count();
    ed.command("blockout join --union");
    ed.select_object(left);
    ed.command("blockout wait");
    ed.step_frame_headless();
    CHECK(a->active && b->active && ed.scene().object_count() == count && ed.undo_depth_for_test() == steps);
    ed.select_object_add(right);
    ed.command("blockout join --union");
    ed.command("blockout wait");
    ed.step_frame_headless();
    if (!meshops::boolean_available()) {
      CHECK(a->active && b->active && ed.scene().object_count() == count && ed.undo_depth_for_test() == steps);
      return;
    }
    CHECK(!a->active && !b->active && ed.scene().object_count() == count + 1);
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "Boolean Union");
    CHECK(ed.undo_depth_for_test() == steps + 1);
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.scene().object_count() == count);
    CHECK(ed.scene().find(left) && ed.scene().find(left)->active);
    CHECK(ed.scene().find(right) && ed.scene().find(right)->active);
  });
}
