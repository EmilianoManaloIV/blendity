// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ac123/inspector.h"
#include "../../src/scene/ac123/model.h"
#include "../../src/scene/ac123/profiles.h"

#include "../../src/scene/ac123/api.h"
#include "../../src/scene/ac123/save.h"

#include <limits>
#include <set>
#include <sstream>

void run_ac123_inspector_tests() {
  using namespace bl::ac123;
  test("0991: two pieces and their folder select the completed result without changing the cut", [] {
    Editor ed;
    ed.init_headless(1360, 2100);
    ed.viewport_device_for_test(1);
    ed.set_render_cache_verify(false);
    auto *result = ed.scene().create("Wall");
    result->add<Blockout>();
    auto *folder = ed.scene().create("Wall parts", result);
    auto *wall = ed.scene().create("Solid", folder);
    wall->add<BlockoutPiece>()->size = {5,3,0.5f};
    auto *slot = ed.scene().create("Doorway", folder);
    auto *cut = slot->add<BlockoutPiece>();
    cut->operation = (int)blockout::Op::Subtract;
    cut->size = {1,2,1};
    slot->set_local_position({0,-0.5f,0});
    ed.commit_change("Wall and doorway");
    ed.command("blockout wait");
    ed.select_for_test(wall->id, false);
    ed.select_for_test(slot->id, true);
    ed.record_buttons_for_test(true);
    r34_steps(ed, 3);
    const auto depth = ed.undo_depth_for_test();
    const auto input = hash_component(*cut);
    const auto *mesh = result->mesh_filter() ? result->mesh_filter()->mesh.get() : nullptr;
    CHECK(mesh && mesh->face_count());
    Recti row;
    auto click = [&](const char *label) {
      if (!ed.button_rect_for_test(label, row) || row.empty()) return false;
      r34_click(ed, row.x + row.w/2, row.y + row.h/2);
      r34_steps(ed, 2);
      return true;
    };
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    CHECK(click("Select Blockout Result"));
    CHECK(ed.selection_size_for_test() == 1 && ed.active_object_for_test() == result);
    CHECK(ed.button_rect_for_test("Preview Colliders", row));
    CHECK(!ed.button_rect_for_test("Select Blockout Result", row));
    ed.select_for_test(folder->id, false);
    r34_steps(ed, 2);
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    CHECK(click("Pin"));
    CHECK(!ed.button_rect_for_test("Select Blockout Result", row));
    CHECK(click("Pinned"));
    CHECK(click("Select Blockout Result"));
    CHECK(ed.selection_size_for_test() == 1 && ed.active_object_for_test() == result);
    CHECK(hash_component(*cut) == input && ed.undo_depth_for_test() == depth);
    CHECK(result->mesh_filter() && result->mesh_filter()->mesh.get() == mesh);
    for (auto *object : {result, wall, slot})
      CHECK(!object->get<ColliderComponent>() && !object->get<CompoundColliderComponent>());
  });

  test("0991: overlapping hierarchy groups select only active results and explicitly selected meshes", [] {
    Editor ed;
    ed.init_headless(1360, 2100);
    ed.viewport_device_for_test(1);
    ed.set_render_cache_verify(false);
    auto *group = ed.scene().create("Street");
    auto *nested = ed.scene().create("Houses", group);
    auto make_result = [&](const char *name, GameObject *parent) {
      auto *root = ed.scene().create(name, parent);
      root->add<Blockout>();
      ed.scene().create("Block", root)->add<BlockoutPiece>();
      return root;
    };
    auto *one = make_result("House One", group);
    auto *two = make_result("House Two", nested);
    auto *inactive = ed.scene().create("Hidden folder", group);
    make_result("Inactive House", inactive);
    inactive->active = false;
    make_result("Disabled House", nested)->get<Blockout>()->enabled = false;
    make_result("Other Street", nullptr);
    auto *prop = ed.scene().create("Unselected prop", nested);
    prop->add<MeshFilter>()->mesh = primitives::cube();
    auto *extra = ed.scene().create("Selected prop");
    extra->add<MeshFilter>()->mesh = primitives::cube();
    ed.commit_change("Grouped results");
    ed.command("blockout wait");
    ed.record_buttons_for_test(true);
    ed.select_for_test(one->id, false);
    ed.select_for_test(nested->id, true);
    ed.select_for_test(group->id, true);
    ed.select_for_test(extra->id, true);
    r34_steps(ed, 3);
    const auto before = ed.undo_depth_for_test();
    Recti row;
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    const bool shown = ed.button_rect_for_test("Select Blockout Results", row);
    CHECK(shown);
    if (!shown) return;
    r34_click(ed, row.x + row.w/2, row.y + row.h/2);
    r34_steps(ed, 2);
    const auto selected = ed.selected_objects_for_test();
    CHECK(selected.size() == 3);
    for (auto *target : {one, two, extra})
      CHECK(std::find(selected.begin(), selected.end(), target) != selected.end());
    CHECK(ed.button_rect_for_test("Preview Selected Objects", row));
    CHECK(ed.undo_depth_for_test() == before);
    ed.select_for_test(inactive->id, false);
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    CHECK(!ed.button_rect_for_test("Select Blockout Results", row));
    CHECK(!ed.button_rect_for_test("Select Blockout Result", row));
  });

  test("0956: presets reset fit parameters and invalid capsules block preview", [] {
    InspectorOptions o;
    o.padding = 0.25f;
    choose_preset(o, static_cast<int>(ProfileId::Stairs));
    CHECK(o.preset == static_cast<int>(ProfileId::Stairs));
    CHECK(o.limit == 48 && o.padding == 0);
    o.limit = 7;
    o.padding = 0.05f;
    choose_preset(o, -1);
    CHECK(o.limit == 7 && o.padding == 0.05f && inspector_problem(o).empty());
    o.limit = 65;
    CHECK(inspector_problem(o).empty());
    for (int limit : {0, -1}) {
      o.limit = limit;
      CHECK(!inspector_problem(o).empty());
    }
    o.limit = 64;
    for (float pad : {-0.1f, 1.1f, std::numeric_limits<float>::quiet_NaN()}) {
      o.padding = pad;
      CHECK(!inspector_problem(o).empty());
    }
    o.padding = 1;
    CHECK(inspector_problem(o).empty());
    o.height = 2 * o.radius;
    CHECK(inspector_problem(o).find("radius") != std::string::npos);
    o.height = std::numeric_limits<float>::infinity();
    CHECK(!inspector_problem(o).empty());
    o.height = 2;
    o.radius = 0;
    CHECK(!inspector_problem(o).empty());
    CHECK(applied_label(true, 0).find("refit") != std::string::npos);
    CHECK(applied_label(true, 2).find("2") != std::string::npos);
    CHECK(applied_label(false, 0) != applied_label(true, 0));
  });

  test("0956: keyboard edits a part without changing its sibling and restores inheritance", [] {
    Compound set;
    set.parts.resize(2);
    set.parts.front().id = 9;
    auto &p = set.parts.back();
    p.id = 3;
    p.size = {1, 1, 1};
    ui::Context u;
    u.record_buttons = true;
    Image image;
    image.resize(500, 450);
    const Recti area{10, 10, 480, 420};
    double t = 0;
    auto frame = [&] {
      u.begin_frame(&image, t += 0.1);
      ui::Layout lay{area, area.y};
      bool changed = edit_part(u, lay, p);
      u.end_frame();
      u.in = {};
      return changed;
    };
    auto key = [&](int code) {
      u.in.key_pressed[code] = true;
      bool changed = frame();
      frame();
      return changed;
    };
    auto type = [&](const char *s) {
      u.in.text = s;
      frame();
    };
    u.focus_first_in(area);
    frame();
    frame();
    CHECK(key(platform::KEY_SPACE));
    CHECK(p.locked && u.controls.size() == 1);
    CHECK(key(platform::KEY_SPACE));
    CHECK(!p.locked);
    key(platform::KEY_TAB);
    type("2.5");
    CHECK(key(platform::KEY_TAB));
    CHECK_NEAR(p.center.x, 2.5f, 1e-6f);
    // Center Y and Z, angles XYZ and box dimensions XYZ precede Material.
    for (int i = 0; i < 8; ++i) key(platform::KEY_TAB);
    type("Rubber");
    key(platform::KEY_TAB);
    CHECK(p.material == "Rubber");
    type("31");
    CHECK(key(platform::KEY_TAB));
    CHECK(p.layer == 31);
    CHECK(key(platform::KEY_SPACE));
    CHECK(p.trigger);
    u.focus_request(u.id("layer"));
    frame();
    frame();
    type("-1");
    CHECK(key(platform::KEY_ENTER));
    CHECK(!p.layer);
    // Leaving Material untouched must not mark an automatic part manual.
    u.focus_request(u.id("material"));
    frame();
    frame();
    CHECK(!key(platform::KEY_TAB));
    CHECK(p.material == "Rubber");
    CHECK(p.id == 3 && set.parts.front().id == 9);
    CHECK(!set.parts.front().trigger && set.parts.front().material.empty());
    auto number_count = [&] {
      int n = 0;
      for (const auto &control : u.controls)
        if (std::string(control.kind) == "number") ++n;
      return n;
    };
    const int box_fields = number_count();
    p.shape = bl::ac123::Shape::Hull;
    frame();
    CHECK(number_count() == box_fields - 3);
  });

  test("0956: advanced preview validates before generation and cancel restores basic controls", [] {
    Editor ed;
    ed.init_headless(1360, 2100);
    ed.viewport_device_for_test(1);
    ed.set_render_cache_verify(false);
    ed.command("create Cube");
    ed.record_buttons_for_test(true);
    r34_steps(ed, 3);
    auto *g = ed.active_object_for_test();
    CHECK(g);
    if (!g) return;
    auto &c = ed.auto_colliders();
    const auto before = ed.undo_depth_for_test();
    Recti r;
    auto shown = [&](const char *label) { return ed.button_rect_for_test(label, r); };
    auto click = [&](const char *label) {
      CHECK(shown(label));
      if (!shown(label)) return;
      r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
      r34_steps(ed, 2);
    };
    CHECK(!shown("Preview Colliders") && !shown("Advanced Preview"));
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    CHECK(!g->get<ColliderComponent>() && !g->get<CompoundColliderComponent>());
    CHECK(ed.undo_depth_for_test() == before);
    CHECK(shown("Preview Colliders"));
    c.options.height = 0.1f;
    click("Advanced Preview");
    CHECK(c.options.advanced);
    CHECK(!shown("Generate Preview") && !shown("Apply Pending Parts"));
    CHECK(!c.busy() && !c.pending(g->id));
    click("Cancel and Return to Basic");
    CHECK(!c.options.advanced && shown("Preview Colliders"));
    c.options.height = 1.8f;
    click("Advanced Preview");
    CHECK(shown("Generate Preview") && !shown("Preview Colliders"));
    click("Generate Preview");
    for (int i = 0; c.busy() && i < 120; ++i) {
      CHECK(!shown("Apply Pending Parts"));
      ed.step_frame_headless();
    }
    r34_steps(ed, 2);
    CHECK(shown("Apply Pending Parts") && !shown("Generate Preview"));
    const auto *draft = c.pending(g->id);
    CHECK(draft && !draft->parts.empty());
    CHECK(!c.pending(g->id + 1));
    if (draft && !draft->parts.empty()) {
      auto bad = draft->parts.front();
      bad.layer = 32;
      CHECK(!c.edit(bad));
      draft = c.pending(g->id);
      CHECK(draft && !draft->parts.empty() && draft->parts.front().layer != 32);
    }
    CHECK(!g->get<CompoundColliderComponent>() && ed.undo_depth_for_test() == before);
    click("Cancel and Return to Basic");
    CHECK(!g->get<CompoundColliderComponent>() && ed.undo_depth_for_test() == before);
    CHECK(!c.pending(g->id) && !c.busy());
    g->add<ColliderComponent>();
    r34_steps(ed, 2);
    CHECK(!shown("Advanced Preview") && !shown("Preview Colliders"));
  });

  test("0956: keyboard route and part tools change only the pending preview", [] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("create Cube");
    ed.step_frame_headless();
    auto *g = ed.active_object_for_test();
    CHECK(g && g->get<MeshFilter>());
    if (!g || !g->get<MeshFilter>()) return;
    const auto id = g->id;
    auto &mesh = g->get<MeshFilter>()->mesh;
    mesh_make_mutable(mesh);
    const int first_right_face = mesh->face_count() + 1;
    const Mesh copy = *mesh;
    meshops::append_mesh(*mesh, copy, Mat4::translate({4, 0, 0}));
    mesh->touch();
    ed.commit_change("Two shells");
    ed.step_frame_headless();
    const auto depth = ed.undo_depth_for_test();
    auto &c = ed.auto_colliders();
    c.options.advanced = true;
    c.options.radius = 0.4f;
    CHECK(c.preview(ed, id));
    auto count = [&] {
      const auto *set = c.pending(id);
      return set ? int(set->parts.size()) : 0;
    };
    auto finish = [&] {
      for (int i = 0; i < 1000 && c.busy(); ++i) ed.step_frame_headless();
      CHECK(!c.busy());
    };
    finish();
    CHECK(count() == 2);
    if (count() != 2) return;

    // Draw the real controls on a tall canvas so no foldout needs scrolling.
    ui::Context u;
    u.record_buttons = true;
    Image image;
    image.resize(540, 1600);
    int index = 1;
    double now = 0;
    auto frame = [&] {
      u.begin_frame(&image, now += 0.1);
      ui::Layout lay{{10, 10, 520, 1580}, 10};
      draw_inspector(ed, u, lay, id, index);
      u.end_frame();
      u.in = {};
    };
    auto rect = [&](const char *label) {
      for (const auto &control : u.controls)
        if (control.label == label && control.tab_stop) return control.r;
      return Recti{};
    };
    auto key = [&](int code) {
      u.in.key_pressed[code] = true;
      frame();
      frame();
    };
    auto activate = [&](const char *label) {
      frame();
      auto r = rect(label);
      CHECK(r.w > 0);
      if (!r.w) return;
      u.focus_first_in(r);
      frame();
      frame();
      key(platform::KEY_SPACE);
    };
    auto &tools = c.options.tools;
    frame();
    CHECK(!rect("Split Box").w && !rect("Add Box").w && !rect("Check Supported Segment").w);
    activate("Add, protect or exclude");
    CHECK(tools.regions);
    tools.face = first_right_face;
    activate("Toggle Shell Exclusion");
    finish();
    CHECK(count() == 1 && index == 1);
    if (count() != 1) return;
    const auto original = c.pending(id)->parts.front();
    CHECK_NEAR(original.center.x, 0.f, 1e-5f);
    tools.face = 1;
    activate("Toggle Shell Exclusion");
    CHECK(!c.busy() && count() == 1 && c.status.find("Keep at least") != std::string::npos);

    activate("Route clearance");
    CHECK(tools.route);
    key(platform::KEY_TAB);
    u.in.text = "-3";
    frame();
    key(platform::KEY_ENTER);
    CHECK_NEAR(tools.start.x, -3.f, 1e-5f);
    tools.start = {-3, 0, 0};
    tools.end = tools.start;
    frame();
    CHECK(!rect("Check Supported Segment").w && !rect("Require Segment Until Apply").w);
    tools.end.x = 3;
    activate("Check Supported Segment");
    CHECK(c.status.find("Blocked") == 0 && c.status.find("part #") != std::string::npos);
    activate("Require Segment Until Apply");
    CHECK(c.status.find("unchanged") != std::string::npos);
    tools.start.z = tools.end.z = original.size.z * .5f + c.options.radius + .02f;
    activate("Check Supported Segment");
    CHECK(c.status.find("Caution") == 0);
    tools.start.z = tools.end.z = 4;
    activate("Check Supported Segment");
    CHECK(c.status.find("Clear / clearance") == 0);
    // A changed avatar makes this snapshot stale before the next editor tick.
    c.options.radius = .45f;
    activate("Check Supported Segment");
    CHECK(c.status.find("Unknown") == 0);
    c.options.radius = .4f;
    activate("Require Segment Until Apply");
    CHECK(c.status.find("required until") != std::string::npos);
    auto clearance_count = [&] {
      int n = 0;
      for (const auto &sample : c.overlay.samples)
        if (sample.mode == OverlayMode::Clearance) ++n;
      return n;
    };
    CHECK(clearance_count() == 2);
    activate("Check Supported Segment");
    CHECK(clearance_count() == 4);
    u.focus_request(u.id("Start feetx"));
    frame();
    frame();
    u.in.text = "-2";
    frame();
    key(platform::KEY_ENTER);
    CHECK_NEAR(tools.start.x, -2.f, 1e-5f);
    CHECK(c.overlay.mode == OverlayMode::XRay);
    c.overlay.mode = OverlayMode::Clearance;
    frame();
    CHECK(clearance_count() == 2);  // Only the required endpoints survive.

    activate("Route clearance");
    CHECK(!tools.route && !rect("Check Supported Segment").w);

    activate("Split, merge or delete");
    CHECK(tools.parts && !rect("Delete Pending Part").w);
    activate("Lock part");
    CHECK(count() == 1 && c.pending(id)->parts.front().locked && !rect("Split Box").w);
    activate("Lock part");
    activate("Split Box");
    CHECK(count() == 2);
    if (count() != 2) return;
    // ADR 0202 retires both merge operands. Snapshot values before the gesture replaces the preview.
    const auto split = c.pending(id);
    const auto first = split->parts.front().id;
    const auto second = split->parts.back().id;
    const auto merged = split->high_water + 1;
    CHECK(merged > first && merged > second);
    CHECK(index == 2);
    activate("Lock part");
    CHECK(count() == 2 && !c.pending(id)->parts.front().locked && c.pending(id)->parts.back().locked);
    activate("Lock part");
    CHECK(count() == 2 && !c.pending(id)->parts.front().locked && !c.pending(id)->parts.back().locked);
    tools.other = 1;
    activate("Merge Boxes");
    CHECK(count() == 1 && index == 1);
    if (count() != 1) return;
    CHECK(c.pending(id)->parts.front().id == merged && c.pending(id)->high_water == merged);

    tools.low = {0, 0, 0};
    tools.high = {0, 1, 1};
    frame();
    CHECK(!rect("Add Box").w && !rect("Protect Empty Box").w);
    tools.high = {.05f, .05f, .05f};
    activate("Add Box");
    CHECK(count() == 2 && index == 2);
    if (count() != 2) return;
    const auto added = c.pending(id)->parts.back().id;
    activate("Merge Boxes");
    CHECK(count() == 2 && index == 2 && c.status.find("touching faces") != std::string::npos);
    auto unchanged = [&] {
      const auto *set = c.pending(id);
      return set && set->parts.size() == 2 && set->parts.front().id == merged && set->parts.back().id == added;
    };
    CHECK(unchanged());
    // The small added box alone cannot cover the shell. Refusing deletion must keep both IDs.
    index = 1;
    activate("Delete Pending Part");
    CHECK(unchanged() && index == 1);
    // The fitter reports the missed distance for this refusal, so check its limit and repair.
    CHECK(c.status.find("Distance ") == 0 &&
          c.status.find(" m exceeds 0.02 m. Allow more parts or split the mesh.") != std::string::npos);
    // Stale settings refuse a split. A jump to the last part would still be a valid index.
    c.options.radius = .45f;
    activate("Split Box");
    CHECK(unchanged() && index == 1 && c.status.find("Settings changed") == 0);
    c.options.radius = .4f;
    if (!unchanged()) return;

    // A half turn around Z sends local +X toward smaller world X and the lower child ID.
    index = 2;
    auto reversed = c.pending(id)->parts.back();
    reversed.rotation = {0, 0, 1, 0};
    CHECK(c.edit(reversed));
    activate("Split Box");
    CHECK(count() == 3 && index == 3);
    if (count() != 3) return;
    const auto *three = c.pending(id);
    CHECK(three->parts.back().center.x < reversed.center.x && reversed.center.x < three->parts[1].center.x);
    CHECK(three->parts.back().id < three->parts[1].id);
    const auto rejoined = three->high_water + 1;
    activate("Lock part");
    CHECK(count() == 3 && !c.pending(id)->parts.front().locked && !c.pending(id)->parts[1].locked &&
          c.pending(id)->parts.back().locked);
    activate("Lock part");
    CHECK(count() == 3 && !c.pending(id)->parts.back().locked);
    tools.other = 2;
    activate("Merge Boxes");
    CHECK(count() == 2 && index == 2 && c.pending(id)->parts.front().id == merged &&
          c.pending(id)->parts.back().id == rejoined);
    activate("Delete Pending Part");
    CHECK(count() == 1 && index == 1 && c.pending(id)->parts.front().id == merged);
    tools.low = {-5, 0, 0};
    tools.high = {-4, 1, 1};
    c.overlay.mode = OverlayMode::Collision;
    activate("Protect Empty Box");
    CHECK(c.overlay.mode == OverlayMode::Clearance);
    activate("Cancel and Return to Basic");
    CHECK(!c.options.advanced && !c.pending(id) && !c.busy());
    CHECK(!ed.scene().find(id)->get<CompoundColliderComponent>() && ed.undo_depth_for_test() == depth);
  });

  test("0956: editor OBJ exports named parts once and preserves files on stale geometry", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("create Cube");
    auto *g = ed.active_object_for_test();
    CHECK(g && g->evaluated_mesh());
    if (!g || !g->evaluated_mesh()) return;
    g->name = "Gate";
    ed.select_for_test(g->id, false);
    g->add<LODGroupComponent>()->levels = 2;
    const auto *mesh = g->evaluated_mesh();
    FitInput input;
    input.positions = mesh->positions;
    input.face_offsets = mesh->face_offsets;
    input.corner_verts = mesh->corner_verts;
    Compound set;
    set.owner = g->id;
    set.source = geometry_source(input);
    set.high_water = 8;
    for (int id : {3, 8}) {
      bl::ac123::Part p;
      p.id = id;
      p.size = {0.2f, 1, 1};
      p.center.x = id == 3 ? -0.4f : 0.4f;
      set.parts.push_back(p);
    }
    auto *cc = g->add<CompoundColliderComponent>();
    CHECK(encode_compound(set, cc->data));
    auto options = export_defaults(int(ExportFormat::OBJ));
    options.selection_only = true;
    options.materials = false;
    options.collider_names = 2;
    const auto path = fs::join(test_dir(), "0956_gate.obj");
    auto check_objects = [&](std::multiset<std::string> expected) {
      CHECK(!ed.export_model_for_test(options, path).empty());
      std::string bytes;
      CHECK(fs::read_file(path, bytes));
      std::istringstream obj(bytes);
      std::multiset<std::string> names;
      std::string line;
      while (std::getline(obj, line)) {
        if (line.compare(0, 2, "o ") != 0) continue;
        std::string name;
        std::istringstream(line.substr(2)) >> name;
        names.insert(name);
      }
      CHECK(names == expected);
    };
    options.lods = false;
    check_objects({"Gate", "UCX_Gate_00", "UCX_Gate_01"});
    if (meshops::decimate_available()) {
      options.lods = true;
      check_objects({"Gate_LOD0", "Gate_LOD1", "UCX_Gate_LOD0_00", "UCX_Gate_LOD0_01"});
      options.lods = false;
    }
    // A valid record fitted to different vertices must still reach export preflight.
    input.positions.front().x += 0.125f;
    set.source = geometry_source(input);
    CHECK(encode_compound(set, cc->data));
    CHECK(fs::write_file(path, "keep"));
    CHECK(ed.export_model_for_test(options, path).empty());
    std::string bytes;
    CHECK(fs::read_file(path, bytes) && bytes == "keep");
    options.collider_names = 0;
    check_objects({"Gate"});
  });

  test("0956: stale enabled compound warns that Jolt skips the object and offers both repairs", [] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("create Cube");
    auto *g = ed.active_object_for_test();
    CHECK(g && g->evaluated_mesh());
    if (!g || !g->evaluated_mesh()) return;
    const auto *mesh = g->evaluated_mesh();
    FitInput input;
    input.positions = mesh->positions;
    input.face_offsets = mesh->face_offsets;
    input.corner_verts = mesh->corner_verts;
    Compound set;
    set.owner = g->id;
    set.source = geometry_source(input);
    set.high_water = 1;
    set.parts.resize(1);
    set.parts.front().id = 1;
    set.parts.front().size = {1, 1, 1};
    auto *cc = g->add<CompoundColliderComponent>();
    cc->enabled = true;
    CHECK(encode_compound(set, cc->data));
    CHECK(checked_geometry_label(*g).find("Geometry matches") != std::string::npos);
    g->add<Rigidbody>();
    CHECK(checked_geometry_label(*g).find("Jolt skips") != std::string::npos);
    g->get<Rigidbody>()->enabled = false;
    CHECK(checked_geometry_label(*g).find("Geometry matches") != std::string::npos);
    input.positions.front().x += 0.125f;
    set.source = geometry_source(input);
    CHECK(encode_compound(set, cc->data));
    const auto warning = to_lower(checked_geometry_label(*g));
    CHECK(warning.find("jolt skips") != std::string::npos);
    CHECK(warning.find("refit") != std::string::npos && warning.find("remove") != std::string::npos);
    CHECK(warning.find("fallback") == std::string::npos && warning.find("triangle") == std::string::npos);
    g->add<ColliderComponent>();
    CHECK(checked_geometry_label(*g).find("Single Collider") != std::string::npos);
  });

  test("0956: single and batch Rigidbody previews require explicit Moving Objects selection", [] {
    Editor ed;
    ed.init_headless(1360, 2400);
    ed.viewport_device_for_test(1);
    ed.set_render_cache_verify(false);
    ed.record_buttons_for_test(true);
    ed.command("create Cube");
    auto *g = ed.active_object_for_test();
    CHECK(g);
    if (!g) return;
    const auto first = g->id;
    auto *body = g->add<Rigidbody>();
    body->enabled = false;
    auto &options = ed.auto_colliders().options;
    const int initial = options.preset;
    const int moving = int(ProfileId::MovingObjects);
    Recti r;
    auto shown = [&](const char *label) { return ed.button_rect_for_test(label, r); };
    auto click = [&](const char *label) {
      CHECK(shown(label));
      if (!shown(label)) return;
      r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
      r34_steps(ed, 2);
    };
    r34_steps(ed, 3);
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    CHECK(shown("Preview Colliders") && shown("Advanced Preview"));
    body->enabled = true;
    ed.commit_change("Enable Rigidbody");
    r34_steps(ed, 2);
    CHECK(!shown("Preview Colliders"));
    click("Advanced Preview");
    CHECK(options.preset == initial && !shown("Generate Preview"));
    click("Use Moving Objects");
    CHECK(options.preset == moving && shown("Generate Preview"));
    click("Cancel and Return to Basic");
    choose_preset(options, initial);
    ed.command("create Cube");
    auto *other = ed.active_object_for_test();
    CHECK(other && other->id != first);
    if (!other || other->id == first) return;
    other->add<Rigidbody>()->is_kinematic = true;
    ed.select_for_test(first, true);
    r34_steps(ed, 3);
    CHECK(ed.selection_size_for_test() == 2);
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    CHECK(options.preset == initial && !shown("Preview Selected Objects"));
    click("Use Moving Objects");
    CHECK(options.preset == moving && shown("Preview Selected Objects"));
    ed.select_for_test(first, false);
    ed.scene().find(first)->add<ColliderComponent>();
    ed.commit_change("Add single Collider");
    r34_steps(ed, 2);
    CHECK(!shown("Advanced Preview") && !shown("Preview Colliders") && !shown("Generate Preview"));
  });

  test("0956: distance refusal shows metre values and preserves protected opening advice", [] {
    Diagnostic d;
    d.code = "error";
    d.units = "m";
    d.observed = 0.125;
    d.limit = 0.0625;
    const auto advice = fit_advice(d);
    CHECK(advice.find("0.125 m") != std::string::npos && advice.find("0.0625 m") != std::string::npos);
    CHECK(advice.find("For excess distance, reduce padding") != std::string::npos);
    d.code = "protected";
    d.repair = "Move the part to preserve the opening.";
    CHECK(fit_advice(d) == d.repair);
  });

  test("0956: Tab and Shift+Tab preserve exact metre defaults and edit each distance independently", [] {
    InspectorOptions o;
    CHECK(o.max_missed == .02 && o.max_excess == .01);
    for (int i = 0; i <= int(ProfileId::MovingObjects); ++i) {
      o.max_missed = 9;
      o.max_excess = 8;
      choose_preset(o, i);
      const auto defaults = profile_defaults(ProfileId(i));
      CHECK(o.max_missed == defaults.max_missed && o.max_excess == defaults.max_excess);
    }
    choose_preset(o, int(ProfileId::Furniture));
    ui::Context u;
    Image image;
    image.resize(540, 800);
    double now = 0;
    auto frame = [&] {
      u.begin_frame(&image, now += .1);
      ui::Layout lay{{10, 10, 520, 780}, 10};
      bool valid = draw_settings(u, lay, o);
      u.end_frame();
      u.in = {};
      return valid;
    };
    auto tab = [&](bool back = false) {
      u.in.key_pressed[platform::KEY_TAB] = true;
      u.in.key_mods[platform::KEY_TAB] = back ? platform::MOD_SHIFT : 0;
      frame();
      return frame();
    };
    auto focus = [&](const char *field) {
      u.focus_request(u.id(field));
      frame();
      frame();
      CHECK(u.editing(u.id(field)));
    };
    const char *missed = "Max missed (m)", *excess = "Max excess (m)";
    focus("pad");
    CHECK(tab() && u.editing(u.id(missed)));
    CHECK(tab() && u.editing(u.id(excess)));
    CHECK(tab() && u.editing(u.id("radius")));
    CHECK(tab(true) && u.editing(u.id(excess)));
    CHECK(tab(true) && u.editing(u.id(missed)));
    CHECK(o.max_missed == .025 && o.max_excess == .015);
    u.in.text = "0.02345678901234567";
    frame();
    CHECK(tab() && o.max_missed == .02345678901234567 && o.max_excess == .015);
    u.in.text = "0.00125";
    frame();
    CHECK(tab(true) && o.max_missed == .02345678901234567 && o.max_excess == .00125);
    CHECK(tab(true) && u.editing(u.id("pad")));
    CHECK(o.max_missed == .02345678901234567 && o.max_excess == .00125);
    u.stop_editing();
    for (const char *field : {missed, excess}) {
      for (const char *bad : {"1m", "nan", "inf", "-0.01", "1000000.01", "1e500"}) {
        focus(field);
        u.in.text = bad;
        CHECK(!frame());
        CHECK(!tab());
        CHECK(inspector_problem(o).find(field == missed ? "missed" : "excess") != std::string::npos);
        choose_preset(o, int(ProfileId::Architecture));
        CHECK(inspector_problem(o).empty());
        u.stop_editing();
      }
    }
    focus(missed);
    u.in.text = "0";
    frame();
    CHECK(tab() && o.max_missed == 0);
    u.in.text = "1000000";
    frame();
    CHECK(tab() && o.max_excess == 1000000);
  });

  test("0956: metre overrides reach single and batch previews, invalidate old work and reload for refit", [] {
    Editor ed;
    ed.init_headless(1360, 2400);
    ed.viewport_device_for_test(1);
    ed.set_render_cache_verify(false);
    ed.record_buttons_for_test(true);
    ed.command("create Cube");
    r34_steps(ed, 3);
    auto *g = ed.active_object_for_test();
    CHECK(g);
    if (!g) return;
    const auto id = g->id;
    auto &c = ed.auto_colliders();
    auto &o = c.options;
    o.advanced = true;
    choose_preset(o, int(ProfileId::Furniture));
    o.limit = 11;
    o.max_missed = .02345678901234567;
    o.max_excess = .044;
    const auto expected = o;
    auto check = [&](const Compound &set) {
      ProfileSettings settings{};
      CHECK(decode_profile(set.options, settings));
      CHECK(settings.id == ProfileId::Furniture && settings.limit == expected.limit);
      CHECK(settings.max_missed == expected.max_missed && settings.max_excess == expected.max_excess);
    };
    auto finish = [&] {
      for (int i = 0; i < 1000 && c.busy(); ++i) ed.step_frame_headless();
      CHECK(!c.busy());
    };
    CHECK(c.preview(ed, id));
    finish();
    CHECK(c.pending(id));
    if (!c.pending(id)) return;
    check(*c.pending(id));
    o.max_missed = .04;
    CHECK(!c.apply(ed));
    ed.step_frame_headless();
    auto *owner = ed.scene().find(id);
    CHECK(owner && !c.pending(id) && !owner->get<CompoundColliderComponent>());
    if (!owner) return;
    o = expected;
    CHECK(c.preview(ed, id));
    finish();
    CHECK(c.apply(ed));
    choose_preset(o, int(ProfileId::Architecture));
    o.tools.invalid_excess = "bad";
    r34_steps(ed, 3);
    Recti r;
    CHECK(!ed.button_rect_for_test("Generate Preview", r));
    CHECK(ed.button_rect_for_test("Load Saved Fit Settings", r));
    if (!ed.button_rect_for_test("Load Saved Fit Settings", r)) return;
    r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
    r34_steps(ed, 2);
    CHECK(o.preset == expected.preset && o.limit == expected.limit);
    CHECK(o.max_missed == expected.max_missed && o.max_excess == expected.max_excess);
    CHECK(ed.button_rect_for_test("Generate Preview", r));
    ed.command("create Cube");
    auto *other = ed.active_object_for_test();
    CHECK(other && other->id != id);
    if (!other || other->id == id) return;
    const auto second = other->id;
    ed.select_for_test(id, true);
    r34_steps(ed, 3);
    ed.command("component Auto Colliders");
    r34_steps(ed, 2);
    CHECK(ed.button_rect_for_test("Preview Selected Objects", r));
    o.tools.invalid_missed = "bad";
    r34_steps(ed, 2);
    CHECK(!ed.button_rect_for_test("Preview Selected Objects", r));
    CHECK(!c.preview_batch(ed, {id, second}));
    o = expected;
    CHECK(c.preview_batch(ed, {id, second}));
    finish();
    CHECK(c.batch.rows().size() == 2);
    for (const auto *row : c.batch.rows()) {
      CHECK(row && row->status == Status::Ready);
      if (row) check(row->result.compound);
    }
    o.max_excess = .03;
    ed.step_frame_headless();
    CHECK(c.batch.rows().empty() && !c.apply_batch(ed));
  });

  test("1263: Auto Colliders preview excludes a locked trigger beside an eligible mesh", [] {
    Editor ed;
    ed.init_headless(1360, 2100);
    ed.viewport_device_for_test(1);
    ed.set_render_cache_verify(false);
    auto *mesh = create_primitive(ed.scene(), "Cube");
    auto *trigger = ed.scene().create("Locked trigger");
    auto *locked = trigger->add<CompoundColliderComponent>();
    locked->managed_trigger = true;
    ed.commit_change("Mixed collision setup");
    ed.select_for_test(trigger->id, false);
    ed.select_for_test(mesh->id, true);
    ed.record_buttons_for_test(true);
    r34_steps(ed, 3);
    Recti row;
    CHECK(!ed.button_rect_for_test("Preview Selected Objects", row));
    const auto depth = ed.undo_depth_for_test();
    const auto saved_trigger = hash_component(*locked);
    ed.command("component Auto Colliders");
    r34_steps(ed, 3);
    const auto reason = trigger->name + " (#" + std::to_string(trigger->id) + ")  Object is locked.";
    const auto &tips = ed.ui_for_test().tooltip_texts;
    CHECK(std::any_of(tips.begin(), tips.end(), [&](const auto &tip) { return tip.second == reason; }));
    auto click = [&](const char *label) {
      if (!ed.button_rect_for_test(label, row) || row.empty()) return false;
      r34_click(ed, row.x + row.w / 2, row.y + row.h / 2);
      r34_steps(ed, 2);
      return true;
    };
    const bool previewed = click("Preview Selected Objects");
    CHECK(previewed);
    if (!previewed) return;
    auto &controller = ed.auto_colliders();
    for (int i = 0; i < 1000 && controller.busy(); ++i) ed.step_frame_headless();
    CHECK(!controller.busy());
    const auto rows = controller.batch.rows();
    CHECK(rows.size() == 1 && rows.front()->input->token.owner == mesh->id && rows.front()->status == Status::Ready);
    CHECK(click("Cancel Batch"));
    CHECK(controller.batch.rows().empty());
    CHECK(!mesh->get<ColliderComponent>() && !mesh->get<CompoundColliderComponent>());
    auto *preserved = trigger->get<CompoundColliderComponent>();
    CHECK(preserved && preserved->managed_trigger && hash_component(*preserved) == saved_trigger);
    CHECK(ed.undo_depth_for_test() == depth);
  });
}
