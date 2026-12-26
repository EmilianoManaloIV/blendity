// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/profiles.h"
#include "../../src/scene/ac123/save.h"
#include "../../src/scene/ac123/sweep.h"
#include "../../src/scene/blockout_object.h"
#include "../../src/scene/colliders.h"

#include <limits>

namespace {
uint64_t add_cube(Editor &ed) {
  ed.command("create Cube");
  ed.step_frame_headless();
  auto *cube = ed.selected_object();
  CHECK(cube && cube->get<MeshFilter>());
  return cube ? cube->id : 0;
}

CompoundColliderComponent *saved(Editor &ed, uint64_t id) {
  auto *g = ed.scene().find(id);
  return g ? g->get<CompoundColliderComponent>() : nullptr;
}

void finish(Editor &ed) {
  auto &c = ed.auto_colliders();
  // Pump normal frames, including job delivery. Guard a stuck job without measuring speed.
  for (int i = 0; i < 1000 && c.busy(); ++i) ed.step_frame_headless();
  CHECK(!c.busy());
}

bool ready(Editor &ed, uint64_t id) {
  auto &c = ed.auto_colliders();
  CHECK(c.preview(ed, id));
  finish(ed);
  CHECK(c.pending(id) && !c.pending(id)->parts.empty());
  return c.pending(id) != nullptr;
}
}  // namespace

void run_ac123_editor_tests() {
  test("1005: Auto chooses per mesh, preserves disabled roles and accepts overrides", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    if (!id) return;
    std::string report;
    CHECK(ed.auto_fit_collision(id, report));
    ed.step_frame_headless();
    auto *cc = saved(ed, id);
    CHECK(cc && cc->enabled && !ed.scene().find(id)->get<ColliderComponent>());
    if (!cc) return;
    const auto original = cc->data;
    CHECK(ed.set_collision_enabled(id, false));
    CHECK(!ed.auto_fit_collision(id, report) && !cc->enabled && cc->data == original);
    CHECK(ed.set_collision_enabled(id, true));
    CHECK(ed.set_collision_type(id, CollisionType::Mesh, true, report));
    CHECK(!ed.auto_fit_collision(id, report));
    CHECK(ed.set_collision_type(id, CollisionType::Primitive, true, report));
    CHECK(cc->enabled && cc->data == original);
    ed.step_frame_headless();
    auto *floor = ed.scene().create("Open surface");
    floor->add<MeshFilter>()->mesh = primitives::plane(2, 1);
    ed.commit_change("Open surface");
    ed.step_frame_headless();  // Finish creating the object before the separate Auto Fit action.
    const auto depth = ed.undo_depth_for_test();
    const auto fid = floor->id;
    CHECK(ed.auto_fit_collision(fid, report));
    auto *single = floor->get<ColliderComponent>();
    CHECK(single && single->shape == 4 && single->enabled);
    ed.step_frame_headless();
    CHECK(ed.undo_depth_for_test() == depth + 1);
    ed.command("undo");
    CHECK(ed.scene().find(fid) && !ed.scene().find(fid)->get<ColliderComponent>());
    ed.command("redo");
    CHECK(ed.scene().find(fid) && ed.scene().find(fid)->get<ColliderComponent>());
    auto *body = ed.scene().create("Moving");
    body->add<MeshFilter>()->mesh = primitives::cube();
    body->add<Rigidbody>();
    CHECK(!ed.auto_fit_collision(body->id, report) && !body->get<ColliderComponent>());
  });
  test("1006: Auto picks exact treads for a joined flight and allows mesh overrides", [] {
    if (!blockout::crisp_available()) return;
    Editor ed;
    ed.init_headless(800, 500);
    auto *root = ed.scene().create("Flight");
    root->add<Blockout>();
    auto *bp = ed.scene().create("Steps", root)->add<BlockoutPiece>();
    blockout_preset_defaults(*bp, kPresetStairsL);
    blockout_preset_numbers(*bp, {2, 3.5f, 3.5f, 10});
    bp->fill_under = true;
    ed.commit_change("Build stairs");
    ed.command("blockout wait");
    ed.step_frame_headless();
    std::string why;
    CHECK(ed.auto_fit_collision(root->id, why));
    std::printf("    %s\n", why.c_str());
    auto *flight = saved(ed, root->id);
    CHECK(flight && flight->enabled && !root->get<ColliderComponent>());
    if (!flight) return;
    const auto original = flight->data;
    CHECK(ed.set_collision_type(root->id, CollisionType::Mesh, true, why));
    const auto *single = root->get<ColliderComponent>();
    CHECK(single && single->enabled && single->shape == 4);
    CHECK(ed.set_collision_type(root->id, CollisionType::Primitive, true, why));
    std::vector<ColliderPart> parts;
    CHECK(flight->enabled && flight->data == original);
    CHECK(compound_parts(*root, parts) && parts.size() == 20);
  });
  test("1004: a saved trigger survives a Mesh override and independent bounds sensor", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    if (!id || !ready(ed, id)) return;
    CHECK(ed.auto_colliders().apply(ed));
    auto *cc = saved(ed, id);
    if (!cc) return;
    ac123::Compound set;
    CHECK(ac123::decode_compound(cc->data, id, set));
    for (auto &part : set.parts) part.trigger = true;
    CHECK(ac123::encode_compound(set, cc->data));
    ed.commit_change("Make trigger volume");
    std::string error;
    auto change = [&](CollisionType type, bool on) {
      CHECK(ed.set_collision_type(id, type, on, error));
      ed.step_frame_headless();
    };
    change(CollisionType::Bounds, true);
    change(CollisionType::Trigger, false);
    CHECK(ed.set_collision_enabled(id, true));
    auto *g = ed.scene().find(id);
    CHECK(ac123::installed_compound(*g, set));
    change(CollisionType::Trigger, false);
    change(CollisionType::Mesh, true);
    change(CollisionType::Mesh, false);
    change(CollisionType::Trigger, true);
    CHECK(!g->get<ColliderComponent>() && ac123::installed_compound(*g, set));
    change(CollisionType::Bounds, false);
    CHECK(ac123::installed_compound(*g, set));
    CHECK(g->children.size() == 1);
    if (!g->children.empty()) CHECK(!ac123::installed_compound(*g->children.front(), set));
  });
  test("1004: switch fitted solids and mesh independently of one saved trigger, with Undo", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    if (!id) return;
    std::string error;
    auto choose = [&](CollisionType type, bool enabled) {
      const auto depth = ed.undo_depth_for_test();
      const bool changed = ed.set_collision_type(id, type, enabled, error);
      if (!changed) std::printf("    collision choice failed: %s\n", error.c_str());
      ed.step_frame_headless();
      CHECK(changed && ed.undo_depth_for_test() == depth + 1);
      return changed;
    };
    if (!choose(CollisionType::Primitive, true)) return;
    auto *initial = saved(ed, id);
    CHECK(initial && initial->data.compare(0, 3, "cc1") == 0);
    if (!initial) return;
    const auto data = initial->data;
    auto check_solid = [&](Scene &scene, bool mesh) {
      auto *owner = scene.find(id);
      auto *cc = owner ? owner->get<CompoundColliderComponent>() : nullptr;
      CHECK(cc && cc->data == data && cc->enabled == !mesh);
      if (!owner) return;
      auto *single = owner->get<ColliderComponent>();
      std::vector<ColliderPart> parts;
      if (mesh) {
        CHECK(single && single->enabled && single->shape == 4);
        CHECK(!compound_parts(*owner, parts));
      } else {
        CHECK(!single && compound_parts(*owner, parts) && !parts.empty());
      }
    };
    auto check_trigger = [&](Scene &scene, bool enabled) {
      auto *owner = scene.find(id);
      CHECK(owner && owner->children.size() == 1);
      if (!owner || owner->children.size() != 1) return;
      auto *child = owner->children.front();
      auto *cc = child->get<CompoundColliderComponent>();
      CHECK(cc && cc->managed_trigger);
      ac123::Compound active;
      CHECK(ac123::installed_compound(*child, active) == enabled);
      if (enabled) CHECK(active.parts.size() == 1 && active.parts[0].trigger && active.parts[0].shape == ac123::Shape::Box);
    };
    check_solid(ed.scene(), false);
    if (!choose(CollisionType::Trigger, true)) return;
    check_trigger(ed.scene(), true);
    if (!choose(CollisionType::Mesh, true)) return;
    check_solid(ed.scene(), true);
    check_trigger(ed.scene(), true);
    ed.command("undo");
    check_solid(ed.scene(), false);
    check_trigger(ed.scene(), true);
    ed.command("redo");
    check_solid(ed.scene(), true);
    if (!choose(CollisionType::Trigger, false)) return;
    check_trigger(ed.scene(), false);
    check_solid(ed.scene(), true);
    if (!choose(CollisionType::Trigger, true) || !choose(CollisionType::Primitive, true)) return;
    check_solid(ed.scene(), false);
    check_trigger(ed.scene(), true);
    Scene back;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, error));
    check_solid(back, false);
    check_trigger(back, true);
  });

  test("1004: returning from Mesh to Primitive restores an authored single capsule", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    if (!id) return;
    auto *capsule = ed.scene().find(id)->add<ColliderComponent>();
    capsule->shape = 2;
    capsule->fit = false;
    capsule->radius = 0.375f;
    capsule->height = 1.75f;
    capsule->center = {0.125f, 0.25f, -0.5f};
    ed.commit_change("Author capsule");
    std::string error;
    CHECK(ed.set_collision_type(id, CollisionType::Mesh, true, error));
    ed.step_frame_headless();
    // Recreate the override from the saved Undo entry before switching back.
    ed.command("undo");
    ed.command("redo");
    auto *owner = ed.scene().find(id);
    CHECK(owner);
    if (!owner) return;
    auto *mesh = owner->get<ColliderComponent>();
    CHECK(mesh && mesh->enabled && mesh->shape == 4);
    CHECK(ed.set_collision_type(id, CollisionType::Primitive, true, error));
    auto *restored = ed.scene().find(id)->get<ColliderComponent>();
    CHECK(restored && restored->enabled && restored->shape == 2 && !restored->fit);
    CHECK(restored && restored->radius == 0.375f && restored->height == 1.75f);
    CHECK(restored && restored->center.x == 0.125f && restored->center.y == 0.25f && restored->center.z == -0.5f);
    CHECK(!saved(ed, id));
  });

  test("0994: a whole folder fits two live rooms once and Undo leaves an unrelated room alone", [] {
    using namespace ac123;
    Editor ed;
    ed.init_headless(1260, 2300);
    ed.viewport_device_for_test(1);
    ed.set_render_cache_verify(false);
    auto *folder = ed.scene().create("Units");
    auto unit = [&](const char *name, GameObject *parent, float x) {
      auto *root = ed.scene().create(name, parent);
      root->add<Blockout>();
      root->set_world_position({x, 0, 0});
      auto *piece = ed.scene().create("Room", root)->add<BlockoutPiece>();
      piece->room = true;
      piece->size = {4, 2.6f, 4};
      piece->wall = piece->floor = piece->ceiling = 0.2f;
      return root->id;
    };
    const auto a = unit("A", folder, 0), b = unit("B", folder, 6), other = unit("Other", nullptr, 12);
    ed.commit_change("Build three units");
    ed.command("blockout wait");
    ed.select_for_test(folder->id, false);
    ed.record_buttons_for_test(true);
    r34_steps(ed, 3);
    const auto depth = ed.undo_depth_for_test();
    auto click = [&](const char *name) {
      Recti r;
      if (!ed.button_rect_for_test(name, r) || r.empty()) return false;
      r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
      r34_steps(ed, 2);
      return true;
    };
    Recti row;
    CHECK(!ed.button_rect_for_test("Select Blockout Results", row));
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    CHECK(!saved(ed, a) && !saved(ed, b) && !saved(ed, other));
    CHECK(ed.undo_depth_for_test() == depth);
    CHECK(click("Select Blockout Results"));
    CHECK(ed.selection_size_for_test() == 2);
    CHECK(click("Preview Selected Objects"));
    finish(ed);
    auto &batch = ed.auto_colliders().batch;
    CHECK(batch.rows().size() == 2);
    r34_steps(ed, 2);
    for (auto id : {a, b}) {
      const auto label = ed.scene().find(id)->name + " #" + std::to_string(id);
      Recti r{};
      for (const auto &control : ed.ui_for_test().controls)
        if (control.label == label) r = control.r;
      CHECK(!r.empty());
      if (r.empty()) return;
      r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
      r34_steps(ed, 2);
    }
    CHECK(click("Apply Checked Objects"));
    CHECK(saved(ed, a) && saved(ed, b) && !saved(ed, other));
    CHECK(ed.undo_depth_for_test() == depth + 1);
    for (auto id : {a, b}) {
      Compound set;
      auto *owner = ed.scene().find(id);
      CHECK(owner && installed_compound(*owner, set));
      CHECK(set.parts.size() >= 6 && set.parts.size() <= 32);
      for (const auto &part : set.parts) CHECK(part.shape == ac123::Shape::Box && !part.trigger);
    }
    ed.command("undo");
    CHECK(!saved(ed, a) && !saved(ed, b) && !saved(ed, other));
    ed.command("redo");
    CHECK(saved(ed, a) && saved(ed, b) && !saved(ed, other));
    ed.command("blockout wait");
    for (auto id : {a, b}) {
      Compound set;
      auto *owner = ed.scene().find(id);
      CHECK(owner && installed_compound(*owner, set));
      CHECK(sweep_route(set.parts, {{-1, -1.27f, 0}, {1, -1.27f, 0}}).state == SweepState::Clear);
      CHECK(sweep_route(set.parts, {{0, -1.27f, 0}, {3, -1.27f, 0}}).state == SweepState::Blocked);
    }
  });

  test("0990: Architecture preserves both room interiors, the doorway and solid walls before and after Apply", [] {
    using namespace ac123;
    for (int layout = 0; layout < 3; ++layout) {
      const bool door = layout == 0, detached = layout == 2;
      Editor ed;
      ed.init_headless(800, 500);
      ed.command("blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6");
      ed.command("blockout wait");
      ed.command(detached ? "blockout draw room auto at 5 0 0 normal 0 1 0 size 4 4 2.6" :
                            "blockout draw room auto at 4.2 0 0 normal 0 1 0 size 4 4 2.6");
      ed.command("blockout wait");
      if (door) {
        ed.command("blockout add door");
        ed.command("blockout wait");
      }
      auto *piece = ed.selected_object();
      auto *owner = piece ? piece->parent : nullptr;
      CHECK(owner && owner->get<Blockout>());
      if (!owner) return;
      const auto id = owner->id;
      ed.command("blockout bake");
      ed.select_for_test(id, false);
      ed.step_frame_headless();
      owner = ed.scene().find(id);
      CHECK(owner && owner->get<BlockoutBaked>());
      auto &c = ed.auto_colliders();
      choose_preset(c.options, int(ProfileId::Architecture));
      c.options.radius = 0.30f;
      c.options.height = 1.80f;
      if (!ready(ed, id)) return;
      auto verify = [&](const Compound &set) {
        CHECK(!set.parts.empty() && set.parts.size() <= 32);
        for (const auto &p : set.parts) CHECK(!p.trigger && p.shape == ac123::Shape::Box);
        auto cross = [&](float x, float end, float z, float y = 0.03f, float height = 1.8f) {
          SweepProfile avatar;
          avatar.height = height;
          return sweep_route(set.parts, {{x,y,z},{end,y,z}}, avatar).state;
        };
        CHECK(cross(1,3,2) == SweepState::Clear);
        CHECK(cross(6,7.5f,2) == SweepState::Clear);
        CHECK(cross(3,6,2) == (door ? SweepState::Clear : SweepState::Blocked));
        CHECK(cross(6,3,2) == (door ? SweepState::Clear : SweepState::Blocked));
        CHECK(cross(3,6,1) == SweepState::Blocked);
        CHECK(cross(3,6,3) == SweepState::Blocked);
        CHECK(cross(3,6,2,0.03f,2.2f) == SweepState::Blocked);  // lintel
        CHECK(cross(1,3,2,-0.05f) == SweepState::Blocked);      // floor
        CHECK(cross(1,-1,2) == SweepState::Blocked);           // outside wall
      };
      verify(*c.pending(id));
      CHECK(!saved(ed,id));
      CHECK(c.apply(ed));
      Compound installed;
      owner = ed.scene().find(id);
      CHECK(owner && installed_compound(*owner,installed));
      verify(installed);
    }
  });

  test("0981: the active collider has dim through-wall edges while background shapes stay depth tested", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto first = add_cube(ed);
    if (!first) return;
    ed.scene().find(first)->add<ColliderComponent>();
    const auto depth = ed.undo_depth_for_test();
    const auto lines = ed.collider_lines_for_test();
    size_t hidden = 0;
    for (const auto &op : lines.ops) {
      if (!op.depth_test) { ++hidden; CHECK((op.color >> 24) < 128); }
    }
    CHECK(hidden && lines.ops.size() >= hidden * 2);
    CHECK(ed.undo_depth_for_test() == depth);
    const auto second = add_cube(ed);
    if (!second) return;
    const auto background = ed.collider_lines_for_test();
    CHECK(!background.ops.empty());
    for (const auto &op : background.ops) CHECK(op.depth_test);
    ed.select_for_test(first, true);
    const auto key = ed.overlay_key_for_test();
    ed.select_for_test(second, true);
    CHECK(ed.overlay_key_for_test() != key);
    ed.select_for_test(second, false);
    if (!ready(ed, second)) return;
    CHECK(ed.auto_colliders().apply(ed));
    const auto applied = ed.collider_lines_for_test();
    CHECK(std::any_of(applied.ops.begin(), applied.ops.end(), [](const auto &op) { return !op.depth_test; }));
    CHECK(ed.set_collision_enabled(second, false));
    const auto disabled = ed.collider_lines_for_test();
    for (const auto &op : disabled.ops) CHECK(op.depth_test);
  });
  test("0976: hiding a preview preserves pending data, saved collision toggles persist and undo", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    auto &c = ed.auto_colliders();
    if (!ready(ed, id)) return;
    const auto depth = ed.undo_depth_for_test();
    const auto part = c.pending(id)->parts.front().id;
    CHECK(c.overlay.mode == ac123::OverlayMode::XRay);
    c.overlay.mode = ac123::OverlayMode::Collision;
    c.overlay.visible = false;
    ed.step_frame_headless();
    CHECK(c.pending(id) && !c.pending(id)->parts.empty() && c.pending(id)->parts.front().id == part);
    CHECK(!saved(ed, id) && ed.undo_depth_for_test() == depth);
    c.overlay.visible = true;
    CHECK(c.apply(ed));
    if (!saved(ed, id)) return;
    const auto bytes = saved(ed, id)->data;
    CHECK(ed.set_collision_enabled(id, false));
    CHECK(!ed.set_collision_enabled(id, false));
    ed.step_frame_headless();
    CHECK(ed.undo_depth_for_test() == depth + 2);
    Scene back;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, error));
    auto *owner = back.find(id);
    auto *component = owner ? owner->get<CompoundColliderComponent>() : nullptr;
    CHECK(component && !component->enabled && component->data == bytes);
    ed.command("undo");
    CHECK(saved(ed, id) && saved(ed, id)->enabled && saved(ed, id)->data == bytes);
    ed.command("redo");
    CHECK(saved(ed, id) && !saved(ed, id)->enabled && saved(ed, id)->data == bytes);
    CHECK(ed.set_collision_enabled(id, true));
    CHECK(saved(ed, id) && saved(ed, id)->enabled && saved(ed, id)->data == bytes);
    ed.step_frame_headless();
    auto *g = ed.scene().find(id);
    if (!g) return;
    auto *single = g->add<ColliderComponent>();
    CHECK(ed.set_collision_enabled(id, false));
    CHECK(!single->enabled && saved(ed, id) && saved(ed, id)->enabled);
    CHECK(ed.set_collision_enabled(id, true) && single->enabled);
  });

  test("0959: Preview changes nothing, Apply and replacement each take one Undo", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed), other = add_cube(ed);
    const auto depth = ed.undo_depth_for_test();
    if (!ready(ed, id)) return;
    CHECK(!saved(ed, id) && !saved(ed, other));
    CHECK(ed.undo_depth_for_test() == depth);
    CHECK(c.apply(ed));
    CHECK(!c.pending(id) && !c.apply(ed));
    CHECK(ed.undo_depth_for_test() == depth + 1);
    CHECK(saved(ed, id) && !saved(ed, id)->data.empty() && !saved(ed, other));
    if (!saved(ed, id)) return;
    const auto initial = saved(ed, id)->data;
    c.options.limit = 31;  // Change the saved settings without consuming the profile excess tolerance.
    if (!ready(ed, id)) return;
    CHECK(saved(ed, id) && saved(ed, id)->data == initial);
    c.scene_limit = 0;
    CHECK(!c.apply(ed));
    CHECK(saved(ed, id) && saved(ed, id)->data == initial);
    CHECK(ed.undo_depth_for_test() == depth + 1);
    c.scene_limit = c.pending(id) ? c.pending(id)->parts.size() : 0;
    CHECK(c.apply(ed));  // Count the replacement once, without the previous parts.
    CHECK(ed.undo_depth_for_test() == depth + 2);
    CHECK(saved(ed, id) && saved(ed, id)->data != initial);
    ed.command("undo");
    CHECK(saved(ed, id) && saved(ed, id)->data == initial);
    if (!ready(ed, id)) return;
    ed.command("undo");
    CHECK(!c.pending(id) && !saved(ed, id));
    CHECK(ed.scene().find(other) && !saved(ed, other));
    CHECK(c.preview(ed, id));
    ed.command("redo");
    finish(ed);
    CHECK(!c.pending(id) && saved(ed, id) && saved(ed, id)->data == initial);
  });

  test("0959: newer requests supersede old fits and Cancel discards in-flight work", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto a = add_cube(ed), b = add_cube(ed);
    CHECK(c.preview(ed, a));
    if (!ready(ed, b)) return;
    CHECK(!c.pending(a) && c.overlay.owner == b);
    auto part = c.pending(b)->parts.front();
    part.material = "Stone";
    CHECK(c.edit(part));
    CHECK(!c.toggle_shell(0));
    CHECK(!c.busy() && c.pending(b) && c.pending(b)->parts.front().material == "Stone");
    CHECK(c.status.find("Keep at least one") != std::string::npos);
    c.cancel();
    CHECK(!c.pending(b) && c.overlay.samples.empty() && !c.apply(ed));
    CHECK(c.preview(ed, a));
    c.cancel();
    ed.step_frame_headless();
    CHECK(!c.busy() && !c.pending(a) && !c.apply(ed));
    CHECK(!saved(ed, a) && !saved(ed, b));
    CHECK(!c.preview(ed, 0));
    if (!ready(ed, b)) return;
    ed.scene().find(b)->add<ColliderComponent>();
    CHECK(!c.apply(ed) && !saved(ed, b));
    CHECK(!c.preview(ed, b));
  });

  test("0959: F9 adjustments invalidate manual previews and auto refit follows the latest edit", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    ed.command("fsel facing 0 1 0");
    ed.command("editop extrude");
    ed.step_frame_headless();
    CHECK(ed.last_op_valid_for_test());
    if (!ready(ed, id)) return;
    const auto first = c.overlay.source;
    platform::Event key{};
    key.type = platform::EventType::KeyDown;
    key.key = platform::KEY_F9;
    ed.step_frame_headless({key});
    key.type = platform::EventType::KeyUp;
    ed.step_frame_headless({key});
    ed.command("redo amount 1");  // Same run_last_op(false) as the F9 amount field.
    CHECK(!c.apply(ed));
    ed.step_frame_headless();
    CHECK(!c.pending(id) && !c.busy());
    if (!ready(ed, id)) return;
    const auto second = c.overlay.source;
    CHECK(first != second);
    c.auto_refit = true;
    ed.command("redo amount 2");
    ed.step_frame_headless();
    CHECK(!c.pending(id));
    ed.command("redo amount 3");
    for (int i = 0; i < 1000 && !c.pending(id); ++i) ed.step_frame_headless();
    CHECK_NEAR(ed.last_op_amount_for_test(), 3.0f, 1e-5f);
    CHECK(c.pending(id) && c.overlay.source != second && !saved(ed, id));
    const auto latest = c.overlay.source;
    if (ready(ed, id)) CHECK(c.overlay.source == latest);
  });

  test("0959: refitting an applied collider leaves the saved parts in place until Apply", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    auto &c = ed.auto_colliders();
    c.auto_refit = true;
    if (!ready(ed, id)) return;
    const auto first = c.overlay.source;
    CHECK(c.apply(ed));
    if (!saved(ed, id)) return;
    const auto initial = saved(ed, id)->data;
    ed.step_frame_headless();
    CHECK(!c.busy() && !c.pending(id));
    auto &mesh = ed.scene().find(id)->get<MeshFilter>()->mesh;
    mesh_make_mutable(mesh);
    for (auto &p : mesh->positions) p.x *= 2;
    mesh->touch();
    ed.commit_change("Stretch the box");
    for (int i = 0; i < 1000 && !c.pending(id); ++i) ed.step_frame_headless();
    CHECK(c.pending(id) && c.overlay.source != first);
    CHECK(saved(ed, id) && saved(ed, id)->data == initial);
    c.cancel();
    ed.step_frame_headless();
    CHECK(!c.pending(id) && !c.busy() && !c.apply(ed));
  });

  test("0959: new scenes and independent scratch projects cannot inherit an old preview", [] {
    const auto base = test_run_dir(test_dir(), test_run_stamp(), 959);
    const char *env = std::getenv("BLENDITY_PROJECT");
    struct RestoreProject {
      std::string project, assets;
      ~RestoreProject() {
        if (project.empty()) clear_env("BLENDITY_PROJECT");
        else set_env("BLENDITY_PROJECT", project);
        set_asset_root(assets);
      }
    } restore{env ? env : "", asset_root()};
    uint64_t previous = 0;
    for (const char *folder : {"one", "two"}) {
      const auto root = fs::join(base, folder);
      CHECK(fs::make_dirs(fs::join(root, "Assets")));
      set_env("BLENDITY_PROJECT", root);
      Editor ed;
      ed.init_headless(800, 500);
      auto &c = ed.auto_colliders();
      ed.command("newscene");
      const auto id = add_cube(ed);
      CHECK(!previous || id == previous);
      CHECK(!c.busy() && !c.pending(id) && !c.apply(ed));
      previous = id;
      if (!ready(ed, id)) break;
      ed.command("newscene");
      CHECK(add_cube(ed) == id);
      CHECK(!c.pending(id) && !c.apply(ed) && !saved(ed, id));
      CHECK(c.preview(ed, id));
      ed.command("newscene");
      ed.step_frame_headless();
      CHECK(!c.busy() && !c.pending(id));
      CHECK(c.preview(ed, add_cube(ed)));  // Close the editor with a fit outstanding.
    }
  });

  test("0959: a supported world segment reports obstruction and replaces clearance markers on reroute", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    ed.scene().find(id)->set_local_position({10, 0, 0});
    ed.commit_change("Move route obstacle");
    if (!ready(ed, id)) return;
    const auto depth = ed.undo_depth_for_test();
    ac123::WalkGraph graph;
    graph.feet = {{7, 0, 0}, {13, 0, 0}};
    graph.links = {{0, 1, false}};
    graph.complete = true;
    CHECK(c.route(ed, graph, 0, 1).state == ac123::SweepState::Blocked);
    CHECK(c.overlay.owner == id && c.overlay.mode == ac123::OverlayMode::Clearance);
    bool blocked = false;
    for (const auto &sample : c.overlay.samples)
      if (sample.mode == ac123::OverlayMode::Clearance && sample.state == ac123::Observation::Blocked)
        blocked = true;
    CHECK(blocked);
    graph.feet = {{7, 0, 4}, {13, 0, 4}};
    CHECK(c.route(ed, graph, 0, 1).state == ac123::SweepState::Clear);
    int count = 0;
    for (const auto &sample : c.overlay.samples) {
      if (sample.mode != ac123::OverlayMode::Clearance) continue;
      CHECK(sample.state == ac123::Observation::Pass);
      CHECK_NEAR(sample.local.z, 4.0f, 1e-5f);
      CHECK_NEAR(sample.local.x, count == 0 ? -3.0f : 3.0f, 1e-5f);
      ++count;
    }
    CHECK(count == 2 && !saved(ed, id) && ed.undo_depth_for_test() == depth);
    CHECK(c.require_segment(ed, graph.feet[0], graph.feet[1]));
    CHECK(!c.require_segment(ed, {7, 0, 0}, {13, 0, 0}));
    CHECK(c.pending(id) && !c.pending(id)->parts.empty());
    if (!c.pending(id) || c.pending(id)->parts.empty()) return;
    auto part = c.pending(id)->parts.front();
    part.layer = 2;  // A valid override keeps the clearance check independent of material resolution.
    CHECK(c.edit(part));
    CHECK(!saved(ed, id) && ed.undo_depth_for_test() == depth);
    CHECK(c.apply(ed));
    CHECK(saved(ed, id) && ed.undo_depth_for_test() == depth + 1);
  });

  test("0959: two protected boxes survive Apply, scene reload and another fit", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    if (!ready(ed, id)) return;
    ac123::PartEdit protect;
    protect.action = ac123::PartAction::Protect;
    for (float x : {3.0f, 6.0f}) {
      protect.value = {x, 0, 0};
      protect.corner = {x + 1, 1, 1};
      CHECK(c.gesture(0, protect));
    }
    CHECK(!saved(ed, id));
    for (int pass = 0; pass < 2; ++pass) {
      if (pass && !ready(ed, id)) return;
      CHECK(c.apply(ed));
      Scene back;
      std::string error;
      CHECK(load_scene_text(save_scene_text(ed.scene()), back, error));
      auto *owner = back.find(id);
      auto *component = owner ? owner->get<CompoundColliderComponent>() : nullptr;
      CHECK(component);
      if (!component) return;
      ac123::Compound set;
      ac123::Exclusions exclusions;
      CHECK(ac123::decode_compound(component->data, id, set, &exclusions));
      CHECK(exclusions.boxes.size() == 2);
      if (exclusions.boxes.size() != 2) return;
      CHECK_NEAR(exclusions.boxes[0].center.x, 3.5f, 1e-5f);
      CHECK_NEAR(exclusions.boxes[1].center.x, 6.5f, 1e-5f);
    }
  });

  test("0959: excluding a shell keeps reviewed edits on refusal and only omits the chosen box", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    auto &c = ed.auto_colliders();
    auto &mesh = ed.scene().find(id)->get<MeshFilter>()->mesh;
    mesh_make_mutable(mesh);
    const auto faces = mesh->face_count();
    const Mesh copy = *mesh;
    meshops::append_mesh(*mesh, copy, Mat4::translate({4, 0, 0}));
    mesh->touch();
    ed.commit_change("Two closed shells");
    ed.step_frame_headless();
    const auto depth = ed.undo_depth_for_test();
    if (!ready(ed, id)) return;
    CHECK(c.pending(id)->parts.size() == 2);
    if (c.pending(id)->parts.size() != 2) return;
    const auto &parts = c.pending(id)->parts;
    auto right = parts[0].center.x > 2 ? parts[0] : parts[1];
    right.material = "Stone";
    CHECK(c.edit(right));
    CHECK(c.toggle_shell(faces));
    CHECK(c.busy() && !c.apply(ed));
    finish(ed);
    CHECK(c.pending(id) && c.pending(id)->parts.size() == 2);
    if (!c.pending(id)) return;
    bool retained = false;
    for (const auto &part : c.pending(id)->parts)
      if (part.id == right.id && part.material == "Stone") retained = true;
    CHECK(retained && !saved(ed, id) && ed.undo_depth_for_test() == depth);
    c.cancel();
    if (!ready(ed, id)) return;
    CHECK(c.toggle_shell(faces));
    finish(ed);
    CHECK(c.pending(id) && c.pending(id)->parts.size() == 1);
    if (!c.pending(id) || c.pending(id)->parts.size() != 1) return;
    CHECK_NEAR(c.pending(id)->parts.front().center.x, 0.0f, 1e-5f);
    CHECK(!c.toggle_shell(0));
    CHECK(c.apply(ed));
    CHECK(saved(ed, id) && ed.undo_depth_for_test() == depth + 1);
    if (!saved(ed, id)) return;
    ac123::Compound set;
    ac123::Exclusions exclusions;
    CHECK(ac123::decode_compound(saved(ed, id)->data, id, set, &exclusions));
    CHECK(exclusions.faces.size() == size_t(faces) && set.parts.size() == 1);
    if (!ready(ed, id)) return;
    CHECK(c.pending(id)->parts.size() == 1);
    CHECK(c.toggle_shell(faces + 1));
    finish(ed);
    CHECK(c.pending(id) && c.pending(id)->parts.size() == 2);
  });

  test("0959: splitting warns before Apply and a refused refit preserves the saved halves", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    auto &c = ed.auto_colliders();
    if (!ready(ed, id)) return;
    ac123::PartEdit split;
    split.action = ac123::PartAction::Split;
    CHECK(c.gesture(c.pending(id)->parts.front().id, split));
    CHECK(c.pending(id) && c.pending(id)->parts.size() == 2);
    CHECK(c.status.find("prevents later refit") != std::string::npos);
    CHECK(c.apply(ed));
    CHECK(saved(ed, id));
    if (!saved(ed, id)) return;
    const auto bytes = saved(ed, id)->data;
    CHECK(c.preview(ed, id));
    finish(ed);
    CHECK(!c.pending(id) && !c.apply(ed));
    CHECK(saved(ed, id) && saved(ed, id)->data == bytes);
  });

  test("0959: batch refusal is atomic and one Undo removes only the chosen sets", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto a = add_cube(ed), b = add_cube(ed), other = add_cube(ed);
    const auto depth = ed.undo_depth_for_test();
    CHECK(c.preview_batch(ed, {b, a, other, b}));
    finish(ed);
    CHECK(c.batch.rows().size() == 3);
    CHECK(!c.apply_batch(ed));
    CHECK(c.batch.choose(a, true) && c.batch.choose(b, true));
    c.scene_limit = 1;
    CHECK(!c.apply_batch(ed));
    CHECK(ed.undo_depth_for_test() == depth && !saved(ed, a) && !saved(ed, b));
    c.scene_limit = 4096;
    CHECK(c.apply_batch(ed));
    CHECK(saved(ed, a) && saved(ed, b) && !saved(ed, other));
    CHECK(ed.undo_depth_for_test() == depth + 1);
    ed.command("undo");
    CHECK(!saved(ed, a) && !saved(ed, b) && !saved(ed, other));
    CHECK(ed.scene().find(a) && ed.scene().find(b) && ed.scene().find(other));
    CHECK(c.preview_batch(ed, {a, b}));
    finish(ed);
    CHECK(c.batch.choose(a, true) && c.batch.choose(b, true));
    ed.scene().find(b)->add<ColliderComponent>();
    CHECK(!c.apply_batch(ed));
    CHECK(!saved(ed, a) && !saved(ed, b) && ed.undo_depth_for_test() == depth);
  });

  test("0959: Moving Objects requires a valid enabled Rigidbody and never installs a static fallback", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    const auto depth = ed.undo_depth_for_test();
    ac123::choose_preset(c.options, int(ac123::ProfileId::MovingObjects));
    CHECK(!c.preview(ed, id) && !c.apply(ed));
    auto *body = ed.scene().find(id)->add<Rigidbody>();
    body->enabled = false;
    CHECK(!c.preview(ed, id) && !c.apply(ed));
    ac123::choose_preset(c.options, int(ac123::ProfileId::Architecture));
    if (!ready(ed, id)) return;
    CHECK(!c.pending(id)->moving);
    body->enabled = true;
    CHECK(!c.apply(ed) && !c.preview(ed, id));
    ac123::choose_preset(c.options, int(ac123::ProfileId::MovingObjects));
    body->mass = 0;
    CHECK(!c.preview(ed, id));
    body->mass = 1;
    body->velocity.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!c.preview(ed, id));
    body->velocity.x = 0;
    if (!ready(ed, id)) return;
    CHECK(c.pending(id)->moving);
    body->mass = 2;  // Still valid, but different from the reviewed body.
    CHECK(!c.apply(ed));
    CHECK(!saved(ed, id) && !ed.scene().find(id)->get<ColliderComponent>());
    CHECK(ed.undo_depth_for_test() == depth);
    if (!ready(ed, id)) return;
    CHECK(c.apply(ed) && saved(ed, id));
    if (!saved(ed, id)) return;
    ac123::Compound set;
    CHECK(ac123::decode_compound(saved(ed, id)->data, id, set) && set.moving);
    const auto original = saved(ed, id)->data;
    if (!ready(ed, id)) return;
    body->enabled = false;
    CHECK(!c.apply(ed));
    CHECK(saved(ed, id) && saved(ed, id)->data == original && ed.undo_depth_for_test() == depth + 1);
  });

  test("0959: one changed body blocks the entire moving batch until a fresh preview", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto a = add_cube(ed), b = add_cube(ed), missing = add_cube(ed);
    ed.scene().find(a)->add<Rigidbody>();
    ed.scene().find(b)->add<Rigidbody>()->is_kinematic = true;
    ed.commit_change("Attach moving bodies");
    ed.step_frame_headless();
    const auto depth = ed.undo_depth_for_test();
    ac123::choose_preset(c.options, int(ac123::ProfileId::MovingObjects));
    CHECK(c.preview_batch(ed, {a, b, missing}));
    finish(ed);
    CHECK(!c.batch.choose(missing, true));
    CHECK(c.batch.choose(a, true) && c.batch.choose(b, true));
    ed.scene().find(b)->get<Rigidbody>()->is_kinematic = false;
    CHECK(!c.apply_batch(ed));
    CHECK(!saved(ed, a) && !saved(ed, b) && !saved(ed, missing) && ed.undo_depth_for_test() == depth);
    ed.scene().find(b)->get<Rigidbody>()->is_kinematic = true;
    CHECK(c.preview_batch(ed, {a, b}));
    finish(ed);
    CHECK(c.batch.choose(a, true) && c.batch.choose(b, true));
    CHECK(c.apply_batch(ed));
    for (auto id : {a, b}) {
      ac123::Compound set;
      CHECK(saved(ed, id) && ac123::decode_compound(saved(ed, id)->data, id, set) && set.moving);
    }
    CHECK(ed.undo_depth_for_test() == depth + 1);
    ed.command("undo");
    CHECK(!saved(ed, a) && !saved(ed, b));
    auto *body = ed.scene().find(b)->get<Rigidbody>();
    CHECK(body && body->is_kinematic);
  });

  test("0959: moving parts refuse sensors, mixed filters and unresolved materials without changing the preview", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    ed.scene().find(id)->add<Rigidbody>();
    ac123::choose_preset(c.options, int(ac123::ProfileId::MovingObjects));
    if (!ready(ed, id)) return;
    ac123::PartEdit split;
    split.action = ac123::PartAction::Split;
    CHECK(c.gesture(c.pending(id)->parts.front().id, split));
    CHECK(c.pending(id) && c.pending(id)->parts.size() == 2);
    if (!c.pending(id) || c.pending(id)->parts.size() != 2) return;
    const auto first = c.pending(id)->parts.front();
    auto edit = first;
    edit.trigger = true;
    CHECK(!c.edit(edit));
    edit = first;
    edit.layer = 2;
    CHECK(!c.edit(edit));
    edit = first;
    edit.mask = 1;
    CHECK(!c.edit(edit));
    edit = first;
    edit.material = "Stone";
    CHECK(!c.edit(edit));
    CHECK(!saved(ed, id) && c.pending(id));
    if (!c.pending(id) || c.pending(id)->parts.empty()) return;
    const auto &kept = c.pending(id)->parts.front();
    CHECK(!kept.trigger && kept.layer == first.layer && kept.mask == first.mask && kept.material.empty());
  });

  test("0959: unresolved static material survives refused Apply until explicitly cleared", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    if (!ready(ed, id)) return;
    CHECK(c.apply(ed) && saved(ed, id));
    if (!saved(ed, id)) return;
    // Simulate a previously authored material intended for export.
    ac123::Compound set;
    ac123::Exclusions exclusions;
    CHECK(ac123::decode_compound(saved(ed, id)->data, id, set, &exclusions));
    if (set.parts.empty()) return;
    set.parts.front().material = "Wood";
    set.parts.front().manual = true;
    CHECK(ac123::encode_compound(set, saved(ed, id)->data, exclusions));
    const auto original = saved(ed, id)->data;
    const auto before_load = ed.undo_depth_for_test();
    ed.commit_change("Load export material");
    ed.step_frame_headless();  // Finish the fixture edit before measuring either refusal.
    const auto depth = ed.undo_depth_for_test();
    CHECK(depth == before_load + 1);
    CHECK(c.preview_batch(ed, {id}));
    finish(ed);
    CHECK(c.batch.rows(true).size() == 1 && !c.batch.choose(id, true));
    CHECK(!c.apply_batch(ed));
    const auto *after_batch = saved(ed, id);
    CHECK(after_batch);
    if (after_batch) CHECK(after_batch->data == original);
    CHECK(ed.undo_depth_for_test() == depth);
    if (!ready(ed, id)) return;
    auto part = c.pending(id)->parts.front();
    CHECK(part.material == "Wood");
    part.material = "Stone";
    CHECK(c.edit(part));
    CHECK(!c.apply(ed));
    CHECK(c.status.find("Play") != std::string::npos && c.status.find("Clear") != std::string::npos);
    CHECK(c.pending(id) && c.pending(id)->parts.front().material == "Stone");
    const auto *after_single = saved(ed, id);
    CHECK(after_single);
    if (after_single) CHECK(after_single->data == original);
    CHECK(ed.undo_depth_for_test() == depth);
    part.material.clear();
    CHECK(c.edit(part));
    CHECK(c.apply(ed));
    CHECK(ed.undo_depth_for_test() == depth + 1);
    ed.command("undo");
    const auto *restored = saved(ed, id);
    CHECK(restored);
    if (restored) CHECK(restored->data == original);
    CHECK(ed.undo_depth_for_test() == depth);
  });

  test("0959: Redo restores exact split IDs and a different Undo branch gets fresh IDs", [] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("newscene");
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    ac123::PartEdit split;
    split.action = ac123::PartAction::Split;
    if (!ready(ed, id)) return;
    const auto first = c.pending(id)->parts.front().id;
    CHECK(c.gesture(first, split));
    CHECK(c.apply(ed) && saved(ed, id));
    if (!saved(ed, id)) return;
    const auto bytes = saved(ed, id)->data;
    ac123::Compound original;
    CHECK(ac123::decode_compound(bytes, id, original));
    CHECK(original.parts.size() == 2 && original.high_water > first);
    ed.command("undo");
    CHECK(!saved(ed, id));
    ed.command("redo");
    CHECK(saved(ed, id) && saved(ed, id)->data == bytes);
    ed.command("undo");
    CHECK(!saved(ed, id));

    split.axis = 1;
    if (!ready(ed, id)) return;
    CHECK(c.gesture(c.pending(id)->parts.front().id, split));
    CHECK(c.apply(ed) && saved(ed, id));
    if (!saved(ed, id)) return;
    ac123::Compound branch;
    CHECK(ac123::decode_compound(saved(ed, id)->data, id, branch));
    CHECK(branch.parts.size() == 2);
    for (const auto &part : branch.parts) CHECK(part.id > original.high_water);

    ed.command("newscene");
    CHECK(add_cube(ed) == id);
    if (ready(ed, id)) CHECK(c.pending(id)->parts.front().id == first);
  });

  test("0959: only committed batch owners retire IDs after cancellation, refusal and Undo", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto a = add_cube(ed), b = add_cube(ed), other = add_cube(ed);
    if (!ready(ed, a)) return;
    const auto first = c.pending(a)->parts.front().id;
    ac123::PartEdit split;
    split.action = ac123::PartAction::Split;
    CHECK(c.gesture(first, split));
    c.cancel();
    if (!ready(ed, a)) return;
    CHECK(c.pending(a)->parts.front().id == first);
    c.scene_limit = 0;
    CHECK(!c.apply(ed));
    c.cancel();
    const auto depth = ed.undo_depth_for_test();
    CHECK(c.preview_batch(ed, {a, b, other}));
    finish(ed);
    CHECK(c.batch.choose(a, true) && c.batch.choose(b, true));
    CHECK(!c.apply_batch(ed));
    CHECK(ed.undo_depth_for_test() == depth);
    c.cancel();
    c.scene_limit = 4096;
    CHECK(c.preview_batch(ed, {a, b, other}));
    finish(ed);
    CHECK(c.batch.rows().size() == 3);
    CHECK(c.batch.choose(a, true) && c.batch.choose(b, true));
    CHECK(c.apply_batch(ed));
    CHECK(!saved(ed, other));
    for (const auto owner : {a, b}) {
      CHECK(saved(ed, owner));
      if (!saved(ed, owner)) return;
      ac123::Compound set;
      CHECK(ac123::decode_compound(saved(ed, owner)->data, owner, set));
      CHECK(set.parts.size() == 1 && set.parts.front().id == first && set.high_water == first);
    }
    const auto bytes_a = saved(ed, a)->data;
    const auto bytes_b = saved(ed, b)->data;
    ed.command("undo");
    CHECK(!saved(ed, a) && !saved(ed, b));
    ed.command("redo");
    CHECK(saved(ed, a) && saved(ed, a)->data == bytes_a);
    CHECK(saved(ed, b) && saved(ed, b)->data == bytes_b);
    CHECK(!saved(ed, other));
    ed.command("undo");
    CHECK(!saved(ed, a) && !saved(ed, b));
    CHECK(c.preview_batch(ed, {a, b, other}));
    finish(ed);
    CHECK(c.batch.rows().size() == 3);
    for (const auto *row : c.batch.rows()) {
      const auto &parts = row->result.compound.parts;
      CHECK(parts.size() == 1);
      if (parts.empty()) continue;
      if (row->result.token.owner == other) CHECK(parts.front().id == first);
      else CHECK(parts.front().id > first);
    }
  });

  test("0959: Undo from an exhausted imported ID range cannot wrap a split or a fresh fit", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    if (!ready(ed, id)) return;
    CHECK(c.apply(ed) && saved(ed, id));
    if (!saved(ed, id)) return;
    const auto bytes = saved(ed, id)->data;
    ac123::Compound imported;
    ac123::Exclusions exclusions;
    CHECK(ac123::decode_compound(bytes, id, imported, &exclusions));
    imported.high_water = std::numeric_limits<uint64_t>::max();
    CHECK(ac123::encode_compound(imported, saved(ed, id)->data, exclusions));
    ed.commit_change("Import exhausted collider IDs");
    ed.step_frame_headless();
    ed.command("undo");
    CHECK(saved(ed, id) && saved(ed, id)->data == bytes);
    const auto depth = ed.undo_depth_for_test();
    if (!ready(ed, id)) return;  // Matching the existing box needs no new ID.
    ac123::PartEdit split;
    split.action = ac123::PartAction::Split;
    CHECK(!c.gesture(c.pending(id)->parts.front().id, split));
    CHECK(c.pending(id) && c.pending(id)->parts.size() == 1);
    CHECK(saved(ed, id) && saved(ed, id)->data == bytes);
    CHECK(ed.undo_depth_for_test() == depth);
    ed.command("undo");
    CHECK(!saved(ed, id));
    CHECK(c.preview(ed, id));
    finish(ed);
    CHECK(!c.pending(id) && !c.apply(ed));
    CHECK(!saved(ed, id) && ed.undo_depth_for_test() + 1 == depth);
  });

  test("0959: unparsed distance text blocks part edits and Apply before the next frame", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    const auto depth = ed.undo_depth_for_test();
    for (auto *field : {&c.options.tools.invalid_missed, &c.options.tools.invalid_excess}) {
      if (!ready(ed, id)) return;
      auto part = c.pending(id)->parts.front();
      part.layer = 2;
      *field = "1e";
      CHECK(!c.edit(part));
      ac123::PartEdit split;
      split.action = ac123::PartAction::Split;
      CHECK(!c.gesture(part.id, split));
      CHECK(!c.apply(ed));
      CHECK(!saved(ed, id) && ed.undo_depth_for_test() == depth);
      field->reset();
      CHECK(c.preview_batch(ed, {id}));
      finish(ed);
      CHECK(c.batch.choose(id, true));
      *field = "1e";
      CHECK(!c.apply_batch(ed));
      CHECK(!saved(ed, id) && ed.undo_depth_for_test() == depth);
      field->reset();
    }
  });

  test("0959: padded corners need extra clearance and automatic refit saves exact distance limits", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    c.options.padding = .0078125f;  // Corners extend about 13.53 mm.
    CHECK(c.preview(ed, id));
    finish(ed);
    CHECK(!c.pending(id) && !saved(ed, id));
    CHECK(c.status.find("reduce padding") != std::string::npos);
    c.options.max_excess = .014;
    if (!ready(ed, id)) return;
    c.auto_refit = true;
    c.options.max_missed = .023456789123;
    c.options.max_excess = .014567891234;
    ed.step_frame_headless();
    CHECK(!c.pending(id));
    for (int i = 0; i < 1000 && !c.pending(id); ++i) ed.step_frame_headless();
    CHECK(c.pending(id) && !saved(ed, id));
    CHECK(c.apply(ed));
    CHECK(saved(ed, id));
    if (!saved(ed, id)) return;
    ac123::Compound set;
    CHECK(ac123::decode_compound(saved(ed, id)->data, id, set));
    ac123::ProfileSettings profile{};
    CHECK(ac123::decode_profile(set.options, profile));
    CHECK(profile.max_missed == .023456789123);
    CHECK(profile.max_excess == .014567891234);
  });
}
