// SPDX-License-Identifier: GPL-2.0-or-later
// The interaction pass's first round (task 0189, ADR 0060): the command palette (Ctrl+K or F3: every command, typed
// for, with its shortcut - VS Code's palette, Blender's F3 search), Quick Favorites (Shift+Q: the commands you put
// there, per layout - Blender's Q menu) and the status bar's hints for what the mouse and keys do where it is
// (Blender 2.8's status bar). The commands are the keymap's actions and the console's lines: nothing new to wire.
#include "editor.h"
#include "retired_windows.h"
#include "learn.h"
#include "artist126/modeling/a126_modeling_toolbar.h"

#include <algorithm>
#include <cstdlib>

namespace bl {

using namespace platform;

namespace {

/* Console-backed commands worth finding by name (each line is a console command; the menus' and buttons' tooltips
 * name the same). The keymap's actions, the windows, the layouts and the GameObject menu's objects join these. */
struct Curated {
  const char *name, *category, *help, *command;
};
const Curated kCurated[] = {
    {"Volume Groups", "Windows", "Browse sensor groups and edit profiles in the Inspector.", "volume_groups"},
    {"Select Volumes", "Volumes", "Pick regions inside a mesh.", "volume_groups pick"},
    {"Generate Volumes From Rooms", "Volumes", "Preview room sensors.", "volume_groups generate"},
    {"Volume Overlay", "Volumes", "Toggle group outlines independently of collision previews.", "volume_groups overlay"},
    {"Volume Trace", "Volumes", "Inspect Play events.", "volume_groups trace"},
    {"Rig Hair from Mesh", "Rigging", "Chains of spring bones from the selected hair mesh, the mesh skinned to them (its locks and bones asked first).", "hair dialog"},
    {"Humanoid Rig", "Rigging", "A person's skeleton with IK on the hands and feet.", "rig humanoid"},
    {"Quadruped Rig", "Rigging", "A four-legged skeleton with IK on each foot.", "rig quadruped"},
    {"Auto IK on Selected Skeleton", "Rigging", "Two-bone IK on an imported skeleton's arms and legs.", "rig autoik"},
    {"Unwrap (LSCM)", "UV", "Unwrap the selected mesh along its seams.", "uv unwrap"},
    {"Smart UV Project", "UV", "Group faces by normal, project and pack: no seams needed.", "uv smart"},
    {"Part Unwrap", "UV", "PartUV's charts by parts under a stretch bound.", "uv parts"},
    {"Pack Islands", "UV", "Pack the UV islands into the 0-1 square.", "uv pack"},
    {"UV Report", "UV", "Charts, seam length and stretch of the selected mesh's UVs, in a report.", "report uv report"},
    {"Render Preview", "Render", "A quick render at the preview settings.", "preview"},
    {"Save Render", "Render", "Save the last render to Renders/.", "saverender"},
    {"Generate Lighting", "Lighting", "Bake the scene's lightmaps.", "bake start"},
    {"Develop the Last Render", "Editing", "Open the last render in the Editing tab.", "develop open render"},
    {"Use as Camera Look", "Editing", "Give the Main Camera the Editing tab's look.", "develop look"},
    {"Inspect Unity Live Link", "Live Link", "Show the Unity bridge status.", "livelink peer unity"},
    {"Inspect Unreal Live Link", "Live Link", "Show the Unreal bridge status.", "livelink peer unreal"},
    {"Inspect Godot Live Link", "Live Link", "Show the Godot bridge status.", "livelink peer godot"},
    {"Inspect Blender Live Link", "Live Link", "Show the Blender bridge status.", "livelink peer blender"},
    {"Reconnect All Live Link Bridges", "Live Link", "Restart the listener and interrupt all transfers.", "livelink reconnect all"},
    {"Stop Live Link", "Live Link", "Disconnect all local bridges.", "livelink stop"},
    {"Start Live Link", "Live Link", "Send the scene to Blender, Unity, Godot or Unreal live.", "livelink start"},
    {"Install a Bridge...", "Live Link", "Put the Live Link bridge into Blender, or a Unity, Godot or Unreal project (Window > Live Link).", "window Live Link"},
    {"Subdivide", "Mesh", "Split every face of the selected mesh.", "subdivide"},
    {"Smooth", "Mesh", "Relax the selected mesh's vertices.", "smooth"},
    {"Separate Loose Parts", "Mesh", "One object per loose part of the selected mesh.", "separate loose"},
    {"Apply Modifiers", "Mesh", "Bake the selected object's modifiers into its mesh.", "applymods"},
    {"New Material Asset", "Materials", "A material asset from the selection's first material.", "newmat"},
    {"New Surface", "Texturing", "A layered surface on the selected object's material (Paint and smart materials work on it).", "surface new"},
    {"Bake Mesh Maps...", "Texturing", "The object's normal, curvature, occlusion and thickness in its UVs: what the masks read.", "bakedialog maps"},
    {"Bake Textures...", "Texturing", "The object's look baked into plain images.", "bakedialog textures"},
    {"Preferences", "Edit", "Preferences.", "preferences"},
    {"Manual", "Help", "The user manual.", "manual"},
    {"References", "Help", "The papers behind Blendity's features (Learn).", "references"},
    {"Scene Statistics", "Help", "Objects, vertices and faces, in a report.", "report stats"},
    {"Bring Windows Back", "Windows", "Every window's tabs back into the main window.", "dock bringback"},
};

const Curated kViewportQuality[] = {
    {"Low Viewport Quality", "Performance", "Set Viewport Resolution Scale to 67%.", "quality low"},
    {"Medium Viewport Quality", "Performance", "Set Viewport Resolution Scale to 85%.", "quality medium"},
    {"High Viewport Quality", "Performance", "Set Viewport Resolution Scale to 100%.", "quality high"},
};

std::string lower(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

bool contains_words(const std::string &text, const std::string &query,
                    const std::vector<std::string> &chords = {}) {
  size_t at = 0;
  while (at < query.size()) {
    const size_t sp = std::min(query.size(), query.find(' ', at));
    const std::string word = query.substr(at, sp - at);
    at = sp + 1;
    if (word.empty() || text.find(word) != std::string::npos) continue;
    const std::string canonical = word.find('+') == std::string::npos ? "" : chord_text(parse_chord(word));
    if (std::none_of(chords.begin(), chords.end(), [&](const std::string &c) { return c == canonical || lower(c) == word; }))
      return false;
  }
  return true;
}

/* Both name and action are saved identities. Look up operation metadata without rewriting either. */
const EditOpInfo *palette_edit_op(const PaletteEntry &e, EditElement element) {
  if (e.command.compare(0, 9, "edittool ") == 0) return find_edit_op(e.command.substr(9));
  if (e.action.empty()) return nullptr;
  if (e.action == "mesh.extrude") return find_edit_op(element == EditElement::Face ? "extrude" : "extrude_edges");
  if (e.action == "mesh.dissolve")
    return find_edit_op(element == EditElement::Vertex ? "dissolve_vertices" :
                        element == EditElement::Edge ? "dissolve" : "dissolve_faces");
  if (e.action == "mesh.merge_distance") return find_edit_op("merge_distance");
  if (e.action == "edit.delete") return nullptr;  // The Delete action also works on objects.
  for (const EditOpInfo &op : edit_op_table())
    if (e.action == op.keys) return &op;
  return nullptr;
}

template<class UserActions>
std::vector<std::string> palette_chords(const PaletteEntry &e, const Keymap &keymap,
                                        const UserActions &user_actions, const EditOpInfo *op) {
  std::vector<std::string> chords;
  const auto append = [&](const std::string &id) {
    const auto binding = keymap.find(id);
    if (binding == keymap.end()) return;
    for (const KeyChord &chord : binding->second) {
      const auto label = chord_text(chord);
      if (!label.empty() && std::find(chords.begin(), chords.end(), label) == chords.end()) chords.push_back(label);
    }
  };
  append(e.action);
  if (e.action.empty() && op) {
    if (std::string(op->op) == "extrude_edges") append("mesh.extrude");
    else append(op->keys);
  }
  if (!e.command.empty()) {
    const auto command = lower(e.command);
    for (const auto &user : user_actions)
      if (lower(user.command) == command) append(user.id);
  }
  return chords;
}

std::string join_chords(const std::vector<std::string> &chords) {
  std::string text;
  for (const auto &chord : chords) text += (text.empty() ? "" : " / ") + chord;
  return text;
}

/* Aliases and live bindings match after the existing name and category ranks. */
template<class UserActions>
int match_score(const PaletteEntry &e, const std::string &query, const EditOpInfo *op,
                const Keymap &keymap, const UserActions &user_actions) {
  if (query.empty()) return 4;
  const std::string name = lower(e.name), all = name + " " + lower(e.category);
  if (contains_words(all, query)) {
    if (name == query) return 0;
    if (name.compare(0, query.size(), query) == 0) return 1;
    if (name.find(" " + query) != std::string::npos) return 2;
    return 3;
  }
  std::string terms = all;
  if (op) terms += " " + lower(op->label);
  if (e.action == "mesh.merge_center" || e.action == "mesh.merge_distance") terms += " weld";
  if (e.action == "mesh.merge_distance") terms += " remove doubles";
  if (e.action == "mesh.merge_center") terms += " centre";
  if (e.action == "mesh.dissolve") terms += " edges";
  if (e.action == "mesh.fill") terms += " fill holes";
  if (e.action == "mesh.push_pull") terms += " push pull";
  if (e.action == "mesh.triangulate") terms += " triangles";
  return contains_words(terms, query, palette_chords(e, keymap, user_actions, op)) ? 4 : -1;
}

}  // namespace

/* ---- the catalogue ---- */

const std::vector<PaletteEntry> &Editor::palette_entries() {
  if (!palette_entries_.empty()) return palette_entries_;
  /* Names are unique (favorites and recents key on them): the keymap's actions first, then what they don't name. */
  auto add = [this](const PaletteEntry &e) {
    if (!palette_find_built(e.name)) palette_entries_.push_back(e);
  };
  for (const ShortcutAction &a : shortcut_actions()) add({a.label, a.category, "", "", a.id});
  for (int k = 0; k < (int)WindowKind::Count; k++)
    if (!retired_window((WindowKind)k))
      add({std::string(window_title((WindowKind)k)) + " Window", "Windows", "Open it (or show it where it is).", std::string("window ") + window_title((WindowKind)k), ""});
  int nw = 0;
  const Workspace *ws = builtin_workspaces(nw);
  for (int i = 0; i < nw; i++) add({std::string("Layout: ") + ws[i].name, "Layouts", "", std::string("layout ") + ws[i].name, ""});
  for (const char *k : {"Cube", "Sphere", "Icosphere", "Quad Sphere", "Cylinder", "Capsule", "Cone", "Torus", "Plane", "Quad", "Teapot", "Empty", "Directional Light", "Point Light",
                        "Spot Light", "Area Light", "Light Probe Group", "Camera", "Lattice", "Armature"})
    add({std::string("Create ") + k, "Create", "", std::string("create ") + k, ""});
  for (const Curated &c : kCurated) add({c.name, c.category, c.help, c.command, ""});
  /* The user's own (task 0231), unless the line is a curated entry's already (then that entry carries the chord's name). */
  for (const UserAction &a : user_actions_) {
    bool known = false;
    for (const PaletteEntry &e : palette_entries_) known = known || lower(e.command) == lower(a.command);
    if (!known) add({a.label, "Yours", "Your shortcut: " + a.command, a.command, a.id});
  }
  /* Add the preset names after user actions so saved labels such as "quality low" still resolve in favorites and tools. */
  for (const Curated &c : kViewportQuality) add({c.name, c.category, c.help, c.command, ""});
  for (const EditOpInfo &op : edit_op_table()) {
    const std::string id = op.op;
    // Existing actions retain their contextual behavior. Shared bindings still get specific named commands.
    if (id == "merge_distance") continue;
    const auto shortcut = std::find_if(shortcut_actions().begin(), shortcut_actions().end(),
                                      [&](const ShortcutAction &a) { return std::string(a.id) == op.keys; });
    if (shortcut != shortcut_actions().end() && id != "delete" && id != "dissolve_vertices" && id != "dissolve_faces")
      continue;
    std::string name = op.label;
    if (id == "subdivide_edges") name = "Subdivide Edges";
    if (id == "delete") name = "Delete Elements";
    if (palette_find_built(name)) name += " (Edit Mode)";
    // User commands can have arbitrary names. Find an unused label without reassigning an existing favorite.
    for (int n = 2; palette_find_built(name); ++n) name = std::string(op.label) + " (Edit Mode " + std::to_string(n) + ")";
    add({name, "Edit Mesh", op.tip, "edittool " + id, ""});
  }
  return palette_entries_;
}

const PaletteEntry *Editor::palette_find_built(const std::string &name) const {
  for (const PaletteEntry &e : palette_entries_)
    if (lower(e.name) == lower(name)) return &e;
  return nullptr;
}

const PaletteEntry *Editor::palette_find(const std::string &name) {
  palette_entries();
  return palette_find_built(name);  // (any case: the console's favorite <name>)
}

/* The entries answering `query`, best first; with no query, the recent ones first. */
std::vector<const PaletteEntry *> Editor::palette_matches(const std::string &query) {
  const std::string q = lower(query);
  std::vector<std::pair<int, const PaletteEntry *>> scored;
  for (const PaletteEntry &e : palette_entries()) {
    const int s = match_score(e, q, palette_edit_op(e, elem_), keymap_, user_actions_);
    if (s < 0) continue;
    const auto recent = std::find(palette_recent_.begin(), palette_recent_.end(), e.name);
    const int boost = recent == palette_recent_.end() ? 0 : -10 + (int)(recent - palette_recent_.begin());  // (used lately: first)
    scored.push_back({s * 100 + boost, &e});
  }
  std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  std::vector<const PaletteEntry *> out;
  for (auto &s : scored) out.push_back(s.second);
  return out;
}

ActionAvailability Editor::palette_availability(const PaletteEntry &e) {
  if (e.command == "applymods") return apply_modifiers_availability();
  if (e.command == "uv unwrap") return unwrap_availability();
  const EditOpInfo *op = palette_edit_op(e, elem_);
  const auto action = std::find_if(shortcut_actions().begin(), shortcut_actions().end(),
                                   [&](const ShortcutAction &a) { return e.action == a.id; });
  // An explicit palette choice works outside the Scene focus. The edit context still requires a live mesh.
  const bool edit_context = action != shortcut_actions().end() && (action->context == 1 || action->context == 3);
  if (!op && !edit_context) return {};
  if (playing_) return {"The scene is in Play mode.", "Stop Play mode to edit.", ""};
  if (collaboration_view_only()) return {"This scene is view only.", "Request edit access.", ""};
  const GameObject *editing = edit_object();
  if (!edit_mode_ || !editing) return {"This command needs Edit Mode.", "Enter Edit Mode on a mesh first.", ""};
  if (!op) {
    if (e.action == "select.linked_pick" && !scene_hovered_)
      return {"The pointer is outside the Scene view.", "Move it over the mesh.", ""};
    return {};
  }
  if (!edit_op_available(op->op)) {
    const char *mode = (op->elements & 4) ? "Face" : (op->elements & 2) ? "Edge" : "Vertex";
    return {std::string("Switch to ") + mode, "Select Mode.", ""};
  }
  if (modal_.active || pp_.active || xf_.active || knife_.active)
    return {"A modeling tool is in progress.", "Finish it or press Esc.", ""};

  using namespace artist126::modeling;
  const Mesh &mesh = *editing->mesh_filter()->mesh;
  const std::string id = op->op;
  const auto selected_faces_of_size = [&](uint32_t corners, size_t minimum) {
    for (size_t i = 0; i < std::min(mesh.face_count(), face_sel_.size()); ++i)
      if (face_sel_[i] && mesh.face_size(i) == corners && --minimum == 0) return true;
    return false;
  };
  if (id == "merge_center" || id == "connect") {
    if (!has_selected_vertices(vert_sel_, mesh.vert_count(), 2))
      return {"Too few vertices selected.", "Select at least two vertices.", ""};
  }
  if (id == "loopcut") {
    if (edge_sel_.size() != 1 || !has_selected_edge(edge_sel_, mesh.edge_cache(), mesh.vert_count()))
      return {"Loop Cut needs one edge.", "Select exactly one edge.", ""};
  }
  if (id == "follow" && elem_ == EditElement::Edge && (!follow_pick_.active || follow_pick_.obj != editing->id))
    return {"No sweep face picked.", "Pick a face with Follow in Face Select Mode first.", ""};
  if (id == "bevel" || id == "subdivide_edges" || id == "select_loop" || id == "select_ring" || id == "edge_split" ||
      id == "collapse" ||
      (elem_ == EditElement::Edge && (id == "dissolve" || id == "extrude_edges" || id == "spin" || id == "pipe" ||
                                    id == "bridge" || id == "follow" || id == "delete"))) {
    if (edge_sel_.empty() || !has_selected_edge(edge_sel_, mesh.edge_cache(), mesh.vert_count()))
      return {"No edge selected.", "Select an edge.", ""};
  }
  if (id == "shrink_fatten" || id == "to_sphere" || id == "randomize" || id == "origin_to_selection") {
    if (!has_selected_vertices(vert_sel_, mesh.vert_count(), 1))
      return {"No mesh elements selected.", "Select vertices, edges or faces.", ""};
  }
  if (elem_ == EditElement::Vertex &&
      (id == "dissolve_vertices" || id == "extrude_edges" || id == "spin" || id == "smooth" || id == "delete")) {
    if (!has_selected_vertices(vert_sel_, mesh.vert_count(), 1)) return {"No vertex selected.", "Select a vertex.", ""};
  }
  if (id == "pipe" && elem_ == EditElement::Vertex && !has_selected_vertices(vert_sel_, mesh.vert_count(), 2))
    return {"No path selected.", "Select at least two connected vertices.", ""};
  if (id == "tris_to_quads" && !selected_faces_of_size(3, 2))
    return {"Too few triangles selected.", "Select at least two adjacent triangles.", ""};
  if (id == "grid" && !selected_faces_of_size(4, 1))
    return {"No quad selected.", "Select a four-sided face.", ""};
  if (id == "bridge" && elem_ == EditElement::Face) {
    const auto end = face_sel_.begin() + std::min(mesh.face_count(), face_sel_.size());
    if (std::count(face_sel_.begin(), end, 1) < 2)
      return {"Too few faces selected.", "Select faces in two separate regions.", ""};
  }
  if (id == "triangulate_faces") {
    if (!has_selected_face(face_sel_, mesh.face_offsets, 4))
      return {"No polygon selected.", "Select a face with at least four corners.", ""};
  }
  else if (elem_ == EditElement::Face && (op->elements == 4 || id == "follow" || id == "delete") &&
           id != "shade_smooth" && id != "shade_flat" && !has_selected_face(face_sel_, mesh.face_offsets, 3))
    return {"No face selected.", "Select a face.", ""};
  return {};
}

void Editor::palette_run(const PaletteEntry &e) {
  const auto state = palette_availability(e);
  if (!state.enabled()) {
    Log::warn("%s: %s", e.name.c_str(), state.explanation().c_str());
    return;
  }
  palette_recent_.erase(std::remove(palette_recent_.begin(), palette_recent_.end(), e.name), palette_recent_.end());
  palette_recent_.insert(palette_recent_.begin(), e.name);
  if (palette_recent_.size() > 10) palette_recent_.resize(10);
  last_palette_command_ = e.action.empty() ? e.command : "action " + e.action;
  if (e.action == "mesh.loop_cut") edit_tool("loopcut");  // A named command uses the selected edge.
  else if (!e.action.empty()) {
    action_asked_for_ = true;  // (task 0260: an action named here is meant, whatever window has the keyboard)
    run_action(e.action);
    action_asked_for_ = false;
  }
  else run_console_command(e.command);
}

/* ---- favorites (per layout) ---- */

std::vector<std::string> &Editor::favorites() { return favorites_[workspace_]; }

bool Editor::toggle_favorite(const std::string &name) {
  std::vector<std::string> &f = favorites();
  auto it = std::find(f.begin(), f.end(), name);
  if (it != f.end()) {
    f.erase(it);
    Log::info("Quick Favorites: %s removed", name.c_str());
    return false;
  }
  f.push_back(name);
  Log::info("Quick Favorites (%s): %s added - Shift+Q lists them", workspace_.c_str(), name.c_str());
  return true;
}

/* A menu row right-clicked (ui::Context::favorite_request): its command, found by its label, offered a place - the
 * favorites, or the Wheel's set for where the mouse is (task 0230). */
void Editor::take_favorite_request() {
  if (ui_.favorite_request.empty()) return;
  const std::string label = ui_.favorite_request;
  ui_.favorite_request.clear();
  const PaletteEntry *found = nullptr;
  for (const std::string &n : {label, "Layout: " + label, "Create " + label, label + " Window"})
    if (!found) found = palette_find(n);
  if (!found) {
    Log::info("Quick Favorites: \"%s\" has no command of its own to keep (the palette, Ctrl+K, lists those that do)", label.c_str());
    return;
  }
  open_command_ctx(found->name);
}

/* The small menu for a command: Add to (or Remove from) Quick Favorites, Add to the Wheel - the set for where the
 * mouse is. */
void Editor::open_command_ctx(const std::string &name) {
  command_ctx_ = name;
  command_ctx_mode_ = wheel_mode_at(ui_.in.mx, ui_.in.my);
  ui_.close_popups();
  ui_.open_popup(ui_.id("command_ctx"), {ui_.in.mx, ui_.in.my, 0, 0});
}

void Editor::command_ctx_run(int item, const std::string &panel) {
  const PaletteEntry *e = palette_find(command_ctx_);
  if (!e) return;
  if (item == 0) toggle_favorite(e->name);
  else if (item == 1) wheel_add(command_ctx_mode_, e->name, "", panel);  // (task 0291: `panel` is the ring here)
  else if (item == 2) panel_add(panel.empty() ? panel_free_name() : panel, e->name);  // (task 0231)
  else if (item == 3) capture_shortcut_for(std::string(e->name));  // (a copy: the capture may rebuild the palette)
  ui_.close_popups();
}

/* ---- the popups ---- */

void Editor::open_palette() {
  palette_query_.clear();
  palette_sel_ = palette_first_ = 0;
  const Recti anchor{fb_.width / 2 - ui_.px(260), ui_.row_h() * 3, ui_.px(520), 0};
  ui_.close_popups();
  ui_.open_popup(ui_.id("command_palette"), anchor);
}

void Editor::open_favorites() {
  ui_.close_popups();
  ui_.open_popup(ui_.id("quick_favorites"), {ui_.in.mx, ui_.in.my, 0, 0});
}

void Editor::draw_command_palette() {
  auto &u = ui_;
  u.popup(u.id("command_palette"), std::min(u.px(520), u.canvas.width()), [this] { draw_palette_body(); });
  u.popup(u.id("command_ctx"), u.px(280), [this] {  // (task 0230)
    auto &u = ui_;
    const PaletteEntry *e = palette_find(command_ctx_);
    if (!e) return;
    u.menu_label(e->name);
    const bool fav = std::find(favorites().begin(), favorites().end(), e->name) != favorites().end();
    if (u.menu_item(fav ? "Remove from Quick Favorites" : "Add to Quick Favorites")) command_ctx_run(0);
    const std::vector<std::string> rings = wheel_ring_choices(command_ctx_mode_);
    if (rings.size() < 2 && u.menu_item("Add to the Wheel (" + command_ctx_mode_ + ")")) command_ctx_run(1);
    if (rings.size() >= 2)  // (task 0291: into one of the set's rings too)
      u.submenu("Add to the Wheel (" + command_ctx_mode_ + ")", u.px(220), [this, rings] {
        for (size_t i = 0; i < rings.size(); i++)
          if (ui_.menu_item(rings[i])) command_ctx_run(1, i == 0 ? std::string() : rings[i]);
      });
    u.submenu("Add to My Tools", u.px(220), [this] {  // (task 0231)
      auto &u = ui_;
      for (const CustomPanel &p : std::vector<CustomPanel>(panels_))
        if (u.menu_item(p.name)) command_ctx_run(2, p.name);
      if (u.menu_item("New Panel")) command_ctx_run(2, panel_free_name());
    });
    if (u.menu_item("Assign Shortcut...")) command_ctx_run(3);
    u.favorite_request.clear();  // (a right-click on these rows is nothing)
  });
  u.popup(u.id("quick_favorites"), u.px(300), [this] {
    auto &u = ui_;
    u.menu_label("Quick Favorites (" + workspace_ + ")");
    if (favorites().empty()) u.menu_label("Right-click a command in the palette (" + key("edit.palette") + ") or a menu row");
    for (const std::string &n : std::vector<std::string>(favorites())) {
      const PaletteEntry *e = palette_find(n);
      if (!e) continue;
      const auto keys = join_chords(palette_chords(*e, keymap_, user_actions_, palette_edit_op(*e, elem_)));
      const auto state = palette_availability(*e);
      if (u.menu_item(e->name, keys.empty() ? nullptr : keys.c_str(), false, state.enabled(), ui::Icon::None,
                      state.explanation().c_str())) {
        palette_run(*e);
        return;
      }
      u.note_lesson(state.lesson);
      if (!u.hovered(u.last_widget()) || !u.in.pressed[1]) continue;
      toggle_favorite(e->name);
      u.favorite_request.clear();  // (this right-click removed it: not added back)
    }
  });
}

void Editor::draw_palette_body() {
  auto &u = ui_;
  if (u.in.key_pressed[KEY_ESCAPE]) {  // (the field would take Esc as "undo the typing" and stay open)
    u.in.key_pressed[KEY_ESCAPE] = false;
    u.close_popups();
    return;
  }
  u.in.key_pressed[KEY_TAB] = false;  // (Tab would move the keyboard to a field behind the palette)
  Recti sr = u.popup_row(u.row_h() + u.px(8));
  const ui::Id fid = u.id("palette_query");
  if (!u.editing(fid)) u.begin_edit(fid, palette_query_, false);
  bool committed = false;
  // Enter and a click outside the field both commit even unchanged text.
  const auto before = palette_query_;
  u.text_field(fid, sr.shrink(u.px(3)), palette_query_, &committed, "Type a command: hair, unwrap, render...");
  if (palette_query_ != before) palette_sel_ = palette_first_ = 0;
  const auto found = palette_matches(palette_query_);
  const int count = (int)found.size();
  if (!count) {
    const Recti empty = u.popup_row();
    u.label(empty, "0 matches. Try another name, category or shortcut.", u.theme.text_dim, ui::Align::Center);
    if (u.record_buttons) u.button_rects["palette:0 matches"] = empty;
    return;
  }
  const int room = (u.canvas.height() - u.px(16)) / u.row_h() - 3;
  const int shown = std::min(count, std::clamp(room, 1, 14));
  const Recti list{sr.x, sr.bottom(), sr.w, (shown + 2) * u.row_h()};
  if (u.hovered(list) && u.in.wheel_y != 0) {
    const int step = (int)std::clamp(u.in.wheel_y * 3, -float(count), float(count));
    palette_first_ -= step ? step : (u.in.wheel_y > 0 ? 1 : -1);
    palette_first_ = std::clamp(palette_first_, 0, count - shown);
    palette_sel_ = std::clamp(palette_sel_, palette_first_, palette_first_ + shown - 1);
    u.in.wheel_y = 0;
    u.redraw = true;
  }
  if (u.in.key_pressed[KEY_PAGE_DOWN]) palette_sel_ += shown;
  if (u.in.key_pressed[KEY_PAGE_UP]) palette_sel_ -= shown;
  if (u.in.key_pressed[KEY_DOWN]) ++palette_sel_;
  if (u.in.key_pressed[KEY_UP]) --palette_sel_;
  palette_sel_ = std::clamp(palette_sel_, 0, count - 1);
  palette_first_ = std::clamp(palette_first_, std::max(0, palette_sel_ - shown + 1), std::min(palette_sel_, count - shown));
  const auto &selected = *found[(size_t)palette_sel_];
  const auto state = palette_availability(selected);
  if (committed && u.in.key_pressed[KEY_ENTER] && state.enabled()) {
    u.close_popups();
    palette_run(selected);
    return;
  }
  const auto count_text = strprintf("%d-%d of %d %s", palette_first_ + 1, palette_first_ + shown, count,
                                   count == 1 ? "match" : "matches");
  const Recti summary = u.popup_row();
  u.label(summary, count_text, u.theme.text_dim, ui::Align::Center);
  if (u.record_buttons) u.button_rects["palette:" + count_text] = summary;
  for (int i = palette_first_; i < palette_first_ + shown; i++) {
    const PaletteEntry &e = *found[(size_t)i];
    const EditOpInfo *op = palette_edit_op(e, elem_);
    const auto keys = join_chords(palette_chords(e, keymap_, user_actions_, op));
    const bool fav = std::find(favorites().begin(), favorites().end(), e.name) != favorites().end();
    Recti row = u.popup_row();
    const auto availability = palette_availability(e);
    if (u.record_buttons) u.button_rects["palette:" + e.name] = row;
    if (i == palette_sel_) u.canvas.fill_rect(row, u.theme.selection);
    const std::string right = (availability.enabled() ? e.category : "Unavailable") + (keys.empty() ? "" : "   " + keys);
    const int pad = u.px(10), rw = std::min(row.w / 2, u.font.text_width(right));
    u.label({row.x + pad, row.y, std::max(0, row.w - rw - 3 * pad), row.h}, (fav ? "* " : "") + e.name,
            availability.enabled() ? u.theme.text_bright : u.theme.text_dim);
    u.label({row.right() - pad - rw, row.y, rw, row.h}, right, u.theme.text_dim, ui::Align::Right);
    u.mark_widget(row);
    const auto help = !e.help.empty() ? e.help : op ? std::string(op->tip) : e.category + ": " + e.name + ".";
    const std::string shortcut = keys.empty() ? "" : "\nShortcuts: " + keys;
    u.tooltip((availability.enabled() ? help : availability.explanation()) + shortcut + "\nRight-click: Quick Favorites or the Wheel.");
    if (u.hovered(row) && u.in.pressed[1]) { open_command_ctx(e.name); return; }
    if (!u.hovered(row) || !u.in.released[0]) continue;
    palette_sel_ = i;
    if (!availability.enabled()) { u.redraw = true; continue; }
    u.close_popups();
    palette_run(e);
    return;
  }
  const auto current = palette_availability(*found[(size_t)palette_sel_]);
  const auto hint = current.enabled() ? "Use the arrows or scroll to browse." : current.explanation();
  const Recti footer = u.popup_row();
  u.label(footer, hint, current.enabled() ? u.theme.text_dim : u.theme.warning, ui::Align::Center);
  if (u.record_buttons) u.button_rects["palette:" + hint] = footer;
}

/* ---- the console: palette <query> lists, palette run <query> runs the best, favorite <name> toggles ---- */

void Editor::palette_command(const std::vector<std::string> &t, const std::string &line) {
  const bool run = t.size() > 1 && lower(t[1]) == "run";
  const size_t at = line.find(t[0]) + t[0].size() + (run ? line.substr(line.find(t[0]) + t[0].size()).find(t[1]) + t[1].size() : 0);
  std::string q = at < line.size() ? line.substr(at) : "";
  while (!q.empty() && q.front() == ' ') q.erase(0, 1);
  if (t[0] == "favorite") {
    if (const PaletteEntry *e = palette_find(q)) toggle_favorite(e->name);
    else Log::warn("favorite: no command named \"%s\" (palette %s lists matches)", q.c_str(), q.c_str());
    return;
  }
  const std::vector<const PaletteEntry *> found = palette_matches(q);
  if (run && !found.empty()) {
    palette_run(*found[0]);
    return;
  }
  for (size_t i = 0; i < found.size() && i < 10; i++) {
    const auto &e = *found[i];
    const auto keys = join_chords(palette_chords(e, keymap_, user_actions_, palette_edit_op(e, elem_)));
    const auto detail = keys.empty() && !e.command.empty() ? "console: " + e.command : keys;
    Log::info("  %s  (%s)   %s", e.name.c_str(), e.category.c_str(), detail.c_str());
  }
  if (found.empty()) Log::info("palette: nothing matches \"%s\"", q.c_str());
}

/* ---- the status bar's hints ---- */

/* statusbar_hint(): the hint table in hints.cpp (task 0254). */

/* The hint in the status bar's middle, and the last action with Undo beside it (Nielsen: system status, undo). */
void Editor::draw_statusbar_hint(const Recti &r) {
  auto &u = ui_;
  int x = r.x;
  if (!undo_.empty() && r.w > u.px(140)) {
    const Recti undo_r{x, r.y, u.px(50), r.h};  // (round 509: the strip's whole height - a row, not 2 px less)
    /* The label before the button: a click undoes the last step, which can leave the stack empty (round 433's soak:
     * back() on the emptied vector - undefined; the debug build's assertion caught it). */
    const std::string label = undo_.back().label;
    if (u.record_buttons) u.button_rects["status:Undo"] = undo_r;
    if (u.button(undo_r, "Undo")) undo();
    u.tooltip("Undo the last scene step: " + label + ". Open History to check the shortcut target.");
    const std::string last = "Last: " + label;
    const int lw = std::min(u.font.text_width(last), r.w / 4);
    const Recti last_r{undo_r.right() + u.px(6), r.y, lw, r.h};
    u.canvas.text_ellipsis(u.font, last_r.x, r.y + (r.h - u.font.line_height()) / 2, lw, last, u.theme.text_dim);
    u.mark_widget(last_r);
    if (u.record_buttons) u.button_rects["status:Last"] = last_r;
    u.tooltip("The History window: every step, a click goes back to it.");
    if (u.hovered(last_r) && u.in.pressed[0]) dock_open(WindowKind::History);  // (task 0254)
    x = undo_r.right() + u.px(18) + lw;
  }
  /* Task 0270: ? beside the hint opens the Learn lesson for what is under way (the hint row's topic). */
  if (r.right() - x > u.px(80)) {
    const int qs = r.h;
    const Recti qr{x, r.y, qs, qs};
    if (u.record_buttons) u.button_rects["status:?"] = qr;
    if (u.button(qr, "?")) open_hint_lesson();
    const auto chord = key("window.learn");
    u.tooltip("Open Learn for this task: " + std::string(lesson(hint_lesson()).title) + (chord.empty() ? "" : " (" + chord + ")"));
    x = qr.right() + u.px(6);
  }
  const int w = r.right() - x;
  if (!guidance_.hints) return;
  if (u.record_buttons && w > u.px(40)) u.button_rects["status:hint"] = {x, r.y, w, r.h};
  if (w > u.px(40)) u.canvas.text_ellipsis(u.font, x, r.y + (r.h - u.font.line_height()) / 2, w, statusbar_hint(), u.theme.text_dim);
}

std::string Editor::favorites_prefs_text() const {
  std::string s, recent;
  for (const std::string &r : palette_recent_) recent += (recent.empty() ? "" : ";") + r;
  s += "palette_recent=" + recent + "\n";
  for (const auto &kv : favorites_) {
    if (kv.second.empty()) continue;
    std::string line = "favorites=" + kv.first + "|";
    for (size_t i = 0; i < kv.second.size(); i++) line += (i ? ";" : "") + kv.second[i];
    s += line + "\n";
  }
  return s;
}

void Editor::load_favorites_pref(const std::string &v) {
  const size_t bar = v.find('|');
  if (bar == std::string::npos) return;
  favorites_[v.substr(0, bar)] = split_list(v.substr(bar + 1), ';');
}

std::string Editor::statusbar_text_for_test() const {
  return statusbar_hint() + (undo_.empty() ? std::string() : "  ||  Last: " + undo_.back().label);
}

}  // namespace bl
