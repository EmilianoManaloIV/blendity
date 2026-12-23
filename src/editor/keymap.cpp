// SPDX-License-Identifier: GPL-2.0-or-later
// Rebindable shortcuts: every shortcut is a named action with up to a few key
// chords, from a preset (Unity, Blender, Maya, 3ds Max, SketchUp) plus the
// user's own changes (Preferences > Keymap). Like Blender's keymap editor
// and Unity's Shortcuts Manager: actions have a context (anywhere, Edit Mode,
// the Scene view) so one key can mean different things in different places,
// and conflicts are found within overlapping contexts.
#include "editor.h"

#include <algorithm>

namespace bl {

using platform::Key;

/* ------------------------------------------------------------ chords */

std::string chord_text(const KeyChord &c) {
  if (!c.key) return "";
  std::string s;
  if (c.mods & platform::MOD_CTRL) s += "Ctrl+";
  if (c.mods & platform::MOD_SHIFT) s += "Shift+";
  if (c.mods & platform::MOD_ALT) s += "Alt+";
  const int k = c.key;
  if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) s += (char)k;
  else if (k >= platform::KEY_F1 && k <= platform::KEY_F12) s += strprintf("F%d", k - platform::KEY_F1 + 1);
  else {
    switch (k) {
      case platform::KEY_SPACE: s += "Space"; break;
      case platform::KEY_ESCAPE: s += "Esc"; break;
      case platform::KEY_ENTER: s += "Enter"; break;
      case platform::KEY_TAB: s += "Tab"; break;
      case platform::KEY_BACKSPACE: s += "Backspace"; break;
      case platform::KEY_DELETE: s += "Delete"; break;
      case platform::KEY_INSERT: s += "Insert"; break;
      case platform::KEY_LEFT: s += "Left"; break;
      case platform::KEY_RIGHT: s += "Right"; break;
      case platform::KEY_UP: s += "Up"; break;
      case platform::KEY_DOWN: s += "Down"; break;
      case platform::KEY_HOME: s += "Home"; break;
      case platform::KEY_END: s += "End"; break;
      case platform::KEY_PAGE_UP: s += "PageUp"; break;
      case platform::KEY_PAGE_DOWN: s += "PageDown"; break;
      case platform::KEY_MINUS: s += "-"; break;
      case platform::KEY_EQUALS: s += "="; break;
      case platform::KEY_LBRACKET: s += "["; break;
      case platform::KEY_RBRACKET: s += "]"; break;
      case platform::KEY_SEMICOLON: s += ";"; break;
      case platform::KEY_APOSTROPHE: s += "'"; break;
      case platform::KEY_COMMA: s += ","; break;
      case platform::KEY_PERIOD: s += "."; break;
      case platform::KEY_SLASH: s += "/"; break;
      case platform::KEY_BACKSLASH: s += "\\"; break;
      case platform::KEY_GRAVE: s += "`"; break;
      default: s += strprintf("Key%d", k); break;
    }
  }
  return s;
}

KeyChord parse_chord(const std::string &text_in) {
  KeyChord c;
  std::string t = text_in;
  for (;;) {
    std::string lower = to_lower(t);
    if (starts_with(lower, "ctrl+")) c.mods |= platform::MOD_CTRL, t = t.substr(5);
    else if (starts_with(lower, "shift+")) c.mods |= platform::MOD_SHIFT, t = t.substr(6);
    else if (starts_with(lower, "alt+")) c.mods |= platform::MOD_ALT, t = t.substr(4);
    else break;
  }
  if (t.empty()) return KeyChord{};
  const std::string l = to_lower(t);
  if (t.size() == 1) {
    const char ch = (char)std::toupper((unsigned char)t[0]);
    if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) c.key = ch;
    else {
      static const std::pair<char, int> sym[] = {{'-', platform::KEY_MINUS},     {'=', platform::KEY_EQUALS}, {'[', platform::KEY_LBRACKET},
                                                 {']', platform::KEY_RBRACKET},  {';', platform::KEY_SEMICOLON}, {'\'', platform::KEY_APOSTROPHE},
                                                 {',', platform::KEY_COMMA},     {'.', platform::KEY_PERIOD}, {'/', platform::KEY_SLASH},
                                                 {'\\', platform::KEY_BACKSLASH}, {'`', platform::KEY_GRAVE}};
      for (auto &p : sym)
        if (p.first == t[0]) c.key = p.second;
    }
  }
  else if (l[0] == 'f' && l.size() <= 3 && std::isdigit((unsigned char)l[1])) {
    const int n = std::atoi(l.c_str() + 1);
    if (n >= 1 && n <= 12) c.key = platform::KEY_F1 + n - 1;
  }
  else {
    static const std::pair<const char *, int> names[] = {
        {"space", platform::KEY_SPACE},   {"esc", platform::KEY_ESCAPE},       {"escape", platform::KEY_ESCAPE}, {"enter", platform::KEY_ENTER},
        {"tab", platform::KEY_TAB},       {"backspace", platform::KEY_BACKSPACE}, {"delete", platform::KEY_DELETE}, {"insert", platform::KEY_INSERT},
        {"left", platform::KEY_LEFT},     {"right", platform::KEY_RIGHT},      {"up", platform::KEY_UP},         {"down", platform::KEY_DOWN},
        {"home", platform::KEY_HOME},     {"end", platform::KEY_END},          {"pageup", platform::KEY_PAGE_UP}, {"pagedown", platform::KEY_PAGE_DOWN}};
    for (auto &p : names)
      if (l == p.first) c.key = p.second;
  }
  if (!c.key) c.mods = 0;
  return c;
}

/* ------------------------------------------------------------ actions */

enum ActCtx { CTX_GLOBAL = 0, CTX_EDIT = 1, CTX_SCENE = 2, CTX_SCENE_EDIT = 3, CTX_DRAW = 4, CTX_BOARD = 5 };  // (CTX_BOARD: the pointer over the reference board, task 0299)  // (CTX_DRAW: the pointer over the Draw tab's pad, round 319)

const std::vector<ShortcutAction> &shortcut_actions() {
  static const std::vector<ShortcutAction> acts = {
      /* File and edit */
      {"file.save", "Save Scene", "File", CTX_GLOBAL},
      {"file.save_as", "Save Scene As", "File", CTX_GLOBAL},
      {"file.new", "New Scene", "File", CTX_GLOBAL},
      {"file.open", "Open Scene", "File", CTX_GLOBAL},
      {"edit.undo", "Undo", "Edit", CTX_GLOBAL},
      {"edit.palette", "Command Palette", "Edit", CTX_GLOBAL},
      {"edit.favorites", "Quick Favorites", "Edit", CTX_GLOBAL},
      {"menu.wheel", "The Wheel", "Edit", CTX_GLOBAL},  // task 0230: the radial menu
      {"edit.redo", "Redo", "Edit", CTX_GLOBAL},
      {"edit.duplicate", "Duplicate", "Edit", CTX_GLOBAL},
      {"edit.select_all", "Select All", "Edit", CTX_GLOBAL},
      {"edit.select_none", "Deselect All", "Edit", CTX_GLOBAL},
      {"edit.delete", "Delete", "Edit", CTX_SCENE},
      {"edit.rename", "Rename", "Edit", CTX_SCENE},
      {"edit.adjust_last", "Adjust Last Operation", "Edit", CTX_SCENE},  // (task 0266: an added primitive, a UV operator, a Draw shape too)
      {"assets.refresh", "Refresh Assets", "Edit", CTX_GLOBAL},
      /* Objects */
      {"object.join", "Join Objects", "Object", CTX_GLOBAL},
      {"object.create_empty", "Create Empty", "Object", CTX_GLOBAL},
      {"object.create_empty_child", "Create Empty Child", "Object", CTX_GLOBAL},
      {"object.move_to_view", "Move to View", "Object", CTX_GLOBAL},
      /* Play */
      {"play.toggle", "Play / Stop", "Play", CTX_GLOBAL},
      {"play.pause", "Pause", "Play", CTX_GLOBAL},
      {"play.step", "Step", "Play", CTX_GLOBAL},
      /* Animation (task 0258): the clip, not Play mode. */
      {"anim.key", "Set Key (every track, at the playhead)", "Animation", CTX_GLOBAL},
      {"anim.play", "Play / Pause the Clip", "Animation", CTX_GLOBAL},
      {"anim.prev_key", "Previous Key", "Animation", CTX_GLOBAL},
      {"anim.next_key", "Next Key", "Animation", CTX_GLOBAL},
      {"anim.record", "Record (keys from edits)", "Animation", CTX_GLOBAL},
      /* Round 541 (task 0521): Blender 5.3's animation tools. In the Scene view with only bones selected (Pose context) the chords are
       * these; anywhere else they are passed on (Ctrl+R refreshes the assets, Ctrl+V is the Reference Board's). */
      {"pose.rotation_convert", "Convert Rotation (Euler / Quaternion)", "Animation", CTX_SCENE},
      {"pose.copy", "Copy Pose", "Animation", CTX_SCENE},
      {"pose.paste", "Paste Pose", "Animation", CTX_SCENE},
      {"pose.paste_flipped", "Paste Pose Flipped", "Animation", CTX_SCENE},
      {"pose.align", "Align to Transform Orientation", "Animation", CTX_SCENE},
      {"seq.add_edit", "Add Edit at the Playhead (the Sequencer)", "Sequencer", CTX_GLOBAL},  // (round 391: Premiere's; Ctrl+K stays the palette)
      {"seq.ripple", "Ripple Delete (the Sequencer)", "Sequencer", CTX_GLOBAL},
      /* Lighting */
      {"lighting.update", "Update Lighting", "Lighting", CTX_GLOBAL},
      /* Tools and transforms */
      {"tool.view", "View Tool (pan)", "Tools", CTX_SCENE},
      {"tool.move", "Move Tool", "Tools", CTX_SCENE},
      {"tool.rotate", "Rotate Tool", "Tools", CTX_SCENE},
      {"tool.scale", "Scale Tool", "Tools", CTX_SCENE},
      {"tool.transform", "Transform Tool", "Tools", CTX_SCENE},
      {"transform.grab", "Grab (move with the mouse)", "Tools", CTX_SCENE},
      {"transform.rotate", "Rotate with the mouse", "Tools", CTX_SCENE},
      {"transform.scale", "Scale with the mouse", "Tools", CTX_SCENE},
      {"view.frame", "Frame Selected", "View", CTX_SCENE},
      {"view.active_camera", "Set Active Camera (the selected one)", "View", CTX_SCENE},
      {"view.perspective", "Perspective View", "View", CTX_SCENE},  // task 0063 (Unreal: Alt+G / H / J / K)
      {"view.front", "Front View", "View", CTX_SCENE},
      {"view.top", "Top View", "View", CTX_SCENE},
      {"view.side", "Side View", "View", CTX_SCENE},
      {"object.drop_to_floor", "Drop to Floor", "Object", CTX_SCENE},
      /* Modes */
      {"mode.edit_toggle", "Edit Mode On / Off", "Modes", CTX_SCENE},
      {"mode.sculpt_toggle", "Sculpt Mode On / Off", "Modes", CTX_SCENE},  // (task 0236; unbound: the palette, the Wheel, the Tools window)
      {"mode.paint_toggle", "Paint Mode On / Off", "Modes", CTX_SCENE},    // (task 0245)
      {"tool.room", "Draw Piece Tool On / Off (Blockout)", "Tools", CTX_SCENE},  // (round 479: drag a rectangle or a circle, pull it up into a room)
      /* Task 0261: one brush grammar - the active brush (Sculpt, Paint, Weight Paint, Strokes, Scatter) answers the same keys. */
      {"brush.smaller", "Brush Smaller", "Brushes", CTX_SCENE},
      {"brush.larger", "Brush Larger", "Brushes", CTX_SCENE},
      {"brush.erase", "Eraser On / Off (Sculpt: Carve)", "Brushes", CTX_SCENE},  // (Paint's eraser, Sculpt's Carve; unbound outside the Adobe preset)
      {"mode.vertex", "Vertex Select Mode", "Modes", CTX_SCENE_EDIT},
      {"mode.edge", "Edge Select Mode", "Modes", CTX_SCENE_EDIT},
      {"mode.face", "Face Select Mode", "Modes", CTX_SCENE_EDIT},
      /* Mesh editing */
      {"mesh.push_pull", "Push/Pull", "Mesh", CTX_SCENE_EDIT},
      {"mesh.push_through", "Push Through", "Mesh", CTX_SCENE_EDIT},
      {"mesh.extrude", "Extrude", "Mesh", CTX_EDIT},
      {"mesh.inset", "Inset", "Mesh", CTX_EDIT},
      {"mesh.bevel", "Bevel", "Mesh", CTX_EDIT},
      {"mesh.bridge", "Bridge", "Mesh", CTX_EDIT},
      {"mesh.loop_cut", "Loop Cut", "Mesh", CTX_SCENE_EDIT},
      {"mesh.knife", "Knife / Line", "Mesh", CTX_SCENE_EDIT},
      {"mesh.dissolve", "Dissolve", "Mesh", CTX_EDIT},
      {"mesh.triangulate", "Triangulate", "Mesh", CTX_EDIT},
      {"mesh.tris_to_quads", "Tris to Quads", "Mesh", CTX_SCENE_EDIT},
      {"mesh.fill", "Make Face", "Mesh", CTX_EDIT},  // anywhere in Edit Mode (not only over the Scene view)
      {"mesh.merge_center", "Merge at Center", "Mesh", CTX_SCENE_EDIT},
      {"points.toggle_closed", "Toggle Closed (Curve)", "Curve", CTX_SCENE},  // task 0054 (Blender: Toggle Cyclic)
      {"mesh.merge_distance", "Merge by Distance", "Mesh", CTX_SCENE_EDIT},
      {"mesh.connect", "Connect", "Mesh", CTX_SCENE_EDIT},
      {"mesh.recalc_normals", "Recalculate Normals", "Mesh", CTX_SCENE_EDIT},
      {"mesh.shrink_fatten", "Shrink / Fatten", "Mesh", CTX_SCENE_EDIT},
      {"mesh.to_sphere", "To Sphere", "Mesh", CTX_SCENE_EDIT},
      {"mesh.relax_loops", "Relax Edge Loops", "Mesh", CTX_SCENE_EDIT},  // LoopTools (round 537)
      {"mesh.space_loops", "Space Edge Loops Evenly", "Mesh", CTX_SCENE_EDIT},
      {"mesh.circularize", "To Circle", "Mesh", CTX_SCENE_EDIT},
      {"mesh.flatten_loops", "Flatten", "Mesh", CTX_SCENE_EDIT},
      {"mesh.curve_loops", "Curve Edge Loops Between Selected", "Mesh", CTX_SCENE_EDIT},
      {"mesh.duplicate", "Duplicate Elements", "Mesh", CTX_SCENE_EDIT},
      {"mesh.proportional", "Proportional Editing", "Mesh", CTX_SCENE_EDIT},
      /* Selection */
      {"select.linked", "Select Linked", "Select", CTX_EDIT},
      {"select.linked_pick", "Select Linked under the Mouse", "Select", CTX_SCENE_EDIT},
      {"select.invert", "Invert Selection", "Select", CTX_EDIT},
      {"select.more", "Select More", "Select", CTX_EDIT},
      {"select.less", "Select Less", "Select", CTX_EDIT},
      /* Drawing */
      {"draw.polyline", "Draw Polyline / Line", "Draw", CTX_SCENE},
      {"draw.rectangle", "Draw Rectangle", "Draw", CTX_SCENE},
      {"draw.circle", "Draw Circle", "Draw", CTX_SCENE},
      {"draw.arc", "Draw Arc", "Draw", CTX_SCENE},
      {"draw.polygon", "Draw Polygon", "Draw", CTX_SCENE},
      {"draw.sketch", "Open Draw Tab", "Draw", CTX_SCENE},
      {"draw.hide_ui", "Draw Tab: Hide the Tools", "Draw", CTX_DRAW},  // (round 319: SketchBook's Tab)
      {"draw.fit", "Draw Tab: Fit to the Tab", "Draw", CTX_DRAW},
      {"draw.flip", "Draw Tab: Flip Canvas", "Draw", CTX_DRAW},
      {"draw.brush", "Draw Tab: the Last Brush", "Draw", CTX_DRAW},  // (round 320: SketchBook's B, E, [ ])
      {"draw.eraser", "Draw Tab: Eraser", "Draw", CTX_DRAW},
      {"draw.smaller", "Draw Tab: Brush Smaller", "Draw", CTX_DRAW},
      {"draw.larger", "Draw Tab: Brush Larger", "Draw", CTX_DRAW},
      {"draw.fainter", "Draw Tab: Brush Fainter", "Draw", CTX_DRAW},
      {"draw.stronger", "Draw Tab: Brush Stronger", "Draw", CTX_DRAW},
      {"draw.zoom_in", "Draw Tab: Zoom In", "Draw", CTX_DRAW},  // (task 0303: a pen display's dial and keys - Photoshop's view keys)
      {"draw.zoom_out", "Draw Tab: Zoom Out", "Draw", CTX_DRAW},
      {"draw.zoom_actual", "Draw Tab: Zoom 100%", "Draw", CTX_DRAW},
      {"draw.turn_left", "Draw Tab: Turn Left", "Draw", CTX_DRAW},
      {"draw.turn_right", "Draw Tab: Turn Right", "Draw", CTX_DRAW},
      {"draw.turn_reset", "Draw Tab: Upright", "Draw", CTX_DRAW},
      {"board.zoom_in", "Board: Zoom In", "Board", CTX_BOARD},
      {"board.zoom_out", "Board: Zoom Out", "Board", CTX_BOARD},
      {"board.delete", "Board: Delete", "Board", CTX_BOARD},  // (task 0299: PureRef's keys over the board)
      {"board.duplicate", "Board: Duplicate", "Board", CTX_BOARD},
      {"board.select_all", "Board: Select All", "Board", CTX_BOARD},
      {"board.paste", "Board: Paste Image", "Board", CTX_BOARD},
      {"board.fit", "Board: Fit All", "Board", CTX_BOARD},
      {"board.frame", "Board: Frame Selected", "Board", CTX_BOARD},
      {"board.front", "Board: Bring to Front", "Board", CTX_BOARD},
      {"board.back", "Board: Send to Back", "Board", CTX_BOARD},
      /* Windows and rendering */
      {"render.image", "Render Image", "Render", CTX_GLOBAL},
      {"render.screenshot", "Screenshot", "Render", CTX_GLOBAL},
      {"render.animation", "Render Animation", "Render", CTX_GLOBAL},
      {"window.render", "Render Window", "Windows", CTX_GLOBAL},
      {"window.learn", "Learn Window", "Windows", CTX_GLOBAL},
      {"window.scene", "Scene Window", "Windows", CTX_GLOBAL},
      {"window.game", "Game Window", "Windows", CTX_GLOBAL},
      {"window.inspector", "Inspector", "Windows", CTX_GLOBAL},
      {"window.hierarchy", "Hierarchy", "Windows", CTX_GLOBAL},
      {"window.project", "Project", "Windows", CTX_GLOBAL},
      {"window.console", "Console", "Windows", CTX_GLOBAL},
      {"window.profiler", "Profiler", "Windows", CTX_GLOBAL},
      {"window.research", "References (Learn)", "Windows", CTX_GLOBAL},
      {"window.uv", "UV Editor", "Windows", CTX_GLOBAL},
      {"window.history", "History", "Windows", CTX_GLOBAL},  // (task 0254; no chord in any preset)
      {"ui.focus_window", "Focus Next Window's Controls", "Windows", CTX_GLOBAL},  // (round 509, ADR 0145: F6; Shift+F6 goes to the previous window)
      {"ui.menu_bar", "Focus the Menu Bar", "Windows", CTX_GLOBAL},                // (F10, or Alt pressed and let go alone)
  };
  return acts;
}

const char *const kKeymapPresets[kKeymapPresetCount] = {"Unity", "Unreal", "Blender", "Maya", "3ds Max", "SketchUp", "Adobe"};
const char *const kEditorFeels[kEditorFeelCount] = {"Unity", "Unreal", "Blender", "Maya"};

/* The bindings shared by every preset: files, undo, windows, rendering. */
static void common_bindings(Keymap &k) {
  auto b = [&](const char *id, std::initializer_list<const char *> chords) {
    auto &v = k[id];
    v.clear();
    for (const char *c : chords) v.push_back(parse_chord(c));
  };
  b("file.save", {"Ctrl+S"});
  b("points.toggle_closed", {"Alt+C"});
  b("file.save_as", {"Ctrl+Shift+S"});
  b("file.new", {"Ctrl+N"});
  b("file.open", {"Ctrl+O"});
  b("edit.undo", {"Ctrl+Z"});
  b("edit.redo", {"Ctrl+Y", "Ctrl+Shift+Z"});
  b("edit.palette", {"Ctrl+K", "F3"});  // (VS Code's palette key; Blender's F3 search)
  b("edit.favorites", {"Shift+Q"});     // (Blender's Q menu; Q is a tool key in these presets)
  b("menu.wheel", {"Space"});           // (task 0230: the Wheel; SketchUp's Space is its Select tool, see below)
  b("render.image", {"F12"});
  b("render.screenshot", {"Shift+F12"});
  b("render.animation", {"Ctrl+F12"});
  b("window.render", {"F11"});
  b("window.learn", {"F1"});
  b("ui.focus_window", {"F6", "Shift+F6"});  // (round 509, ADR 0145: the keyboard's way into a window's controls; Shift goes back)
  b("ui.menu_bar", {"F10"});
  b("edit.adjust_last", {"F9"});
  b("play.toggle", {"Ctrl+P"});
  b("play.pause", {"Ctrl+Shift+P"});
  b("play.step", {"Ctrl+Alt+P"});
  b("anim.key", {"Shift+K"});  // (task 0258: Unity's Animation window keys with K; K is the Knife here, so Shift+K)
  b("anim.record", {"Ctrl+Shift+K"});
  b("seq.add_edit", {"Alt+B"});
  b("seq.ripple", {"Shift+Delete"});
  b("anim.prev_key", {","});
  b("anim.next_key", {"."});
  b("pose.rotation_convert", {"Ctrl+R"});  // (round 541: Pose context only - see run_action)
  b("pose.copy", {"Ctrl+C"});
  b("pose.paste", {"Ctrl+V"});
  b("pose.paste_flipped", {"Ctrl+Shift+V"});
  b("pose.align", {});
  b("lighting.update", {"Ctrl+Shift+L"});
  b("object.create_empty", {"Ctrl+Shift+N"});
  b("object.create_empty_child", {"Alt+Shift+N"});
  b("object.move_to_view", {"Ctrl+Alt+F"});
  b("edit.rename", {"F2"});
  b("tool.room", {"Shift+R"});  // (round 479: no other action has it in any preset)
  b("draw.hide_ui", {"Tab"});  // (round 319: over the Draw tab's pad only - its context comes first there)
  b("draw.fit", {"Home", "Ctrl+0"});  // (Ctrl+0: Photoshop's Fit on Screen)
  b("board.delete", {"Delete", "Backspace"});  // (over the reference board only: its context comes first there)
  b("board.duplicate", {"Ctrl+D"});
  b("board.select_all", {"Ctrl+A"});
  b("board.paste", {"Ctrl+V"});
  b("board.fit", {"Home", "Ctrl+0"});
  b("board.frame", {"F"});
  b("board.front", {"Ctrl+]"});
  b("board.back", {"Ctrl+["});
  b("draw.zoom_in", {"Ctrl+=", "Ctrl+Shift+="});  // (task 0303: Ctrl++ on a US keyboard is Ctrl+Shift+=; the dial's default pair)
  b("draw.zoom_out", {"Ctrl+-"});
  b("draw.zoom_actual", {"Ctrl+1"});
  b("draw.turn_left", {"4"});  // (Krita's canvas keys: a dial or an express key can send them)
  b("draw.turn_right", {"6"});
  b("draw.turn_reset", {"5"});
  b("board.zoom_in", {"Ctrl+=", "Ctrl+Shift+="});
  b("board.zoom_out", {"Ctrl+-"});
  b("draw.brush", {"B"});
  b("draw.eraser", {"E"});
  b("draw.smaller", {"["});
  b("draw.larger", {"]"});
  b("draw.fainter", {"Shift+["});
  b("draw.stronger", {"Shift+]"});
  b("brush.smaller", {"["});  // (task 0261: Photoshop's, Substance's and Blender's size keys, in every preset)
  b("brush.larger", {"]"});
  const char *wins[] = {"window.scene", "window.game", "window.inspector", "window.hierarchy", "window.project",
                        "window.console", "window.profiler", "window.research", "window.uv"};
  for (int i = 0; i < 9; i++) k[wins[i]] = {KeyChord{platform::KEY_1 + i, platform::MOD_CTRL}};
}

/* Unreal Editor's keys where they differ from Unity's: Alt+P plays in the editor, Ctrl+W duplicates as well, End drops
 * the selection to the floor, Alt+G / H / J / K are the perspective, front, top and side views. */
static void unreal_bindings(Keymap &k) {
  auto b = [&](const char *id, std::initializer_list<const char *> chords) {
    auto &v = k[id];
    v.clear();
    for (const char *c : chords) v.push_back(parse_chord(c));
  };
  b("play.toggle", {"Alt+P", "Ctrl+P"});
  b("mesh.push_through", {});  // (Alt+P is Play here)
  b("edit.duplicate", {"Ctrl+D", "Ctrl+W"});
  b("object.drop_to_floor", {"End"});
  b("view.perspective", {"Alt+G"});
  b("view.front", {"Alt+H"});
  b("view.top", {"Alt+J"});
  b("view.side", {"Alt+K"});
  b("mesh.tris_to_quads", {});  // (Alt+J is the top view)
}

/* Photoshop's and Substance Painter's keys on top of Unity's (task 0261): B is the brush (Paint Mode), E the eraser, V the
 * move tool, [ ] the size (every preset has them). Unity's E (the Rotate tool) gives way: the toolbar has it. */
static void adobe_bindings(Keymap &k) {
  auto b = [&](const char *id, std::initializer_list<const char *> chords) {
    auto &v = k[id];
    v.clear();
    for (const char *c : chords) v.push_back(parse_chord(c));
  };
  b("mode.paint_toggle", {"B"});
  b("brush.erase", {"E"});
  b("tool.rotate", {});
  b("tool.move", {"V", "W"});  // (Photoshop's V; Unity's W kept)
  b("tool.view", {"Q", "H"});  // (round 389: Photoshop's Hand tool is H; Unity's Q kept)
  b("menu.wheel", {"Shift+Space"});  // (round 389: Space held is Photoshop's pan - the Wheel moves to Shift+Space)
}

Keymap keymap_preset(const std::string &name, bool blender_transform_keys) {
  Keymap k;
  for (const ShortcutAction &a : shortcut_actions()) k[a.id];  // every action present, maybe unbound
  common_bindings(k);
  auto b = [&](const char *id, std::initializer_list<const char *> chords) {
    auto &v = k[id];
    v.clear();
    for (const char *c : chords) v.push_back(parse_chord(c));
  };
  const std::string p = to_lower(name);
  if (p == "blender") {
    b("transform.grab", {"G"});
    b("anim.key", {"Shift+I"});  // (task 0258: Blender's I is Inset in Edit Mode here, so Shift+I; Up / Down jump between keys)
    b("anim.next_key", {"Up"});
    b("anim.prev_key", {"Down"});
    b("transform.rotate", {"R"});
    b("transform.scale", {"S"});
    b("tool.move", {"Shift+Space"});
    b("view.frame", {"."});
    b("view.active_camera", {"Ctrl+0"});  // Blender: Ctrl+Numpad0 (the numpad digits arrive as the digit keys)
    b("mode.edit_toggle", {"Tab"});
    b("mode.vertex", {"1"});
    b("mode.edge", {"2"});
    b("mode.face", {"3"});
    b("edit.select_all", {"A"});
    b("edit.select_none", {"Alt+A"});
    b("edit.delete", {"X", "Delete"});
    b("edit.duplicate", {"Shift+D"});
    b("mesh.duplicate", {"Shift+D"});
    b("object.join", {"Ctrl+J"});
    b("mesh.extrude", {"E"});
    b("mesh.inset", {"I"});
    b("mesh.bevel", {"Ctrl+B"});
    b("mesh.bridge", {"Ctrl+Shift+B"});
    b("mesh.loop_cut", {"Ctrl+R"});
    b("mesh.knife", {"K"});
    b("mesh.dissolve", {"Ctrl+X"});
    b("mesh.triangulate", {"Ctrl+T"});
    b("mesh.tris_to_quads", {"Alt+J"});
    b("mesh.fill", {"F", "Alt+F"});
    b("mesh.merge_center", {"M"});
    b("mesh.merge_distance", {"Alt+M"});
    b("mesh.connect", {"J"});
    b("mesh.recalc_normals", {"Shift+N"});
    b("mesh.shrink_fatten", {"Alt+S"});
    b("mesh.to_sphere", {"Shift+Alt+S"});
    b("mesh.proportional", {"O"});
    b("mesh.push_pull", {"P"});
    b("mesh.push_through", {"Alt+P"});
    b("select.linked", {"Ctrl+L"});
    b("select.linked_pick", {"L"});
    b("select.invert", {"Ctrl+I"});
    b("select.more", {"Ctrl+="});
    b("select.less", {"Ctrl+-"});
    b("assets.refresh", {});
    b("play.toggle", {"Ctrl+P"});
  }
  else if (p == "maya") {
    b("tool.view", {"Q"});
    b("anim.key", {"S"});  // (task 0258: Maya's Set Key)
    b("tool.move", {"W"});
    b("tool.rotate", {"E"});
    b("tool.scale", {"R"});
    b("view.frame", {"F"});
    b("mode.edit_toggle", {"F8"});
    b("mode.vertex", {"F9"});
    b("mode.edge", {"F10"});
    b("ui.menu_bar", {});  // (F10 is Edge mode in Maya: the menu bar keeps Alt)
    b("mode.face", {"F11"});
    b("window.render", {});  // F11 is Face mode in Maya
    b("edit.adjust_last", {"Ctrl+F9"});  // F9 is Vertex mode
    b("edit.select_all", {"Ctrl+A"});
    b("edit.select_none", {"Ctrl+Shift+A"});
    b("edit.delete", {"Delete", "Backspace"});
    b("edit.duplicate", {"Ctrl+D"});
    b("mesh.duplicate", {"Ctrl+D"});
    b("object.join", {"Ctrl+J"});
    b("mesh.extrude", {"Ctrl+E"});
    b("mesh.inset", {"Ctrl+I"});
    b("mesh.bevel", {"Ctrl+B"});
    b("mesh.bridge", {"Ctrl+Shift+B"});
    b("mesh.loop_cut", {"Ctrl+R"});
    b("mesh.knife", {"Ctrl+Shift+X"});  // Maya: Multi-Cut
    b("mesh.merge_center", {"Ctrl+M"});
    b("mesh.proportional", {"B"});      // Maya: Soft Select
    b("mesh.push_pull", {"P"});
    b("select.linked", {"Ctrl+L"});
    b("select.invert", {"Ctrl+Shift+I"});
    b("select.more", {"Shift+.", "Ctrl+="});
    b("select.less", {"Shift+,", "Ctrl+-"});
    b("edit.undo", {"Ctrl+Z", "Z"});
    b("edit.redo", {"Ctrl+Y", "Shift+Z"});
  }
  else if (p == "3ds max") {
    b("tool.view", {"Q"});
    b("tool.move", {"W"});
    b("tool.rotate", {"E"});
    b("tool.scale", {"R"});
    b("view.frame", {"Z"});
    b("mode.edit_toggle", {"Tab"});
    b("mode.vertex", {"1"});
    b("mode.edge", {"2"});
    b("mode.face", {"4"});
    b("edit.select_all", {"Ctrl+A"});
    b("edit.select_none", {"Ctrl+D"});
    b("edit.delete", {"Delete", "Backspace"});
    b("edit.duplicate", {"Ctrl+V"});  // 3ds Max: Clone
    b("mesh.duplicate", {"Ctrl+V"});
    b("pose.paste", {});  // (round 541: Ctrl+V is Clone here)
    b("object.join", {"Ctrl+J"});
    b("mesh.extrude", {"Shift+E"});
    b("mesh.inset", {"Shift+I"});
    b("mesh.bevel", {"Ctrl+Shift+C"});  // 3ds Max: Chamfer
    b("mesh.bridge", {"Ctrl+Shift+B"});
    b("mesh.connect", {"Ctrl+Shift+E"});
    b("mesh.loop_cut", {"Ctrl+R"});
    b("mesh.knife", {"Alt+C"});  // 3ds Max: Cut
    b("mesh.merge_center", {"Ctrl+Alt+C"});  // Collapse
    b("mesh.push_pull", {"P"});
    b("select.linked", {"Ctrl+L"});
    b("select.invert", {"Ctrl+I"});
    b("select.more", {"Ctrl+="});
    b("select.less", {"Ctrl+-"});
  }
  else if (p == "sketchup") {
    b("tool.view", {"Space"});  // Select
    b("menu.wheel", {"Shift+Space"});
    b("tool.move", {"M"});
    b("tool.rotate", {"Q"});
    b("tool.scale", {"S"});
    b("view.frame", {"Shift+Z"});  // Zoom Extents
    b("mode.edit_toggle", {"Tab"});
    b("mode.vertex", {"1"});
    b("mode.edge", {"2"});
    b("mode.face", {"3"});
    b("edit.select_all", {"Ctrl+A"});
    b("edit.select_none", {"Ctrl+T"});
    b("edit.delete", {"Delete", "E"});  // E: Eraser
    b("edit.duplicate", {"Ctrl+D"});
    b("mesh.duplicate", {"Ctrl+D"});
    b("object.join", {"Ctrl+J"});
    b("mesh.push_pull", {"P"});
    b("mesh.push_through", {"Alt+P"});
    b("mesh.extrude", {"Ctrl+E"});
    b("mesh.inset", {"F"});  // Offset
    b("mesh.knife", {"K"});
    b("draw.polyline", {"L"});
    b("draw.rectangle", {"R"});
    b("draw.circle", {"C"});
    b("draw.arc", {"A"});
    b("draw.polygon", {"Shift+P"});
    b("mesh.fill", {"Alt+F"});
    b("select.linked", {"Ctrl+L"});
    b("select.invert", {"Ctrl+Shift+I"});
  }
  else {  /* Unity, plus Blender-style modelling keys that don't clash with it */
    b("tool.view", {"Q"});
    b("tool.move", {"W"});
    b("tool.rotate", {"E"});
    b("tool.scale", {"R"});
    b("tool.transform", {"Y"});
    b("transform.grab", {"G"});
    b("view.frame", {"F"});
    b("mode.edit_toggle", {"Tab"});
    b("mode.vertex", {"1"});
    b("mode.edge", {"2"});
    b("mode.face", {"3"});
    b("edit.select_all", {"Ctrl+A"});
    b("edit.select_none", {"Ctrl+Shift+A"});
    b("edit.delete", {"Delete", "Backspace"});
    b("edit.duplicate", {"Ctrl+D"});
    b("mesh.duplicate", {"Shift+D"});
    b("object.join", {"Ctrl+J"});
    b("assets.refresh", {"Ctrl+R"});
    b("mesh.extrude", {"Ctrl+E"});
    b("mesh.inset", {"I", "Ctrl+I"});
    b("mesh.bevel", {"Ctrl+B"});
    b("mesh.bridge", {"Ctrl+Shift+B"});
    b("mesh.loop_cut", {"Ctrl+R"});
    b("mesh.knife", {"K"});
    b("mesh.dissolve", {"Ctrl+X"});
    b("mesh.triangulate", {"Ctrl+T"});
    b("mesh.tris_to_quads", {"Alt+J"});
    b("mesh.fill", {"Alt+F"});
    b("mesh.merge_center", {"Alt+M"});
    b("mesh.connect", {"J"});
    b("mesh.recalc_normals", {"Shift+N"});
    b("mesh.shrink_fatten", {"Alt+S"});
    b("mesh.to_sphere", {"Shift+Alt+S"});
    b("mesh.proportional", {"O"});
    b("mesh.push_pull", {"P"});
    b("mesh.push_through", {"Alt+P"});
    b("select.linked", {"Ctrl+L"});
    b("select.linked_pick", {"L"});
    b("select.invert", {"Ctrl+Shift+I"});
    b("select.more", {"Ctrl+="});
    b("select.less", {"Ctrl+-"});
    if (blender_transform_keys) {  // the old "Blender Transform Keys" preference
      b("transform.rotate", {"R"});
      b("transform.scale", {"S"});
      b("tool.scale", {"T"});
    }
  }
  if (p == "unreal") unreal_bindings(k);  // (Unity's keys, with Unreal's own on top)
  if (p == "adobe") adobe_bindings(k);    // (task 0261: Unity's keys, with Photoshop's brush keys on top)
  return k;
}

/* Two actions clash when a chord is bound to both and their contexts can be active together. */
static bool contexts_overlap(int a, int b) {
  /* A window's own keys (the Draw tab's pad, the reference board) are looked at first while the pointer is over it:
   * they shadow the rest there by design, and clash only among themselves. */
  if (a == CTX_DRAW || b == CTX_DRAW || a == CTX_BOARD || b == CTX_BOARD) return a == b;
  if (a == CTX_GLOBAL || b == CTX_GLOBAL) return true;
  if (a == b) return true;
  /* Edit (anywhere in Edit Mode) overlaps Scene-Edit; Scene overlaps Scene-Edit. */
  return (a == CTX_EDIT && b == CTX_SCENE_EDIT) || (b == CTX_EDIT && a == CTX_SCENE_EDIT) || (a == CTX_SCENE && b == CTX_SCENE_EDIT) ||
         (b == CTX_SCENE && a == CTX_SCENE_EDIT);
}

/* Pairs meant to share a key (the same command in two modes) are not conflicts. */
static bool intended_pair(const std::string &a, const std::string &b) {
  auto is = [&](const char *x, const char *y) { return (a == x && b == y) || (a == y && b == x); };
  return is("edit.duplicate", "mesh.duplicate") || is("assets.refresh", "mesh.loop_cut") || is("edit.select_all", "edit.select_none") ||
         is("pose.rotation_convert", "assets.refresh") || is("pose.rotation_convert", "mesh.loop_cut") ||  // (round 541: Ctrl+R in Pose context; passed on otherwise)
         is("points.toggle_closed", "mesh.knife");  // (a curve's points outside Edit Mode; the knife in it)
}

std::vector<std::string> keymap_conflicts(const Keymap &k, const std::string &id, const KeyChord &c) {
  std::vector<std::string> out;
  if (!c.key) return out;
  int ctx = CTX_GLOBAL;
  for (const ShortcutAction &a : shortcut_actions())
    if (a.id == id) ctx = a.context;
  for (const ShortcutAction &a : shortcut_actions()) {
    if (a.id == id || intended_pair(a.id, id) || !contexts_overlap(ctx, a.context)) continue;
    auto it = k.find(a.id);
    if (it == k.end()) continue;
    for (const KeyChord &o : it->second)
      if (o == c) out.push_back(a.id);
  }
  return out;
}

/* ------------------------------------------------------------ editor side */

void Editor::rebuild_keymap() {
  keymap_ = keymap_preset(keymap_preset_, blender_keys_);
  for (auto &kv : keymap_overrides_) keymap_[kv.first] = kv.second;
}

/* Whether this frame's key press is one of the action's chords under the preset (the UV editor's tools: task 0255). */
bool Editor::action_pressed(const std::string &id) const {
  const auto it = keymap_.find(id);
  if (it == keymap_.end()) return false;
  const auto &in = ui_.in;
  for (const KeyChord &c : it->second)
    if (c.key > 0 && c.key < platform::KEY_COUNT && in.key_pressed[c.key] && c.mods == in.chord_mods(c.key)) return true;  // (round 548: the chord as its key went down)
  return false;
}

/* The animation chords stand down where a window reads the arrow keys itself (the Hierarchy, the Project window, the
 * UV editor), where typing goes (the Console), and while the view is flown (S flies in the Maya preset). */
bool Editor::anim_shortcuts_stand_down() const {
  if (action_asked_for_) return false;  // (named in the palette or the Wheel: meant, whatever has the keyboard)
  if (drag_ == Drag::Fly || ui_.in.down[1]) return true;
  return focused_ == WindowKind::Hierarchy || focused_ == WindowKind::Project || focused_ == WindowKind::Console || focused_ == WindowKind::UVEditor;
}

std::string Editor::shortcut_text(const std::string &id) const {
  auto it = keymap_.find(id);
  if (it == keymap_.end() || it->second.empty()) return "";
  return chord_text(it->second[0]);
}

void Editor::set_binding(const std::string &id, const std::vector<KeyChord> &chords) {
  keymap_overrides_[id] = chords;
  rebuild_keymap();
}

/* The overrides go, except the user actions' chords (`user.<n>`, task 0231): a preset has none for them. */
void Editor::clear_keymap_overrides() {
  for (auto it = keymap_overrides_.begin(); it != keymap_overrides_.end();) {
    if (it->first.rfind("user.", 0) == 0) ++it;
    else it = keymap_overrides_.erase(it);
  }
}

void Editor::set_keymap_preset(const std::string &name) {
  keymap_preset_ = name;
  clear_keymap_overrides();  // a preset is a fresh start (Blender: Load Keymap Preset)
  rebuild_keymap();
  Log::info("Keymap: %s", name.c_str());
}

/* Task 0261: the active brush's size by a quarter step (x 1.25 or / 1.25) - Sculpt's and Weight Paint's radius in pixels,
 * Paint's radius, Strokes' size and Scatter's radius in metres - said in a toast; nothing with no brush mode on. */
/* A brush size stepped by a quarter inside its field's limits: pixels by at least one, so 1 grows and 2 shrinks. */
static float brush_stepped(float r, int dir, float lo, float hi, bool whole_px) {
  const float f = dir > 0 ? 1.25f : 0.8f;
  float v = r * f;
  if (whole_px) v = dir > 0 ? std::max(r + 1.0f, std::round(v)) : std::min(r - 1.0f, std::round(v));
  return std::max(lo, std::min(hi, v));
}

bool Editor::brush_step(int dir) {
  auto px = [&](float &r, const char *what) {
    r = brush_stepped(r, dir, 1.0f, 500.0f, true);  // (the Inspector's fields' 1-500)
    toast(LogLevel::Info, strprintf("%s: %.0f px", what, r));
  };
  auto metres = [&](float &r, float lo, float hi, const char *what) {
    r = brush_stepped(r, dir, lo, hi, false);
    toast(LogLevel::Info, strprintf("%s: %.3g m", what, r));
  };
  if (sculpt_) px(sculpt_brush_.radius, "Sculpt radius");
  else if (paint_) px(paint_brush_.radius, "Paint size");
  else if (weight_paint_) px(wp_brush_.radius, "Weight Paint radius");
  else if (strokeobj_) metres(strokeobj_size_, 0.001f, 100.0f, "Stroke size");
  else if (scatter_) metres(scatter_brush_.radius, 0.01f, 1000.0f, "Scatter radius");
  else return false;
  ui_.redraw = true;
  return true;
}

/* Task 0261: Paint's eraser (Photoshop's E); in any other mode a toast says whose it is. */
bool Editor::brush_erase_toggle() {
  if (sculpt_) {  // (round 368: in Sculpt, E switches Carve - the brush inverted, as the pen's eraser end does)
    sculpt_brush_.carve = !sculpt_brush_.carve;
    toast(LogLevel::Info, sculpt_brush_.carve ? "Sculpt: inverted (Carve)" : "Sculpt: not inverted");
    return true;
  }
  if (!paint_) {
    refuse("Eraser: Paint Mode's eraser, or Sculpt Mode's Carve (the pen's eraser end erases or inverts there too)", "paint on", "Paint Mode");
    return false;
  }
  paint_brush_.erase = !paint_brush_.erase;
  toast(LogLevel::Info, paint_brush_.erase ? "Eraser on" : "Eraser off: painting");
  return true;
}

/* Task 0261: every action's chords under every preset, a Markdown table (the manual's chapter 12 is pasted from it). */
std::string Editor::keymap_table() const {
  std::string s = "| Action |";
  for (const char *pn : kKeymapPresets) s += std::string(" ") + pn + " |";
  s += "\n|---|";
  for (int k = 0; k < kKeymapPresetCount; k++) s += "---|";
  s += "\n";
  std::vector<Keymap> maps;
  for (const char *pn : kKeymapPresets) maps.push_back(keymap_preset(pn, false));
  for (const ShortcutAction &a : shortcut_actions()) {
    s += strprintf("| %s: %s |", a.category, a.label);
    for (const Keymap &m : maps) {
      const auto it = m.find(a.id);
      std::string chords;
      if (it != m.end())
        for (const KeyChord &c : it->second) chords += (chords.empty() ? "" : " / ") + chord_text(c);
      s += " " + (chords.empty() ? std::string("-") : chords) + " |";
    }
    s += "\n";
  }
  return s;
}

/* Task 0261: the first-run picker's answer. Unity, Unreal, Blender: that feel (keys and navigation). Adobe (Photoshop and
 * Substance): Unity's feel with the Adobe keys. Anything else: Unity. */
void Editor::apply_origin(const std::string &origin) {
  const std::string o = to_lower(origin);
  const bool adobe = o.find("adobe") != std::string::npos || o.find("photoshop") != std::string::npos || o.find("substance") != std::string::npos;
  set_editor_feel(o == "unreal" || o == "blender" ? o : "unity");
  if (adobe) {  // (on Unity's feel; the user's own key changes kept, as the feel keeps them)
    keymap_preset_ = "Adobe";
    rebuild_keymap();
    Log::info("Keymap: Adobe (Unity's keys with B brush, E eraser, V move, [ ] size)");
  }
  save_prefs();
}

std::string Editor::keymap_overrides_text() const {
  std::string s;
  for (auto &kv : keymap_overrides_) {
    std::string chords;
    for (const KeyChord &c : kv.second) chords += (chords.empty() ? "" : "|") + chord_text(c);
    s += (s.empty() ? "" : ";") + kv.first + "=" + chords;
  }
  return s;
}

void Editor::parse_keymap_overrides(const std::string &text) {
  keymap_overrides_.clear();
  size_t a = 0;
  while (a < text.size()) {
    size_t b = text.find(';', a);
    if (b == std::string::npos) b = text.size();
    const std::string item = text.substr(a, b - a);
    const size_t eq = item.find('=');
    if (eq != std::string::npos) {
      std::vector<KeyChord> chords;
      size_t p = eq + 1;
      while (p <= item.size()) {
        size_t q = item.find('|', p);
        if (q == std::string::npos) q = item.size();
        const KeyChord c = parse_chord(item.substr(p, q - p));
        if (c.key) chords.push_back(c);
        p = q + 1;
      }
      keymap_overrides_[item.substr(0, eq)] = chords;
    }
    a = b + 1;
  }
  rebuild_keymap();
}

/* The Draw tab's and the reference board's own actions (rounds 319-323): -1 when `id` isn't one of theirs, else whether
 * it was taken (a stroke or a drag under way takes it and does nothing, so it never reaches the views behind). Undo and Redo over the
 * board are the board's own. */
Editor::UndoTarget Editor::undo_target() {
  if (board_has_mouse()) return UndoTarget::Board;
  if (draw_source_ == 2) {
    const WindowKind under = wheel_window_at(ui_.in.mx, ui_.in.my);
    if (under == WindowKind::Draw || under == WindowKind::Layers) return UndoTarget::Paper;
  }
  return edit_window_has_mouse() ? UndoTarget::Image : UndoTarget::Scene;
}

int Editor::window_action(const std::string &id) {
  static const std::map<std::string, std::string> kCommands = {
      {"draw.hide_ui", "draw tools toggle"}, {"draw.fit", "draw view fit"}, {"draw.flip", "draw view flip"},
      {"draw.zoom_in", "draw view in"}, {"draw.zoom_out", "draw view out"}, {"draw.zoom_actual", "draw view actual"},
      {"draw.turn_left", "draw view turn -15"}, {"draw.turn_right", "draw view turn 15"}, {"draw.turn_reset", "draw view upright"},
      {"draw.brush", "sketch brush last"}, {"draw.eraser", "sketch brush Eraser"}, {"draw.smaller", "sketch brush smaller"},
      {"draw.larger", "sketch brush larger"}, {"draw.fainter", "sketch brush fainter"}, {"draw.stronger", "sketch brush stronger"},
      {"board.delete", "board delete"}, {"board.duplicate", "board duplicate"}, {"board.select_all", "board select all"},
      {"board.paste", "board paste"}, {"board.fit", "board fit"}, {"board.frame", "board frame"}, {"board.front", "board front"},
      {"board.back", "board back"}, {"board.zoom_in", "board in"}, {"board.zoom_out", "board out"}};
  if (id == "edit.undo" || id == "edit.redo") {
    const bool back = id == "edit.undo";
    switch (undo_target()) {
      case UndoTarget::Board: back ? board_undo() : board_redo(); return 1;
      case UndoTarget::Paper: paper_step(back); return 1;
      case UndoTarget::Image: if (back) edit_doc_.undo(); else edit_doc_.redo(); return 1;
      case UndoTarget::Scene: break;
    }
  }
  const auto it = kCommands.find(id);
  if (it == kCommands.end()) return -1;
  const bool board = id.compare(0, 6, "board.") == 0;
  if (board && board_drag_) return 1;  // (a drag holds the items: the key is held, doing nothing - review 322)
  if (!board && id != "draw.hide_ui" && pad_busy()) return 1;  // (a stroke under way: its view and brush stay; the key is held)
  if (id == "draw.brush" || id == "draw.eraser") draw_pad_pick(id == "draw.eraser");
  else run_console_command(it->second);
  return 1;
}

bool Editor::run_action(const std::string &id) {
  auto &in = ui_.in;
  if (id.rfind("user.", 0) == 0) return run_user_action(id);  // (a console line with a key of its own, task 0231)
  if (const int w = window_action(id); w >= 0) return w != 0;
  const WindowKind wins[] = {WindowKind::Scene,   WindowKind::Game,     WindowKind::Inspector, WindowKind::Hierarchy, WindowKind::Project,
                             WindowKind::Console, WindowKind::Profiler, WindowKind::Research,  WindowKind::UVEditor};  // (Research: Learn > References)
  const char *win_ids[] = {"window.scene", "window.game", "window.inspector", "window.hierarchy", "window.project",
                           "window.console", "window.profiler", "window.research", "window.uv"};
  for (int k = 0; k < 9; k++)
    if (id == win_ids[k]) {
      dock_open(wins[k]);
      return true;
    }
  if (id == "file.save") save_scene_cmd(false);
  else if (id == "file.save_as") save_scene_cmd(true);
  else if (id == "file.new") new_scene_asked();  // (task 0254: asks when the scene has unsaved changes)
  else if (id == "file.open") open_scene_dialog_asked();
  else if ((id == "edit.palette" || id == "edit.favorites") && (drag_ == Drag::Fly || ui_.in.down[1]))
    return false;  // (flying: Shift+Q is "down, fast", not a menu)
  else if (id == "edit.palette") open_palette();
  else if (id == "edit.favorites") open_favorites();
  else if (id == "menu.wheel" && (drag_ == Drag::Fly || in.down[1] || (playing_ && !paused_ && focused_ == WindowKind::Game)))
    return false;  // (flying, or a game taking Space)
  else if (id == "menu.wheel" && qm_.open) qm_.open = false;
  else if (id == "menu.wheel" && pad_takes_space() && !((action_mods_ >= 0 ? action_mods_ : in.mods) & platform::MOD_SHIFT)) pad_space_begin();  // (round 319: Space+drag pans the pad; a tap is the Wheel; round 548: Shift as Space went down)
  else if (id == "menu.wheel") quick_menu_open(in.mx, in.my, false);  // (task 0230)
  else if (id == "edit.undo") undo();
  else if (id == "edit.redo") redo();
  else if (id == "edit.duplicate") {
    if (edit_mode_) edit_tool("duplicate");
    else duplicate_selected();
  }
  else if (id == "edit.select_all") {
    if (edit_mode_) edit_select_all(true);
    else {
      selection_.clear();
      scene_->for_each([&](GameObject &g) { selection_.push_back(g.id); });
    }
  }
  else if (id == "edit.select_none") {
    if (edit_mode_) edit_select_all(false);
    else clear_selection();
  }
  else if (id == "edit.delete") {
    /* In the Hierarchy, Delete removes objects (Unity), also from Edit Mode; elsewhere in
     * Edit Mode it deletes the selected vertices / edges / faces. */
    if (edit_mode_ && focused_ != WindowKind::Hierarchy) edit_op("delete");
    else {
      if (edit_mode_) exit_edit_mode();
      delete_selected();
    }
  }
  else if (id == "edit.rename") {
    if (!active_) return false;
    rename_id_ = active_;
    if (GameObject *g = scene_->find(active_)) rename_buf_ = g->name;
  }
  else if (id == "edit.adjust_last") {
    if (last_op_hidden_) {
      last_op_hidden_ = false;
      last_op_open_ = obj_last_open_ = true;
    }
    else if (obj_last_valid()) obj_last_open_ = !obj_last_open_;  // (task 0266)
    else last_op_open_ = !last_op_open_;
  }
  else if (id == "assets.refresh") {
    refresh_project_assets();
  }
  else if (id == "object.join") {
    if (edit_mode_) return false;
    join_selected();
  }
  else if (id == "object.create_empty") create_object("Empty");
  else if (id == "object.create_empty_child") create_object("Empty", true);
  else if (id == "object.move_to_view") {
    for (GameObject *g : selected_objects(true)) g->set_world_position(cam_.pivot);
    mark_changed("Move To View");
  }
  else if (id == "view.perspective") cam_.ortho = false;
  else if (id == "view.front") view_along(0.0f, 0.0f, true);
  else if (id == "view.top") view_along(0.0f, 90.0f, true);
  else if (id == "view.side") view_along(-90.0f, 0.0f, true);
  else if (id == "object.drop_to_floor") drop_to_floor();
  else if (id == "play.toggle") {
    if (playing_) exit_play();
    else enter_play();
  }
  else if (id == "play.pause") paused_ = !paused_;
  else if (id == "lighting.update") lighting_update();
  else if (id == "play.step") step_requested_ = true;
  else if (id == "tool.view") tool_ = Tool::View;
  else if (id == "tool.move") tool_ = Tool::Move;
  else if (id == "tool.rotate") tool_ = Tool::Rotate;
  else if (id == "tool.scale") tool_ = Tool::Scale;
  else if (id == "tool.transform") tool_ = Tool::Transform;
  else if (id == "transform.grab") transform_begin(0);
  else if (id == "transform.rotate") transform_begin(1);
  else if (id == "transform.scale") transform_begin(2);
  else if (id == "view.frame") frame_selected();
  else if (id == "view.active_camera") {
    if (GameObject *g = scene_->find(active_); g && g->camera()) set_active_camera(g);
    else Log::warn("Set Active Camera: select a camera first");
  }
  else if (id == "mode.edit_toggle") {
    if (edit_mode_) exit_edit_mode();
    else enter_edit_mode();
  }
  else if (id == "mode.sculpt_toggle") set_sculpt(!sculpt_);  // (task 0236)
  else if (id == "mode.paint_toggle") set_paint(!paint_);     // (task 0245)
  else if (id == "tool.room") set_room_tool(!room_.active);   // (round 479)
  else if (id == "brush.smaller") return brush_step(-1);     // (task 0261)
  else if (id == "brush.larger") return brush_step(1);
  else if (id == "brush.erase") return brush_erase_toggle();
  else if (id == "mode.vertex") set_edit_element(EditElement::Vertex);
  else if (id == "mode.edge") set_edit_element(EditElement::Edge);
  else if (id == "mode.face") set_edit_element(EditElement::Face);
  else if (id == "mesh.push_pull") edit_tool("push_pull");
  else if (id == "mesh.push_through") edit_tool("push_through");
  else if (id == "points.toggle_closed") return point_shortcut(id);
  else if (id == "mesh.extrude") extrude_and_move();
  else if (id == "mesh.inset") modal_begin("inset");
  else if (id == "mesh.bevel") modal_begin("bevel");
  else if (id == "mesh.bridge") edit_tool("bridge");
  else if (id == "mesh.loop_cut") {
    if (!scene_hovered_) return false;  // over other windows Ctrl+R keeps refreshing the assets
    if (edit_op_available("loopcut")) edit_loop_cut_at(scene_rect_, in.mx, in.my);
    else edit_tool("loopcut");
  }
  else if (id == "mesh.knife") edit_tool("knife");
  else if (id == "mesh.dissolve") edit_tool(elem_ == EditElement::Vertex ? "dissolve_vertices" : elem_ == EditElement::Edge ? "dissolve" : "dissolve_faces");
  else if (id == "mesh.triangulate") edit_tool("triangulate_faces");
  else if (id == "mesh.tris_to_quads") edit_tool("tris_to_quads");
  else if (id == "mesh.fill") edit_tool("fill");
  else if (id == "mesh.merge_center") edit_tool("merge_center");
  else if (id == "mesh.merge_distance") edit_tool("merge_distance");
  else if (id == "mesh.connect") edit_tool("connect");
  else if (id == "mesh.recalc_normals") edit_tool("recalc_normals");
  else if (id == "mesh.shrink_fatten") edit_tool("shrink_fatten");
  else if (id == "mesh.to_sphere") edit_tool("to_sphere");
  else if (id == "mesh.relax_loops") edit_tool("relax_loops");  // LoopTools (round 537)
  else if (id == "mesh.space_loops") edit_tool("space_loops");
  else if (id == "mesh.circularize") edit_tool("circularize");
  else if (id == "mesh.flatten_loops") edit_tool("flatten_loops");
  else if (id == "mesh.curve_loops") edit_tool("curve_loops");
  else if (id == "mesh.duplicate") edit_tool("duplicate");
  else if (id == "mesh.proportional") proportional_ = !proportional_;
  else if (id == "select.linked") edit_tool("select_linked");
  else if (id == "select.linked_pick") {
    if (!scene_hovered_) return false;
    edit_pick(scene_rect_, in.mx, in.my, in.shift() ? SEL_TOGGLE : SEL_ADD);
    edit_tool("select_linked");
  }
  else if (id == "select.invert") edit_tool("select_invert");
  else if (id == "select.more") edit_tool("select_more");
  else if (id == "select.less") edit_tool("select_less");
  else if (id == "draw.sketch") {
    if (sketch_.active && !sketch_pad_only_) sketch_end();  // Explicit legacy overlay.
    else dock_open(WindowKind::Draw);
  }
  else if (starts_with(id, "draw.")) {
    const std::string shape = id.substr(5);
    for (int k = 0; k < kDrawShapeCount; k++)
      if (to_lower(kDrawShapes[k]) == shape) draw_begin(k);
  }
  else if (id == "render.image") start_final_render();
  else if (id == "render.screenshot") screenshot_dialog();
  else if (id == "render.animation") ranim_.active ? stop_render_animation() : (void)start_render_animation_from_fields();
  else if (id == "window.render") dock_open(WindowKind::Render);
  else if (id == "window.learn") open_hint_lesson();
  else if (id == "window.history") dock_open(WindowKind::History);
  else if (id == "ui.focus_window") focus_window_step(((action_mods_ >= 0 ? action_mods_ : in.mods) & platform::MOD_SHIFT) ? -1 : 1);  // (round 548: Shift as F6 went down)
  else if (id == "ui.menu_bar") focus_menu_bar();
  else if (id == "pose.rotation_convert" || id == "pose.copy" || id == "pose.paste" || id == "pose.paste_flipped" || id == "pose.align") {
    /* Round 541 (task 0521): Pose context only - the Scene view with only bones selected; anywhere else the chord is passed on (Ctrl+R
     * refreshes the assets, the Animation window's Ctrl+C / Ctrl+V copy keys, the Reference Board's Ctrl+V pastes). The palette
     * and the Wheel name the action on purpose: any selection then. */
    /* (Align has no chord of its own - it is only ever named - so the guard is for the chords alone.) */
    const bool chord_guard = id != "pose.align" && !action_asked_for_;
    if (chord_guard && (!scene_hovered_ || !pose_context())) return false;  // (the pointer over the Scene view: not over the Animation window, whose Ctrl+C / Ctrl+V copy keys, nor any other)
    if (id == "pose.rotation_convert") anim_rotation_convert(0, false);
    else if (id == "pose.copy") pose_copy();
    else if (id == "pose.paste") pose_paste_step(1.0f, false, false);
    else if (id == "pose.paste_flipped") pose_paste_step(1.0f, true, false);
    else pose_align();
  }
  else if (id.rfind("anim.", 0) == 0 && anim_shortcuts_stand_down()) return false;  // (task 0258: the Hierarchy's and the UV editor's own arrows, a flown view)
  else if (id == "anim.key") anim_key_all();
  else if (id == "anim.play") anim_toggle_play();
  else if (id == "anim.prev_key") anim_step_key(-1);
  else if (id == "anim.next_key") anim_step_key(1);
  else if (id == "anim.record") anim_toggle_record();
  else if (id.rfind("seq.", 0) == 0 && !seq_hovered_) return false;  // (round 391: the Sequencer's keys act over it alone)
  else if (id == "seq.add_edit") seq_blade(seqr_.frame, -1);
  else if (id == "seq.ripple") seq_ripple(seqr_.selected_name);
  else return false;
  return true;
}

/* Every key pressed this frame, with the modifiers held, against the keymap:
 * the most specific context first (Scene + Edit Mode, then Edit Mode, then the
 * Scene view, then anywhere), so one key can mean different things there. */
void Editor::handle_shortcuts() {
  auto &in = ui_.in;
  const bool tool_running = pp_.active || modal_.active || xf_.active || bone_drag_.modal || drag_ == Drag::Gizmo || blockout_drag_.active || (room_.active && room_.stage > 0);
  if (tool_running) ui_.focus_release();  // (round 509: a tool started with a control focused - Enter, Esc and Space are the tool's from here)
  if (!tool_running && !qm_.open && capturing_binding_.empty()) alt_alone_poll();
  else alt_clean_ = false, alt_was_down_ = in.key_down[platform::KEY_ALT];  // (Alt+wheel in a modal, a key being bound: not "Alt alone")
  // Scene and Learn may share a dock. Preserve the Scene's release and cancel path until the handle is up.
  if (blockout_drag_.active && !ui_.wants_keyboard() && dialog_ == Dialog::None && !qm_.open &&
      capturing_binding_.empty() && action_pressed("window.learn"))
    open_hint_lesson();
  if (handle_help_window_ == active_window_) {
    if (blockout_drag_.active) {
      const std::string move = blockout_drag_.planar ? "Move a Blockout point in its plane." :
                                                       "Resize a Blockout piece along its side. Shift moves both sides.";
      ui_.keyboard_help({scene_rect_.x + ui_.px(8), scene_rect_.y + ui_.row_h(), 1, 1},
                        move + " Ctrl bypasses snapping.\nRelease to finish or press Esc to cancel. Learn opens afterwards.");
    }
    else {
      handle_help_window_ = -1;
      dock_open(WindowKind::Learn);
    }
  }
  if (ui_.wants_keyboard() || dialog_ != Dialog::None || tool_running) return;  // a running operator (or a gizmo drag's typed number) takes the keys
  if (qm_.open) return;  // (the Wheel's keys: 1-8, letters, Esc - task 0230)
  if (!capturing_binding_.empty()) return;  // Preferences is waiting for a key to bind
  const bool scene_ctx = focused_ == WindowKind::Scene || focused_ == WindowKind::Hierarchy || scene_hovered_;
  const bool scene_ok = scene_ctx && drag_ != Drag::Fly && !in.down[1];
  const bool draw_ok = pad_takes_space();  // (the pointer over the Draw tab's pad, drawn just now)
  const bool board_ok = board_has_mouse();
  auto active = [&](int ctx) {
    switch (ctx) {
      case CTX_GLOBAL: return true;
      case CTX_DRAW: return draw_ok;
      case CTX_BOARD: return board_ok;
      case CTX_EDIT: return edit_mode_;
      case CTX_SCENE: return scene_ok;
      default: return scene_ok && edit_mode_;
    }
  };
  for (int key = 1; key < platform::KEY_COUNT; key++) {
    if (!in.key_pressed[key] || key == platform::KEY_SHIFT || key == platform::KEY_CTRL || key == platform::KEY_ALT) continue;
    const KeyChord pressed{key, in.chord_mods(key)};  // (round 548: the modifiers as this key went down - Shift let go in the same frame was read as a bare R, the Scale tool)
    bool done = false;
    /* Edit Mode's keys on a curve's or lattice's points, outside Edit Mode (task 0054): Extrude, Loop Cut, Merge at
     * Center and Delete act on the points when the active curve or lattice shows them. */
    if (scene_ok && !edit_mode_)
      for (const char *id : {"mesh.extrude", "mesh.loop_cut", "mesh.merge_center", "edit.delete"}) {
        if (std::string(id) == "edit.delete" && focused_ == WindowKind::Hierarchy && !scene_hovered_) continue;  // there Delete removes objects
        auto it = keymap_.find(id);
        if (it == keymap_.end() || std::find(it->second.begin(), it->second.end(), pressed) == it->second.end()) continue;
        if (point_shortcut(id)) {
          done = true;
          break;
        }
      }
    if (done) continue;
    for (int ctx : {CTX_BOARD, CTX_DRAW, CTX_SCENE_EDIT, CTX_EDIT, CTX_SCENE, CTX_GLOBAL}) {
      if (!active(ctx)) continue;
      for (const ShortcutAction &a : shortcut_actions()) {
        if (a.context != ctx) continue;
        auto it = keymap_.find(a.id);
        if (it == keymap_.end()) continue;
        if (std::find(it->second.begin(), it->second.end(), pressed) == it->second.end()) continue;
        action_mods_ = pressed.mods;  // (round 548: the actions read their Shift from the chord, not the frame's last event)
        const bool ran = run_action(a.id);
        action_mods_ = -1;
        if (ran) {
          done = true;
          break;
        }
      }
      if (done) break;
    }
    if (!done) user_action_shortcuts(pressed);  // (the user's own, task 0231)
  }
  /* Esc in the Scene view puts away the Adjust Last Operation panel and ends Edit Origin. */
  if (scene_ok && in.key_pressed[platform::KEY_ESCAPE]) {
    if (edit_mode_) last_op_hidden_ = true;
    if (origin_edit_) origin_edit_ = false;
  }
}

/* Round 509 (ADR 0145): the keyboard's way into the controls. */
void Editor::dock_leaves_in_order(const DockNode *n, std::vector<const DockNode *> &out) const {
  if (!n) return;
  if (!n->split) {
    if (!n->tabs.empty()) out.push_back(n);
    return;
  }
  dock_leaves_in_order(n->a.get(), out);
  dock_leaves_in_order(n->b.get(), out);
}

/* F6: the focus goes to the first control of the window under the pointer - or, when it is in a window already, of the
 * next one in docking order (Shift+F6: the previous). A window with no control keeps the focus where it was. */
void Editor::focus_window_step(int dir) {
  std::vector<const DockNode *> leaves;
  dock_leaves_in_order(dock_.get(), leaves);
  if (leaves.empty()) return;
  const int n = (int)leaves.size();
  const Recti held = ui_.focus_rect();
  const auto leaf_of = [&](int x, int y) {
    for (int k = 0; k < n; k++)
      if (leaves[(size_t)k]->rect.contains(x, y)) return k;
    return -1;
  };
  const int from = held.empty() ? -1 : leaf_of(held.x + held.w / 2, held.y + held.h / 2);
  const int under = leaf_of(ui_.in.mx, ui_.in.my);
  const int target = from >= 0 ? (from + dir + n) % n : under >= 0 ? under : dir > 0 ? 0 : n - 1;
  const DockNode *leaf = leaves[(size_t)target];
  const WindowKind k = leaf->tabs[(size_t)std::max(0, std::min(leaf->active, (int)leaf->tabs.size() - 1))];
  const auto it = window_rects_.find(k);
  ui_.focus_first_in(it != window_rects_.end() ? it->second : leaf->rect);  // (its content: not the tab strip above it)
}

/* F10: the menu bar's first menu has the focus; Left / Right change menu, Down opens it. */
void Editor::focus_menu_bar() {
  ui_.close_popups();
  ui_.focus_request(ui_.id("File"), 0);
}

/* Alt pressed and let go alone focuses the menu bar. A key already held when Alt goes down counts as other input,
 * as do keys and mouse gestures during the Alt press. Called once a frame. */
void Editor::alt_alone_poll() {
  const auto &in = ui_.in;
  const bool down = in.key_down[platform::KEY_ALT];
  const bool fresh = in.key_pressed[platform::KEY_ALT] && !alt_was_down_;  // (auto-repeat is not a new press)
  bool other = in.down[0] || in.down[1] || in.down[2] || in.pressed[0] || in.pressed[1] || in.pressed[2] || in.released[0] || in.released[1] || in.released[2];
  for (int key = 1; !other && key < platform::KEY_COUNT; key++)
    if (key != platform::KEY_ALT && (in.key_pressed[key] || in.key_down[key])) other = true;
  if (in.wheel_x != 0 || in.wheel_y != 0 || in.ctrl() || in.shift()) other = true;  // (Alt+wheel, Ctrl+Alt, Shift+Alt: not Alt alone)
  if (fresh) alt_clean_ = true;
  if (other) alt_clean_ = false;
  const bool released = (alt_was_down_ || fresh) && !down;
  alt_was_down_ = down;
  if (released && alt_clean_ && !ui_.wants_keyboard() && dialog_ == Dialog::None) focus_menu_bar();
  if (!down) alt_clean_ = false;
}

/* The editor's feel (task 0063): Unity, Unreal, Blender or Maya keys and mouse navigation, together. The keymap preset
 * can still be chosen on its own afterwards (3ds Max, SketchUp: Unity's navigation). */
void Editor::set_editor_feel(const std::string &name_in) {
  const std::string n = to_lower(name_in);
  NavStyle style = NavStyle::Unity;
  if (n == "unreal") style = NavStyle::Unreal;
  else if (n == "blender") style = NavStyle::Blender;
  else if (n == "maya") style = NavStyle::Maya;
  else if (n != "unity") return Log::warn("feel: Unity, Unreal, Blender or Maya, not '%s'", name_in.c_str());
  nav_style_ = style;
  keymap_preset_ = kEditorFeels[(int)style];
  rebuild_keymap();  // (the user's own key changes stay on top)
  save_prefs();
  Log::info("Editor feel: %s (keys and Scene view navigation%s)", kEditorFeels[(int)style],
            keymap_overrides_.empty() ? "" : strprintf("; your %zu own key changes kept", keymap_overrides_.size()).c_str());
}

void Editor::view_along(float yaw, float pitch, bool ortho) {
  cam_.animate_to(cam_.pivot, yaw, pitch, cam_.distance, clock_now());
  cam_.ortho = ortho;
}

/* Unreal's End: each selected object comes down (or up) so the bottom of its bounds rests on the ground (y = 0). */
void Editor::drop_to_floor() {
  bool moved = false;
  for (GameObject *g : selected_objects(true)) {
    AABB b;  // (the object and everything below it: Unreal drops the whole actor)
    std::vector<GameObject *> stack{g};
    while (!stack.empty()) {
      GameObject *x = stack.back();
      stack.pop_back();
      b.add(x->world_bounds());
      for (GameObject *c : x->children) stack.push_back(c);
    }
    if (!b.valid() || !std::isfinite(b.min.y)) continue;
    Vec3 p = g->world_position();
    p.y -= b.min.y;
    g->set_world_position(p);
    moved = true;
  }
  if (moved) mark_changed("Drop to Floor");
}

/* Preferences > Keymap: a preset, then each action's bindings. Click a binding and
 * press the new key (Esc cancels, Backspace clears it); clashes are listed. */
void Editor::draw_keymap_settings() {
  auto &u = ui_;
  auto &in = u.in;
  auto row = [&](int h = -1) {
    Recti r = u.popup_row(h);
    return Recti{r.x + u.px(12), r.y, r.w - u.px(24), r.h};
  };
  Recti head = row(u.row_h() + u.px(6));
  u.label(head, "Keymap", u.theme.text_bright);
  Recti pr = row(u.row_h() + u.px(4));
  u.label({pr.x, pr.y, u.px(150), pr.h}, "Preset");
  int pi = 0;
  for (int k = 0; k < kKeymapPresetCount; k++)
    if (keymap_preset_ == kKeymapPresets[k]) pi = k;
  if (u.combo(u.id("km_preset"), {pr.x + u.px(150), pr.y + u.px(2), u.px(140), pr.h - u.px(4)}, pi, kKeymapPresets, kKeymapPresetCount))
    set_keymap_preset(kKeymapPresets[pi]);
  u.tooltip("Shortcuts laid out like another program: Unity (Blendity's own), Unreal, Blender, Maya, 3ds Max or SketchUp.\n"
            "Choosing one replaces your own changes. Editor Feel (below) sets the keys and the mouse navigation together.");
  Recti fr = row(u.row_h() + u.px(4));
  u.label({fr.x, fr.y, u.px(150), fr.h}, "Editor Feel");
  int fi = (int)nav_style_;
  if (u.combo(u.id("km_feel"), {fr.x + u.px(150), fr.y + u.px(2), u.px(140), fr.h - u.px(4)}, fi, kEditorFeels, kEditorFeelCount))
    set_editor_feel(kEditorFeels[fi]);
  u.tooltip("Work the way another program does: its keys (the preset above) and its Scene view mouse navigation.\n"
            "Unity: RMB look + WASD, Alt+LMB orbit, MMB pan, Alt+RMB zoom.  Unreal: RMB look + WASD, Alt+LMB orbit, MMB or LMB+RMB pan.\n"
            "Blender: MMB orbit, Shift+MMB pan, Ctrl+MMB zoom.  Maya: Alt+LMB tumble, Alt+MMB track, Alt+RMB dolly.");
  if (u.button({pr.x + u.px(300), pr.y + u.px(2), u.px(150), pr.h - u.px(4)}, strprintf("Reset Changes (%zu)", keymap_overrides_.size())) &&
      !keymap_overrides_.empty()) {
    clear_keymap_overrides();
    rebuild_keymap();
  }
  Recti sr = row(u.row_h() + u.px(4));
  u.label({sr.x, sr.y, u.px(150), sr.h}, "Find");
  u.text_field(u.id("km_search"), {sr.x + u.px(150), sr.y + u.px(2), sr.w - u.px(150), sr.h - u.px(4)}, keymap_search_, nullptr,
               "an action or a key (e.g. bevel, Ctrl+B)");
  /* Which actions: those matching the search, else one category at a time. */
  static int category = 0;
  /* Static: the combo's popup reads the option strings at the end of the frame. */
  static std::vector<std::string> cats;
  static std::vector<const char *> cat_ptrs;
  if (cats.empty()) {
    for (const ShortcutAction &a : shortcut_actions())
      if (std::find(cats.begin(), cats.end(), a.category) == cats.end()) cats.push_back(a.category);
    for (const std::string &c : cats) cat_ptrs.push_back(c.c_str());
  }
  const std::string f = to_lower(keymap_search_);
  if (f.empty()) {
    Recti cr = row(u.row_h() + u.px(4));
    u.label({cr.x, cr.y, u.px(150), cr.h}, "Category");
    u.combo(u.id("km_cat"), {cr.x + u.px(150), cr.y + u.px(2), u.px(140), cr.h - u.px(4)}, category, cat_ptrs.data(), (int)cat_ptrs.size());
  }
  int shown = 0;
  for (const ShortcutAction &a : shortcut_actions()) {
    std::vector<KeyChord> chords = keymap_[a.id];
    std::string keys;
    for (const KeyChord &c : chords) keys += " " + to_lower(chord_text(c));
    if (f.empty() ? a.category != cats[(size_t)std::max(0, std::min(category, (int)cats.size() - 1))]
                  : to_lower(a.label).find(f) == std::string::npos && to_lower(a.id).find(f) == std::string::npos && keys.find(f) == std::string::npos)
      continue;
    if (++shown > 24) break;
    Recti r = row(u.row_h() + u.px(2));
    const bool changed = keymap_overrides_.count(a.id) > 0;
    u.label({r.x, r.y, u.px(260), r.h}, std::string(a.label) + (changed ? "  *" : ""), changed ? u.theme.accent : u.theme.text);
    for (int slot = 0; slot < 2; slot++) {
      Recti br{r.x + u.px(270) + slot * u.px(150), r.y + u.px(1), u.px(144), r.h - u.px(2)};
      const bool capturing = capturing_binding_ == a.id && capturing_slot_ == slot;
      const std::string text = capturing ? "Press a key..." : slot < (int)chords.size() ? chord_text(chords[(size_t)slot]) : std::string("-");
      if (u.button(br, text, capturing)) {
        capturing_binding_ = a.id;
        capturing_slot_ = slot;
      }
      u.tooltip("Click, then press the key (with Ctrl / Shift / Alt) to bind it. Esc cancels, Backspace clears this binding.");
    }
    /* Clashes with this action's bindings. */
    for (const KeyChord &c : chords) {
      const std::vector<std::string> clash = keymap_conflicts(keymap_, a.id, c);
      if (clash.empty()) continue;
      std::string names;
      for (const std::string &cid : clash)
        for (const ShortcutAction &o : shortcut_actions())
          if (cid == o.id) names += (names.empty() ? "" : ", ") + std::string(o.label);
      Recti wr = row();
      u.label({wr.x + u.px(12), wr.y, wr.w, wr.h}, chord_text(c) + " is also: " + names, u.theme.warning);
    }
  }
  if (!shown) u.label(row(), "No action matches.", u.theme.text_dim);
  /* (A key being waited for is taken by keymap_capture_frame, each frame, wherever the editor is: task 0231.) */
}

}  // namespace bl
