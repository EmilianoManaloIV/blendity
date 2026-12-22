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
    for (int limit : {0, 65}) {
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
    CHECK(c.overlay.mode == OverlayMode::Collision);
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
    index = 2;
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
    CHECK(unchanged() && index == 1 && c.status.find("Edit rejected") != std::string::npos);
    index = 2;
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
    CHECK(options.preset == initial && !shown("Preview Selected Objects"));
    click("Use Moving Objects");
    CHECK(options.preset == moving && shown("Preview Selected Objects"));
    ed.select_for_test(first, false);
    ed.scene().find(first)->add<ColliderComponent>();
    ed.commit_change("Add single Collider");
    r34_steps(ed, 2);
    CHECK(!shown("Advanced Preview") && !shown("Preview Colliders") && !shown("Generate Preview"));
  });
}
