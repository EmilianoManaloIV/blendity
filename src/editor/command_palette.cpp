// SPDX-License-Identifier: GPL-2.0-or-later
// The interaction pass's first round (task 0189, ADR 0060): the command palette (Ctrl+K or F3: every command, typed
// for, with its shortcut - VS Code's palette, Blender's F3 search), Quick Favorites (Shift+Q: the commands you put
// there, per layout - Blender's Q menu) and the status bar's hints for what the mouse and keys do where it is
// (Blender 2.8's status bar). The commands are the keymap's actions and the console's lines: nothing new to wire.
#include "editor.h"
#include "learn.h"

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

/* How well `name` answers `query` (lower case): -1 no match; lower is better - the name starts with it, a word of it
 * does, it is inside; every word of the query must be in the name or the category. */
int match_score(const PaletteEntry &e, const std::string &query) {
  if (query.empty()) return 3;
  const std::string name = lower(e.name), all = name + " " + lower(e.category);
  size_t at = 0;
  while (at < query.size()) {
    const size_t sp = std::min(query.size(), query.find(' ', at));
    const std::string word = query.substr(at, sp - at);
    if (!word.empty() && all.find(word) == std::string::npos) return -1;
    at = sp + 1;
  }
  if (name.compare(0, query.size(), query) == 0) return 0;
  if (name.find(" " + query) != std::string::npos) return 1;
  return 2;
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
    if ((WindowKind)k != WindowKind::Research)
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
    const int s = match_score(e, q);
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
  return e.command == "uv unwrap" ? unwrap_availability() : ActionAvailability{};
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
  if (!e.action.empty()) {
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
      const std::string keys = e->action.empty() ? std::string() : shortcut_text(e->action);
      const auto state = palette_availability(*e);
      if (u.menu_item(e->name, keys.empty() ? nullptr : keys.c_str(), false, state.enabled(), ui::Icon::None,
                      state.explanation().c_str())) {
        palette_run(*e);
        return;
      }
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
    u.label(empty, "0 matches. Try another name or category.", u.theme.text_dim, ui::Align::Center);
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
    const std::string keys = e.action.empty() ? std::string() : shortcut_text(e.action);
    const bool fav = std::find(favorites().begin(), favorites().end(), e.name) != favorites().end();
    Recti row = u.popup_row();
    const auto availability = palette_availability(e);
    if (u.record_buttons) u.button_rects["palette:" + e.name] = row;
    if (i == palette_sel_) u.canvas.fill_rect(row, u.theme.selection);
    const std::string right = availability.enabled() ? e.category + (keys.empty() ? "" : "   " + keys) : "Unavailable";
    const int pad = u.px(10), rw = std::min(row.w / 2, u.font.text_width(right));
    u.label({row.x + pad, row.y, std::max(0, row.w - rw - 3 * pad), row.h}, (fav ? "* " : "") + e.name,
            availability.enabled() ? u.theme.text_bright : u.theme.text_dim);
    u.label({row.right() - pad - rw, row.y, rw, row.h}, right, u.theme.text_dim, ui::Align::Right);
    u.mark_widget(row);
    const auto help = e.help.empty() ? e.category + ": " + e.name + "." : e.help;
    u.tooltip((availability.enabled() ? help : availability.explanation()) + "\nRight-click: Quick Favorites or the Wheel.");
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
  for (size_t i = 0; i < found.size() && i < 10; i++)
    Log::info("  %s  (%s)%s", found[i]->name.c_str(), found[i]->category.c_str(),
              found[i]->action.empty() ? ("   console: " + found[i]->command).c_str() : ("   " + shortcut_text(found[i]->action)).c_str());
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
    u.tooltip("Undo " + label + " (" + key("edit.undo") + ").");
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
    u.tooltip("The Learn lesson for this: " + std::string(lesson(hint_lesson()).title) + " (" + key("window.learn") + " opens Learn).");
    x = qr.right() + u.px(6);
  }
  const int w = r.right() - x;
  if (!guidance_.hints) return;
  if (u.record_buttons && w > u.px(40)) u.button_rects["status:hint"] = {x, r.y, w, r.h};
  if (w > u.px(40)) u.canvas.text_ellipsis(u.font, x, r.y + (r.h - u.font.line_height()) / 2, w, statusbar_hint(), u.theme.text_dim);
}

/* Task 0270: the lesson a hint row belongs to, by a word of its title; the shortcut sheet when nothing fits. */
int Editor::hint_lesson() const {
  static const std::pair<const char *, const char *> kTopics[] = {
      {"sculpt", "Sculpting"}, {"remesh job", "Sculpting"}, {"hidden faces", "Sculpting"}, {"paint", "Painting the Surface"},
      {"mesh maps job", "Painting the Surface"}, {"surface job", "Painting the Surface"}, {"strokes", "Stylized Environments"},
      {"scatter", "Stylized Environments"}, {"weight paint", "Modifiers vs Components"}, {"edit mode", "Edit Mode"},
      {"knife", "Advanced Modeling Tools"}, {"push/pull", "Points, Lines, N-gons"}, {"operator modal", "Bevel, Bridge"},
      {"transform modal", "Move, Rotate, Scale"}, {"gizmo drag", "Move, Rotate, Scale"}, {"uv editor", "UV Mapping"},
      {"draw", "Points, Lines, N-gons"}, {"sketch", "Drawing in Perspective"}, {"wheel", "Customizing the Editor"},
      {"record", "Modifiers vs Components"}, {"baking", "Baked and Realtime Lighting"}, {"rendering", "Render Engines"},
      {"pilot", "Cameras and Projection"}, {"edit origin", "Move, Rotate, Scale"}, {"object tools", "Navigating the Scene View"}};
  const std::string row = hint_row_now().name;
  const char *want = "Navigating the Scene View";
  for (const auto &t : kTopics)
    if (row == t.first) want = t.second;
  for (int i = 0; i < lesson_count(); i++)
    if (std::string(lesson(i).title).find(want) != std::string::npos) return i;
  return 2;  // (the shortcut sheet)
}

void Editor::open_hint_lesson() {
  lesson_ = hint_lesson();
  dock_open(WindowKind::Learn);
  hci_log("hint help: " + std::string(lesson(lesson_).title));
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
