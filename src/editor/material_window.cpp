// SPDX-License-Identifier: GPL-2.0-or-later
// The Materials window: every material in the scene and every material asset
// as a thing of its own, the way Unity treats materials (Project window
// previews + their own Inspector) and Blender's Material browser / Asset
// Browser do. Each tile is a shaded preview sphere; click one to edit it
// right here, drag it onto an object, a face, a Hierarchy row or a slot.
#include "editor.h"
#include "../render/shading.h"
#include "../texture/procedural_texture.h"
#include "../core/jobs.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace bl {

using ui::Icon;

namespace {

struct Preview {
  uint64_t version = 0;
  std::vector<uint32_t> px;
  int size = 0;
  /* The textures it was drawn from, weakly: a key match with a texture since freed (and another allocated at its
   * address) is a miss, without keeping old textures alive. */
  std::weak_ptr<const Texture> tex[5];
  std::weak_ptr<const LiveTexture> live[5];
  uint64_t last_used = 0;
};

/* A small software-shaded sphere: Lambert + Blinn-Phong from the material's
 * colour, metallic, roughness and emission, with its base texture wrapped on. */
std::unordered_map<const Material *, Preview> &preview_cache() {
  static std::unordered_map<const Material *, Preview> cache;
  return cache;
}

/* Round 418: the preview drawn last for this material at this size, whatever has changed since - or null when there is
 * none. A grid over its frame's budget shows these (or a blank tile) and draws the rest in the frames after: each
 * preview resolves its material's textures (images loaded) and shades a sphere, and a project of 50 textured materials
 * had spent 270 ms on them in the frame that opened the window. */
const Preview *material_preview_shown(const Material &m, int size) {
  auto it = preview_cache().find(&m);
  return it != preview_cache().end() && it->second.size == size && !it->second.px.empty() ? &it->second : nullptr;
}

const Preview &material_preview(const Material &m, int size) {
  auto &cache = preview_cache();
  static uint64_t calls = 0;
  calls++;
  /* Entries of materials not drawn for a while go (undo and redo clone every material: new addresses). */
  if ((calls & 1023) == 0)
    for (auto it = cache.begin(); it != cache.end();) it = calls - it->second.last_used > 4096 ? cache.erase(it) : std::next(it);
  Preview &p = cache[&m];
  p.last_used = calls;
  /* The key is the material's content (its fields, not its address or version: a material allocated where a freed
   * one was can't pass for it) and its textures (new objects when they change); not every texture edit anywhere (a
   * drag elsewhere would redraw every preview each frame). */
  const Material::Resolved &rt = m.textures();  // resolved here (one thread), not in the evaluation below
  uint64_t key = hash_reflect([&](Reflector &r) { const_cast<Material &>(m).reflect(r); });
  const TexturePtr *slots[5] = {&rt.base, &rt.metallic, &rt.roughness, &rt.normal, &rt.emission};
  for (const TexturePtr *tp : slots) key = key * 1099511628211ull + (uint64_t)(uintptr_t)tp->get();
  for (const auto &l : rt.live) key = key * 1099511628211ull + (uint64_t)(uintptr_t)l.get();
  for (const MaterialPtr &part : rt.axis)
    if (part) key = key * 1099511628211ull + hash_reflect([&](Reflector &r) { part->reflect(r); });
  bool same = p.size == size && p.version == key && !p.px.empty();
  for (int k = 0; k < 5 && same; k++) same = p.tex[k].lock().get() == slots[k]->get() && p.live[k].lock().get() == rt.live[k].get();
  if (same) return p;
  p.size = size;
  p.version = key;
  for (int k = 0; k < 5; k++) p.tex[k] = *slots[k], p.live[k] = rt.live[k];
  p.px.assign((size_t)size * size, 0);
  const Vec3 L = normalize(Vec3(-0.45f, 0.65f, 0.6f)), V(0, 0, 1);
  const Vec3 H = normalize(L + V);
  const float rough = clampf(m.roughness, 0.03f, 1.0f);
  const float shin = std::max(2.0f, 2.0f / (rough * rough * rough * rough) - 2.0f);
  /* Round 418: the rows on every core (the Materials window's first frame shaded every preview on one thread: 270 ms
   * for 60 tiles; the renderer evaluates the same materials from every thread). */
  JobSystem::global().parallel_for(size, 4, [&](int64_t y0, int64_t y1) {
  for (int y = (int)y0; y < (int)y1; y++)
    for (int x = 0; x < size; x++) {
      const float nx = (x + 0.5f) / size * 2 - 1, ny = 1 - (y + 0.5f) / size * 2;
      const float r2 = nx * nx + ny * ny;
      /* Behind the sphere: a checker, so transparency shows. */
      const bool chk = ((x / std::max(1, size / 8)) + (y / std::max(1, size / 8))) & 1;
      Vec3 bg = chk ? Vec3(0.20f) : Vec3(0.12f);
      if (r2 > 1.0f) {
        p.px[(size_t)y * size + x] = Color::from(Vec3(linear_to_srgb(bg.x), linear_to_srgb(bg.y), linear_to_srgb(bg.z)));
        continue;
      }
      const Vec3 n(nx, ny, std::sqrt(1 - r2));
      /* The material's own evaluation (its maps, procedurals, an axis material's parts) on a unit sphere. */
      SurfacePoint sp;
      sp.live_textures = true;  // procedural textures evaluated per pixel (task 0031)
      sp.position = sp.local_position = n;
      sp.normal = sp.geo_normal = sp.local_normal = n;
      sp.uv = Vec2(0.5f + std::atan2(n.x, n.z) / (2 * kPi), 0.5f - std::asin(clampf(n.y, -1.0f, 1.0f)) / kPi);
      sp.local_bounds.add(Vec3(-1.0f));
      sp.local_bounds.add(Vec3(1.0f));
      const SurfaceSample ss = evaluate_material(m, rt, sp);
      Vec3 albedo = ss.albedo;
      const float ndl = std::max(0.0f, dot(n, L));
      const Vec3 f0 = Vec3(0.04f) * (1 - m.metallic) + albedo * m.metallic;
      const float spec = std::pow(std::max(0.0f, dot(n, H)), shin) * (shin + 8) / (8 * kPi) * ndl;
      /* A sky-ish ambient for the shadowed side, and a fake reflection for metals. */
      const Vec3 sky = Vec3(0.35f, 0.40f, 0.48f) * (0.5f + 0.5f * n.y);
      Vec3 c = m.unlit || m.shading_model == 2 ? albedo : albedo * (1 - m.metallic) * (ndl * 0.9f + 0.12f) + f0 * spec + f0 * sky * (0.3f + 0.7f * m.metallic);
      c += m.emission * m.emission_strength;
      if (m.alpha < 1.0f) c = c * m.alpha + bg * (1 - m.alpha);
      /* Soft edge. */
      const float edge = clampf((1 - std::sqrt(r2)) * size * 0.5f, 0.0f, 1.0f);
      c = c * edge + bg * (1 - edge);
      p.px[(size_t)y * size + x] = Color::from(Vec3(linear_to_srgb(std::min(c.x, 1.0f)), linear_to_srgb(std::min(c.y, 1.0f)), linear_to_srgb(std::min(c.z, 1.0f))));
    }
  });
  return p;
}

void blit(ui::Context &u, const Preview &p, Recti r) {
  Image *img = u.canvas.target();
  const Recti c = r.intersect(u.canvas.clip());
  for (int y = c.y; y < c.bottom(); y++)
    for (int x = c.x; x < c.right(); x++) img->row(y)[x] = p.px[(size_t)((y - r.y) * p.size / std::max(1, r.h)) * p.size + (size_t)((x - r.x) * p.size / std::max(1, r.w))];
}

}  // namespace

MaterialPtr Editor::material_by_name(const std::string &name) {
  /* Round 418: a material asset's name is its file's stem, so only the files of that name are loaded to look (every
   * .mat under Assets was read and parsed to compare names: 230 ms a lookup in a project of 870 materials). */
  for (const std::string &path : material_asset_paths()) {
    if (fs::stem(path) != name) continue;
    MaterialPtr m = material_asset(path);
    if (m && m->name == name) return m;
  }
  for (const MaterialPtr &m : scene_materials())
    if (m->name == name) return m;
  return nullptr;
}

void Editor::select_objects_using(const MaterialPtr &m) {
  selection_.clear();
  scene_->for_each([&](GameObject &g) {
    const auto *mr = g.get<MeshRenderer>();
    if (mr && std::find(mr->materials.begin(), mr->materials.end(), m) != mr->materials.end()) selection_.push_back(g.id);
  });
  if (!selection_.empty()) active_ = selection_.back();
}

void Editor::request_material_delete(const MaterialPtr &one) {
  if (material_multi_.items.size() > 1) material_delete_many_ = material_multi_.items, material_delete_ = nullptr;
  else material_delete_ = one, material_delete_many_.clear();
}

/* Round 332: the presets by group as menu items (Basic, Glass, Metal, Stylized, Volume): the one picked, or "". */
std::string Editor::material_preset_menu() {
  std::string picked;
  for (const auto &group : material_preset_groups()) {
    ui_.menu_label(group.first);
    for (const std::string &p : group.second)
      if (ui_.menu_item(p)) picked = p;
  }
  return picked;
}

/* Round 332: the Materials window's Of Type... button and its menu. */
void Editor::draw_material_of_type(const Recti &b) {
  auto &u = ui_;
  if (u.record_buttons) u.button_rects["mat_of_type"] = b;
  if (u.button(b, "Of Type...")) u.open_popup(u.id("mat_of_type"), b);
  u.tooltip("A new material asset from a preset: Solid, Glass, Metal, Toon, a Volume fog...");
  u.popup(u.id("mat_of_type"), u.px(200), [this] {
    const std::string p = material_preset_menu();
    if (p.empty()) return;
    material_selected_ = new_material_asset(make_material_preset(p), false);
    material_search_.clear();
    ui_.redraw = true;
  });
}

void Editor::draw_materials_window(const Recti &r) {
  auto &u = ui_;
  auto &in = u.in;
  if (u.hovered(r) && in.pressed[0]) focused_ = WindowKind::Materials;
  expire_field_reset();
  if (online_materials_open_) return draw_online_materials(r);
  /* Everything: the scene's materials and the asset files (assets first). */
  struct Entry {
    MaterialPtr m;
    int users = 0;
  };
  std::vector<Entry> list;
  std::unordered_set<const Material *> seen;
  preload_material_assets(material_asset_paths());  // (round 418: the files not loaded yet, read and parsed on every core)
  for (const std::string &path : material_asset_paths())
    if (MaterialPtr m = material_asset(path))
      if (seen.insert(m.get()).second) list.push_back({m, 0});
  for (const MaterialPtr &m : scene_materials())
    if (seen.insert(m.get()).second) list.push_back({m, 0});
  {  // users per material in one pass (not materials x slots x objects: this draws every frame)
    std::unordered_map<const Material *, int> users;
    scene_->for_each([&](GameObject &g) {
      if (auto *mr = g.mesh_renderer())
        for (auto &s : mr->materials)
          if (s) users[s.get()]++;
    });
    for (Entry &e : list)
      if (auto it = users.find(e.m.get()); it != users.end()) e.users = it->second;
  }
  const std::string f = to_lower(material_search_);
  const size_t all = list.size();
  list.erase(std::remove_if(list.begin(), list.end(), [&](const Entry &e) { return !f.empty() && to_lower(e.m->name).find(f) == std::string::npos; }),
             list.end());
  /* Toolbar */
  const int bh = u.row_h() + u.px(8);
  Recti bar{r.x, r.y, r.w, bh};
  u.canvas.fill_rect(bar, u.theme.bar);
  if (u.button({bar.x + u.px(6), bar.y + u.px(3), u.px(150), bh - u.px(6)}, "New Material Asset", false, Icon::Plus)) {
    material_selected_ = new_material_asset(nullptr, false);
    /* The new one in view: a search left from earlier would hide it (the user saw nothing appear). */
    material_search_.clear();
    u.redraw = true;
  }
  u.tooltip("A new .mat in Assets/Materials (Unity: Create > Material).");
  /* Round 332: a new material of a type, by group (Basic, Glass, Metal, Stylized, Volume) - fog among them; the search
   * after it, both left of Assign and Edit UVs (which show when there is room). */
  const bool of_type_fits = bar.w >= u.px(330);
  const Recti tb{bar.x + u.px(162), bar.y + u.px(3), of_type_fits ? u.px(90) : 0, bh - u.px(6)};
  if (of_type_fits) draw_material_of_type(tb);
  const int slot_width = u.font.text_width("Slot 0") + u.px(12);
  const int right_buttons = bar.w > u.px(640) ? u.px(258) + slot_width : (material_selected_ && bar.w > u.px(480)) ? u.px(102) : 0;
  if (material_selected_ && bar.w > u.px(480)) {  // (task 0186: the UV Editor on this material's faces)
    if (u.button({bar.right() - u.px(96), bar.y + u.px(3), u.px(90), bh - u.px(6)}, "Edit UVs")) uv_edit_material(material_selected_);
    u.tooltip("The UV Editor on the selected object's faces of this material (the others dimmed).");
  }
  if (bar.w > u.px(640)) {  // (task 0257: Assign to Selection as a button, not only the right-click item)
    u.label({bar.right() - u.px(252) - slot_width, bar.y, slot_width, bh}, "Slot 0", u.theme.text_dim);
    const bool can = material_selected_ && !selection_.empty();
    if (u.button_enabled({bar.right() - u.px(96) - u.px(156), bar.y + u.px(3), u.px(150), bh - u.px(6)}, "Assign to Selection", can,
                         material_selected_ ? "Select an object to assign it to." : "Select a material first."))
      for (GameObject *g : selected_objects(false)) assign_material(g, 0, material_selected_);
    u.tooltip("Replace Slot 0 (Element 0) on selected meshes. Other slots stay unchanged.");
  }
  int search_x = (of_type_fits ? tb.right() : bar.x + u.px(156)) + u.px(6);
  // Do not make an existing filter impossible to clear when the inspector opens.
  if (bar.right() - right_buttons - search_x < u.px(160) && r.h > 3*bh) {
    bar.y += bh;
    u.canvas.fill_rect(bar, u.theme.bar);
    search_x = bar.x + u.px(6);
  }
  const int end_x = bar.right() - (bar.y == r.y ? right_buttons : 0);
  if (end_x - search_x >= u.px(132)) {
    if (u.button({search_x, bar.y + u.px(3), u.px(70), bh - u.px(6)}, "Online")) online_materials_open_ = true;
    u.tooltip("Browse CC0 textures. Search and paging fetch previews. Download saves a local copy.");
    search_x += u.px(76);
  }
  const Recti sf{search_x, bar.y + u.px(4), std::max(0, std::min(u.px(200), end_x - search_x - u.px(6))), bh - u.px(8)};
  u.text_field(u.id("mat_search"), sf, material_search_, nullptr, "Search materials");
  if (!f.empty() && list.size() < all)  // say that the search hides some
    u.label({sf.right() + u.px(8), bar.y, std::max(0, end_x - sf.right() - u.px(12)), bh},
            strprintf("Showing %zu of %zu (search)", list.size(), all), u.theme.text_dim);
  /* Grid of previews on top, the selected material's editor below. */
  const bool editing = material_selected_ != nullptr;
  const int available = r.bottom() - bar.bottom();
  if (available < 1) return;
  const int reserve = std::min(available / 2, u.row_h()+1);
  const int grid_h = editing ? std::min(available-reserve, std::max(u.px(120), available * 2 / 5)) : available;
  Recti grid{r.x, bar.bottom(), r.w, grid_h};
  const int tile = u.px(84), pad = u.px(6);
  const int cols = std::max(1, (grid.w - pad) / (tile + pad));
  const int rows = ((int)list.size() + cols - 1) / cols;
  ui::Id sid = u.id("mat_grid");
  const int off = u.begin_scroll(sid, grid, rows * (tile + u.row_h() + pad) + pad);
  std::vector<MaterialPtr> shown;
  for (const Entry &e : list) shown.push_back(e.m);
  material_multi_.sync(shown, material_selected_);  // the multi-selection (task 0053)
  const bool asking = material_delete_ || !material_delete_many_.empty();  // a question is up: no new selection or Delete
  constexpr double kPreviewBudgetMs = 20.0;  // (round 418, ADR 0105: the previews a frame draws; the rest in the frames after)
  ScopedTimer previews_t;
  bool previews_left = false;
  for (size_t i = 0; i < list.size(); i++) {
    const int cx = grid.x + pad + (int)(i % (size_t)cols) * (tile + pad);
    const int cy = grid.y + pad + (int)(i / (size_t)cols) * (tile + u.row_h() + pad) - off;
    Recti cell{cx, cy, tile, tile + u.row_h()};
    if (cell.bottom() < grid.y || cell.y > grid.bottom()) continue;
    const MaterialPtr &m = list[i].m;
    const bool sel = material_multi_.has(m);
    if (u.record_buttons) u.button_rects["mat:" + m->name] = cell;  // (tests click thumbnails)
    const bool hot = u.hovered(cell);
    if (sel || hot) u.canvas.fill_round_rect(cell, u.px(4), sel ? u.theme.selection : u.theme.row_hover);
    const Recti pic{cx + u.px(4), cy + u.px(4), tile - u.px(8), tile - u.px(8)};
    if (previews_t.ms() < kPreviewBudgetMs) blit(u, material_preview(*m, tile - u.px(8)), pic);
    else if (const Preview *shown = material_preview_shown(*m, tile - u.px(8))) {
      blit(u, *shown, pic);
      previews_left = true;  // (it may be out of date: drawn again in a later frame)
    }
    else {
      u.canvas.fill_round_rect(pic, u.px(3), u.theme.bar);
      previews_left = true;
    }
    u.label({cx, cy + tile, tile, u.row_h()}, m->name, u.theme.text, ui::Align::Center);
    if (!m->asset_path.empty()) u.draw_icon(Icon::File, {cx + u.px(4), cy + u.px(4), u.px(12), u.px(12)}, u.theme.accent);
    u.tooltip(m->name + (m->asset_path.empty() ? "  (scene material)" : "  (" + m->asset_path + ")") +
              strprintf("\nUsed by %d slot(s). Click to edit; drag onto an object, a face, a Hierarchy row or a slot.", list[i].users) +
              /* (round 485: where someone about to edit one looks - its file is Unity's and never written) */
              (m->foreign ? "\nRead from a Unity .mat: what you change lasts this session, and reading it again (Assets > Reimport Unity Materials, or its "
                            "package imported again) puts the file's values back."
                          : ""));
    if (hot && in.pressed[0] && !asking) {
      /* Ctrl toggles, Shift selects the range from the last click (task 0053); a plain click selects it and may drag. */
      material_multi_.click(shown, i, in.ctrl(), in.shift());
      material_selected_ = material_multi_.has(m) ? m : material_multi_.items.empty() ? nullptr : material_multi_.items.back();
      if (!in.ctrl() && !in.shift()) asset_drag_ = {true, false, m->asset_path, m, in.mx, in.my};
    }
    if (hot && in.pressed[1]) {
      if (!material_multi_.has(m)) material_multi_.only(m);  // (right-click inside a selection keeps it)
      material_selected_ = m;
      u.open_popup(u.id("mat_ctx"), {in.mx, in.my, 0, 0});
    }
  }
  if (list.empty()) u.label({grid.x, grid.y + u.px(20), grid.w, u.row_h()}, "No materials yet. New Material Asset makes one.", u.theme.text_dim, ui::Align::Center);
  if (previews_left) u.redraw = true;  // (the next frame draws the next previews)
  u.end_scroll();
  MaterialPtr selm = material_selected_;
  u.popup(u.id("mat_ctx"), u.px(230), [this, selm] {
    auto &u = ui_;
    if (!selm) return;
    if (u.menu_item("Assign to Slot 0", nullptr, false, !selection_.empty()))
      for (GameObject *g : selected_objects(false)) assign_material(g, 0, selm);
    if (selm->asset_path.empty() && u.menu_item("Save as Material Asset")) material_selected_ = new_material_asset(selm, true);
    if (u.menu_item("Duplicate as Asset")) {
      auto copy = std::make_shared<Material>(*selm);
      copy->asset_path.clear();
      copy->name = selm->name + " Copy";
      material_selected_ = new_material_asset(copy, false);
    }
    if (u.menu_item("Select Objects Using It")) select_objects_using(selm);
    u.menu_separator();
    if (delete_menu_item(material_multi_.items.size(), "Delete Material...", "Materials")) request_material_delete(selm);
  });
  /* Ctrl+A over the window: every material shown (the search applies). Delete (or Backspace) asks to delete the
   * selected material(s). */
  const MaterialPtr *last = select_all_key(r, asking) ? material_multi_.select_all(shown) : nullptr;
  if (last) material_selected_ = *last;
  if (delete_key(r, asking || !material_selected_)) request_material_delete(material_selected_);
  /* Several at once (task 0053): one question, then each as Delete Material does; the slots they empty are one undo
   * step (every mark_changed of one frame is). */
  if (!material_delete_many_.empty()) {
    const std::vector<MaterialPtr> dms = material_delete_many_;
    DeleteQuestion q;
    q.id = "mat_delete_many";
    q.at = {r.x + r.w / 2 - u.px(190), r.y + u.px(40), 0, 0};
    q.title = strprintf("Delete %zu materials?", dms.size());
    q.confirm = "Delete All";
    size_t files = 0;
    for (const MaterialPtr &m : dms) q.names.push_back(m->name), files += !m->asset_path.empty();
    const size_t users = slots_using([&](const MaterialPtr &s) { return std::find(dms.begin(), dms.end(), s) != dms.end(); });
    std::string note = users ? strprintf("%zu slot(s) use them; their faces get the default material.", users) : std::string("No object uses them.");
    if (files) note += strprintf(" %zu file(s) go to the %s.", files, trash_name());
    q.notes.push_back(note);
    q.on_delete = [this, dms] {
      for (const MaterialPtr &m : dms) delete_material(m);
      material_multi_.items.clear();
    };
    q.on_close = [this] { material_delete_many_.clear(); };
    ask_delete(q);
  }
  /* Delete Material's confirmation (like the Project window's). */
  if (material_delete_) {
    const MaterialPtr dm = material_delete_;
    const size_t users = slots_using([&](const MaterialPtr &s) { return s == dm; });
    DeleteQuestion q;
    q.id = "mat_delete";
    q.at = {r.x + r.w / 2 - u.px(190), r.y + u.px(40), 0, 0};
    q.title = "Delete the material " + dm->name + "?";
    q.notes.push_back(users ? strprintf("%zu slot(s) use it; their faces get the default material.", users) : std::string("No object uses it."));
    if (!dm->asset_path.empty()) q.notes.push_back("Its file " + fs::filename(dm->asset_path) + " goes to the " + trash_name() + ".");
    q.on_delete = [this, dm] { delete_material(dm); };
    q.on_close = [this] { material_delete_ = nullptr; };  // (clicking away now cancels it, as in the other windows)
    ask_delete(q);
  }
  if (!editing) return;
  /* The material's own inspector, outside any object. */
  Recti ed{r.x, grid.bottom() + 1, r.w, r.bottom() - grid.bottom() - 1};
  if (ed.h < 1 || ed.w <= u.px(18)) return;
  u.canvas.hline(ed.x, ed.right(), ed.y - 1, u.theme.border);
  ui::Id eid = u.id("mat_edit_scroll");
  static int content_h = 0;
  const int eoff = u.begin_scroll(eid, ed, content_h);
  ui::Layout lay{{ed.x + u.px(6), ed.y, ed.w - u.px(18), ed.h}, ed.y + u.px(6) - eoff};
  lay.row_h = u.row_h();
  Recti head = lay.row(u.row_h() + u.px(4));
  const Preview &p = material_preview(*material_selected_, u.px(64));
  (void)p;
  u.label(head, material_selected_->name + (material_selected_->asset_path.empty() ? "  (scene material)" : "  (" + material_selected_->asset_path + ")"),
          u.theme.text_bright);
  u.push_id((uint64_t)(uintptr_t)material_selected_.get());
  draw_material_fields(lay, material_selected_, material_multi_.items.size() > 1 ? &material_multi_.items : nullptr);  // several selected: all of them (task 0147)
  u.pop_id();
  content_h = lay.y + eoff - ed.y + u.px(20);
  u.end_scroll();
}

size_t Editor::delete_material(const MaterialPtr &m) {
  if (!m) return 0;
  size_t slots = 0;
  scene_->for_each([&](GameObject &g) {
    if (auto *mr = g.get<MeshRenderer>())
      for (MaterialPtr &s : mr->materials)
        if (s == m) {
          s = nullptr;  // an empty slot: the default material
          slots++;
        }
  });
  const std::string name = m->name;
  bool file = false;
  if (!m->asset_path.empty()) {
    const std::string abs = resolve_asset_path(m->asset_path);
    if (fs::exists(abs)) file = delete_project_entry(abs);
    else forget_material_assets(m->asset_path);
  }

  if (material_selected_ == m) material_selected_ = nullptr;
  if (material_delete_ == m) material_delete_ = nullptr;
  mark_changed("Delete Material " + name);
  Log::info("Deleted the material %s: %zu slot(s) emptied%s", name.c_str(), slots, file ? ", its file is in the Recycle Bin / Trash" : "");
  return slots;
}

void Editor::set_material_ref(Material *mat, const std::string &field, const MaterialPtr &picked) {
  if (!mat || !picked) return;
  if (picked->asset_path.empty()) {
    Log::warn("%s takes a material asset: save %s as a Material Asset first", field.c_str(), picked->name.c_str());
    return;
  }
  if (picked.get() == mat) {
    Log::warn("%s: a material can't be its own part (leave it empty for its own maps)", field.c_str());
    return;
  }
  std::string *slot = field == "Axis Top"      ? &mat->axis_top
                      : field == "Axis Side"   ? &mat->axis_side
                      : field == "Axis Bottom" ? &mat->axis_bottom
                      : field == "Axis High"   ? &mat->axis_high  // task 0040
                                               : nullptr;
  if (!slot) return;
  *slot = picked->asset_path;
  mat->touch();
  mark_changed("Set " + field + " " + picked->name);
}

/* Everything a face or slot can use: the object's own slots first, then the
 * material assets (every folder), then the scene's other materials. */
std::vector<MaterialPtr> Editor::pickable_materials(GameObject *g) {
  std::vector<MaterialPtr> out;
  std::unordered_set<const Material *> seen;
  auto add = [&](const MaterialPtr &m) {
    if (m && seen.insert(m.get()).second) out.push_back(m);
  };
  if (g)
    if (auto *mr = g->get<MeshRenderer>())
      for (auto &m : mr->materials) add(m);
  for (const std::string &path : material_asset_paths()) add(material_asset(path));
  for (const MaterialPtr &m : scene_materials()) add(m);
  return out;
}

bool Editor::assign_material_to_selected_faces(const MaterialPtr &m) {
  GameObject *g = edit_object();
  if (!g || !m) return false;
  for (size_t f = 0; f < face_sel_.size(); f++)
    if (face_sel_[f]) {
      assign_material_to_face(g, (uint32_t)f, m);  // all selected faces, through a selected one
      return true;
    }
  Log::warn("Select faces first (press 3 for face mode)");
  return false;
}

/* A popup grid of material previews (Unity's object picker for materials):
 * the materials themselves, not slot numbers. */
void Editor::material_picker_popup(ui::Id pid, GameObject *g, std::function<void(const MaterialPtr &)> pick) {
  auto &u = ui_;
  u.popup(pid, u.px(380), [this, g, pick] {
    auto &u = ui_;
    Recti sr = u.popup_row(u.row_h() + u.px(6));
    u.text_field(u.id("matpick_search"), {sr.x + u.px(6), sr.y + u.px(3), sr.w - u.px(12), sr.h - u.px(6)}, material_pick_search_, nullptr,
                 "Search materials");
    const std::string f = to_lower(material_pick_search_);
    std::vector<MaterialPtr> list = pickable_materials(g);
    list.erase(std::remove_if(list.begin(), list.end(), [&](const MaterialPtr &m) { return !f.empty() && to_lower(m->name).find(f) == std::string::npos; }),
               list.end());
    std::vector<MaterialPtr> slots;
    if (g)
      if (auto *mr = g->get<MeshRenderer>()) slots = mr->materials;
    const int tile = u.px(64), pad = u.px(6);
    const int cols = 5;
    for (size_t i = 0; i < list.size(); i += cols) {
      Recti row = u.popup_row(tile + u.row_h() + pad);
      for (size_t k = i; k < std::min(list.size(), i + cols); k++) {
        const MaterialPtr &m = list[k];
        Recti cell{row.x + pad + (int)(k - i) * (tile + pad), row.y + pad / 2, tile, tile + u.row_h()};
        const bool hot = u.hovered(cell);
        if (hot) u.canvas.fill_round_rect(cell, u.px(4), u.theme.row_hover);
        blit(u, material_preview(*m, tile - u.px(6)), {cell.x + u.px(3), cell.y + u.px(3), tile - u.px(6), tile - u.px(6)});
        u.label({cell.x, cell.y + tile, cell.w, u.row_h()}, m->name, u.theme.text, ui::Align::Center);
        int slot = -1;
        for (size_t s = 0; s < slots.size(); s++)
          if (slots[s] == m && slot < 0) slot = (int)s;
        if (slot >= 0) u.canvas.text(u.font, cell.x + u.px(4), cell.y + u.px(2), strprintf("%d", slot), u.theme.text_bright);
        else if (!m->asset_path.empty()) u.draw_icon(Icon::File, {cell.x + u.px(4), cell.y + u.px(4), u.px(12), u.px(12)}, u.theme.accent);
        u.tooltip(m->name + (slot >= 0 ? strprintf("  (slot %d of this object)", slot) : m->asset_path.empty() ? "  (scene material)" : "  (" + m->asset_path + ")"));
        if (hot && u.in.pressed[0]) {
          pick(m);
          u.close_popups();
          u.consume_click();
          return;
        }
      }
    }
    if (list.empty()) {
      Recti r = u.popup_row();
      u.label(r, "No materials match.", u.theme.text_dim, ui::Align::Center);
    }
    Recti b = u.popup_row(u.row_h() + u.px(6));
    if (u.button({b.x + u.px(6), b.y + u.px(3), b.w - u.px(12), b.h - u.px(6)}, "New Material Asset", false, Icon::Plus)) {
      if (MaterialPtr m = new_material_asset(nullptr, false)) pick(m);
      u.close_popups();
    }
  });
}

}  // namespace bl
