// SPDX-License-Identifier: GPL-2.0-or-later
// The Project window, Unity's way: a folder tree of Assets on the left (each
// folder a drop target), the current folder's files on the right. Assets are
// organised by dragging them onto folders, renamed with F2 (a material's
// file name is its name, both ways) and deleted to the Recycle Bin / Trash
// with Delete. Moving or renaming a material or image keeps every reference
// to it working: the shared material instances, texture paths and the
// .scene files that mention it.
#include "editor.h"
#include "../scene/blockout_object.h"
#include "../texture/procedural_texture.h"

#include <algorithm>
#include <unordered_set>

namespace bl {

using ui::Icon;

static std::string clean_name(std::string s) {
  for (char &c : s)
    if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
  while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
  while (!s.empty() && s.front() == ' ') s.erase(s.begin());
  return s;
}

/* `path` is `dir` or inside it (absolute paths, '/' or '\' separators). */
static bool path_inside(std::string path, std::string dir) {
  std::replace(path.begin(), path.end(), '\\', '/');
  std::replace(dir.begin(), dir.end(), '\\', '/');
  return path == dir || (path.size() > dir.size() && path.compare(0, dir.size(), dir) == 0 && path[dir.size()] == '/');
}

const std::vector<std::string> &Editor::material_asset_paths() {
  if (ui_.time - material_paths_listed_ < 2.0 && material_paths_listed_ > 0) return material_paths_;
  material_paths_listed_ = std::max(1e-3, ui_.time);
  material_paths_.clear();
  /* Round 418: Assets' own project-relative path worked out once, each file's as that plus its path inside Assets (two
   * canonical-path lookups per .mat had been 150 ms for a project of 870 materials, every two seconds the window was
   * open and for every material looked up by name). */
  std::string assets_rel = make_asset_relative(assets_dir_);
  const bool rel_ok = assets_rel != assets_dir_;  // (made relative: the files' paths follow it)
  std::replace(assets_rel.begin(), assets_rel.end(), '\\', '/');
  for (const std::string &f : fs::find_files(assets_dir_, ".mat"))
    material_paths_.push_back(rel_ok ? assets_rel + "/" + f : make_asset_relative(fs::join(assets_dir_, f)));
  for (std::string &p : material_paths_) std::replace(p.begin(), p.end(), '\\', '/');
  /* Round 485 (task 0461): a package still unpacking has no GUID table yet - a .mat read now finds none of its
   * textures. Its folder's files are left out until it has landed (poll_unity_package asks for a fresh list then). */
  const std::string unpacking = pkg_job_ ? pkg_job_->into_rel + "/" : std::string();
  const auto inside = [&](const std::string &p) { return !unpacking.empty() && p.compare(0, unpacking.size(), unpacking) == 0; };
  material_paths_.erase(std::remove_if(material_paths_.begin(), material_paths_.end(), inside), material_paths_.end());
  std::sort(material_paths_.begin(), material_paths_.end());
  return material_paths_;
}

void Editor::refresh_project_assets() {
  invalidate_project_listing();
  std::unordered_map<std::string, std::pair<const Material *, uint64_t>> refreshed;
  refresh_native_material_assets([&](const Material &m, uint64_t previous) {
    refreshed[m.asset_path] = {&m, previous};
  });
  if (!refreshed.empty()) visit_material_states([&](Material &m) {
    const auto it = refreshed.find(material_history_path(m));
    if (it == refreshed.end() || m.version != it->second.second) return;
    const Material &fresh = *it->second.first;
    if (m.asset_redirect_start == fresh.asset_redirect_start) m = fresh;
  });
  if (scene_ && !refreshed.empty()) reconcile_live_link_material_ids(*scene_);
  invalidate_material_textures();
  ui_.redraw = true;
}

void Editor::invalidate_project_listing() {
  project_listed_ = -100;
  material_paths_listed_ = -100;
  anim_clip_paths_listed_ = -100;
  seq_paths_listed_ = -100;
}

/* Animation clips moved (task 0059): the library, every Animation component naming one - in the scene and in every
 * undo / redo state, which aren't shared like materials - and the clips' texts the undo states keep. */
void Editor::retarget_clip_references(const std::string &from, const std::string &to) {
  retarget_clip_assets(from, to);
  retarget_sequence_assets(from, to);
  seq_paths_listed_ = -100;  // (the files have moved already: the listing is walked again)
  for (const std::string &p : seq_paths()) sequence_asset(p);  // (every sequence loaded: the ones naming a moved clip follow it)
  retarget_sequence_clips(from, to);
  save_dirty_sequence_assets();
  auto moved_seq_text = [&](std::pair<std::string, std::string> &kv) {
    if (fs::extension(kv.first) != ".seq") return;
    Sequence s;
    if (!load_sequence_text(kv.second, s)) return;
    for (SeqTrack &t : s.tracks)
      for (SeqInstance &i : t.items) {
        std::replace(i.clip.begin(), i.clip.end(), '\\', '/');
        if (i.clip == from || (i.clip.size() > from.size() && i.clip.compare(0, from.size(), from) == 0 && i.clip[from.size()] == '/'))
          i.clip = to + i.clip.substr(from.size());
      }
    kv.second = save_sequence_text(s);
  };
  auto moved = [&](std::string &p) {
    std::replace(p.begin(), p.end(), '\\', '/');
    const bool under = p == from || (p.size() > from.size() && p.compare(0, from.size(), from) == 0 && p[from.size()] == '/');
    if (under) p = to + p.substr(from.size());
  };
  auto fix_scene = [&](Scene *s) {
    if (!s) return;
    moved(s->sequence);  // (the scene's own, task 0070)
    s->for_each([&](GameObject &g) {
      if (Animation *an = g.get<Animation>()) moved(an->clip);
      if (Sequencer *sq = g.get<Sequencer>()) moved(sq->sequence);
      // Blockout rebuilds use these project paths even after Undo or Unbake.
      if (auto *b = g.get<Blockout>()) for (auto &path : b->material) moved(path);
      if (auto *b = g.get<BlockoutBaked>()) for (auto &path : b->material) moved(path);
      if (auto *part = g.get<BlockoutLeaf>()) moved(part->material);
      if (auto *p = g.get<BlockoutPiece>()) {
        for (auto &path : p->material) moved(path);
        for (auto &face : p->face_surfaces) moved(face.material);
      }
    });
  };
  fix_scene(scene_.get());
  fix_scene(stable_.get());
  for (std::vector<UndoState> *list : {&undo_, &redo_})
    for (UndoState &u : *list) {
      fix_scene(u.scene.get());
      for (auto &kv : u.clips) moved(kv.first), moved_seq_text(kv);
    }
  for (auto &kv : clip_before_) moved(kv.first), moved_seq_text(kv);
  anim_clip_paths_listed_ = -100;
  seq_paths_listed_ = -100;
}

/* Every reference to `from` (a file or a folder, project-relative) now points at `to`. */
void Editor::retarget_asset_references(const std::string &from, const std::string &to) {
  retarget_material_assets(from, to);
  retarget_texture_assets(from, to);
  retarget_clip_references(from, to);
  std::unordered_set<Material *> visited;
  auto fix = [&](Material &m) {
    if (!visited.insert(&m).second) return;
    bool changed = false;
    auto move_path = [&](std::string &path) {
      std::string p = path;
      std::replace(p.begin(), p.end(), '\\', '/');
      if (p == from || (p.size() > from.size() && p.compare(0, from.size(), from) == 0 && (p[from.size()] == '/' || p[from.size()] == '#'))) {
        path = to + p.substr(from.size());
        changed = true;
      }
    };
    for (TextureRef *t : {&m.base_map, &m.metallic_map, &m.roughness_map, &m.normal_map, &m.emission_map,
                          &m.toon_ramp_map, &m.shade_map, &m.toon_shadow_bias_map, &m.toon_specular_map,
                          &m.toon_rim_map, &m.face_shadow_map, &m.line_map, &m.hatch_map, &m.lil.shadow_color_tex,
                          &m.lil.strength_mask, &m.lil.border_mask, &m.lil.shadow2_color_tex, &m.lil.rim_color_tex,
                          &m.lil.backlight_tex, &m.lil.matcap_tex, &m.lil.matcap_mask, &m.lil.emission_map,
                          &m.lil.emission_blend_mask}) move_path(t->path);
    for (TextureRef &t : m.engine_maps) move_path(t.path);
    for (std::string *path : {&m.axis_top, &m.axis_side, &m.axis_bottom, &m.axis_high}) move_path(*path);
    if (changed) m.touch();
  };
  visit_material_states(fix, true);
  for (auto &kv : loaded_material_assets()) fix(*kv.second);
  invalidate_material_textures();
  const size_t files = retarget_scene_files(assets_dir_, from, to);
  if (files) Log::info("Updated %zu scene file(s) that referred to %s", files, from.c_str());
  save_dirty_material_assets();
}

bool Editor::move_project_entry(const std::string &from, const std::string &to_dir, const std::string &new_name) {
  if (from.empty() || !fs::exists(from)) return false;
  const std::string name = new_name.empty() ? fs::filename(from) : new_name;
  const std::string to = fs::join(to_dir, name);
  if (to == from || fs::normalize(to) == fs::normalize(from)) return false;
  if (fs::is_dir(from) && path_inside(fs::normalize(to_dir), fs::normalize(from))) {
    Log::warn("Can't move a folder into itself");
    return false;
  }
  if (!path_inside(fs::normalize(to_dir), fs::normalize(project_root_))) {
    Log::warn("Assets stay inside the project");
    return false;
  }
  if (fs::exists(to)) {
    Log::warn("'%s' already exists there", name.c_str());
    return false;
  }
  save_dirty_material_assets();  // the file on disk is up to date before it moves
  if (!fs::move(from, to)) {
    Log::error("Could not move %s", from.c_str());
    return false;
  }
  std::string rf = make_asset_relative(from), rt = make_asset_relative(to);
  std::replace(rf.begin(), rf.end(), '\\', '/');
  std::replace(rt.begin(), rt.end(), '\\', '/');
  retarget_asset_references(rf, rt);
  if (path_inside(project_selected_, from)) project_selected_ = to + project_selected_.substr(from.size());
  if (path_inside(project_dir_, from)) project_dir_ = to + project_dir_.substr(from.size());
  invalidate_project_listing();
  Log::info("%s -> %s", rf.c_str(), rt.c_str());
  return true;
}

bool Editor::rename_project_entry(const std::string &path, const std::string &new_name_in) {
  std::string base = clean_name(new_name_in);
  if (base.empty()) return false;
  const bool dir = fs::is_dir(path);
  const std::string ext = dir ? "" : fs::extension(path);
  /* Typing the extension again is fine; leaving it off keeps it (Unity hides it). */
  if (!ext.empty() && to_lower(fs::extension(base)) == ext) base = base.substr(0, base.size() - ext.size());
  const std::string name = base + (dir ? "" : fs::filename(path).substr(fs::filename(path).size() - ext.size()));
  if (name == fs::filename(path)) return true;
  return move_project_entry(path, fs::parent(path), name);
}

std::string Editor::create_project_folder(const std::string &dir_in) {
  const std::string dir = dir_in.empty() || !path_inside(fs::normalize(dir_in), fs::normalize(assets_dir_)) ? assets_dir_ : dir_in;
  std::string p = fs::join(dir, "New Folder");
  for (int i = 1; fs::exists(p); i++) p = fs::join(dir, strprintf("New Folder %d", i));
  if (!fs::make_dirs(p)) {
    Log::error("Could not create %s", p.c_str());
    return std::string();
  }
  invalidate_project_listing();
  return p;
}

bool Editor::delete_project_entry(const std::string &path) {
  if (path.empty() || !fs::exists(path)) return false;
  /* Only what the Project window shows: inside Assets or the screenshots (not those folders themselves). The
   * research folder is the user's and no longer shown (task 0034). */
  const std::string np = fs::normalize(path);
  bool deletable = false;
  for (const std::string &root : {assets_dir_, screenshots_dir_})
    deletable = deletable || (path_inside(np, fs::normalize(root)) && np != fs::normalize(root));
  if (!deletable) {
    Log::warn("Only things inside Assets or Screenshots can be deleted here");
    return false;
  }
  save_dirty_material_assets();
  save_dirty_texture_assets();  // the trash keeps the last edits
  std::string rel = make_asset_relative(path);
  std::replace(rel.begin(), rel.end(), '\\', '/');
  std::string err;
  if (!fs::move_to_trash(path, &err)) {
    Log::error("Could not delete %s: %s", rel.c_str(), err.c_str());
    return false;
  }
  /* Materials from it stay on the objects that use them, as scene materials. */
  const size_t n = forget_material_assets(rel);
  forget_texture_assets(rel);
  forget_clip_assets(rel);  // (a deleted clip isn't written back)
  forget_sequence_assets(rel);
  if (path_inside(project_selected_, path)) project_selected_.clear();
  if (path_inside(project_dir_, path)) project_dir_ = fs::parent(path);
  invalidate_project_listing();
  Log::info("Deleted %s (it is in the %s)%s", rel.c_str(),
#ifdef _WIN32
            "Recycle Bin",
#else
            "Trash",
#endif
            n ? strprintf("; %zu material(s) stay on their objects as scene materials", n).c_str() : "");
  return true;
}

/* Unity: renaming a material renames its file (and the other way round). */
void Editor::sync_material_asset_names() {
  if (ui_.any_editing() || playing_) return;  // not while the name is being typed
  /* (loaded_material_assets() is a reference to a list rebuilt when the library changes: the loop
   * returns right after the one call that changes it, move_project_entry, and must keep doing so.) */
  for (auto &kv : loaded_material_assets()) {
    const MaterialPtr &m = kv.second;
    if (!m || m->asset_path.empty() || m->name.empty()) continue;
    /* The usual case ("Assets/Materials/<name>.mat") without parsing the path: this runs for every
     * asset every frame. */
    const size_t n = m->name.size(), len = kv.first.size();
    if (len >= n + 4 && kv.first.compare(len - 4, 4, ".mat") == 0 && kv.first.compare(len - 4 - n, n, m->name) == 0 &&
        (len == n + 4 || kv.first[len - 5 - n] == '/'))
      continue;
    if (m->name == fs::stem(kv.first)) continue;
    const std::string abs = resolve_asset_path(kv.first);
    if (!fs::exists(abs)) continue;
    std::string want = clean_name(m->name);
    if (want.empty()) {
      m->name = fs::stem(kv.first);
      continue;
    }
    std::string target = fs::join(fs::parent(abs), want + ".mat");
    for (int i = 1; fs::exists(target); i++) target = fs::join(fs::parent(abs), strprintf("%s %d.mat", want.c_str(), i));
    if (!move_project_entry(abs, fs::parent(abs), fs::filename(target))) m->name = fs::stem(kv.first);
    return;  // the library changed; the rest next frame
  }
}

/* A press on a file row: Ctrl toggles, Shift selects a range (task 0053); a plain press selects it and may start a drag
 * (anything onto folders; materials and images onto objects, faces and slots too, as in Unity). Either way the
 * Inspector shows the files. */
void Editor::project_row_pressed(const std::string &full, const std::vector<std::string> &shown, size_t index) {
  auto &in = ui_.in;
  if (in.ctrl() || in.shift()) {
    clear_selection();
    project_multi_.click(shown, index, in.ctrl(), in.shift());
    project_selected_ = project_multi_.has(full) ? full : project_multi_.items.empty() ? std::string() : project_multi_.items.back();
    return;
  }
  asset_drag_ = {true, false, full, nullptr, in.mx, in.my};
  /* A press that becomes a drag leaves the selection (and the Inspector) as it was, so a file can be dropped on an
   * Inspector field without locking it (as the Hierarchy does for objects); a click selects it when the button comes
   * up (task 0064). */
  project_select_on_release_ = full;
}

/* The Recycle Bin (Windows) or the Trash: where deleted assets go. */
const char *trash_name() {
#ifdef _WIN32
  return "Recycle Bin";
#else
  return "Trash";
#endif
}

void Editor::ask_delete(const DeleteQuestion &q) {
  auto &u = ui_;
  const ui::Id did = u.id(q.id);
  if (!u.popup_open(did)) u.open_popup(did, q.at);
  std::string listed;  // the first four names, then how many more
  for (size_t k = 0; k < q.names.size() && k < 4; k++) listed += (k ? ", " : "") + q.names[k];
  if (q.names.size() > 4) listed += strprintf(" and %zu more", q.names.size() - 4);
  u.popup(did, u.px(q.width), [this, q, listed] {
    auto &u = ui_;
    auto line = [&](const std::string &text, uint32_t color, int extra) {
      const Recti row = u.popup_row(u.row_h() + extra);
      u.label({row.x + u.px(10), row.y, row.w - u.px(20), row.h}, text, color);
    };
    line(q.title, u.theme.text_bright, u.px(6));
    if (!listed.empty()) line(listed, u.theme.text_dim, 0);
    for (const std::string &n : q.notes) line(n, u.theme.text_dim, 0);
    const Recti b = u.popup_row(u.row_h() + u.px(10));
    const Recti ok{b.right() - u.px(180), b.y + u.px(4), u.px(80), b.h - u.px(8)};
    confirm_rects_[q.id] = ok;
    const bool confirmed = u.button(ok, q.confirm);
    const bool cancelled = u.button({b.right() - u.px(92), b.y + u.px(4), u.px(80), b.h - u.px(8)}, "Cancel");
    if (!confirmed && !cancelled) return;
    if (confirmed) q.on_delete();
    q.on_close();
    u.close_popups();
  });
  if (!u.popup_open(did)) q.on_close();  // clicked away
}

bool Editor::delete_menu_item(size_t selected, const char *one, const char *plural, bool enabled) {
  const std::string label = selected > 1 ? strprintf("Delete %zu %s...", selected, plural) : std::string(one);
  return ui_.menu_item(label, "Del", false, enabled);
}

bool Editor::select_all_key(const Recti &over, bool blocked) {
  auto &u = ui_;
  // (round 548: Ctrl as A went down)
  if (blocked || !(u.in.chord_mods(platform::KEY_A) & platform::MOD_CTRL) || !u.in.key_pressed[platform::KEY_A]) return false;
  if (!u.hovered(over) || u.wants_keyboard() || u.any_editing()) return false;
  u.in.key_pressed[platform::KEY_A] = false;  // (never the scene's Select All from over this window)
  return true;
}

bool Editor::delete_key(const Recti &over, bool blocked) {
  auto &u = ui_;
  if (blocked || !(u.in.key_pressed[platform::KEY_DELETE] || u.in.key_pressed[platform::KEY_BACKSPACE])) return false;
  if (!u.hovered(over) || u.wants_keyboard() || u.any_editing()) return false;
  u.in.key_pressed[platform::KEY_DELETE] = u.in.key_pressed[platform::KEY_BACKSPACE] = false;
  return true;
}

size_t Editor::slots_using(const std::function<bool(const MaterialPtr &)> &match) {
  size_t n = 0;
  scene_->for_each([&](GameObject &g) {
    const auto *mr = g.get<MeshRenderer>();
    if (!mr) return;
    for (const MaterialPtr &s : mr->materials) n += match(s);
  });
  return n;
}

void Editor::request_project_delete(const std::string &one) {
  if (project_multi_.items.size() > 1) project_delete_many_ = project_multi_.items, project_delete_.clear();
  else project_delete_ = one, project_delete_many_.clear();
}

/* Keys while the Project window has focus and the mouse is over it (a Delete meant for the Hierarchy or the Scene view
 * must never reach a file selected here earlier): F2 renames, Delete deletes (after asking). */
void Editor::project_keys(const Recti &r) {
  auto &in = ui_.in;
  if (focused_ != WindowKind::Project || project_selected_.empty() || !fs::exists(project_selected_)) return;
  if (in.key_pressed[platform::KEY_F2] && ui_.hovered(r) && !ui_.any_editing()) {
    project_rename_ = project_selected_;
    project_rename_buf_ = fs::is_dir(project_selected_) ? fs::filename(project_selected_) : fs::stem(project_selected_);
    in.key_pressed[platform::KEY_F2] = false;
  }
  if (delete_key(r, !project_delete_.empty() || !project_delete_many_.empty())) request_project_delete(project_selected_);
}

void Editor::edit_material_asset(const std::string &path) {
  MaterialPtr m = material_asset(make_asset_relative(path));
  if (!m) return;
  material_selected_ = m;
  dock_open(WindowKind::Materials);
}

void Editor::draw_project(const Recti &r) {
  auto &u = ui_;
  auto &in = u.in;
  if (u.hovered(r) && (in.pressed[0] || in.pressed[1])) focused_ = WindowKind::Project;
  if (u.time - project_listed_ > 2.0) {
    project_entries_ = fs::list(project_dir_);
    project_rows_.valid = false;
    project_folder_missing_ = project_entries_.empty() && !fs::is_dir(project_dir_);
    project_dir_cache_.clear();
    project_listed_ = u.time;
  }
  auto cached_list = [&](const std::string &dir) -> const std::vector<DirEntry> & {
    auto it = project_dir_cache_.find(dir);
    if (it == project_dir_cache_.end()) it = project_dir_cache_.emplace(dir, fs::list(dir)).first;
    return it->second;
  };
  const bool dragging_asset = asset_drag_.pending && asset_drag_.dragging;
  auto folder_target = [&](const Recti &rr, const std::string &dir) {
    drop_folders_.push_back({rr, dir});
    if (dragging_asset && rr.contains(in.mx, in.my)) u.canvas.rect_outline(rr, Color::hex(0x3A79BB), u.px(2));
  };
  int bh = u.row_h() + u.px(8);  // (round 509: the search field a full row high, the strip 2 px taller)
  Recti bar{r.x, r.y, r.w, bh};
  u.canvas.fill_rect(bar, u.theme.bar);
  /* Unity's "+" (Create) menu. */
  Recti plus{bar.x + u.px(4), bar.y + u.px(4), u.px(44), bh - u.px(8)};
  if (u.button(plus, "", false, Icon::Plus)) u.open_popup(u.id("proj_create"), plus);
  u.tooltip("Create a folder or a material in this folder (Unity: Assets > Create).");
  /* Breadcrumb relative to the project root; each part is a drop target too. */
  std::string rel = project_dir_.size() > project_root_.size() ? project_dir_.substr(project_root_.size() + 1) : "";
  std::replace(rel.begin(), rel.end(), '\\', '/');
  int x = plus.right() + u.px(8);
  std::string acc = project_root_;
  std::vector<std::string> parts;
  size_t s = 0, e;
  while ((e = rel.find('/', s)) != std::string::npos) {
    parts.push_back(rel.substr(s, e - s));
    s = e + 1;
  }
  if (s < rel.size()) parts.push_back(rel.substr(s));
  for (size_t i = 0; i < parts.size(); i++) {
    acc = fs::join(acc, parts[i]);
    int w = u.font.text_width(parts[i]) + u.px(10);
    Recti pr{x, bar.y, w, bar.h};
    bool hot = u.hovered(pr);
    u.label(pr, parts[i], hot ? u.theme.text_bright : u.theme.text, ui::Align::Center);
    u.tooltip(acc);
    if (hot && in.pressed[0]) {
      project_dir_ = acc;
      project_listed_ = -100;
    }
    if (path_inside(acc, assets_dir_)) folder_target(pr, acc);
    x += w;
    if (i + 1 < parts.size()) {
      u.draw_icon(Icon::ArrowRight, {x, bar.y + bh / 2 - u.px(4), u.px(8), u.px(8)}, u.theme.text_dim);
      x += u.px(10);
    }
  }
  int sw = std::min(u.px(200), r.w / 3);
  u.text_field(u.id("proj_search"), {bar.right() - sw - u.px(6), bar.y + u.px(4), sw, bh - u.px(8)}, project_search_, nullptr, "Search");

  /* Left: favourites, then the folder tree of Assets. */
  int lw = std::min(u.px(200), r.w / 3);
  Recti left{r.x, bar.bottom(), lw, r.h - bh};
  Recti right{r.x + lw + 1, bar.bottom(), r.w - lw - 1, r.h - bh};
  u.canvas.fill_rect(left, u.theme.pane);
  u.canvas.vline(left.right(), left.y, left.bottom(), u.theme.border);
  int rh = u.row_h();
  struct Fav {
    const char *label;
    std::string path;
    Icon icon;
  };
  Fav favs[] = {{"Assets", assets_dir_, Icon::Folder},
                {"Scenes", fs::join(assets_dir_, "Scenes"), Icon::Scene},
                {"Screenshots", screenshots_dir_, Icon::Folder}};
  ui::Id tid = u.id("proj_tree");
  static int tree_h = 0;
  const int toff = u.begin_scroll(tid, left, tree_h);
  int y = left.y + u.px(4) - toff;
  const int a = u.font.line_height() - u.px(3);
  for (auto &f : favs) {
    Recti fr{left.x, y, left.w, rh};
    bool cur = project_dir_ == f.path;
    bool hot = u.hovered(fr);
    if (cur) u.canvas.fill_rect(fr, u.theme.selection_dim);
    else if (hot) u.canvas.fill_rect(fr, u.theme.row_hover);
    u.draw_icon(f.icon, {fr.x + u.px(10), fr.y + (rh - a) / 2, a, a}, f.icon == Icon::Paper ? u.theme.accent : u.theme.text);
    u.label({fr.x + u.px(16) + a, fr.y, fr.w - a - u.px(20), rh}, f.label);
    if (hot && in.pressed[0]) {
      fs::make_dirs(f.path);
      project_dir_ = f.path;
      project_listed_ = -100;
    }
    if (path_inside(f.path, assets_dir_)) folder_target(fr, f.path);
    y += rh;
  }
  y += u.px(6);
  u.label({left.x + u.px(10), y, left.w, rh}, "Folders", u.theme.text_dim);
  y += rh;
  /* Nested folders, each with an arrow to fold it (Unity's two-column layout). */
  std::function<void(const std::string &, int)> tree = [&](const std::string &dir, int depth) {
    if (depth > 10) return;
    for (const DirEntry &d : cached_list(dir)) {
      if (!d.is_dir) continue;
      const std::string p = fs::join(dir, d.name);
      Recti fr{left.x, y, left.w, rh};
      y += rh;
      const int ind = u.px(10) + depth * u.px(12);
      bool has_sub = false;
      for (const DirEntry &c : cached_list(p)) has_sub = has_sub || c.is_dir;
      bool &open = foldouts_.emplace("proj_" + p, false).first->second;
      if (fr.bottom() >= left.y && fr.y <= left.bottom()) {
        const bool hot = u.hovered(fr);
        if (project_dir_ == p) u.canvas.fill_rect(fr, u.theme.selection_dim);
        else if (hot) u.canvas.fill_rect(fr, u.theme.row_hover);
        Recti arrow{fr.x + ind, fr.y + (rh - a) / 2, a, a};
        if (has_sub) {
          u.draw_icon(open ? Icon::ArrowDown : Icon::ArrowRight, arrow, u.theme.text_dim);
          if (u.hovered(arrow) && in.pressed[0]) {
            open = !open;
            u.consume_click();
          }
        }
        u.draw_icon(Icon::Folder, {arrow.right() + u.px(2), fr.y + (rh - a) / 2, a, a}, u.theme.text);
        u.label({arrow.right() + a + u.px(8), fr.y, fr.right() - arrow.right() - a - u.px(10), rh}, d.name);
        if (hot && in.pressed[0]) {
          project_dir_ = p;
          project_listed_ = -100;
        }
        if (hot && in.pressed[1]) {
          project_selected_ = p;
          u.open_popup(u.id("proj_ctx"), {in.mx, in.my, 0, 0});
        }
        folder_target(fr.intersect(left), p);
      }
      if (open || (path_inside(project_dir_, p) && project_dir_ != p)) tree(p, depth + 1);
    }
  };
  tree(assets_dir_, 0);
  tree_h = y + toff - left.y + rh;
  u.end_scroll();

  /* Right: the folder's files */
  project_rows_.update(project_entries_, project_dir_, project_search_, u.panel_visits);
  const auto &shown = project_rows_.indices;
  /* The multi-selection (task 0053): this folder's shown files; the one selected the usual way always in it. */
  const auto &shown_paths = project_rows_.paths;
  project_multi_.sync(shown_paths, project_selected_);
  bool can_up = project_dir_ != project_root_ && project_dir_.size() > project_root_.size();
  int rows = (int)shown.size() + (can_up ? 1 : 0);
  ui::Id sid = u.id("proj_scroll");
  int off = u.begin_scroll(sid, right, rows * rh + rh);
  int i = 0;
  auto row_rect = [&](int k) { return Recti{right.x, right.y + k * rh - off + u.px(2), right.w, rh}; };
  bool row_clicked = false;
  if (can_up) {
    Recti rr = row_rect(i++);
    bool hot = u.hovered(rr);
    if (hot) u.canvas.fill_rect(rr, u.theme.row_hover);
    u.label({rr.x + u.px(10), rr.y, rr.w, rr.h}, "..", u.theme.text_dim);
    if (hot && in.double_clicked[0]) {
      project_dir_ = fs::parent(project_dir_);
      project_listed_ = -100;
    }
    if (path_inside(fs::parent(project_dir_), assets_dir_)) folder_target(rr.intersect(right), fs::parent(project_dir_));
    row_clicked = row_clicked || (hot && (in.pressed[0] || in.pressed[1]));
  }
  const auto visible = project_rows_.visible(off - u.px(2) - i * rh, right.h, rh);
  for (int si = visible.first; si < visible.end; ++si) {
    ++u.panel_visits.project_drawn;
    const DirEntry *en = &project_entries_[shown[si]];
    Recti rr = row_rect(i + si);
    const std::string &full = shown_paths[si];
    bool sel = project_selected_ == full || project_multi_.has(full);
    if (u.record_buttons) u.button_rects["file:" + en->name] = rr;  // (tests click rows)
    bool hot = u.hovered(rr);
    if (sel) u.canvas.fill_rect(rr, u.theme.selection);
    else if (hot) u.canvas.fill_rect(rr, u.theme.row_hover);
    std::string ext = fs::extension(en->name);
    Icon ic = en->is_dir ? Icon::Folder
              : ext == ".mat" ? Icon::None
              : ext == ".ptex" ? Icon::Grid
              : ext == ".scene" ? Icon::Scene
              : model_extension_supported(ext) ? Icon::Mesh
              : ext == ".pdf" ? Icon::Paper
              : image_extension_supported(ext) ? Icon::Eye
                                               : Icon::File;
    int ia = u.font.line_height() - u.px(2);
    u.draw_icon(ic, {rr.x + u.px(10), rr.y + (rh - ia) / 2, ia, ia}, ext == ".pdf" ? u.theme.accent : u.theme.text);
    if (ext == ".mat") {
      /* A material asset: its colour as a swatch, like Unity's preview ball. */
      if (MaterialPtr mm = material_asset(make_asset_relative(full))) {
        const int sw2 = u.font.line_height() - u.px(4);
        const Vec3 c = mm->base_color;
        u.canvas.fill_circle((float)(rr.x + u.px(10) + sw2 / 2), (float)(rr.y + rh / 2), sw2 * 0.5f,
                             Color::from(Vec3(linear_to_srgb(c.x), linear_to_srgb(c.y), linear_to_srgb(c.z))));
      }
    }
    const Recti name_r{rr.x + u.px(16) + ia, rr.y, rr.w / 2, rh};
    if (project_rename_ == full) {
      /* F2 / Rename: the name in place (the extension stays hidden for files, as in Unity). */
      ui::Id rid = u.id("proj_rename");
      if (!u.editing(rid)) u.begin_edit(rid, project_rename_buf_, true);
      bool done = false;
      u.text_field(rid, {name_r.x, rr.y + 1, std::max(u.px(120), rr.w / 2), rh - 2}, project_rename_buf_, &done);
      if (done || !u.editing(rid)) {
        if (done && !project_rename_buf_.empty()) rename_project_entry(full, project_rename_buf_);
        project_rename_.clear();
      }
    }
    else u.label(name_r, en->name);
    if (!en->is_dir) u.label({rr.x, rr.y, rr.w - u.px(12), rh}, format_bytes(en->size), u.theme.text_dim, ui::Align::Right);
    if (en->is_dir) folder_target(rr.intersect(right), full);
    if (hot && in.pressed[0] && project_rename_ != full) project_row_pressed(full, shown_paths, si);
    if (hot && in.double_clicked[0]) {
      asset_drag_ = AssetDrag{};
      if (en->is_dir) {
        project_dir_ = full;
        project_listed_ = -100;
      }
      else if (ext == ".scene") open_scene_asked(full);  // (task 0254)
      else if (ext == ".ptex") {
        if (ProceduralTexturePtr t = texture_asset(make_asset_relative(full))) texture_selected_ = t;
        dock_open(WindowKind::Textures);
      }
      else if (ext == ".anim") {  // (task 0260: a clip opens the Animation window, not a text editor)
        dock_open(WindowKind::Animation);
        Log::info("%s is an animation clip: give it to a character's Animation component (its Clip field) and the Animation window edits it", fs::filename(full).c_str());
      }
      else if (model_extension_supported(ext) || motion_extension_supported(ext)) import_model_file(full, false);
      else if (ext != ".mat" && ext != ".ptex") fs::open_external(full);
    }
    if (hot && in.pressed[1]) {
      if (!project_multi_.has(full)) project_multi_.only(full);
      project_selected_ = full;
      u.open_popup(u.id("proj_ctx"), {in.mx, in.my, 0, 0});
    }
    row_clicked = row_clicked || (hot && (in.pressed[0] || in.pressed[1]));
  }
  if (shown.empty()) {
    const std::string note = project_folder_missing_ ? "Folder unavailable. Open its parent or restore the folder." :
                             !project_search_.empty() ? "No matching files. Clear Search to show this folder." :
                                          "This folder is empty. Right-click or + to create a folder or material.";
    u.label({right.x, right.y + rh, right.w, rh}, note, project_folder_missing_ ? u.theme.warning : u.theme.text_dim, ui::Align::Center);
    u.tooltip(note + "\n" + project_dir_);
  }
  u.end_scroll();
  /* Empty space: the current folder is the drop target, and right-click creates. */
  if (path_inside(project_dir_, assets_dir_) && !row_clicked) {
    const Recti rest{right.x, right.y + std::max(0, rows * rh - off), right.w, std::max(0, right.h - std::max(0, rows * rh - off))};
    if (rest.h > 0) drop_folders_.push_back({rest, project_dir_});
    if (u.hovered(right) && in.pressed[1]) {
      project_selected_.clear();
      u.open_popup(u.id("proj_create"), {in.mx, in.my, 0, 0});
    }
    if (u.hovered(right) && in.pressed[0] && !row_clicked) project_selected_.clear();
  }
  project_keys(r);
  /* Ctrl+A over the files: every one shown (the search applies). */
  const std::string *last = select_all_key(right, false) ? project_multi_.select_all(shown_paths) : nullptr;
  if (last) project_selected_ = *last;
  /* Several at once (task 0053): one question, then each to the Recycle Bin / Trash. */
  if (!project_delete_many_.empty()) {
    const std::vector<std::string> targets = project_delete_many_;
    DeleteQuestion q;
    q.id = "proj_delete_many";
    q.at = {r.x + r.w / 2 - u.px(180), r.y + r.h / 3, 0, 0};
    q.width = 360;
    q.title = strprintf("Delete %zu items?", targets.size());
    q.confirm = "Delete All";
    q.notes.push_back(strprintf("They go to the %s, where you can restore them.", trash_name()));
    size_t folders = 0, mats = 0;
    for (const std::string &p : targets) q.names.push_back(fs::filename(p)), folders += fs::is_dir(p), mats += fs::extension(p) == ".mat";
    std::string note = folders ? strprintf("%zu folder(s) go with everything in them. ", folders) : std::string();
    if (mats) note += "Objects using a material keep it as a scene material.";
    if (!note.empty()) q.notes.push_back(note);
    q.on_delete = [this, targets] {
      for (const std::string &p : targets) delete_project_entry(p);
      project_multi_.items.clear();
    };
    q.on_close = [this] { project_delete_many_.clear(); };
    ask_delete(q);
  }
  const std::string dir_now = path_inside(project_dir_, assets_dir_) ? project_dir_ : assets_dir_;
  u.popup(u.id("proj_create"), u.px(220), [this, dir_now] {
    auto &u = ui_;
    if (u.menu_item("Folder", nullptr, false, true, Icon::Folder)) {
      const std::string p = create_project_folder(dir_now);
      if (!p.empty()) {
        project_selected_ = p;
        project_rename_ = p;
        project_rename_buf_ = fs::filename(p);
      }
    }
    if (u.menu_item("Material", nullptr, false, true, Icon::Plus)) {
      if (MaterialPtr m = new_material_asset(nullptr, false, dir_now)) {
        project_selected_ = resolve_asset_path(m->asset_path);
        project_rename_ = project_selected_;
        project_rename_buf_ = m->name;
        material_selected_ = m;
      }
    }
    u.tooltip("A new Material asset here. Drag it onto objects, faces or Inspector slots (Unity: Create > Material).");
  });
  std::string sel = project_selected_;
  u.popup(u.id("proj_ctx"), u.px(230), [this, sel, dir_now] {
    auto &u = ui_;
    std::string ext = fs::extension(sel);
    const bool in_assets = path_inside(sel, assets_dir_) && sel != assets_dir_;
    if (ext == ".scene" && u.menu_item("Open Scene")) open_scene(sel);
    if (model_extension_supported(ext) && u.menu_item("Import into Scene")) import_obj_file(sel);
    if (ext == ".mat" && u.menu_item("Assign to Slot 0", nullptr, false, !selection_.empty()))
      if (MaterialPtr m = material_asset(make_asset_relative(sel)))
        for (GameObject *g : selected_objects(false)) assign_material(g, 0, m);
    if (ext == ".ptex" && u.menu_item("Assign to Slot 0", nullptr, false, !selection_.empty())) assign_texture_asset_to_selection(make_asset_relative(sel));
    if (ext == ".mat" && u.menu_item("Edit in Materials Window")) edit_material_asset(sel);
    u.menu_separator();
    if (u.menu_item("Create Folder", nullptr, false, true, Icon::Folder)) {
      const std::string p = create_project_folder(fs::is_dir(sel) && in_assets ? sel : dir_now);
      if (!p.empty()) {
        project_selected_ = p;
        project_rename_ = p;
        project_rename_buf_ = fs::filename(p);
      }
    }
    if (u.menu_item("Create Material", nullptr, false, true, Icon::Plus)) new_material_asset(nullptr, false, fs::is_dir(sel) && in_assets ? sel : dir_now);
    u.menu_separator();
    if (u.menu_item("Rename", key("edit.rename").c_str(), false, in_assets)) {
      project_rename_ = sel;
      project_rename_buf_ = fs::is_dir(sel) ? fs::filename(sel) : fs::stem(sel);
    }
    if (delete_menu_item(project_multi_.items.size(), "Delete", "Items", in_assets)) request_project_delete(sel);
    u.menu_separator();
    if (u.menu_item("Open with System Viewer")) fs::open_external(sel);
    if (u.menu_item("Show in Explorer / Finder")) fs::open_external(fs::is_dir(sel) ? sel : fs::parent(sel));
    if (u.menu_item("Refresh")) refresh_project_assets();
  });
  /* Delete asks first (Unity: "Delete selected asset?"); it goes to the Recycle Bin / Trash. */
  if (!project_delete_.empty()) {
    const std::string target = project_delete_;
    const MaterialPtr m = fs::extension(target) == ".mat" ? material_asset(make_asset_relative(target)) : nullptr;
    const size_t users = m ? slots_using([&](const MaterialPtr &s) { return s == m; }) : 0;
    DeleteQuestion q;
    q.id = "proj_delete";
    q.at = {r.x + r.w / 2 - u.px(170), r.y + r.h / 3, 0, 0};
    q.width = 340;
    q.title = "Delete " + fs::filename(target) + (fs::is_dir(target) ? " and everything in it?" : "?");
    q.notes.push_back(strprintf("It goes to the %s, where you can restore it.", trash_name()));
    if (users) q.notes.push_back(strprintf("%zu slot(s) use it; they keep it as a scene material.", users));
    q.on_delete = [this, target] { delete_project_entry(target); };
    q.on_close = [this] { project_delete_.clear(); };
    ask_delete(q);
  }
}

}  // namespace bl
