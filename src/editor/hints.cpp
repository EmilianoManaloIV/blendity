// SPDX-License-Identifier: GPL-2.0-or-later
// The status bar's hint as a table (task 0254, ADR 0085 F3): rows of {name, when, text} in priority order - the Wheel,
// the modals, the tools with steps, the jobs, the modes, Record, the gizmo drag, the UV editor, Tablet Mode, then the
// Object Mode tools with the feel's navigation. Every mode contributes a row that names it, the shortcuts in the text
// come from the keymap, and the tests can list the rows and ask which one is showing (Nielsen H10: help and
// documentation where the hand is; recognition over recall).
#include "editor.h"
#include "learn.h"

#include "../core/core.h"

#include <cstring>

namespace bl {

namespace {

std::string capitalised(std::string s) {
  if (!s.empty()) s[0] = (char)std::toupper((unsigned char)s[0]);
  return s;
}

}  // namespace

/* The preset's chord for a label (a menu item, a tooltip, a button): nothing when the preset has none or the action is
 * not one (F4: the label says what the keys do, not what Unity's would). */
std::string Editor::key(const char *action) const { return action && *action ? shortcut_text(action) : std::string(); }

std::string Editor::with_key(const std::string &label, const char *action) const {
  const std::string k = key(action);
  return k.empty() ? label : label + " (" + k + ")";
}

/* An edit operation's keys: an action id in the table gives the preset's chord; a gesture ("Double-click") stays as written. */
std::string Editor::op_keys(const EditOpInfo &o) const {
  if (!o.keys || !o.keys[0]) return std::string();
  return std::strchr(o.keys, '.') ? shortcut_text(o.keys) : std::string(o.keys);
}

/* A chord from the keymap for the hint's text, or the action's name when the preset has none. */
std::string Editor::hint_key(const char *action, const char *fallback) const {
  const std::string k = shortcut_text(action);
  return k.empty() ? std::string(fallback) : k;
}

const std::vector<Editor::HintRow> &Editor::hint_rows() const {
  static const std::vector<HintRow> rows = {
      {"wheel", [](const Editor &e) { return e.qm_.open; },
       [](const Editor &) { return std::string("The Wheel: tap or flick a slice  |  1-8, or its first letters  |  Shift: keep it open  |  Esc: back, close"); }, "customize"},
      {"knife", [](const Editor &e) { return e.knife_.active; },
       [](const Editor &e) {
         return std::string(e.knife_.has_first ? "Knife: click the second point to cut" : "Knife: click the first point of the cut") + "  |  Esc / Enter: done";
       }, "modeling"},
      {"blockout handle", [](const Editor &e) { return e.blockout_drag_.active; },
       [](const Editor &e) {
         return "Resizing a Blockout piece (" + e.blockout_drag_.text + "): move the mouse along its side  |  Shift: both sides  |  Ctrl: no snapping  |  Esc or right-click: cancel";
       }, "blockout"},
      {"room tool", [](const Editor &e) { return e.room_.active; },
       [](const Editor &e) {
         const std::string leave = e.room_.stage > 0 ? "  |  Ctrl: no snapping  |  right-click: drop it  |  Esc: leave the tool" : "  |  Ctrl: no snapping  |  Esc: leave the tool";
         if (e.room_.stage == 3) return "Room: click the next corner  |  click the first corner or Enter: close it  |  Backspace: take the last corner back" + leave;
         const bool faces = e.room_.solid && !e.room_.circle && !e.room_.polyline && e.room_.piece >= 3;  // (a wedge, stairs or arch face a way: R turns it a quarter)
         const std::string turn = faces ? "  |  R: turn it" : "";
         if (e.room_.solid && e.room_.piece < 0) {  // a drawn door or window: it is cut into the wall it is drawn on
           const std::string what = e.room_.piece == -1 ? "Door" : "Window";
           if (e.room_.stage == 1) return what + ": release to cut the opening  |  R does nothing: it turns with its wall" + leave;
           return what + ": drag a rectangle on a wall of a Blockout" + leave;
         }
         if (e.room_.stage == 1) {
          static const char *const kShapes[] = {"Room", "Round Room", "Outline Room", "Box", "Cylinder", "Outline", "Wedge", "Stairs", "Arch"};
          const std::string shape = kShapes[blockout_draw_shape(e.room_.solid, e.room_.circle, e.room_.polyline, e.room_.piece)];
          return shape + ": release to fix the " + (e.room_.circle ? "circle's radius" : "rectangle") + turn + leave;
        }
         if (e.room_.stage == 2) return std::string(e.room_.solid ? "Draw Piece: move the mouse for the height  |  Shift: the other of Add and Subtract" : "Room: move the mouse for the height") + turn + "  |  type a height  |  click or Enter: make it" + leave;
         if (e.room_.polyline) return "Room: click the first corner of the outline on the ground or a face" + leave;
         return std::string("Room: drag a ") + (e.room_.circle ? "circle from its centre" : "rectangle") + " on the ground or a face" + leave;
       }, "room-drag"},
      {"transform modal", [](const Editor &e) { return e.xf_.active; },
       [](const Editor &e) {
         static const char *const kModal[] = {"Move", "Rotate", "Scale"};
         return std::string(kModal[std::max(0, std::min(2, e.xf_.mode))]) + ": move the mouse  |  X Y Z: lock an axis  |  type a value  |  Enter: apply  |  Esc: cancel";
       }, "transform"},
      {"operator modal", [](const Editor &e) { return e.modal_.active; },
       [](const Editor &e) { return capitalised(e.modal_.op) + ": move the mouse away from the centre for more  |  Shift: finer  |  ] / [: segments or count  |  type a value  |  Enter: apply  |  Esc: cancel"; }, "bevel"},
      {"push/pull", [](const Editor &e) { return e.pp_.active; },
       [](const Editor &) { return std::string("Push/Pull: move the mouse to push or pull the face  |  type a distance  |  Ctrl: keep the original face  |  click or Enter: done  |  Esc or right-click: cancel"); }, "drawing"},
      {"edit origin", [](const Editor &e) { return e.origin_edit_; },
       [](const Editor &) { return std::string("Edit Origin: drag the gizmo to move the object's pivot (the mesh stays)  |  Done, or Esc: finish"); }, "transform"},
      {"pilot", [](const Editor &e) { return e.pilot_cam_ != 0; },
       [](const Editor &e) {
         const GameObject *g = e.scene_->find(e.pilot_cam_);
         return "Piloting " + (g ? g->name : std::string("the camera")) + ": fly the view and the camera follows  |  Stop Piloting, or Esc: leave it where it is";
       }, "cameras"},
      {"draw", [](const Editor &e) { return e.draw_.active; },
       [](const Editor &e) {
         return std::string("Draw ") + kDrawShapes[std::max(0, std::min(kDrawShapeCount - 1, e.draw_.shape))] +
                ": click the points on the surface or the grid  |  type a length  |  Enter or right-click: finish  |  Esc: cancel";
       }, "drawing"},
      {"sketch", [](const Editor &e) { return e.sketch_.active && !e.tablet_ && e.sketch_in_world(); },
       [](const Editor &) { return std::string("Sketch: the pen draws, its eraser erases  |  Ctrl: freehand  |  arrows, W S: move the view  |  Esc: stop"); }, "perspective"},
      {"gizmo drag", [](const Editor &e) { return e.drag_ == Drag::Gizmo; },
       [](const Editor &) { return std::string("Dragging: type a number for an exact amount  |  V: snap to a vertex  |  Ctrl+Shift: drop onto a surface  |  Esc: cancel"); }, "transform"},
      {"uv editor", [](const Editor &e) { return e.uv_rect_.w > 0 && e.uv_rect_.contains(e.ui_.in.mx, e.ui_.in.my); },
       [](const Editor &e) {
         std::string keys;  // (the preset's chords for the three tools; a preset without them: the toolbar)
         for (const char *id : {"tool.move", "tool.rotate", "tool.scale"}) {
           const std::string k = e.key(id);
           if (!k.empty()) keys += (keys.empty() ? "" : " ") + k;
         }
         return "UV Editor: LMB: select  |  " + (keys.empty() ? std::string("the toolbar") : keys) + ": move, turn, scale the islands  |  MMB drag: pan  |  Wheel: zoom  |  Unwrap: the toolbar";
       }},
      {"remesh job", [](const Editor &e) { return e.sculpt_remesh_ != nullptr; },
       [](const Editor &) { return std::string("Quad Remesh: working on a worker...  |  Esc in the Scene view (Sculpt Mode) or the tray's Cancel: stop it at its next stage"); }},
      {"sculpt", [](const Editor &e) { return e.sculpt_; },
       [](const Editor &e) {
         return std::string("Sculpt (") + kSculptBrushes[std::max(0, std::min(10, e.sculpt_brush_.kind))] +
                "): drag over the mesh  |  Shift: smooth  |  Alt: carve (Draw, Clay, Inflate)  |  Ctrl: mask  |  Ctrl+Shift: isolate the group  |  " + e.brush_keys() + ": size  |  Esc: leave" +
                (e.sculpt_subdiv_levels() ? strprintf("  |  Dynamic Subdivision %d (the mask shows on the cage only)", e.sculpt_subdiv_levels()) : std::string()) +
                (e.sculpt_dyntopo_ ? strprintf("  |  Dyntopo %.2f", e.sculpt_dyntopo_detail_) : std::string());
       }, "sculpt"},
      {"mesh maps job", [](const Editor &e) { return e.meshmaps_job_ != nullptr; },
       [](const Editor &) { return std::string("Mesh Maps: baking on a worker...  |  Esc in the Scene view or the tray's Cancel: stop it at the next row"); }},
      {"paint", [](const Editor &e) { return e.paint_; },
       [](const Editor &e) { return "Paint: drag over the model (the pen's eraser end erases)  |  " + e.brush_keys() + ": size  |  Esc: leave  |  settings: Modeling Tools > Paint"; }, "paint"},
      {"strokes", [](const Editor &e) { return e.strokeobj_; },
       [](const Editor &e) {
         return std::string("Strokes (") + (e.strokeobj_kind_ == 1 ? "ribbon" : "card") +
                "): tap the surface for a card, drag for a ribbon  |  Shift: erase  |  " + e.brush_keys() + ": size  |  Esc: leave  |  settings: Modeling Tools > Strokes";
       }, "stylized"},
      {"scatter", [](const Editor &e) { return e.scatter_; },
       [](const Editor &e) { return "Scatter: drag over the surface to drop instances of the source object  |  Alt, or the pen's eraser: remove  |  " + e.brush_keys() + ": radius  |  Esc: leave  |  Source: Modeling Tools > Scatter"; }, "stylized"},
      {"weight paint", [](const Editor &e) { return e.weight_paint_; },
       [](const Editor &e) { return "Weight Paint: drag to add weight to the active bone's group  |  Ctrl: subtract  |  the pen's eraser erases  |  " + e.brush_keys() + ": radius  |  Esc: leave"; }, "components"},
      {"surface job", [](const Editor &e) { return e.surface_job_ != nullptr; },
       [](const Editor &) { return std::string("Surface: evaluating the stack on a worker (the views show the last result until it lands)"); }},
      {"hidden faces", [](const Editor &e) { return e.hidden_face_count(e.active_object()) != 0; },
       [](const Editor &e) {
         const size_t hidden = e.hidden_face_count(e.active_object());
         return strprintf("%zu face%s of '%s' hidden (Sculpt > Show All)", hidden, hidden == 1 ? "" : "s", e.active_object()->name.c_str());
       }, "sculpt"},
      {"tablet scene", [](const Editor &e) { return e.tablet_ && e.scene_hovered_; },
       [](const Editor &) { return std::string("One finger: orbit, tap: select, double tap: frame  |  Two fingers: zoom, pan, twist  |  Pen side button, or a hold: the Wheel"); }},
      {"tablet", [](const Editor &e) { return e.tablet_; },
       [](const Editor &) { return std::string("Tablet Mode: a finger scrolls lists  |  Pen side button, or a pen or finger held still: the Wheel"); }},
      {"elsewhere", [](const Editor &e) { return !e.scene_hovered_; },
       [](const Editor &e) { return e.hint_key("edit.palette", "Ctrl+K") + ": find any command  |  " + e.hint_key("edit.favorites", "Shift+Q") + ": Quick Favorites"; }},
      {"edit mode", [](const Editor &e) { return e.edit_mode_; },
       [](const Editor &e) {
         static const char *const kEls[] = {"vertices", "edges", "faces"};
         static const char *const kTools[] = {"drag: pan", "the gizmo moves them", "the gizmo turns them", "the gizmo scales them", "the gizmo moves, turns, scales them"};
         return std::string("Edit Mode (") + kEls[(int)e.elem_] + "): LMB: select  |  Shift or Ctrl+LMB: toggle  |  " + kTools[(int)e.tool_] + "  |  " + e.navigation_hint();
       }, "edit"},
      {"record", [](const Editor &e) { return e.anim_.record && !e.playing_; },
       [](const Editor &e) { return strprintf("RECORD: every gizmo edit keys the pose at frame %.0f (the Animation window's Record turns it off)", e.anim_.frame); }, "animation"},
      {"baking", [](const Editor &e) { return e.baking_; },
       [](const Editor &) { return std::string("Baking lighting: the status bar's tray shows the progress, its Cancel stops it; the views keep working meanwhile"); }},
      {"rendering", [](const Editor &e) { return e.rendering_ && !e.render_preview_; },
       [](const Editor &) { return std::string("Rendering: the Render window shows the picture as it resolves  |  Stop there, or the tray's Cancel  |  Save... when it is done"); }},
      {"object tools", [](const Editor &) { return true; },
       [](const Editor &e) {
         switch (e.tool_) {
           case Tool::View: return "View tool: LMB drag: pan  |  " + e.navigation_hint();
           case Tool::Move: return "Move: LMB: select  |  drag an arrow or plane: move along it  |  " + e.navigation_hint();
           case Tool::Rotate: return "Rotate: LMB: select  |  drag a ring: turn about its axis  |  " + e.navigation_hint();
           case Tool::Scale: return "Scale: LMB: select  |  drag a handle: scale along it, the centre: all axes  |  " + e.navigation_hint();
           default: return "Transform: LMB: select  |  arrows move, rings turn, the centre box scales  |  " + e.navigation_hint();
         }
       }},
  };
  return rows;
}

/* The feel's navigation, for the rows that end with it. */
std::string Editor::navigation_hint() const {
  switch (nav_style_) {
    case NavStyle::Unity: return "RMB: fly  |  MMB: pan  |  Alt+LMB: orbit  |  Wheel: zoom";
    case NavStyle::Unreal: return "RMB: fly  |  MMB: pan  |  Alt+LMB: orbit  |  Wheel: zoom";
    case NavStyle::Blender: return "MMB: orbit  |  Shift+MMB: pan  |  Wheel: zoom";
    case NavStyle::Maya: return "Alt+LMB: orbit  |  Alt+MMB: pan  |  Alt+RMB: zoom";
  }
  return "";
}

const Editor::HintRow &Editor::hint_row_now() const {
  const std::vector<HintRow> &rows = hint_rows();
  for (const HintRow &r : rows)
    if (r.when(*this)) return r;
  return rows.back();
}

/* What the mouse and the keys do where the mouse is: the first row whose condition holds. */
std::string Editor::statusbar_hint() const { return hint_row_now().text(*this); }

std::vector<std::string> Editor::hint_row_names_for_test() const {
  std::vector<std::string> names;
  for (const HintRow &r : hint_rows()) names.push_back(r.name);
  return names;
}

std::string Editor::statusbar_hint_row_for_test() const { return hint_row_now().name; }

// Help has a separate priority from short status messages. A job, a pointer over
// the status bar or a hidden hint must not obscure the keyboard user's target.
int Editor::hint_lesson() {
  auto topic = [](const char *id) { return std::max(0, lesson_index(id)); };
  if (blockout_drag_.active) return topic("blockout");
  if (const char *id = ui_.focused_lesson()) return topic(id);
  const auto rect = ui_.focus_rect();
  const auto control = rect.empty() || ui_.any_popup_open() ? WindowKind::Count :
                       wheel_window_at(rect.x + rect.w / 2, rect.y + rect.h / 2);
  const auto under = ui_.any_popup_open() ? WindowKind::Count : wheel_window_at(ui_.in.mx, ui_.in.my);
  const auto pane = control != WindowKind::Count ? control : under;
  if (pane == WindowKind::Scene || pane == WindowKind::Count) {
    if (blockout_handle_target()) return topic("blockout");
    for (const auto &row : hint_rows())
      if (row.topic && row.when(*this)) return topic(row.topic);
  }
  switch (pane == WindowKind::Count ? focused_ : pane) {
    case WindowKind::Scene: return topic("navigation");
    case WindowKind::Game: return topic("play");
    case WindowKind::Hierarchy: return topic("hierarchy");
    case WindowKind::Inspector: return topic("objects");
    case WindowKind::Project: return topic("assets");
    case WindowKind::Console: return topic("layout");
    case WindowKind::Learn: return lesson_;
    case WindowKind::Profiler: return topic("profiling");
    case WindowKind::Render: return topic("engines");
    case WindowKind::UVEditor: return topic("uv");
    case WindowKind::Materials: return topic("textures");
    case WindowKind::Tools: return topic("modeling");
    case WindowKind::Lighting: return topic("bake");
    case WindowKind::Textures: return topic("nodes");
    case WindowKind::Rigging:
    case WindowKind::Avatar:
    case WindowKind::Network: return topic("components");
    case WindowKind::Animation:
    case WindowKind::Sequencer: return topic("animation");
    case WindowKind::LiveLink: return topic("assets");
    case WindowKind::Editing: return topic("develop");
    case WindowKind::MyTools: return topic("customize");
    case WindowKind::Draw:
    case WindowKind::Layers: return topic("sketch");
    case WindowKind::History: return topic("undo");
    case WindowKind::Board: return topic("papers");
    case WindowKind::VersionControl: return topic("version-control");
    default: return topic("welcome");
  }
}

void Editor::open_hint_lesson() {
  lesson_ = hint_lesson();
  if (ui_.focused_lesson() && ui_.any_popup_open()) ui_.close_popups();
  ui_.focus_release();  // A control in another pane must not claim the next Learn request.
  if (blockout_drag_.active) handle_help_window_ = active_window_;
  else dock_open(WindowKind::Learn);
  hci_log("hint help: " + std::string(lesson(lesson_).title));
}

}  // namespace bl
