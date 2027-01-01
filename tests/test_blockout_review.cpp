// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include <algorithm>
#include <sstream>
#include "../src/scene/blockout_compound.h"
#include "../src/scene/blockout_extract.h"
#include "../src/scene/blockout_sections.h"
#include "../src/scene/blockout_selection.h"
#include "../src/scene/blockout_object.h"
#include "../src/scene/blockout_pair.h"
#include "../src/scene/colliders.h"
#include "../src/scene/raycast.h"
#include "../src/editor/blockout_history.h"

using namespace bl;

namespace {
using Event = platform::EventType;

bool point_at(Editor &ed, const std::string &key, bool click) {
  Recti r;
  for (int i = 0; i < 4 && !ed.button_rect_for_test(key, r); ++i) ed.step_frame_headless();
  if (!ed.button_rect_for_test(key, r)) return false;
  platform::Event e;
  e.x = r.x + (key == "field:Open Rim" ? 6 : r.w / 2);
  e.y = r.y + r.h / 2;
  e.type = Event::MouseMove;
  ed.step_frame_headless({e});
  if (click) {
    e.type = Event::MouseDown;
    ed.step_frame_headless({e});
    e.type = Event::MouseUp;
    ed.step_frame_headless({e});
  }
  ed.step_frame_headless();
  return true;
}

void start_review(Editor &ed) {
  ed.record_buttons_for_test(true);
  for (int i = 0; i < 3; ++i) ed.step_frame_headless();
  CHECK(point_at(ed, "menubar:GameObject", true));
  CHECK(point_at(ed, "submenu:Blockout", false));
}
} // namespace

namespace { void tests_join_ui_1554(); }

void tests_blockout_review() {
  tests_join_ui_1554();
  test("Blockout geometry history remembers modes per project and leaves a good preference intact after failed writes", [] {
    using namespace blockout_history;
    const auto a = fs::join(test_dir(), "seam-history-a"), b = fs::join(test_dir(), "seam-history-b");
    CHECK(set_modes(a, 2, 1));
    CHECK(modes(b).history == 0 && diagnostics(b) == 0);
    CHECK(modes(a).history == 2 && diagnostics(a) == 1);
    CHECK(!set_modes(a, 3, 2));
    CHECK(set_modes(a, 1, 2));
    CHECK(modes(b).history == 0 && diagnostics(b) == 0);
    CHECK(modes(a).history == 1 && diagnostics(a) == 2);
    CHECK(project_files::save_artist_settings(folder(a), "12", "01"));
    CHECK(!set_modes(a, 2, 1));
    CHECK(modes(b).history == 0);
    CHECK(modes(a).history == 0 && diagnostics(a) == 1);
  });
  test("Bathroom history previews the paired source and editable mesh against a wider hallway and preserves the passage", [] {
    using namespace blockout_history;
    Editor ed;
    ed.init_headless(1280, 850);
    auto &scene = ed.scene();
    scene.path = fs::join(scratch_project(), "Assets/Scenes/SeamHistory.scene");
    auto *owner = scene.create("Workshop Blockout");
    owner->add<Blockout>();
    owner->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
    owner->add<MeshRenderer>();
    auto room = [&](const char *name, Vec3 pos, Vec3 size) {
      auto *g = scene.create(name, owner);
      auto *p = g->add<BlockoutPiece>();
      p->room = true;
      p->wall = .2f;
      p->size = size;
      g->set_local_position(pos);
      return g;
    };
    auto *hall = room("Primary Hallway",{-.875f,-.25f,2.1980228f},{15.25f,2,1.25f});
    room("Room (4)",{4.425f,-.25f,3.4480228f},{1.25f,2,1.25f});
    auto *bath = room("Bathroom",{5.2750006f,0,4.823023f},{2.9499998f,2.5f,2.5f});
    const auto bathroom = bath->id, hallway = hall->id;
    const float width = bath->get<BlockoutPiece>()->size.x;
    std::string error;
    std::vector<std::string> details;
    CHECK(rebuild_blockout_preview(*owner, error));
    auto *mesh = extract_blockout_pieces(scene, {bathroom}, true, false, details, error);
    CHECK(mesh && error.empty());
    if (!mesh) return;
    const auto mesh_id = mesh->id;
    const auto pair = blockout_pair::resolve(scene, *mesh);
    CHECK(pair.source);
    if (!pair.source) return;
    const auto mesh_hash = blockout_mesh_hash(*mesh->mesh_filter()->mesh);
    const auto root = fs::join(test_dir(), "seam-versions");
    CHECK(set_modes(root, 2, 1));
    CHECK(!store(root, scene, pair, true, "Automatic"));
    CHECK(store(root, scene, pair, false, "Bathroom"));
    CHECK(set_modes(root, 1, 2));
    CHECK(!store(root, scene, pair, false, "Skipped"));
    CHECK(backup(root, scene, *mesh));
    auto &v = session(root, scene, pair);
    listing(v);
    CHECK(v.files.size() == 2);
    CHECK(!candidate(scene, pair, fs::join(root, "missing"), error));
    if (v.files.empty()) return;
    const auto saved = v.files.front();
    // With identical neighbors the checkpoint is exact. A wider hall can change the
    // shared tessellation and UVs, so compare that case to an independent rebuild
    // with the original bathroom and the final hallway, never to the previous hall.
    auto unchanged = candidate(scene, pair, saved, error);
    CHECK(unchanged && blockout_mesh_hash(*unchanged->find(mesh_id)->mesh_filter()->mesh) == mesh_hash);
    auto widened = scene.clone();
    widened->find(hallway)->get<BlockoutPiece>()->size.x = 17;
    CHECK(rebuild_blockout_preview(*widened->find(owner->id), error));
    const auto fitted_hash = blockout_mesh_hash(*widened->find(mesh_id)->mesh_filter()->mesh);
    auto clone = scene.clone();
    auto *edited = clone->find(mesh_id);
    auto &surface = mesh_make_mutable(edited->mesh_filter()->mesh);
    if (!surface->uvs.empty()) surface->uvs[0].x += .125f;
    surface->touch();
    auto &controls = seam::settings(*edited);
    controls.locks = std::to_string(seam::face(*surface, 0));
    controls.mode = seam::Manual;
    auto tile = std::make_shared<Material>();
    tile->name = "Bathroom tile";
    edited->mesh_renderer()->materials = {tile};
    auto edited_pair = blockout_pair::resolve(*clone, *edited);
    Scene reopened;
    CHECK(load_scene_text(snapshot(edited_pair), reopened, error));
    auto *recovered = reopened.find(mesh_id);
    CHECK(recovered && recovered->mesh_filter() && recovered->get<seam::Protection>());
    if (recovered && recovered->mesh_filter() && recovered->get<seam::Protection>()) {
      auto *policy = recovered->get<seam::Protection>();
      CHECK(policy->mode == seam::Manual && policy->locks == controls.locks);
      CHECK(blockout_mesh_hash(*recovered->mesh_filter()->mesh) == blockout_mesh_hash(*surface));
      CHECK(recovered->mesh_renderer() && !recovered->mesh_renderer()->materials.empty() &&
            recovered->mesh_renderer()->materials.front()->name == "Bathroom tile");
    }
    tile->asset_path = "Assets/Materials/MissingHistoryMaterial.mat";
    CHECK(recovered && !apply_member(*recovered, *edited, error));
    CHECK(error.find("MissingHistoryMaterial") != std::string::npos);
    clone->find(bathroom)->get<BlockoutPiece>()->size.x += .3f;
    CHECK(source_key(*pair.source) != source_key(*clone->find(pair.source->id)));
    auto broken = scene.clone();
    broken->find(mesh_id)->blockout_peer = 0;
    CHECK(!candidate(*broken, blockout_pair::resolve(*broken, *broken->find(mesh_id)), saved, error));
    ed.mark_changed_for_test("Linked bathroom");
    ed.select_object(mesh_id);
    ed.command("blockout show history save Bathroom");
    bath->get<BlockoutPiece>()->size.x += .25f;
    hall->get<BlockoutPiece>()->size.x = 16;
    CHECK(rebuild_blockout_preview(*owner, error));
    seam::settings(*mesh).locks = "12345";
    ed.mark_changed_for_test("Edit the rooms");
    auto before = save_scene_text(scene);
    ed.command("blockout show history preview");
    CHECK(view().preview && view().message.find("locked") != std::string::npos);
    CHECK(save_scene_text(scene) == before);
    ed.command("blockout show history cancel");
    CHECK(!view().preview && save_scene_text(scene) == before);
    ed.command("blockout show history preview");
    hall->get<BlockoutPiece>()->size.x = 17;
    ed.command("blockout show history restore");
    CHECK(!view().preview && ed.scene().find(hallway)->get<BlockoutPiece>()->size.x == 17);
    ed.command("blockout show history preview");
    CHECK(view().preview);
    ed.command("blockout show history restore");
    CHECK(ed.scene().find(hallway)->get<BlockoutPiece>()->size.x == 17);
    CHECK(ed.scene().find(bathroom)->get<BlockoutPiece>()->size.x == width);
    CHECK(blockout_mesh_hash(*ed.scene().find(mesh_id)->mesh_filter()->mesh) == fitted_hash);
    Scene loaded;
    CHECK(load_scene_text(save_scene_text(ed.scene()), loaded, error));
    CHECK(loaded.find(mesh_id) && blockout_pair::resolve(loaded, *loaded.find(mesh_id)).source);
    SceneHit hit;
    CHECK(!scene_raycast(loaded,{4.425f,0,3.25f},{0,0,1},1.4f,hit,[](const GameObject &){return false;}));
    ed.step_frame_headless();
    ed.command("undo");
    CHECK(ed.scene().find(bathroom)->get<BlockoutPiece>()->size.x == width + .25f);
  });
  test("Blockout submenu converts a single piece and preserves its sibling", [] {
    Editor ed;
    ed.init_headless(1280, 850);
    auto *root = ed.scene().create("Hall");
    root->add<Blockout>();
    root->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
    root->add<MeshRenderer>();
    auto *a = ed.scene().create("Post", root);
    auto *b = ed.scene().create("Beam", root);
    a->add<BlockoutPiece>()->size = {1, 1, 1};
    b->add<BlockoutPiece>()->size = {1, 1, 1};
    b->set_local_position({3,0,0});
    const auto first = a->id, second = b->id;
    ed.mark_changed_for_test("Hall");
    ed.select_object(first);
    start_review(ed);
    CHECK(point_at(ed, "menu:Convert to Mesh...", true));
    CHECK(point_at(ed, "Finished Geometry", true));
    CHECK(point_at(ed, "Individual Shape", true));
    CHECK(point_at(ed, "Apply Convert to Mesh", true));
    ed.step_frame_headless();
    CHECK(ed.scene().find(first) && ed.scene().find(first)->blockout_peer);
    CHECK(ed.scene().find(second) && ed.scene().find(second)->active_in_hierarchy());
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.scene().find(first) && !ed.scene().find(first)->blockout_peer);
    ed.command("redo");
    ed.step_frame_headless();
    CHECK(ed.scene().find(first) && ed.scene().find(first)->blockout_peer);
  });

  test("Blockout menu identifies mixed picks before a partial Compound", [] {
    Editor ed;
    ed.init_headless(1100, 800);
    auto *root = ed.scene().create("Room");
    root->add<Blockout>();
    root->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
    root->add<MeshRenderer>();
    auto *a = ed.scene().create("Pillar", root);
    auto *b = ed.scene().create("Pillar", root);
    auto *c = ed.scene().create("Pillar", root);
    auto *lamp = ed.scene().create("Lamp");
    lamp->add<Light>();
    for (auto *p : {a,b,c}) p->add<BlockoutPiece>()->size = {1,1,1};
    b->set_local_position({3,0,0});
    c->set_local_position({6,0,0});
    const auto first = a->id, last = c->id, owner = root->id, light = lamp->id;
    ed.mark_changed_for_test("Room");
    ed.select_object(first);
    ed.select_object_add(b->id);
    ed.select_object_add(light);
    start_review(ed);
    CHECK(point_at(ed, "menu:Combine...", true));
    CHECK(point_at(ed, "Highlight Conflict", true));
    // Ctrl+J now defaults to the editable join. Explicit Compound retains this workflow.
    CHECK(point_at(ed, "Compound", true));
    CHECK(point_at(ed, "Exclude non-Blockout objects", true));
    lamp->set_local_position({8,0,0});
    CHECK(point_at(ed, "Apply Compound", true));
    CHECK(ed.scene().find(first)->parent == ed.scene().find(owner));
    CHECK(point_at(ed, "Refresh Preview", true));
    // Ctrl+J now defaults to the editable join. Explicit Compound retains this workflow.
    CHECK(point_at(ed, "Compound", true));
    CHECK(point_at(ed, "Exclude non-Blockout objects", true));
    CHECK(point_at(ed, "Apply Compound", true));
    ed.step_frame_headless();
    CHECK(ed.scene().find(first) && ed.scene().find(first)->parent != ed.scene().find(owner));
    CHECK(ed.scene().find(last) && ed.scene().find(last)->parent == ed.scene().find(owner));
    CHECK(ed.scene().find(light) && !ed.scene().find(light)->parent);
  });

  test("Blockout submenu and Ctrl+J center the finished join without counting shared volume twice", [] {
    for (bool volume : {false, true}) {
      Editor ed;
      ed.init_headless(volume ? 820 : 1280, 800);
      auto &scene = ed.scene();
      auto make = [&](const char *name, Vec3 position, Vec3 size) {
        auto *g = scene.create(name);
        g->add<Blockout>();
        g->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
        g->add<MeshRenderer>();
        g->set_local_position(position);
        scene.create("Wall", g)->add<BlockoutPiece>()->size = size;
        return g;
      };
      auto *a = make("Long", {2,3,5}, {4,2,2});
      auto *b = make("Short", {4,3.5f,5}, {2,1,2});
      const auto source = a->id, other = b->id, part = b->children.front()->id;
      auto *hidden = scene.create("Hidden", a);
      hidden->add<BlockoutPiece>();
      hidden->set_local_position({100,100,100});
      hidden->active = false;
      ed.mark_changed_for_test("Overlapping walls");
      ed.select_object(source);
      ed.select_object_add(other);
      if (volume) {
        start_review(ed);
        CHECK(point_at(ed, "menu:Combine...", true));
      } else {
        ed.record_buttons_for_test(true);
        for (int i = 0; i < 3; ++i) ed.step_frame_headless();
        platform::Event key;
        key.x = key.y = 390;
        key.key = platform::KEY_J;
        key.mods = platform::MOD_CTRL;
        key.type = Event::KeyDown;
        ed.step_frame_headless({key});
        key.type = Event::KeyUp;
        ed.step_frame_headless({key});
      }
      CHECK(point_at(ed, "Bounding Box Center", false));
      CHECK(point_at(ed, "Volume Center", volume));
      CHECK(point_at(ed, "Apply Join Blockouts", true));
      auto *piece = ed.scene().find(part);
      auto *joined = piece ? blockout_of_piece(*piece) : nullptr;
      CHECK(joined && joined->id != source && joined->id != other);
      if (!joined || joined->id == other) continue;
      // The 16 m³ wall gains only 2 m³ at (4.5, 3.5, 5) from the short wall.
      const Vec3 expected = volume ? Vec3(41.f/18,55.f/18,5) : Vec3(2.5f,3,5);
      const auto id = joined->id;
      CHECK(length(joined->world_position() - expected) < .001f);
      CHECK(length(piece->world_position() - Vec3(4,3.5f,5)) < .001f);
      CHECK(!ed.scene().find(source)->mesh_filter() && !ed.scene().find(other)->mesh_filter());
      ed.command("undo");
      ed.step_frame_headless();
      CHECK(ed.scene().find(source)->mesh_filter() && ed.scene().find(other)->mesh_filter());
      ed.command("redo");
      ed.step_frame_headless();
      CHECK(ed.scene().find(id) && length(ed.scene().find(id)->world_position() - expected) < .001f);
      Scene reopened;
      std::string error;
      CHECK(load_scene_text(save_scene_text(ed.scene(), true), reopened, error));
      CHECK(reopened.find(id) && length(reopened.find(id)->world_position() - expected) < .001f);
    }
  });

  test("Ctrl+J at increased scale offers a cancellable preview for nested pieces", [] {
    Editor ed;
    ed.init_headless(1100, 720);
    ed.set_ui_scale_for_test(1.5f);
    auto *outer = ed.scene().create("Parent");
    outer->add<Blockout>();
    auto *root = ed.scene().create("Inner", outer);
    root->add<Blockout>();
    root->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
    root->add<MeshRenderer>();
    auto *folder = ed.scene().create("Section", root);
    for (int i=0; i<2; ++i) {
      auto *a = ed.scene().create("Room", folder);
      auto *piece = a->add<BlockoutPiece>();
      piece->room = true;
      piece->walls = 1;
      piece->size = {4,3,4};
      a->set_local_position({4.f*i,0,0});
    }
    auto *hidden = ed.scene().create("Room", folder);
    hidden->add<BlockoutPiece>();
    hidden->active = false;
    ed.mark_changed_for_test("Rooms");
    ed.select_object(folder->id);
    ed.record_buttons_for_test(true);
    for (int i=0; i<3; ++i) ed.step_frame_headless();
    auto count = ed.scene().object_count();
    platform::Event key;
    key.x = key.y = 390;
    key.key = platform::KEY_J;
    key.mods = platform::MOD_CTRL;
    key.type = Event::KeyDown;
    ed.step_frame_headless({key});
    key.type = Event::KeyUp;
    ed.step_frame_headless({key});
    CHECK(point_at(ed, "Selected pieces", true));
    CHECK(point_at(ed, "Smart Combine", true));
    Recti rect;
    CHECK(!ed.button_rect_for_test("Highlight Conflict", rect));
    CHECK(ed.button_rect_for_test("Apply Smart Combine", rect) && rect.bottom() <= 720);
    key.key = platform::KEY_ESCAPE;
    key.mods = 0;
    key.type = Event::KeyDown;
    ed.step_frame_headless({key});
    key.type = Event::KeyUp;
    ed.step_frame_headless({key});
    ed.step_frame_headless();
    CHECK(!ed.button_rect_for_test("Apply Smart Combine", rect));
    CHECK(ed.scene().object_count() == count);
  });
}

// 1554 acceptance through the editor
// Ctrl+J on the nested and sibling stair bases must keep their owner, world
// placement and relationships. A distant sibling cannot affect the pivot.
// Cross-owner picks must refuse the entire selection in every join mode.
// A detached join must offer a preview before repair. Cancel, undo and reopen
// must preserve the artist's work. Exercise both presets with real input.

namespace {
void join_key_1554(Editor &ed, int key, int mods = 0) {
  platform::Event e;
  e.x = e.y = 390;
  e.key = key;
  e.mods = mods;
  e.type = Event::KeyDown;
  ed.step_frame_headless({e});
  e.type = Event::KeyUp;
  ed.step_frame_headless({e});
  ed.step_frame_headless();
}

void click_1554(Editor &ed, int x, int y) {
  platform::Event e;
  e.x = x;
  e.y = y;
  for (auto type : {Event::MouseMove, Event::MouseDown, Event::MouseUp}) {
    e.type = type;
    ed.step_frame_headless({e});
  }
  ed.step_frame_headless();
}

GameObject *owner_1554(Scene &scene, const char *name) {
  auto *g = scene.create(name);
  g->add<Blockout>()->cell = .08f;
  g->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  g->add<MeshRenderer>();
  return g;
}

GameObject *box_1554(Scene &scene, GameObject *parent, const char *name, Vec3 position) {
  auto *g = scene.create(name, parent);
  g->add<BlockoutPiece>()->size = {2, 1, 2};
  g->set_local_position(position);
  return g;
}

bool destination_1554(Editor &ed, const std::string &name, Recti &rect) {
  for (const auto &control : ed.ui_mut_for_test().controls) {
    if (!control.layer || std::string(control.kind) != "combo" ||
        control.label.find(name) == std::string::npos) continue;
    rect = control.r.intersect(control.clip);
    if (!rect.empty()) return true;
  }
  return false;
}

void tests_join_ui_1554() {
  test("1554: Ctrl+J centers stairs on the selected boxes and keeps the hierarchy through undo and reopen", [] {
    for (bool nested : {false, true}) {
      Editor ed;
      ed.init_headless(nested ? 900 : 1280, 800);
      ed.set_keymap_preset(nested ? "Blender" : "Unity");
      auto &scene = ed.scene();
      auto *owner = owner_1554(scene, "Basement");
      owner->set_local_position({10, 2, 4});
      auto *first = box_1554(scene, owner, "Stair Base", {2, 0, 0});
      auto *second = box_1554(scene, nested ? first : owner, "Base", {nested ? 4.f : 6.f, 0, 0});
      auto *neighbor = box_1554(scene, owner, "Neighbor", {30, 0, 0});
      const auto root_id = owner->id, a = first->id, b = second->id, c = neighbor->id;
      ed.mark_changed_for_test("Stair base");
      ed.set_hierarchy_expanded_for_test(root_id, true);
      ed.select_object(b);
      ed.select_object_add(a);
      ed.record_buttons_for_test(true);
      for (int i = 0; i < 3; ++i) ed.step_frame_headless();
      join_key_1554(ed, platform::KEY_J, platform::MOD_CTRL);
      CHECK(point_at(ed, "Bounding Box Center", false));
      CHECK(point_at(ed, "Apply Join Blockouts", true));
      auto *joined = ed.scene().find(a)->parent;
      CHECK(joined && joined->id != root_id && joined->parent == ed.scene().find(root_id));
      if (!joined || joined->id == root_id) continue;
      const auto group_id = joined->id;
      auto verify = [&](Scene &current) {
        auto *group = current.find(group_id);
        auto *parent = current.find(root_id);
        auto *base = current.find(a);
        auto *child = current.find(b);
        auto *other = current.find(c);
        CHECK(group && parent && base && child && other);
        if (!group || !parent || !base || !child || !other) return;
        CHECK(group->parent == parent && group->components.empty());
        CHECK(base->parent == group && child->parent == (nested ? base : group));
        CHECK(blockout_of_piece(*base) == parent && blockout_of_piece(*child) == parent);
        CHECK(other->parent == parent && length(other->world_position() - Vec3(40, 2, 4)) < .00001f);
        CHECK(length(group->world_position() - Vec3(14, 2, 4)) < .00001f);
        CHECK(length(base->world_position() - Vec3(12, 2, 4)) < .00001f);
        CHECK(length(child->world_position() - Vec3(16, 2, 4)) < .00001f);
      };
      verify(ed.scene());
      ed.step_frame_headless();
      Recti row;
      if (ed.button_rect_for_test("hierarchy:id:" + std::to_string(group_id), row)) {
        const auto first_row = "hierarchy:id:" + std::to_string(a);
        Recti child_row;
        CHECK(!ed.button_rect_for_test(first_row, child_row));
        const int arrow = row.x + ed.ui_mut_for_test().px(23);
        click_1554(ed, arrow, row.y + row.h / 2);
        CHECK(ed.button_rect_for_test(first_row, child_row));
        click_1554(ed, arrow, row.y + row.h / 2);
        CHECK(!ed.button_rect_for_test(first_row, child_row));
      }
      ed.command("undo");
      ed.step_frame_headless();
      CHECK(!ed.scene().find(group_id));
      CHECK(ed.scene().find(b)->parent == ed.scene().find(nested ? a : root_id));
      ed.command("redo");
      ed.step_frame_headless();
      verify(ed.scene());
      Scene reopened;
      std::string error;
      CHECK(load_scene_text(save_scene_text(ed.scene(), true), reopened, error));
      verify(reopened);
      auto *group = reopened.find(group_id);
      if (!group) continue;
      group->set_local_position(group->local().position + Vec3(1, 0, 0));
      CHECK(length(reopened.find(a)->world_position() - Vec3(13, 2, 4)) < .00001f);
      CHECK(length(reopened.find(b)->world_position() - Vec3(17, 2, 4)) < .00001f);
      CHECK(length(reopened.find(c)->world_position() - Vec3(40, 2, 4)) < .00001f);
    }
  });

  test("1554: Ctrl+J and the Blockout menu refuse pieces from different owners before changing the scene", [] {
    for (bool menu : {false, true}) {
      Editor ed;
      ed.init_headless(1150, 800);
      auto &scene = ed.scene();
      auto *west = owner_1554(scene, "West");
      auto *east = owner_1554(scene, "East");
      auto *a = box_1554(scene, west, "Box A", {0, 0, 0});
      auto *b = box_1554(scene, east, "Box B", {2, 0, 0});
      const auto first = a->id, second = b->id, left = west->id, right = east->id;
      ed.mark_changed_for_test("Two Blockouts");
      ed.select_object(first);
      ed.select_object_add(second);
      ed.record_buttons_for_test(true);
      for (int i = 0; i < 3; ++i) ed.step_frame_headless();
      if (menu) {
        start_review(ed);
        CHECK(point_at(ed, "menu:Combine...", true));
      } else {
        join_key_1554(ed, platform::KEY_J, platform::MOD_CTRL);
      }
      const auto count = scene.object_count();
      const auto depth = ed.undo_depth_for_test();
      const auto before = save_scene_text(scene, true);
      CHECK(point_at(ed, "Highlight Conflict", true));
      CHECK(point_at(ed, "Apply Join Blockouts", true));
      CHECK(ed.scene().object_count() == count);
      if (ed.scene().object_count() != count) continue;
      for (const char *mode : {"Compound", "Smart Combine"}) {
        CHECK(point_at(ed, mode, true));
        CHECK(point_at(ed, "Highlight Conflict", false));
        CHECK(point_at(ed, std::string("Apply ") + mode, true));
        CHECK(ed.scene().object_count() == count);
        if (ed.scene().object_count() != count) break;
      }
      CHECK(point_at(ed, "Cancel", true));
      CHECK(ed.undo_depth_for_test() == depth);
      CHECK(save_scene_text(ed.scene(), true) == before);
      CHECK(ed.scene().find(first)->parent == ed.scene().find(left));
      CHECK(ed.scene().find(second)->parent == ed.scene().find(right));
    }
  });

  test("1554: the repair preview suggests an owner, allows another choice and supports cancel and undo", [] {
    Editor ed;
    ed.init_headless(1440, 1000);
    auto &scene = ed.scene();
    auto *target = owner_1554(scene, "Basement");
    auto *other = owner_1554(scene, "Alternate");
    other->set_local_position({20, 0, 0});
    box_1554(scene, other, "Other", {0, 0, 0});
    auto *first = box_1554(scene, target, "Stair Base", {2, 0, 0});
    auto *second = box_1554(scene, first, "Base", {4, 0, 0});
    box_1554(scene, target, "Neighbor", {15, 0, 0});
    const auto a = first->id, b = second->id, owner_id = target->id;
    std::string error, notice;
    // Create the legacy layout through the original section writer.
    const auto plan = prepare_blockout_selection(scene, {a, b}, false, false, false, true);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 2);
    if (!plan.conflicts.empty() || plan.owners.size() != 2) return;
    auto *source = join_editable_sections(scene, plan.owners, "Detached", error);
    CHECK(source && rebuild_blockout_preview(*source, error));
    if (!source || !error.empty()) return;
    CHECK(center_blockout_join(*source, false, notice, error));
    CHECK(rebuild_blockout_preview(*target, error));
    const auto id = source->id;
    ed.mark_changed_for_test("Older join");
    ed.select_object(owner_id);
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 3; ++i) ed.step_frame_headless();
    start_review(ed);
    CHECK(point_at(ed, "menu:Review detached join...", true));
    Recti combo;
    // The first popup frame can still be measuring the scroll area.
    for (int i = 0; i < 4 && !destination_1554(ed, "Basement", combo); ++i) ed.step_frame_headless();
    if (!destination_1554(ed, "Basement", combo)) {
      auto *active = ed.active_object_for_test();
      std::printf("Repair preview: active=%s dialog=%d\n", active ? active->name.c_str() : "-", ed.dialog_open_for_test());
      for (const auto &control : ed.ui_for_test().controls) {
        if (!control.layer) continue;
        std::printf("  %s %s visible=%d\n", control.kind, control.label.c_str(),
                    !control.r.intersect(control.clip).empty());
      }
    }
    CHECK(destination_1554(ed, "Basement", combo));
    if (!destination_1554(ed, "Basement", combo)) return;
    const auto before = save_scene_text(ed.scene(), true);
    click_1554(ed, combo.x + combo.w / 2, combo.y + combo.h / 2);
    // Choose by name, independently of the order or number of suggestions.
    std::string choice;
    for (const auto &control : ed.ui_for_test().controls) {
      if (control.layer > 1 && std::string(control.kind) == "menu" &&
          control.label.find("Alternate") != std::string::npos) choice = control.label;
    }
    CHECK(!choice.empty() && point_at(ed, "menu:" + choice, true));
    CHECK(destination_1554(ed, "Alternate", combo));
    CHECK(point_at(ed, "Cancel", true));
    CHECK(save_scene_text(ed.scene(), true) == before);
    CHECK(ed.scene().find(id)->get<Blockout>());
    ed.select_object(id);
    join_key_1554(ed, platform::KEY_J, platform::MOD_CTRL);
    CHECK(destination_1554(ed, "Basement", combo));
    CHECK(point_at(ed, "Apply Repair Join", true));
    auto *restored = ed.scene().find(id);
    CHECK(restored && restored->parent == ed.scene().find(owner_id) && restored->components.empty());
    if (!restored || !restored->components.empty()) return;
    CHECK(blockout_of_piece(*ed.scene().find(a)) == ed.scene().find(owner_id));
    CHECK(blockout_of_piece(*ed.scene().find(b)) == ed.scene().find(owner_id));
    CHECK(length(ed.scene().find(a)->world_position() - Vec3(2, 0, 0)) < .00001f);
    CHECK(length(ed.scene().find(b)->world_position() - Vec3(6, 0, 0)) < .00001f);
    start_review(ed);
    Recti menu_item;
    CHECK(!ed.button_rect_for_test("menu:Review detached join...", menu_item));
    join_key_1554(ed, platform::KEY_ESCAPE);
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.scene().find(id) && ed.scene().find(id)->get<Blockout>());
    ed.command("redo");
    ed.step_frame_headless();
    CHECK(ed.scene().find(id) && ed.scene().find(id)->parent == ed.scene().find(owner_id));
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(ed.scene(), true), reopened, error));
    CHECK(reopened.find(id) && reopened.find(id)->parent == reopened.find(owner_id));
  });
}
}  // namespace
