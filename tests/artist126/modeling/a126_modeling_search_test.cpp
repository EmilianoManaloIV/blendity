// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

namespace {

using namespace platform;

// Cube creation records its Undo step at frame end. Finish setup before measuring F3 and Enter.
void create_cube_for_search(Editor &ed) {
  const auto before = ed.undo_steps_for_test();
  ed.command("create Cube");
  ed.step_frame_headless();
  CHECK(ed.undo_steps_for_test() == before + 1);
  CHECK(ed.undo_label_for_test(0) == "Create Cube");
}

void press(Editor &ed, int key, int mods = 0) {
  Event event{};
  event.type = EventType::KeyDown;
  event.key = key;
  event.mods = mods;
  ed.step_frame_headless({event});
  event.type = EventType::KeyUp;
  ed.step_frame_headless({event});
}

void type(Editor &ed, const std::string &text) {
  std::vector<Event> events;
  for (unsigned char c : text) {
    Event event{};
    event.type = EventType::Text;
    event.codepoint = c;
    events.push_back(event);
  }
  ed.step_frame_headless(events);
}

bool matches(Editor &ed, const std::string &query, const std::string &name) {
  const auto names = ed.palette_names_for_test(query);
  return std::find(names.begin(), names.end(), name) != names.end();
}

void move(Editor &ed, int x, int y) {
  Event event{};
  event.type = EventType::MouseMove;
  event.x = x;
  event.y = y;
  ed.step_frame_headless({event});
}

Recti visible_tools_control(const Editor &ed, const char *kind, const char *label) {
  const Recti panel = ed.window_rect_for_test(WindowKind::Tools);
  for (const auto &control : ed.ui_for_test().controls) {
    const Recti &r = control.r;
    if (control.layer != 0 || control.label != label || std::string(control.kind) != kind || r.empty()) continue;
    if (panel.contains(r.x, r.y) && panel.contains(r.right() - 1, r.bottom() - 1) &&
        control.clip.contains(r.x, r.y) && control.clip.contains(r.right() - 1, r.bottom() - 1)) return r;
  }
  return {};
}

void click(Editor &ed, const Recti &row) {
  Event mouse{};
  mouse.x = row.x + row.w / 2;
  mouse.y = row.y + row.h / 2;
  move(ed, mouse.x, mouse.y);
  mouse.type = EventType::MouseDown;
  ed.step_frame_headless({mouse});
  mouse.type = EventType::MouseUp;
  ed.step_frame_headless({mouse});
  move(ed, 0, 0);
}

}  // namespace

void test_a126_modeling_search() {
  test("Command search finds aliases, secondary bindings and edits to the active keymap", [] {
    using namespace platform;
    for (const char *preset : {"Unity", "Blender"}) {
      Editor ed;
      ed.init_headless(1200, 800);
      ed.record_buttons_for_test(true);
      ed.command(std::string("keymap ") + preset);
      const auto subdivide = ed.palette_names_for_test("Subdivide");
      CHECK(!subdivide.empty() && subdivide.front() == "Subdivide");
      CHECK(matches(ed, "Subdivide Edges", "Subdivide Edges"));
      CHECK(matches(ed, "weld", "Merge by Distance"));
      CHECK(matches(ed, "weld centre", "Merge at Center"));
      CHECK(matches(ed, "F3", "Command Palette"));
      CHECK(matches(ed, "Ctrl+K", "Command Palette"));
      const bool blender = std::string(preset) == "Blender";
      CHECK(matches(ed, "Alt+M", "Merge by Distance") == blender);
      CHECK(matches(ed, "Alt+M", "Merge at Center") == !blender);
      CHECK(matches(ed, "Extrude Edges", "Extrude Edges"));
      CHECK(matches(ed, "Dissolve Faces", "Dissolve Faces"));
      ed.command("keymap bind edit.palette Ctrl+Alt+Shift+F8");
      CHECK(!matches(ed, "F3", "Command Palette"));
      CHECK(!matches(ed, "Ctrl+K", "Command Palette"));
      CHECK(matches(ed, "Ctrl+Alt+Shift+F8", "Command Palette"));
      press(ed, KEY_F8, MOD_CTRL | MOD_ALT | MOD_SHIFT);
      CHECK(ed.ui_for_test().any_popup_open());
      press(ed, KEY_ESCAPE);
      CHECK(!ed.ui_for_test().any_popup_open() && ed.last_palette_command_for_test().empty());

      ed.command("shortcut Ctrl+Alt+K create Cube");
      press(ed, KEY_F8, MOD_CTRL | MOD_ALT | MOD_SHIFT);
      type(ed, "Ctrl+Alt+K");
      Recti row;
      const bool visible = ed.button_rect_for_test("palette:Create Cube", row);
      CHECK(visible);
      if (!visible) continue;
      const auto objects = ed.scene().object_count();
      click(ed, row);
      CHECK(!ed.ui_for_test().any_popup_open());
      CHECK(ed.scene().object_count() == objects + 1);
    }
  });

  test("Command search explains unavailable Poke Faces, cancels, and runs the enabled command with Enter", [] {
    using namespace platform;
    Editor ed;
    ed.init_headless(1200, 800);
    ed.record_buttons_for_test(true);
    create_cube_for_search(ed);
    GameObject *cube = ed.active_object_for_test();
    CHECK(cube && cube->mesh_filter() && cube->mesh_filter()->mesh);
    if (!cube || !cube->mesh_filter() || !cube->mesh_filter()->mesh) return;
    const uint64_t id = cube->id;
    const auto face_count = [&] {
      const GameObject *object = ed.scene().find(id);
      const auto *filter = object ? object->mesh_filter() : nullptr;
      CHECK(filter && filter->mesh);
      return filter && filter->mesh ? filter->mesh->face_count() : size_t{0};
    };
    const auto initial_faces = face_count();
    ed.command("favorite Subdivide");
    ed.command("edit vertex all");
    const auto undo_before_refusal = ed.undo_steps_for_test();
    press(ed, KEY_F3);
    type(ed, "poke faces");
    press(ed, KEY_ENTER);
    Recti row;
    CHECK(ed.button_rect_for_test("palette:Poke Faces", row));
    CHECK(ed.button_rect_for_test("palette:Switch to Face Select Mode.", row));
    CHECK(ed.ui_for_test().any_popup_open() && ed.last_palette_command_for_test().empty());
    CHECK(face_count() == initial_faces);
    CHECK(ed.undo_steps_for_test() == undo_before_refusal);
    press(ed, KEY_ESCAPE);
    CHECK(!ed.ui_for_test().any_popup_open() && face_count() == initial_faces);
    ed.command("fsel 0");
    press(ed, KEY_F3);
    type(ed, "poke faces");
    CHECK(ed.button_rect_for_test("palette:Use the arrows or scroll to browse.", row));
    ed.command("fsel");  // The displayed command loses its selection before Enter.
    press(ed, KEY_ENTER);
    CHECK(ed.button_rect_for_test("palette:No face selected. Select a face.", row));
    CHECK(ed.ui_for_test().any_popup_open() && ed.last_palette_command_for_test().empty());
    CHECK(face_count() == initial_faces);
    CHECK(ed.undo_steps_for_test() == undo_before_refusal);
    ed.command("fsel 0");
    press(ed, KEY_ENTER);
    CHECK(!ed.ui_for_test().any_popup_open());
    CHECK(ed.last_palette_command_for_test() == "edittool poke");
    CHECK(face_count() == initial_faces + 3);
    const auto recent = ed.palette_names_for_test("");
    CHECK(!recent.empty() && recent.front() == "Poke Faces");
    CHECK(ed.favorites_for_test() == std::vector<std::string>{"Subdivide"});
    ed.command("undo");
    CHECK(face_count() == initial_faces);
  });

  test("Modeling Tools categories can be collapsed and expanded with the keyboard", [] {
    using namespace platform;
    Editor ed;
    ed.init_headless(1600, 1000);
    ed.record_buttons_for_test(true);
    ed.command("window Modeling Tools");
    ed.command("alltools on");
    ed.step_frame_headless();
    const Recti panel = ed.window_rect_for_test(WindowKind::Tools);
    const auto at_create = [&] {
      const Recti focus = ed.ui_for_test().focus_rect_for_test();
      const Recti create = visible_tools_control(ed, "foldout", "Create");
      return !create.empty() && create.x == focus.x && create.y == focus.y && create.w == focus.w && create.h == focus.h;
    };
    CHECK(!panel.empty() && ed.foldout_open_for_test("tools_Create"));
    if (panel.empty()) return;
    move(ed, panel.x + panel.w / 2, panel.y + panel.h / 2);
    press(ed, KEY_F6);
    for (int i = 0; i < 32 && !at_create(); ++i) press(ed, KEY_TAB);
    CHECK(at_create());
    if (!at_create()) return;
    CHECK(!visible_tools_control(ed, "button", "Cube").empty());
    press(ed, KEY_SPACE);
    CHECK(!ed.foldout_open_for_test("tools_Create"));
    CHECK(visible_tools_control(ed, "button", "Cube").empty());
    press(ed, KEY_ENTER);
    CHECK(ed.foldout_open_for_test("tools_Create"));
    CHECK(!visible_tools_control(ed, "button", "Cube").empty());
  });

  test("Command search keeps modeling refusals open and out of the command history", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.record_buttons_for_test(true);
    create_cube_for_search(ed);
    const auto refuse = [&](const char *query, const char *reason) {
      const auto undo = ed.undo_steps_for_test();
      const auto previous = ed.last_palette_command_for_test();
      const auto recent = ed.palette_names_for_test("");
      press(ed, KEY_F3);
      type(ed, query);
      press(ed, KEY_ENTER);
      Recti footer;
      CHECK(ed.button_rect_for_test(std::string("palette:") + reason, footer));
      CHECK(ed.ui_for_test().any_popup_open());
      CHECK(ed.last_palette_command_for_test() == previous);
      CHECK(ed.undo_steps_for_test() == undo);
      CHECK(ed.palette_names_for_test("") == recent);
      press(ed, KEY_ESCAPE);
    };
    ed.command("esel");
    refuse("Collapse", "No edge selected. Select an edge.");
    ed.command("edit vertex");
    ed.command("vsel");
    for (const char *query : {"Randomize", "Shrink / Fatten", "To Sphere"})
      refuse(query, "No mesh elements selected. Select vertices, edges or faces.");
    ed.command("edit face all");
    refuse("Tris to Quads", "Too few triangles selected. Select at least two adjacent triangles.");
    ed.command("fsel 0");
    refuse("Bridge", "Too few faces selected. Select faces in two separate regions.");
    ed.command("edit face all");

    const auto normal = [&] {
      const GameObject *object = ed.edit_object_for_test();
      const auto *filter = object ? object->mesh_filter() : nullptr;
      const bool has_face = filter && filter->mesh && filter->mesh->face_count() > 0;
      CHECK(has_face);
      return has_face ? filter->mesh->face_normal(0) : Vec3(0.0f);
    };
    const Vec3 outward = normal();
    ed.command("edittool flip_faces");
    CHECK(dot(outward, normal()) < -0.99f);
    ed.command("fsel");
    press(ed, KEY_F3);
    type(ed, "Recalculate Normals");
    press(ed, KEY_ENTER);
    CHECK(!ed.ui_for_test().any_popup_open() && ed.last_palette_command_for_test() == "action mesh.recalc_normals");
    CHECK(dot(outward, normal()) > 0.99f);
  });

  test("Modeling Tools keeps a pinned Tris to Quads visible and refuses it outside Edit Mode", [] {
    Editor ed;
    ed.init_headless(1600, 1000);
    ed.record_buttons_for_test(true);
    ed.command("window Modeling Tools");
    ed.command("create Cube");
    ed.command("edit face all");
    ed.command("favorite Tris to Quads");
    ed.step_frame_headless();
    CHECK(!visible_tools_control(ed, "button", "Tris to Quads").empty());
    CHECK(ed.button_disabled_why_for_test("Tris to Quads") ==
          "Too few triangles selected. Select at least two adjacent triangles.");
    ed.command("edittool triangulate_faces");
    ed.command("edit face all");
    ed.step_frame_headless();
    CHECK(!visible_tools_control(ed, "button", "Tris to Quads").empty());
    CHECK(ed.button_disabled_why_for_test("Tris to Quads").empty());
    ed.command("edit off");
    ed.step_frame_headless();
    const Recti pin = visible_tools_control(ed, "button", "Tris to Quads");
    CHECK(!pin.empty());
    CHECK(ed.button_disabled_why_for_test("Tris to Quads") ==
          "This command needs Edit Mode. Enter Edit Mode on a mesh first.");
    if (pin.empty()) return;
    const auto undo = ed.undo_steps_for_test();
    const auto previous = ed.last_palette_command_for_test();
    const auto recent = ed.palette_names_for_test("");
    click(ed, pin);
    CHECK(ed.last_palette_command_for_test() == previous && ed.undo_steps_for_test() == undo);
    CHECK(ed.palette_names_for_test("") == recent);
  });

  test("Modeling Tools placement switches toggle independently under Snapping", [] {
    using namespace platform;
    Editor ed;
    ed.init_headless(1600, 1000);
    ed.record_buttons_for_test(true);
    ed.command("window Modeling Tools");
    ed.command("alltools on");
    ed.step_frame_headless();
    const Recti panel = ed.window_rect_for_test(WindowKind::Tools);
    CHECK(!panel.empty());
    if (panel.empty()) return;
    Event wheel{};
    wheel.x = panel.x + panel.w / 2;
    wheel.y = panel.y + panel.h / 2;
    move(ed, wheel.x, wheel.y);
    wheel.type = EventType::Wheel;
    wheel.wheel_y = -100;
    ed.step_frame_headless({wheel});
    move(ed, 0, 0);
    const char *labels[]{"Editor placement: vertices", "Editor placement: edges", "Editor placement: face centres"};
    Recti switches[3];
    for (int i = 0; i < 3; ++i) {
      switches[i] = visible_tools_control(ed, "button", labels[i]);
      CHECK(!switches[i].empty());
      if (switches[i].empty()) return;
    }
    const auto selected = [&](int i) {
      const Recti &row = switches[i];
      const auto &image = ed.framebuffer();
      const auto &theme = ed.ui_for_test().theme;
      // Sample the fill inside the left border, away from the centered text.
      const auto fill = image.pixels[(size_t)(row.y + row.h / 2) * image.width + row.x + 2];
      CHECK(fill == theme.button_active || fill == theme.button);
      return fill == theme.button_active;
    };
    CHECK(!selected(0) && !selected(1) && !selected(2));
    click(ed, switches[0]);
    CHECK(selected(0) && !selected(1) && !selected(2));
    click(ed, switches[1]);
    CHECK(selected(0) && selected(1) && !selected(2));
    click(ed, switches[2]);
    CHECK(selected(0) && selected(1) && selected(2));
    click(ed, switches[0]);
    CHECK(!selected(0) && selected(1) && selected(2));
  });
}
