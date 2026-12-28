// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/modeling/a126_modeling_toolbar.h"

namespace {

bool toolbar_button(const Editor &editor, const char *name, Recti *out = nullptr) {
  const Recti window = editor.window_rect_for_test(WindowKind::Tools);
  // The toolbar draws before the original tool sections. The label map retains
  // only the last button with a given label, which may be in the Inspector.
  for (const auto &control : editor.ui_for_test().controls) {
    const Recti button = control.r;
    const int x = button.x + button.w / 2, y = button.y + button.h / 2;
    if (control.layer != 0 || std::strcmp(control.kind, "button") != 0 || control.label != name) continue;
    if (button.w <= 0 || button.h <= 0 || !window.contains(x, y) || !control.clip.contains(x, y)) continue;
    if (out) *out = button;
    return true;
  }
  return false;
}

void pointer(Editor &editor, platform::EventType type, Recti button, int mouse_button = 0) {
  platform::Event event{};
  event.type = type;
  event.x = button.x + button.w / 2;
  event.y = button.y + button.h / 2;
  event.button = mouse_button;
  editor.step_frame_headless({event});
}

void click_toolbar(Editor &editor, Recti button, int mouse_button = 0) {
  for (const auto type : {platform::EventType::MouseMove, platform::EventType::MouseDown, platform::EventType::MouseUp})
    pointer(editor, type, button, mouse_button);
  editor.step_frame_headless();
}

std::string toolbar_tip(Editor &editor, Recti button) {
  pointer(editor, platform::EventType::MouseMove, button);
  const auto &tips = editor.ui_for_test().tooltip_texts;
  const auto tip = tips.find(strprintf("%d,%d,%d,%d", button.x, button.y, button.w, button.h));
  return tip != tips.end() ? tip->second : "";
}

const Mesh *object_mesh(Editor &editor, uint64_t object_id) {
  const GameObject *object = editor.scene().find(object_id);
  const MeshFilter *filter = object ? object->mesh_filter() : nullptr;
  return filter ? filter->mesh.get() : nullptr;
}

}  // namespace

void test_a126_modeling_search();

void test_a126_modeling() {
  using namespace bl::artist126::modeling;
  test("Modeling toolbar ignores stale selected vertices, edges and faces", [] {
    CHECK(!has_selected_vertices({0, 1, 1}, 1, 1));
    CHECK(!has_selected_vertices({1, 0, 1}, 2, 2));
    CHECK(has_selected_vertices({1, 1, 1}, 2, 2));

    const std::vector<std::pair<uint32_t, uint32_t>> edges{{0, 1}, {1, 2}, {0, 4}};
    CHECK(!has_selected_edge({Mesh::edge_key(0, 2)}, edges, 3));
    CHECK(!has_selected_edge({Mesh::edge_key(0, 4)}, edges, 3));
    CHECK(has_selected_edge({Mesh::edge_key(1, 2)}, edges, 3));

    const std::vector<uint32_t> offsets{0, 3, 7, 12};
    CHECK(!has_selected_face({0, 0, 0, 1}, offsets, 3));
    CHECK(!has_selected_face({0, 1, 0}, offsets, 5));
    CHECK(has_selected_face({0, 0, 1}, offsets, 5));
  });

  test("Suggested and pinned Create commands refuse to add objects during Play", [] {
    Editor editor;
    editor.init_headless(1600, 1000);
    editor.record_buttons_for_test(true);
    editor.command("window Modeling Tools");
    editor.clear_selection_for_test();
    editor.step_frame_headless();

    Recti cube{};
    CHECK(toolbar_button(editor, "Create Cube", &cube));
    if (cube.w <= 0) return;
    const size_t objects = editor.scene().object_count();
    const size_t undo_steps = editor.undo_steps_for_test();

    // Play starts after the button has accepted its click and before its command runs.
    pointer(editor, platform::EventType::MouseDown, cube);
    editor.defer_for_test([&] { editor.command("play"); });
    pointer(editor, platform::EventType::MouseUp, cube);
    CHECK(editor.playing_for_test());
    CHECK(editor.last_palette_command_for_test().empty());
    CHECK(editor.scene().object_count() == objects);
    CHECK(editor.undo_steps_for_test() == undo_steps);

    editor.command("window Modeling Tools");
    editor.step_frame_headless();
    cube = {};
    CHECK(toolbar_button(editor, "Create Cube", &cube));
    if (cube.w > 0) {
      CHECK(toolbar_tip(editor, cube) == "Stop Play mode to edit the scene.");
      click_toolbar(editor, cube);
    }

    editor.command("favorite Create Cube");
    editor.command("favorite Create Sphere");
    CHECK(editor.favorites_for_test() == std::vector<std::string>({"Create Cube", "Create Sphere"}));
    editor.step_frame_headless();
    for (const char *name : {"Create Cube", "Create Sphere"}) {
      Recti favorite{};
      CHECK(toolbar_button(editor, name, &favorite));
      if (favorite.w <= 0) continue;
      CHECK(toolbar_tip(editor, favorite) == "Stop Play mode to edit the scene.");
      click_toolbar(editor, favorite);
    }
    CHECK(editor.last_palette_command_for_test().empty());
    CHECK(editor.scene().object_count() == objects);
    CHECK(editor.undo_steps_for_test() == undo_steps);
  });

  test("Modeling toolbar follows selection and keeps a triangulation pin available", [] {
    using platform::EventType;
    Editor editor;
    editor.init_headless(1600, 1000);
    editor.record_buttons_for_test(true);
    editor.command("window Modeling Tools");
    editor.clear_selection_for_test();
    editor.step_frame_headless();
    CHECK(toolbar_button(editor, "Search Commands"));
    CHECK(!toolbar_button(editor, "Duplicate Object"));
    Recti create{};
    CHECK(toolbar_button(editor, "Create Cube", &create));
    if (create.w <= 0) return;
    click_toolbar(editor, create);
    GameObject *object = editor.active_object_for_test();
    CHECK(object && object->mesh_filter());
    if (!object || !object->mesh_filter()) return;
    const uint64_t object_id = object->id;

    CHECK(toolbar_button(editor, "Duplicate Object"));
    Recti edit{};
    CHECK(toolbar_button(editor, "Enter Edit Mode", &edit));
    if (edit.w <= 0) return;
    click_toolbar(editor, edit);
    CHECK(editor.in_edit_mode());
    editor.command("edit face");
    editor.select_faces_for_test({0});
    editor.step_frame_headless();
    CHECK(toolbar_button(editor, "Inset Faces"));
    CHECK(!toolbar_button(editor, "Triangulate"));
    editor.command("edit off");

    object = editor.scene().find(object_id);
    CHECK(object && object->mesh_filter());
    if (!object || !object->mesh_filter()) return;
    auto pentagon = std::make_shared<Mesh>();
    for (int i = 0; i < 5; ++i) {
      const float angle = i * 6.2831853f / 5.0f;
      pentagon->add_vert({std::cos(angle), std::sin(angle), 0});
    }
    pentagon->add_face({0, 1, 2, 3, 4});
    object->mesh_filter()->mesh = pentagon;
    editor.mark_changed_for_test("Pentagon fixture");
    editor.step_frame_headless();

    editor.command("edit vertex all");
    editor.step_frame_headless();
    CHECK(toolbar_button(editor, "Connect Vertices"));
    CHECK(!toolbar_button(editor, "Bevel Edges"));
    editor.command("edit edge");
    editor.step_frame_headless();
    CHECK(toolbar_button(editor, "Bevel Edges"));
    CHECK(!toolbar_button(editor, "Connect Vertices"));
    editor.command("edit face");
    editor.select_faces_for_test({});
    editor.step_frame_headless();
    Recti inset{};
    CHECK(toolbar_button(editor, "Inset Faces", &inset));
    if (inset.w <= 0) return;
    CHECK(toolbar_tip(editor, inset).find("Select a face.") != std::string::npos);
    CHECK(!toolbar_button(editor, "Triangulate"));

    editor.select_faces_for_test({0});
    editor.step_frame_headless();
    Recti triangulate{};
    CHECK(toolbar_button(editor, "Triangulate", &triangulate));
    if (triangulate.w <= 0) return;
    click_toolbar(editor, triangulate, 1);
    Recti favorite{};
    CHECK(editor.button_rect_for_test("menu:Add to Quick Favorites", favorite));
    if (favorite.w <= 0) return;
    click_toolbar(editor, favorite);
    CHECK(editor.favorites_for_test() == std::vector<std::string>{"Triangulate"});

    editor.command("edit vertex");
    editor.step_frame_headless();
    CHECK(toolbar_button(editor, "Triangulate", &triangulate));
    CHECK(toolbar_tip(editor, triangulate) == "Switch to Face Select Mode.");
    const size_t undo_steps = editor.undo_steps_for_test();
    click_toolbar(editor, triangulate);
    const Mesh *mesh = object_mesh(editor, object_id);
    CHECK(mesh && mesh->face_count() == 1);
    CHECK(editor.undo_steps_for_test() == undo_steps);

    editor.command("edit face");
    editor.select_faces_for_test({0});
    editor.step_frame_headless();
    CHECK(toolbar_button(editor, "Triangulate", &triangulate));
    CHECK(toolbar_tip(editor, triangulate).find("Split the selected faces into triangles.") != std::string::npos);
    pointer(editor, EventType::MouseDown, triangulate);
    editor.select_faces_for_test({});
    pointer(editor, EventType::MouseUp, triangulate);
    editor.step_frame_headless();
    mesh = object_mesh(editor, object_id);
    CHECK(mesh && mesh->face_count() == 1);
    CHECK(editor.undo_steps_for_test() == undo_steps);

    editor.select_faces_for_test({0});
    editor.step_frame_headless();
    CHECK(toolbar_button(editor, "Triangulate", &triangulate));
    click_toolbar(editor, triangulate);
    mesh = object_mesh(editor, object_id);
    CHECK(mesh && mesh->face_offsets == std::vector<uint32_t>({0, 3, 6, 9}));
    CHECK(editor.undo_steps_for_test() == undo_steps + 1);
    CHECK(editor.favorites_for_test() == std::vector<std::string>{"Triangulate"});

    editor.command("undo");
    mesh = object_mesh(editor, object_id);
    CHECK(mesh && mesh->face_offsets == pentagon->face_offsets && mesh->corner_verts == pentagon->corner_verts);
    CHECK(editor.favorites_for_test() == std::vector<std::string>{"Triangulate"});
  });
  test_a126_modeling_search();
}
