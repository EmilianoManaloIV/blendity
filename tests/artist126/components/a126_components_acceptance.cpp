// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/scene/blockout_object.h"
#include "../../../src/scene/colliders.h"

namespace {

void open_inspector(Editor &ed) {
  ed.init_headless(1500, 1500);
  ed.viewport_device_for_test(1);
  ed.set_render_cache_verify(false);
  ed.record_buttons_for_test(true);
  ed.command("layout Default");
}

bool click_rect(Editor &ed, Recti r) {
  CHECK(!r.empty());
  if (r.empty()) return false;
  r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
  r34_steps(ed, 2);
  return true;
}

bool click_button(Editor &ed, const char *label) {
  Recti r;
  if (!ed.button_rect_for_test(label, r)) {
    std::printf("    missing control: %s\n", label);
  }
  return click_rect(ed, r);
}

bool click_toggle(Editor &ed, const char *label) {
  for (const auto &control : ed.ui_for_test().controls)
    if (control.label == label && std::string_view(control.kind) == "checkbox")
      return click_rect(ed, control.r.intersect(control.clip));
  std::printf("    missing checkbox: %s\n", label);
  return click_rect(ed, {});
}

bool choose_component(Editor &ed, const char *search, const char *name) {
  Recti add;
  if (!r509_scroll_to(ed, WindowKind::Inspector, "Add Component", add)) {
    CHECK(false);
    return false;
  }
  if (!click_rect(ed, add)) return false;
  for (const unsigned char c : std::string_view(search)) {
    platform::Event e;
    e.type = platform::EventType::Text;
    e.codepoint = c;
    ed.step_frame_headless({e});
  }
  const std::string key = std::string("menu:") + name;
  return click_button(ed, key.c_str());
}

bool has_review_row(const Editor &ed, const char *name, const char *reason) {
  for (const auto &entry : ed.ui_for_test().tooltip_texts)
    if (entry.second.rfind(std::string(name) + " (#", 0) == 0 &&
        entry.second.find(reason) != std::string::npos)
      return true;
  return false;
}

GameObject *make_mesh(Editor &ed, const char *name, Vec3 position) {
  auto *object = ed.scene().create(name);
  object->add<MeshFilter>()->mesh = primitives::cube();
  object->add<MeshRenderer>();
  object->set_local_position(position);
  return object;
}

}  // namespace

void test_a126_components_acceptance() {
  test("126 Inspector component review shows mixed reasons, cancels, rejects stale selection and applies in one Undo", [] {
    Editor ed;
    open_inspector(ed);

    const auto first = make_mesh(ed, "North mesh", {2, 1, 0})->id;
    const auto second = make_mesh(ed, "South mesh", {-2, 1, 0})->id;
    const auto empty = ed.scene().create("Empty target")->id;
    auto *trigger = ed.scene().create("Managed trigger", ed.scene().find(first));
    trigger->add<CompoundColliderComponent>()->managed_trigger = true;
    const auto locked = trigger->id;
    ed.commit_change("Create component review fixture");
    auto select_mixed = [&] {
      ed.select_for_test(empty, false);
      ed.select_for_test(locked, true);
      ed.select_for_test(first, true);
      ed.select_for_test(second, true);
      r34_steps(ed, 3);
    };
    auto has_outline = [&](uint64_t id) {
      const auto *object = ed.scene().find(id);
      return object && object->get<Outline>();
    };
    auto check_unmodified = [&] {
      CHECK(!has_outline(first) && !has_outline(second));
      CHECK(!has_outline(locked) && !has_outline(empty));
    };

    select_mixed();
    CHECK(ed.selection_size_for_test() == 4);
    const size_t before = ed.undo_steps_for_test();
    if (!choose_component(ed, "outl", Outline::kName)) return;
    check_unmodified();
    CHECK(ed.undo_steps_for_test() == before);
    CHECK(has_review_row(ed, "North mesh", "Compatible"));
    CHECK(has_review_row(ed, "South mesh", "Compatible"));
    CHECK(has_review_row(ed, "Empty target", "requires a mesh"));
    CHECK(has_review_row(ed, "Managed trigger", "locked"));

    if (!click_button(ed, "Cancel")) return;
    check_unmodified();
    CHECK(ed.undo_steps_for_test() == before);
    Recti apply;
    CHECK(!ed.button_rect_for_test("Apply to Compatible", apply));

    if (!choose_component(ed, "outl", Outline::kName)) return;
    // Move selection while the confirmation is open, as a script or another editor window can.
    ed.select_for_test(first, false);
    r34_steps(ed, 2);
    if (!click_button(ed, "Apply to Compatible")) return;
    check_unmodified();
    CHECK(ed.undo_steps_for_test() == before);

    select_mixed();
    if (!choose_component(ed, "outl", Outline::kName)) return;
    if (!click_button(ed, "Apply to Compatible")) return;
    CHECK(has_outline(first) && has_outline(second));
    CHECK(!has_outline(locked) && !has_outline(empty));
    CHECK(ed.undo_steps_for_test() == before + 1);

    ed.command("undo");
    r34_steps(ed, 3);
    check_unmodified();
    CHECK(ed.undo_steps_for_test() == before);
    const auto *saved_trigger = ed.scene().find(locked);
    CHECK(saved_trigger && saved_trigger->get<CompoundColliderComponent>() &&
          saved_trigger->get<CompoundColliderComponent>()->managed_trigger);
    ed.command("redo");
    r34_steps(ed, 3);
    CHECK(has_outline(first) && has_outline(second));
    CHECK(!has_outline(locked) && !has_outline(empty));
  });

  test("126 Inspector search adds Physics Door to an ordinary leaf as one undoable preset", [] {
    Editor ed;
    open_inspector(ed);
    auto *root = ed.scene().create("Door test Blockout");
    root->add<Blockout>();
    root->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
    root->add<MeshRenderer>();
    ed.select_for_test(root->id, false);
    ed.command("blockout add room box 4 3 4");
    auto *room = ed.active_object_for_test();
    CHECK(room && room->get<BlockoutPiece>());
    if (!room || !room->get<BlockoutPiece>()) return;
    room->set_local_position({0, 0, 0});
    r34_steps(ed, 2);
    ed.command("blockout add door single");
    const auto *door = ed.active_object_for_test();
    CHECK(door && door->get<BlockoutPiece>());
    if (!door || !door->get<BlockoutPiece>()) return;
    const auto door_id = door->id;
    r34_steps(ed, 3);
    ed.command("blockout wait");
    r34_steps(ed, 3);
    auto *current_door = ed.scene().find(door_id);
    CHECK(current_door);
    if (!current_door) return;
    uint64_t leaf_id = 0;
    for (auto *child : current_door->children) {
      const auto *leaf = child->get<BlockoutLeaf>();
      if (leaf && leaf->kind == kPartKindLeaf) leaf_id = child->id;
    }
    auto *leaf = ed.scene().find(leaf_id);
    CHECK(leaf && leaf->mesh_filter() && leaf->mesh_filter()->mesh);
    if (!leaf || !leaf->mesh_filter() || !leaf->mesh_filter()->mesh) return;
    CHECK(!leaf->get<ColliderComponent>() && !leaf->get<Rigidbody>());
    ed.select_for_test(leaf_id, false);
    r34_steps(ed, 3);
    const size_t before = ed.undo_steps_for_test();
    if (!choose_component(ed, "physics door", "Physics Door")) return;
    const auto *collider = leaf->get<ColliderComponent>();
    const auto *body = leaf->get<Rigidbody>();
    CHECK(collider && collider->shape == int(ColliderShape::Box) && collider->enabled);
    CHECK(body && body->enabled && body->is_kinematic && !body->use_gravity);
    CHECK(ed.undo_steps_for_test() == before + 1);
    ed.command("undo");
    r34_steps(ed, 3);
    leaf = ed.scene().find(leaf_id);
    CHECK(leaf && leaf->mesh_filter() && leaf->mesh_filter()->mesh &&
          !leaf->get<ColliderComponent>() && !leaf->get<Rigidbody>());
    CHECK(ed.undo_steps_for_test() == before);
  });

  test("126 Auto Colliders separates setup, pending wires, applied wires and collision enablement", [] {
    Editor ed;
    open_inspector(ed);
    auto *object = make_mesh(ed, "Collision test mesh", {0, 1, 0});
    ed.select_for_test(object->id, false);
    ed.commit_change("Create collision fixture");
    r34_steps(ed, 4);
    const size_t before = ed.undo_steps_for_test();
    const size_t base_wires = ed.collider_lines_for_test().ops.size();
    Recti r;
    CHECK(!ed.button_rect_for_test("Preview Colliders", r));
    // Round 1577 makes the first modifier reachable while collider setup stays optional.
    CHECK(ed.button_rect_for_test("Add Modifier", r));

    if (!choose_component(ed, "auto colliders", "Auto Colliders")) return;
    CHECK(ed.button_rect_for_test("Close Auto Collider Setup", r));
    CHECK(ed.undo_steps_for_test() == before && !object->get<CompoundColliderComponent>());
    if (!click_button(ed, "Preview Colliders")) return;
    CHECK(!object->get<ColliderComponent>() && !object->get<CompoundColliderComponent>());
    CHECK(ed.undo_steps_for_test() == before);
    CHECK(ed.collider_lines_for_test().ops.size() > base_wires);
    CHECK(!ed.button_rect_for_test("Close Auto Collider Setup", r));
    if (!click_toggle(ed, "Show Preview")) return;
    CHECK(ed.collider_lines_for_test().ops.size() == base_wires);
    CHECK(!object->get<CompoundColliderComponent>());
    if (!click_button(ed, "Cancel Preview")) return;
    CHECK(!object->get<CompoundColliderComponent>() && ed.undo_steps_for_test() == before);
    if (!click_button(ed, "Close Auto Collider Setup")) return;
    CHECK(!ed.button_rect_for_test("Preview Colliders", r));
    CHECK(ed.collider_lines_for_test().ops.size() == base_wires);
    if (!choose_component(ed, "auto colliders", "Auto Colliders")) return;
    if (!click_button(ed, "Preview Colliders") || !click_button(ed, "Apply Compound")) return;

    const auto *applied = object->get<CompoundColliderComponent>();
    CHECK(applied && applied->enabled && !applied->data.empty());
    if (!applied) return;
    const auto data = applied->data;
    const size_t applied_wires = ed.collider_lines_for_test().ops.size();
    CHECK(applied_wires > base_wires);
    CHECK(ed.undo_steps_for_test() == before + 1);
    if (!click_button(ed, "Preview Colliders")) return;
    const size_t both_wires = ed.collider_lines_for_test().ops.size();
    CHECK(both_wires > applied_wires);
    if (!click_toggle(ed, "Show Applied Colliders")) return;
    const size_t preview_wires = ed.collider_lines_for_test().ops.size();
    CHECK(preview_wires > base_wires && preview_wires < both_wires);
    if (!click_toggle(ed, "Show Preview")) return;
    CHECK(ed.collider_lines_for_test().ops.size() == base_wires);
    CHECK(applied->enabled && applied->data == data);
    CHECK(ed.undo_steps_for_test() == before + 1);
    if (!click_button(ed, "Cancel Preview") || !click_toggle(ed, "Show Applied Colliders")) return;
    CHECK(ed.collider_lines_for_test().ops.size() == applied_wires);
    if (!click_toggle(ed, "Collision Enabled")) return;
    CHECK(!applied->enabled && applied->data == data);
    CHECK(ed.collider_lines_for_test().ops.size() == base_wires);
  });
}
