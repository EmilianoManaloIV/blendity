// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_files.h"
#include "../src/editor/blockout_snap.h"

namespace {

struct SnapProject {
  std::string root = asset_root();
  std::string project = std::getenv("BLENDITY_PROJECT") ? std::getenv("BLENDITY_PROJECT") : "";
  SnapProject() {
    set_env("BLENDITY_PROJECT", fs::join(test_dir(), "blockout-snap-" + std::to_string(test_run_stamp())));
  }
  ~SnapProject() {
    set_env("BLENDITY_PROJECT", project);
    set_asset_root(root);
  }
};

using SnapEvent = platform::EventType;

void pointer_event(Editor &ed, SnapEvent type, int x, int y, int mods = 0) {
  platform::Event e{};
  e.type = type, e.x = x, e.y = y, e.mods = mods;
  ed.step_frame_headless({e});
}

float resize_box(const char *mode, int mods) {
  SnapProject restore;
  Editor ed;
  ed.init_headless(1600, 1000);
  ed.ui_mut_for_test().record_buttons = true;
  std::vector<GameObject *> roots;
  ed.scene().for_each([&](GameObject &g) { if (!g.parent) roots.push_back(&g); });
  ed.scene().destroy(roots);
  ed.clear_selection_for_test();
  ed.command("camera 30 40 12 0 0 0");
  ed.command("blockout new");
  GameObject *box = ed.active_object_for_test();
  if (!box || !box->get<BlockoutPiece>()) return -1.0f;
  box->set_world_position({0, 0, 0});
  ed.command(std::string("blockout roomopt placement ") + mode);
  for (int i = 0; i < 3; ++i) ed.step_frame_headless();
  int x, y, tx, ty;
  if (!ed.blockout_handle_pixel_for_test("+x", x, y) || !ed.project_to_window({1.59f, 0, 0}, tx, ty)) return -1.0f;
  pointer_event(ed, SnapEvent::MouseMove, x, y, mods);
  pointer_event(ed, SnapEvent::MouseDown, x, y, mods);
  CHECK(ed.blockout_dragging_for_test());
  pointer_event(ed, SnapEvent::MouseMove, tx, ty, mods);
  Recti bar{};
  CHECK(ed.button_rect_for_test("blockout:snap:free", bar));
  pointer_event(ed, SnapEvent::MouseUp, tx, ty, mods);
  return box->get<BlockoutPiece>()->size.x;
}

// Use the same camera and face spacing as the axis move in test_blockout_join.cpp.
float move_piece(const char *mode, bool together, bool whole = false, bool typed = false,
                 bool magnet = false, bool gizmo = false) {
  SnapProject restore;
  Editor ed;
  ed.init_headless(1600, 1000);
  ed.ui_mut_for_test().record_buttons = true;
  ed.command("camera 20 55 22 3 0 0");
  ed.command("blockout new");
  GameObject *left = ed.active_object_for_test();
  if (!left || !left->get<BlockoutPiece>()) return -1.0f;
  left->set_world_position({0, 0, 0});
  left->get<BlockoutPiece>()->size.x = 2.2f;
  ed.command(whole ? "blockout new" : "blockout add box 2 2 2");
  GameObject *right = ed.active_object_for_test();
  if (!right || right == left || !right->get<BlockoutPiece>()) return -1.0f;
  if (whole) {
    if (!right->parent || right->parent == left->parent) return -1.0f;
    right->get<BlockoutPiece>()->size = Vec3(2);
    right->set_local_position({0, 0, 0});
    right = right->parent;
    ed.select_for_test(right->id, false);
  }
  right->set_world_position({4.3f, 0, 0});
  if (together) {
    ed.select_for_test(left->id, false);
    ed.select_for_test(right->id, true);
  }
  ed.command(std::string("blockout roomopt placement ") + mode);
  ed.mark_changed_for_test("test scene");
  for (int i = 0; i < 3; ++i) ed.step_frame_headless();
  int x, y, tx, ty;
  if (!ed.project_to_window({4.3f, 0, 0}, x, y) || !ed.project_to_window({2.18f, 0, 0}, tx, ty)) return -1.0f;
  if (magnet) {
    Recti toggle{};
    for (const auto &control : ed.ui_for_test().controls)
      if (control.label.find("Increment snapping") == 0) toggle = control.r;
    CHECK(toggle.w > 0);
    if (toggle.w <= 0) return -1.0f;
    for (SnapEvent type : {SnapEvent::MouseMove, SnapEvent::MouseDown, SnapEvent::MouseUp})
      pointer_event(ed, type, toggle.x + toggle.w / 2, toggle.y + toggle.h / 2);
    ed.step_frame_headless();
  }
  if (gizmo) {
    ed.command("tool move");
    ed.command("perf drag gizmo x " + std::to_string(tx - x) + " frames 8");
    for (int i = 0; i < 20; ++i) ed.step_frame_headless();
    return right->world_position().x;
  }
  pointer_event(ed, SnapEvent::MouseMove, x, y);
  for (int key : {platform::KEY_G, platform::KEY_X}) {
    platform::Event e{};
    e.key = key;
    e.type = SnapEvent::KeyDown;
    ed.step_frame_headless({e});
    e.type = SnapEvent::KeyUp;
    ed.step_frame_headless({e});
    ed.step_frame_headless();
  }
  if (typed) {
    platform::Event e{};
    e.type = SnapEvent::Text;
    for (char c : std::string("-2.137")) {
      e.codepoint = (uint32_t)c;
      ed.step_frame_headless({e});
    }
    pointer_event(ed, SnapEvent::MouseMove, tx, ty);
    e = {};
    e.key = platform::KEY_ENTER;
    e.type = SnapEvent::KeyDown;
    ed.step_frame_headless({e});
    e.type = SnapEvent::KeyUp;
    ed.step_frame_headless({e});
    return right->world_position().x;
  }
  pointer_event(ed, SnapEvent::MouseMove, tx, ty);
  pointer_event(ed, SnapEvent::MouseMove, tx, ty);
  Recti button{};
  CHECK(ed.button_rect_for_test("blockout:snap:editor", button));
  pointer_event(ed, SnapEvent::MouseDown, tx, ty);
  pointer_event(ed, SnapEvent::MouseUp, tx, ty);
  if (together) CHECK_NEAR(right->world_position().x - left->world_position().x, 4.3f, 0.001f);
  return right->world_position().x;
}

}  // namespace

void run_blockout_snap_tests() {
  test("G then X attracts a piece to a stationary wall only in Blockout mode", [] {
    CHECK_NEAR(move_piece("blockout", false), 2.1f, 0.001f);
    const float free_x = move_piece("free", false);
    CHECK_NEAR(free_x, 2.18f, 0.045f);
    CHECK_NEAR(move_piece("editor", false), free_x, 0.001f);
    CHECK_NEAR(move_piece("blockout", true), move_piece("free", true), 0.001f);
  });
  test("Blockout resize respects Free, the architectural grid and temporary Ctrl bypass", [] {
    CHECK_NEAR(resize_box("blockout", 0), 2.5f, 0.001f);
    CHECK_NEAR(resize_box("free", 0), 2.59f, 0.035f);
    CHECK_NEAR(resize_box("blockout", platform::MOD_CTRL), 2.59f, 0.035f);
    CHECK_NEAR(resize_box("editor", 0), 2.59f, 0.035f);
  });
  test("Blockout Editor grid follows the enabled step and rejects unusable settings", [] {
    using blockout_snap::grid;
    using blockout_snap::Mode;
    CHECK(grid(Mode::Editor, true, 0.5f, false) == 0.5f);
    CHECK(grid(Mode::Editor, false, 0.5f, false) == 0.0f);
    CHECK(grid(Mode::Editor, true, -1.0f, false) == 0.0f);
    CHECK(grid(Mode::Editor, true, 0.5f, true) == 0.0f);
    CHECK(grid(Mode::Free, true, 0.5f, false) == 0.0f);
    CHECK(grid(Mode::Blockout, true, 0.5f, false) == 0.25f);
  });
  test("Selected Blockouts share the last mode with Draw Piece without starting a drag or clearing multi-selection", [] {
    SnapProject restore;
    {
      Editor ed;
      ed.init_headless(1366, 768);
      ed.ui_mut_for_test().record_buttons = true;
      ed.command("blockout new");
      GameObject *piece = ed.active_object_for_test();
      CHECK(piece && piece->parent);
      if (!piece || !piece->parent) return;
      const auto root = piece->parent->id;
      CHECK(blockout_snap::selected(ed.scene(), {piece->id}));
      CHECK(blockout_snap::selected(ed.scene(), {root}));
      CHECK(!blockout_snap::selected(ed.scene(), {}));
      ed.select_for_test(root, false);
      ed.command("blockout new");
      ed.select_for_test(root, true);
      ed.step_frame_headless();
      ed.step_frame_headless();
      const auto before = ed.selected_objects_for_test();
      CHECK(before.size() == 2);
      for (const char *key : {"free", "blockout", "editor"}) {
        Recti button{};
        const bool found = ed.button_rect_for_test(std::string("blockout:snap:") + key, button);
        CHECK(found);
        if (!found) return;
        for (SnapEvent type : {SnapEvent::MouseMove, SnapEvent::MouseDown, SnapEvent::MouseUp})
          pointer_event(ed, type, button.x + button.w / 2, button.y + button.h / 2);
        CHECK(ed.selected_objects_for_test() == before);
        CHECK(!ed.room_tool_active_for_test() && !ed.blockout_dragging_for_test());
      }
      ed.command("blockout roomopt placement invalid");
      ed.command("tool room");
      ed.step_frame_headless();
      CHECK(ed.room_tool_label_for_test() == "Editor");
    }
    Editor reopened;
    reopened.init_headless(1366, 768);
    reopened.command("tool room");
    reopened.step_frame_headless();
    reopened.step_frame_headless();
    CHECK(reopened.room_tool_label_for_test() == "Editor");
  });

  test("G then X on a whole Blockout respects placement mode and exact typed distances", [] {
    CHECK_NEAR(move_piece("blockout", false, true), 2.1f, 0.001f);
    for (const char *mode : {"free", "editor"})
      CHECK_NEAR(move_piece(mode, false, true), 2.18f, 0.045f);
    for (const char *mode : {"free", "blockout", "editor"})
      CHECK_NEAR(move_piece(mode, false, true, true), 2.163f, 0.0001f);
  });
  test("Ctrl requests a movement grid in Blockout and Editor while Free ignores it", [] {
    using blockout_snap::Mode;
    using blockout_snap::MoveSnap;
    using blockout_snap::movement;
    CHECK(movement(Mode::Blockout, true, false) == MoveSnap::Architectural);
    CHECK(movement(Mode::Blockout, false, true) == MoveSnap::Grid);
    CHECK(movement(Mode::Editor, false, true) == MoveSnap::Grid);
    CHECK(movement(Mode::Free, true, true) == MoveSnap::None);
  });
  test("The magnet rounds Editor moves only and leaves typed G X distances exact", [] {
    for (bool whole : {false, true}) {
      for (bool gizmo : {false, true}) {
        const float raw = move_piece("free", false, whole, false, false, gizmo);
        CHECK(raw > 1.5f && raw < 3.0f);
        CHECK_NEAR(move_piece("free", false, whole, false, true, gizmo), raw, 0.001f);
        CHECK_NEAR(move_piece("editor", false, whole, false, false, gizmo), raw, 0.001f);
        const float rounded = 4.3f + std::round((raw - 4.3f) / 0.25f) * 0.25f;
        CHECK(std::fabs(rounded - raw) > 0.005f);
        CHECK_NEAR(move_piece("editor", false, whole, false, true, gizmo), rounded, 0.001f);
      }
      CHECK_NEAR(move_piece("editor", false, whole, true, true), 2.163f, 0.0001f);
    }
  });

}
