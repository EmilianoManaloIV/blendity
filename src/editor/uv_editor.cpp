// SPDX-License-Identifier: GPL-2.0-or-later
// UV Editor window (Blender: UV Editor, blender/source/blender/editors/uvedit
// and space_image). Unity has no UV editor, so this window keeps Unity's
// navigation (MMB pan, wheel zoom, W/E/R tools) around Blender's UV tools.
#include "editor.h"

#include "../core/core.h"
#include "../scene/uv.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace bl {

using ui::Icon;

MeshPtr *Editor::uv_target(GameObject **owner) {
  GameObject *g = edit_mode_ ? edit_object() : active_object();
  if (owner) *owner = g;
  if (!g) return nullptr;
  auto *mf = g->get<MeshFilter>();
  return mf && mf->mesh ? &mf->mesh : nullptr;
}

/* PartField's features for every face of `m` (task 0180): the model loaded the first time; false (with the reason in
 * the Console) when it isn't installed or fails - Part Unwrap then uses the geometric tree. */
bool Editor::partfield_features(const Mesh &m, std::vector<float> &features, int &dims) {
  std::string error;
  if (!partfield_) partfield_ = partfield::load(error);
  if (!partfield_) {
    Log::warn("Part Unwrap: %s - the geometric part tree is used", error.c_str());
    return false;
  }
  ScopedTimer t;
  if (!partfield::face_features(*partfield_, m, dims, features, error)) {
    Log::warn("Part Unwrap: PartField failed (%s) - the geometric part tree is used", error.c_str());
    return false;
  }
  Log::info("PartField: %d features for each of %zu faces in %.0f ms", dims, m.face_count(), t.ms());
  return true;
}

/* PartUV's measures of the UV map (task 0179): islands, cut length, distortion. Changes nothing. */
void Editor::uv_report_log() {
  GameObject *g = nullptr;
  MeshPtr *mp = uv_target(&g);
  if (!mp || !*mp) {
    Log::warn("uv report needs an object with a MeshFilter");
    return;
  }
  const uvops::UVReport r = uvops::uv_report(**mp, nullptr);
  Log::info("UV report: %d chart(s), seams %.3f m long, distortion %.3f (mean) / %.3f (worst; 1 = none)", r.charts, r.seam_length,
            r.distortion_mean, r.distortion_max);
}

ActionAvailability Editor::unwrap_availability() {
  GameObject *g = nullptr;
  if (!uv_target(&g)) return {"No mesh selected.", "Select a mesh in the Hierarchy.", "uv"};
  if (g->get<Blockout>() || g->get<BlockoutPiece>())
    return {"Blockout regenerates UVs.", "Select an editable mesh.", "uv"};
  return {"", "", "uv"};
}

void Editor::uv_op(const std::string &op) {
  if (op == "report") {
    uv_report_log();
    return;
  }
  GameObject *g = nullptr;
  MeshPtr *mp = uv_target(&g);
  if (!mp) {
    Log::warn("UV tools need an object with a MeshFilter (select one, or Tab into Edit Mode)");
    return;
  }
  if (blockout_refuses_edit_mode(g)) return;  // (round 477: UVs written into a Blockout's mesh would go at its next rebuild)
  /* Task 0266: Adjust Last runs an operator with numbers again from this - a detached copy, not a share of the live mesh
   * (a share would make the operator copy it, and whatever holds the mesh would see the old one). */
  const bool pack = op == "pack" || op == "pack_quick" || op == "pack_compact";
  const MeshPtr uv_before = op == "unwrap" || op == "smart" || pack ? mesh_copy_bare(**mp) : nullptr;
  Mesh &m = *mesh_make_mutable(*mp);
  /* Operate on the selected faces in Edit Mode (Blender behaviour), else on everything; only the UV Editor's
   * material slots (task 0186). */
  std::vector<uint8_t> mask;
  const uvops::Mask *pm = nullptr;
  if (edit_mode_ && std::find(face_sel_.begin(), face_sel_.end(), 1) != face_sel_.end()) {
    mask = face_sel_;
    mask.resize(m.face_count(), 0);
    pm = &mask;
  }
  if (!uv_slots_.empty()) {
    if (!pm) mask.assign(m.face_count(), 1);
    for (size_t f = 0; f < m.face_count(); f++) mask[f] = mask[f] && uv_slot_active(m, f);
    pm = &mask;
  }
  ScopedTimer t;
  int islands = -1;
  if (op == "unwrap") islands = uvops::unwrap_lscm(m, pm);
  else if (op == "smart") islands = uvops::smart_project(m, pm);
  else if (op == "parts") {
    uvops::PartUnwrapOptions po;
    po.tau = part_tau_;
    po.multi_tile = part_multi_tile_;
    std::vector<float> features;
    if (part_semantic_ && partfield_features(m, features, po.feature_dims)) po.face_features = &features;
    const uvops::PartUnwrapReport r = uvops::part_unwrap(m, pm, po);
    islands = r.charts;
    Log::info("Part Unwrap: %d chart(s) in %d part(s), distortion %.3f (worst %.3f, bound %.2f), seams %.3f m; %d charts tried, %d by ABF++; the part tree %s",
              r.charts, r.parts, r.distortion, r.distortion_max, po.tau, r.seam_length, r.flattened, r.abf_charts,
              r.learned_tree ? "PartField's" : "from the geometry");
  }
  else if (op == "cube") uvops::project_cube(m, pm, std::max(0.001f, length(m.bounds().extent()) * 2.0f / std::sqrt(3.0f)));
  else if (op == "cylinder") uvops::project_cylinder(m, pm);
  else if (op == "sphere") uvops::project_sphere(m, pm);
  else if (op == "view") {
    float aspect = scene_rect_.h > 0 ? scene_rect_.w / (float)scene_rect_.h : 1.0f;
    uvops::project_view(m, pm, cam_.proj(aspect) * cam_.view() * g->world_matrix());
  }
  else if (op == "reset") uvops::reset(m, pm);
  else if (pack) {
    const auto method = op == "pack_quick" ? uvops::PackMethod::Quick :
                        op == "pack_compact" ? uvops::PackMethod::Compact : uvops::PackMethod::Standard;
    uvops::pack_islands(m, pm, 0.02f, true, method);
  }
  else if (op == "average") uvops::average_island_scale(m, pm);
  else if (op == "mark_seam" || op == "clear_seam" || op == "mark_sharp_seam" || op == "clear_sharp_seam") {
    if (!edit_mode_) {
      Log::warn("Enter Edit Mode and select the edges or faces to mark or clear");
      return;
    }
    const bool both = op == "mark_sharp_seam" || op == "clear_sharp_seam";
    const bool mark = op == "mark_seam" || op == "mark_sharp_seam";
    const size_t n = mark_selected_edges(m, both, true, mark);
    Log::info("%s %zu %s edge(s)", mark ? "Marked" : "Cleared", n, both ? "sharp + seam" : "seam");
  }
  else if (op == "seams_from_sharp" || op == "seams_from_sharp_unwrap") {
    /* Blender: Select Sharp Edges (30 degrees by default) then Mark Seam. In Edit
     * Mode with faces selected, only their edges; otherwise the whole mesh. */
    const size_t n = meshops::seams_from_sharp(m, seam_angle_, pm);
    Log::info("Seams from sharp edges (> %.0f deg): %zu new seam(s)", seam_angle_, n);
    if (op == "seams_from_sharp_unwrap") islands = uvops::unwrap_lscm(m, pm);
  }
  else {
    Log::warn("Unknown UV operation '%s'", op.c_str());
    return;
  }
  m.touch();
  mark_changed("UV: " + op);
  if (g && uv_before) record_uv_last(g->id, op, uv_before, pm);  // (task 0266: Unwrap's and Pack's margin, Smart UV's angle)
  if (islands >= 0) Log::info("UV %s: %d island(s) in %.1f ms", op.c_str(), islands, t.ms());
  else Log::info("UV %s done in %.1f ms", op.c_str(), t.ms());
}

/* Identical Reset quads redraw the same two triangles and four edges. Include
 * winding and ordered edge styles, which affect the sequence of pixel blends. */
static constexpr int reversed_reset_quad = 1 << 8;

static int reset_quad_edges(const Mesh &m, uint32_t b, const std::vector<uint8_t> &selected) {
  static const Vec2 unit[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  auto matches = [&](bool reverse) {
    for (int i = 0; i < 4; ++i) {
      const Vec2 p = unit[reverse ? ((4 - i) % 4) : i], uv = m.uvs[b + i];
      if (uv.x != p.x || uv.y != p.y) return false;
    }
    return true;
  };
  int styles = matches(false) ? 0 : reversed_reset_quad;
  if (styles && !matches(true)) return -1;
  for (int i = 0; i < 4; ++i) {
    const uint32_t a = b + i, z = b + ((i + 1) % 4);
    const int style = m.is_seam(m.corner_verts[a], m.corner_verts[z]) ? 2 : (selected[a] && selected[z] ? 1 : 0);
    styles |= style << (2 * i);
  }
  return styles;
}

/* The canvas truncates coverage times fill alpha per triangle. Capture that
 * alpha using the original rasterizer, then blend both triangles in order at
 * the shared diagonal, even if the next face has a different RGB fill. */
struct ResetQuadFill {
  int draws = 0;
  uint32_t alpha = 0;
  std::vector<uint16_t> coverage;

  bool draw(Canvas &canvas, Image &mask, const Recti &r, const Vec2 *pts, uint32_t fill) {
    if (draws < 4 && ++draws < 4) return false;
    if (coverage.empty()) prepare(mask, r, pts, fill >> 24);
    if (alpha != (fill >> 24)) return false;
    const uint32_t rgb = fill & 0xFFFFFF;
    size_t k = 0;
    for (int y = r.y; y < r.bottom(); ++y) {
      for (int x = r.x; x < r.right(); ++x) {
        const uint16_t a = coverage[k++];
        if (a & 255) canvas.blend_px_a(x, y, rgb | (uint32_t(a & 255) << 24), 1.0f);
        if (a >> 8) canvas.blend_px_a(x, y, rgb | (uint32_t(a >> 8) << 24), 1.0f);
      }
    }
    return true;
  }

  void prepare(Image &mask, const Recti &r, const Vec2 *pts, uint32_t a) {
    if (mask.pixels.empty()) {
      // Keep the original pixel coordinates when evaluating triangle distances.
      mask.width = r.right();
      mask.height = r.bottom();
      mask.pixels.resize((size_t)mask.width * mask.height);
    }
    alpha = a;
    coverage.resize((size_t)r.w * r.h);
    Canvas cv;
    cv.begin(&mask);
    cv.push_clip(r);
    cv.set_blend_max(true);
    for (int i = 0; i < 2; ++i) {
      for (int y = r.y; y < r.bottom(); ++y) std::fill_n(mask.row(y) + r.x, r.w, 0u);
      cv.fill_triangle(pts[0], pts[i + 1], pts[i + 2], a << 24);
      size_t k = 0;
      for (int y = r.y; y < r.bottom(); ++y)
        for (int x = r.x; x < r.right(); ++x) coverage[k++] |= (mask.row(y)[x] >> 24) << (8 * i);
    }
  }
};

void Editor::draw_uv_editor(const Recti &r) {
  auto &u = ui_;
  auto &in = u.in;
  uv_rect_ = r;  // (the hint table's row: task 0254)
  /* ---- toolbar ---- */
  int bh = u.row_h() + u.px(6);
  Recti bar{r.x, r.y, r.w, bh};
  u.canvas.fill_rect(bar, u.theme.bar);
  int x = bar.x + u.px(6), y = bar.y + u.px(3), h = bh - u.px(6);
  struct B { const char *label, *op, *tip; };
  static const B buttons[] = {  // (static: the More menu's popup reads it after this frame's draw - task 0255)
      {"Unwrap", "unwrap", "Unwrap: Least Squares Conformal Maps per seam-bounded island, then pack.\nBlender: UV > Unwrap (Conformal)."},
      {"Smart UV", "smart", "Smart UV Project: group faces by normal, project and pack. No seams needed."},
      {"Part Unwrap", "parts", "Unwrap by parts (PartUV): as few charts as keep each chart's stretch under the bound (the Parts\nbutton sets the bound and the tiles); ABF++ then LSCM; each part's charts packed together. No seams needed."},
      {"Cube", "cube", "Cube Projection: each face projected along its main axis."},
      {"Cylinder", "cylinder", "Cylinder Projection around the object's Y axis."},
      {"Sphere", "sphere", "Sphere Projection (latitude / longitude)."},
      {"View", "view", "Project From View: UVs = what the Scene camera sees."},
      {"Reset", "reset", "Reset: every face fills the 0-1 square."},
      {"Pack", "pack", "Pack Islands into 0-1 with margin and rotation."},
      {"Quick Pack", "pack_quick", "Pack UV islands without rotating them. Skips fitting a rotated box."},
      {"Compact Pack", "pack_compact", "Try multiple row widths and keep the largest island scale."},
      {"Avg Scale", "average", "Average Islands Scale: equal texel density."},
      {"Mark Seam", "mark_seam", "Mark selected edges or face edges as UV seams. N-gon mode skips hidden edges.\nBlender: Edge > Mark Seam."},
      {"Clear Seam", "clear_seam", "Clear seams on selected edges or face edges."},
      {"Mark Sharp + Seam", "mark_sharp_seam", "Make selected edges hard and cut UVs along them."},
      {"Clear Sharp + Seam", "clear_sharp_seam", "Remove both sharp and UV seam marks from selected edges."},
      {"Seams from Sharp", "seams_from_sharp_unwrap", "Mark a seam on every sharp edge (faces meeting at more than the Seam Angle, or marked sharp),\n"
       "then unwrap. Blender: Select Sharp Edges, Mark Seam, Unwrap."}};
  std::vector<const B *> more;  // (task 0255: a narrow window folds the rest into a menu instead of dropping them)
  /* Task 0293: narrower than the bar's two halves, the right-hand half (Parts, materials, background, Stretch) gets a row
   * of its own below, and the tools fold into More only for More's own room. */
  // Resolve against the current target both in the bar and when More draws later.
  auto availability = [this](std::string_view op) -> ActionAvailability {
    auto state = unwrap_availability();
    if (!state.enabled()) return state;
    if (!edit_mode_ && (op == "mark_seam" || op == "clear_seam" || op == "mark_sharp_seam" || op == "clear_sharp_seam"))
      return {"Seams need Edit Mode.", "Enter Edit Mode and select edges or faces.", "uv"};
    return state;
  };
  const bool narrow = r.w < u.px(780);
  const int fold = narrow ? bar.right() - u.font.text_width("More") - u.px(20) : bar.right() - u.px(470) - u.px(48);
  for (const B &b : buttons) {
    int w = u.font.text_width(b.label) + u.px(14);
    if (x + w > fold) {  // (task 0287: room for More left of the Parts button)
      more.push_back(&b);
      continue;
    }
    const auto state = availability(b.op);
    if (u.button_enabled({x, y, w, h}, b.label, state.enabled(), state.explanation().c_str())) uv_op(b.op);
    u.note_lesson(state.lesson);
    u.tooltip(b.tip);
    x += w + u.px(3);
  }
  if (!more.empty()) {
    const int mw = u.font.text_width("More") + u.px(14);
    const ui::Id more_id = u.id("uv_more");
    if (u.button({x, y, mw, h}, "More")) u.open_popup(more_id, {x, y, mw, h});
    u.tooltip(strprintf("%zu more tool%s the bar has no room for.", more.size(), more.size() == 1 ? "" : "s"));
    u.popup(more_id, u.px(220), [this, more, availability] {
      for (const B *b : more) {
        const auto state = availability(b->op);
        if (ui_.menu_item(b->label, nullptr, false, state.enabled(), ui::Icon::None, state.explanation().c_str()))
          uv_op(b->op);
        ui_.note_lesson(state.lesson);
      }
    });
  }
  int rows = 1;
  Recti side = bar;  // (where the right-hand half goes: this bar's right, or a row of its own when narrow)
  int sx = bar.right() - u.px(466);
  if (narrow) {
    side = {r.x, r.y + bh, r.w, bh};
    u.canvas.fill_rect(side, u.theme.bar);
    sx = side.x + u.px(6);
    rows = 2;
  }
  /* A control's place on the side row; in a narrow window one that doesn't fit starts another row. */
  auto place = [&](int w, int gap) {
    if (narrow && sx + w > side.right() - u.px(4)) {
      side = {r.x, side.bottom(), r.w, bh};
      u.canvas.fill_rect(side, u.theme.bar);
      sx = side.x + u.px(6);
      rows++;
    }
    const Recti at{sx, side.y + u.px(3), w, h};
    sx += w + gap;
    return at;
  };
  draw_uv_parts_options(place(u.px(62), u.px(4)));  // (task 0287)
  draw_uv_material_filter(place(u.px(144), narrow ? u.px(4) : u.px(6)));
  static const char *bgs[] = {"Material Texture", "UV Grid", "Color Grid", "None"};
  if (u.combo(u.id("uv_bg"), place(u.px(150), narrow ? u.px(4) : u.px(6)), uv_bg_, bgs, 4)) {
  }
  u.tooltip("What the UV square shows behind the faces: the material's texture, or a grid to judge stretching by.");
  if (u.button(place(u.px(88), 0), "Stretch", uv_stretch_)) uv_stretch_ = !uv_stretch_;
  u.tooltip("Color faces by area distortion: blue = compressed, green = even, red = stretched.");

  Recti bar2{r.x, r.y + rows * bh, r.w, bh};
  rows += draw_uv_tool_row(bar2);
  Recti view{r.x, r.y + rows * bh, r.w, r.h - rows * bh};
  u.canvas.fill_rect(view, Color::hex(0x262626));
  u.canvas.push_clip(view);
  GameObject *g = nullptr;
  MeshPtr *mp = uv_target(&g);
  float size = std::min(view.w, view.h) * 0.85f * uv_zoom_;
  float cx = view.x + view.w * 0.5f + uv_pan_.x, cy = view.y + view.h * 0.5f + uv_pan_.y;
  auto to_screen = [&](Vec2 t) { return Vec2(cx + (t.x - 0.5f) * size, cy - (t.y - 0.5f) * size); };
  auto to_uv = [&](float sx, float sy) { return Vec2((sx - cx) / size + 0.5f, -(sy - cy) / size + 0.5f); };

  /* ---- background image in the 0-1 square ---- */
  TexturePtr bg;
  if (uv_bg_ == 1) bg = texture_uv_grid();
  else if (uv_bg_ == 2) bg = texture_color_grid();
  else if (uv_bg_ == 0 && g)
    if (auto *mr = g->get<MeshRenderer>()) bg = mr->material(uv_slots_.empty() ? 0 : uv_slots_[0])->textures().base;
  Vec2 s0 = to_screen({0, 1}), s1 = to_screen({1, 0});
  Recti sq{(int)s0.x, (int)s0.y, (int)(s1.x - s0.x), (int)(s1.y - s0.y)};
  if (bg && !bg->levels.empty()) {
    int lv = 0;
    while (lv + 1 < (int)bg->levels.size() && bg->levels[lv + 1].w >= sq.w) lv++;
    const Texture::Level &L = bg->levels[lv];
    Recti c = sq.intersect(u.canvas.clip());
    Image *img = u.canvas.target();
    for (int yy = c.y; yy < c.bottom(); yy++)
      for (int xx = c.x; xx < c.right(); xx++) {
        Vec4 v = bg->fetch(lv, (xx - sq.x) * L.w / std::max(1, sq.w), (yy - sq.y) * L.h / std::max(1, sq.h), TexWrap::Extend);
        img->row(yy)[xx] = to_display_pixel(v.xyz() * 0.75f, ViewTransform::Standard, 0.0f);
      }
  }
  else {
    u.canvas.fill_rect(sq, Color::hex(0x303030));
  }
  for (int k = 0; k <= 10; k++) {
    Vec2 a = to_screen({k / 10.0f, 0}), b = to_screen({k / 10.0f, 1});
    u.canvas.line(a.x, a.y, b.x, b.y, Color::hex(0x5A5A5A, k % 5 == 0 ? 160 : 70), 1.0f);
    a = to_screen({0, k / 10.0f});
    b = to_screen({1, k / 10.0f});
    u.canvas.line(a.x, a.y, b.x, b.y, Color::hex(0x5A5A5A, k % 5 == 0 ? 160 : 70), 1.0f);
  }
  u.canvas.rect_outline(sq, Color::hex(0x8A8A8A));

  if (!mp) {
    u.label({view.x, view.y + u.px(20), view.w, u.row_h()}, "Select an object with a mesh (or Tab into Edit Mode) to edit its UVs", u.theme.text_dim, ui::Align::Center);
    u.canvas.pop_clip();
    return;
  }
  const Mesh &m = **mp;
  if (!m.has_uvs()) {
    u.label({view.x, view.y + u.px(20), view.w, u.row_h()}, "This mesh has no UV map yet - press Unwrap or Smart UV", u.theme.warning, ui::Align::Center);
    u.canvas.pop_clip();
    return;
  }
  if (uv_sel_.size() != m.corner_count()) uv_sel_.assign(m.corner_count(), 0);
  /* Faces shown: Edit Mode selection if any (Blender), else all. */
  bool use_sel = !uv_sync_ && edit_mode_ && g && g->id == edit_obj_ && std::find(face_sel_.begin(), face_sel_.end(), 1) != face_sel_.end();  // syncing: every face shows
  auto in_view = [&](size_t f) { return !use_sel || (f < face_sel_.size() && face_sel_[f]); };
  auto shown = [&](size_t f) { return in_view(f) && uv_slot_active(m, f); };  // (editable: drawn, picked, selected)
  uv_clip_selection(m);
  if (!uv_hide_others_)
    for (size_t f = 0; f < m.face_count(); f++) {  // (the other materials' faces: a ghost behind)
      if (!in_view(f) || uv_slot_active(m, f)) continue;
      const uint32_t b = m.face_offsets[f], n = m.face_size(f);
      for (uint32_t i = 0; i < n; i++) {
        const Vec2 p = to_screen(m.uvs[b + i]), q = to_screen(m.uvs[b + (i + 1) % n]);
        u.canvas.line(p.x, p.y, q.x, q.y, Color::hex(0x808080, 60), 1.0f);
      }
    }
  std::vector<float> stretch;
  if (uv_stretch_) stretch = uvops::face_area_stretch(m);
  const bool check_reset_runs = m.face_count() >= 64 && !u.canvas.has_xform();
  int previous_edges = -1;
  uint32_t previous_fill = 0;
  size_t repeats = 0;
  bool settled = false;
  // The two-pixel seam stroke and its antialiasing extend beyond the UV square.
  const Recti footprint = Recti{sq.x - 4, sq.y - 4, sq.w + 8, sq.h + 8}.intersect(u.canvas.clip());
  const size_t footprint_pixels = (size_t)footprint.w * footprint.h;
  const size_t mask_pixels = (size_t)footprint.right() * footprint.bottom();
  // Keep staging below 8 MiB and avoid a full-offset staging image for a narrow clipped square.
  const bool cache_fills = check_reset_runs && footprint.w >= 32 && footprint.h >= 32 &&
                           footprint_pixels <= 1024 * 1024 && mask_pixels <= 2 * 1024 * 1024 &&
                           mask_pixels <= 12 * footprint_pixels;
  std::array<ResetQuadFill, 4> fill_masks;
  Image mask;
  std::vector<uint32_t> before;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (!shown(f)) continue;
    uint32_t b = m.face_offsets[f], n = m.face_size(f);
    std::vector<Vec2> pts(n);
    for (uint32_t i = 0; i < n; i++) pts[i] = to_screen(m.uvs[b + i]);
    uint32_t fill = Color::hex(0x7A7A7A, 40);
    const bool selected_fill = !uv_stretch_ && edit_mode_ && f < face_sel_.size() && face_sel_[f];
    if (uv_stretch_) {
      float d = std::fabs(std::log2(std::max(stretch[f], 1e-4f)));
      Vec3 c = d < 0.5f ? lerp(Vec3(0.2f, 0.4f, 1.0f), Vec3(0.2f, 0.9f, 0.3f), d * 2) : lerp(Vec3(0.2f, 0.9f, 0.3f), Vec3(1.0f, 0.2f, 0.1f), saturate(d - 0.5f));
      fill = Color::from(c, 0.55f);
    }
    else if (selected_fill) fill = Color::hex(0xFF8C1A, 45);
    const int edges = check_reset_runs && n == 4 ? reset_quad_edges(m, b, uv_sel_) : -1;
    if (edges < 0 || edges != previous_edges || fill != previous_fill) {
      previous_edges = edges;
      previous_fill = fill;
      repeats = 0;
      settled = false;
    }
    if (settled) continue;
    // Test a full draw including its edge fringe. Once it changes no pixels,
    // repeating the same sequence on the same buffer cannot change it either.
    const bool check = edges >= 0 && !footprint.empty() && ++repeats % 64 == 0;
    const Image &target = *u.canvas.target();
    if (check) {
      before.resize((size_t)footprint.w * footprint.h);
      for (int y = 0; y < footprint.h; ++y) {
        const size_t offset = (size_t)(footprint.y + y) * target.width + footprint.x;
        std::copy_n(target.pixels.data() + offset, footprint.w, before.data() + (size_t)y * footprint.w);
      }
    }
    const int fill_index = ((edges & reversed_reset_quad) ? 2 : 0) + (selected_fill ? 1 : 0);
    if (!cache_fills || edges < 0 || !fill_masks[fill_index].draw(u.canvas, mask, footprint, pts.data(), fill))
      for (uint32_t i = 1; i + 1 < n; i++) u.canvas.fill_triangle(pts[0], pts[i], pts[i + 1], fill);
    for (uint32_t i = 0; i < n; i++) {
      uint32_t j = (i + 1) % n;
      bool seam = m.is_seam(m.corner_verts[b + i], m.corner_verts[b + j]);
      bool sel = uv_sel_[b + i] && uv_sel_[b + j];
      u.canvas.line(pts[i].x, pts[i].y, pts[j].x, pts[j].y, seam ? Color::hex(0xFF3030) : (sel ? Color::hex(0xFFA733) : Color::hex(0xD0D0D0, 200)), seam ? 2.0f : 1.0f);
    }
    if (check) {
      settled = true;
      for (int y = 0; y < footprint.h && settled; ++y) {
        const auto *saved = before.data() + (size_t)y * footprint.w;
        const size_t offset = (size_t)(footprint.y + y) * target.width + footprint.x;
        settled = std::equal(saved, saved + footprint.w, target.pixels.data() + offset);
      }
    }
  }
  /* Unselected UV vertices only when they will not swamp the layout. */
  bool all_dots = m.corner_count() * 40.0f < size * size * 0.02f || m.corner_count() < 600;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (!shown(f)) continue;
    for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++) {
      if (!uv_sel_[c] && !all_dots) continue;
      Vec2 p = to_screen(m.uvs[c]);
      u.canvas.fill_circle(p.x, p.y, (float)u.px(uv_sel_[c] ? 2.5f : 1.5f), uv_sel_[c] ? Color::hex(0xFFA733) : Color::hex(0x101010));
    }
  }

  /* ---- the gizmo (the Scene view's, in 2D): at the selection's bounds centre ---- */
  struct GizmoHit {
    UvDrag mode = UvDrag::None;
    int axis = 0;
  };
  Vec2 sel_lo(1e30f, 1e30f), sel_hi(-1e30f, -1e30f);
  size_t sel_n = 0;
  for (size_t k = 0; k < uv_sel_.size() && k < m.corner_count(); k++)
    if (uv_sel_[k]) {
      sel_lo = Vec2(std::min(sel_lo.x, m.uvs[k].x), std::min(sel_lo.y, m.uvs[k].y));
      sel_hi = Vec2(std::max(sel_hi.x, m.uvs[k].x), std::max(sel_hi.y, m.uvs[k].y));
      sel_n++;
    }
  const bool gizmo_on = sel_n > 0 && (tool_ == Tool::Move || tool_ == Tool::Rotate || tool_ == Tool::Scale || tool_ == Tool::Transform);
  const Vec2 gc = to_screen((sel_lo + sel_hi) * 0.5f);
  const float arm = (float)u.px(64), ring = (float)u.px(48), box = (float)u.px(5);
  const bool show_move = tool_ == Tool::Move || tool_ == Tool::Transform, show_rot = tool_ == Tool::Rotate || tool_ == Tool::Transform,
             show_scale = tool_ == Tool::Scale || tool_ == Tool::Transform;
  const float scale_arm = tool_ == Tool::Transform ? arm * 0.7f : arm;
  uv_gizmo_valid_ = gizmo_on;
  uv_gizmo_centre_ = gc;
  uv_gizmo_arm_ = arm;
  auto seg_dist = [](Vec2 p, Vec2 a, Vec2 b) {
    const Vec2 ab = b - a;
    const float t = clampf(dot(p - a, ab) / std::max(1e-6f, dot(ab, ab)), 0.0f, 1.0f);
    return length(a + ab * t - p);
  };
  auto gizmo_hit = [&](Vec2 p) {
    GizmoHit h;
    if (!gizmo_on) return h;
    const float tol = (float)u.px(6);
    if (std::fabs(p.x - gc.x) <= box * 1.6f && std::fabs(p.y - gc.y) <= box * 1.6f) {
      h.mode = show_move ? UvDrag::Move : show_scale ? UvDrag::Scale : UvDrag::None;
      return h;
    }
    if (show_scale) {
      if (length(p - (gc + Vec2(scale_arm, 0))) <= box * 2) return GizmoHit{UvDrag::Scale, 1};
      if (length(p - (gc + Vec2(0, -scale_arm))) <= box * 2) return GizmoHit{UvDrag::Scale, 2};
    }
    if (show_move) {
      if (seg_dist(p, gc, gc + Vec2(arm, 0)) <= tol) return GizmoHit{UvDrag::Move, 1};
      if (seg_dist(p, gc, gc + Vec2(0, -arm)) <= tol) return GizmoHit{UvDrag::Move, 2};
    }
    if (show_rot && std::fabs(length(p - gc) - ring) <= tol) return GizmoHit{UvDrag::Rotate, 0};
    return h;
  };
  {
    const GizmoHit hh = gizmo_hit(Vec2((float)in.mx, (float)in.my));
    uv_gizmo_hot_ = uv_drag_ != UvDrag::None ? uv_gizmo_hot_ : hh.mode == UvDrag::None ? -1 : (int)hh.mode * 4 + hh.axis;
  }
  if (gizmo_on) {
    auto col = [&](UvDrag md, int axis, uint32_t base) {
      const int id = (int)md * 4 + axis;
      return uv_gizmo_hot_ == id ? Color::hex(0xFFE060) : base;
    };
    const uint32_t red = Color::hex(0xE04040), green = Color::hex(0x50D050), blue = Color::hex(0x5090FF);
    if (show_rot) {
      const int segs = 48;
      for (int k = 0; k < segs; k++) {
        const float a0 = 2.0f * kPi * k / segs, a1 = 2.0f * kPi * (k + 1) / segs;
        u.canvas.line(gc.x + std::cos(a0) * ring, gc.y + std::sin(a0) * ring, gc.x + std::cos(a1) * ring, gc.y + std::sin(a1) * ring,
                      col(UvDrag::Rotate, 0, blue), 2.0f);
      }
    }
    if (show_move) {
      const Vec2 ex = gc + Vec2(arm, 0), ey = gc + Vec2(0, -arm);
      u.canvas.line(gc.x, gc.y, ex.x, ex.y, col(UvDrag::Move, 1, red), 2.5f);
      u.canvas.fill_triangle(ex + Vec2(8, 0), ex + Vec2(-4, -6), ex + Vec2(-4, 6), col(UvDrag::Move, 1, red));
      u.canvas.line(gc.x, gc.y, ey.x, ey.y, col(UvDrag::Move, 2, green), 2.5f);
      u.canvas.fill_triangle(ey + Vec2(0, -8), ey + Vec2(-6, 4), ey + Vec2(6, 4), col(UvDrag::Move, 2, green));
    }
    if (show_scale) {
      const Vec2 sx = gc + Vec2(scale_arm, 0), sy = gc + Vec2(0, -scale_arm);
      if (!show_move) {
        u.canvas.line(gc.x, gc.y, sx.x, sx.y, col(UvDrag::Scale, 1, red), 2.5f);
        u.canvas.line(gc.x, gc.y, sy.x, sy.y, col(UvDrag::Scale, 2, green), 2.5f);
      }
      u.canvas.fill_rect({(int)(sx.x - box), (int)(sx.y - box), (int)(2 * box), (int)(2 * box)}, col(UvDrag::Scale, 1, red));
      u.canvas.fill_rect({(int)(sy.x - box), (int)(sy.y - box), (int)(2 * box), (int)(2 * box)}, col(UvDrag::Scale, 2, green));
    }
    const UvDrag centre = show_move ? UvDrag::Move : UvDrag::Scale;
    if (show_move || show_scale)
      u.canvas.fill_rect({(int)(gc.x - box), (int)(gc.y - box), (int)(2 * box), (int)(2 * box)}, col(centre, 0, Color::hex(0xDDDDDD, 220)));
  }

  /* ---- interaction ---- */
  bool hot = u.hovered(view) && !u.any_popup_open();
  if (hot && in.pressed[0]) focused_ = WindowKind::UVEditor;
  if (hot && in.wheel_y != 0) {
    Vec2 before = to_uv((float)in.mx, (float)in.my);
    uv_zoom_ = clampf(uv_zoom_ * std::pow(1.15f, in.wheel_y), 0.05f, 50.0f);
    size = std::min(view.w, view.h) * 0.85f * uv_zoom_;
    Vec2 after = to_uv((float)in.mx, (float)in.my);
    uv_pan_ += Vec2((after.x - before.x) * size, -(after.y - before.y) * size);
  }
  auto nearest_corner = [&](float mx, float my) {
    int best = -1;
    float bd = (float)u.px(10);
    for (size_t f = 0; f < m.face_count(); f++) {
      if (!shown(f)) continue;
      for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++) {
        Vec2 p = to_screen(m.uvs[c]);
        float d = length(p - Vec2(mx, my));
        if (d < bd) { bd = d; best = (int)c; }
      }
    }
    return best;
  };
  /* The face whose UV polygon contains a screen point (the last drawn, i.e. on top). */
  auto face_under = [&](float mx, float my) {
    const Vec2 p = to_uv(mx, my);
    int hit = -1;
    for (size_t f = 0; f < m.face_count(); f++) {
      if (!shown(f)) continue;
      bool in_poly = false;
      const uint32_t b0 = m.face_offsets[f], n = m.face_size(f);
      for (uint32_t i = 0, j = n - 1; i < n; j = i++) {
        const Vec2 a = m.uvs[b0 + i], c2 = m.uvs[b0 + j];
        if ((a.y > p.y) != (c2.y > p.y) && p.x < (c2.x - a.x) * (p.y - a.y) / (c2.y - a.y) + a.x) in_poly = !in_poly;
      }
      if (in_poly) hit = (int)f;
    }
    return hit;
  };
  /* Sticky selection: corners of the same vertex at the same UV move together. */
  auto select_shared = [&](uint32_t c, uint8_t value) {
    uint32_t v = m.corner_verts[c];
    Vec2 t = m.uvs[c];
    for (size_t k = 0; k < m.corner_count(); k++)
      if (m.corner_verts[k] == v && std::fabs(m.uvs[k].x - t.x) + std::fabs(m.uvs[k].y - t.y) < 1e-5f) uv_sel_[k] = value;
  };
  if (hot && (in.touch_pan_x != 0.0f || in.touch_pan_y != 0.0f) && std::isfinite(in.touch_pan_x) && std::isfinite(in.touch_pan_y))
    uv_pan_ += Vec2(in.touch_pan_x, in.touch_pan_y);  // (task 0265: two fingers pan, as in the Scene view)
  if (uv_drag_ == UvDrag::None && hot) {
    if (in.pressed[2] || (in.pressed[0] && uv_hand_)) uv_drag_ = UvDrag::Pan, uv_pan_button_ = in.pressed[2] ? 2 : 0;
    else if (in.pressed[0] && gizmo_hit(Vec2((float)in.mx, (float)in.my)).mode != UvDrag::None) {
      /* A gizmo handle: that transform, along its axis, about the gizmo's centre. */
      const GizmoHit gh = gizmo_hit(Vec2((float)in.mx, (float)in.my));
      uv_press_x_ = in.mx;
      uv_press_y_ = in.my;
      uv_drag_ = gh.mode;
      uv_axis_ = gh.axis;
      uv_drag_start_.clear();
      for (size_t k = 0; k < uv_sel_.size(); k++)
        if (uv_sel_[k]) uv_drag_start_.push_back({(uint32_t)k, m.uvs[k]});
      uv_pivot_ = (sel_lo + sel_hi) * 0.5f;
    }
    else if (in.pressed[0]) {
      uv_press_x_ = in.mx;
      uv_press_y_ = in.my;
      uv_axis_ = 0;
      int c = nearest_corner((float)in.mx, (float)in.my);
      bool on_sel = c >= 0 && uv_sel_[c];
      const int under = uv_select_mode_ ? face_under((float)in.mx, (float)in.my) : -1;
      if (under >= 0) {
        /* Face / Island mode: inside a selected face grabs the selection; an unselected one is picked first. */
        bool all = true;
        for (uint32_t k = m.face_offsets[(size_t)under]; k < m.face_offsets[(size_t)under + 1]; k++) all = all && uv_sel_[k];
        if (all) on_sel = true;
        else if (tool_ == Tool::Move && !in.shift() && !in.ctrl()) {
          uv_select(uv_select_mode_ == 2 ? "island" : "face", under);
          on_sel = true;
        }
        if (c < 0) c = (int)m.face_offsets[(size_t)under];
      }
      bool any_sel = std::find(uv_sel_.begin(), uv_sel_.end(), 1) != uv_sel_.end();
      UvDrag mode = UvDrag::Box;
      if (tool_ == Tool::Move && on_sel) mode = UvDrag::Move;
      else if ((tool_ == Tool::Rotate || tool_ == Tool::Scale) && any_sel) mode = tool_ == Tool::Rotate ? UvDrag::Rotate : UvDrag::Scale;
      else if (tool_ == Tool::Move && c >= 0 && !in.shift() && !in.ctrl() && uv_select_mode_ == 0) {
        /* Click-drag an unselected vertex: select it and move straight away. */
        std::fill(uv_sel_.begin(), uv_sel_.end(), 0);
        select_shared((uint32_t)c, 1);
        mode = UvDrag::Move;
      }
      uv_drag_ = mode;
      if (mode != UvDrag::Box) {
        uv_drag_start_.clear();
        Vec2 sum(0, 0);
        for (size_t k = 0; k < uv_sel_.size(); k++)
          if (uv_sel_[k]) {
            uv_drag_start_.push_back({(uint32_t)k, m.uvs[k]});
            sum += m.uvs[k];
          }
        uv_pivot_ = uv_drag_start_.empty() ? Vec2(0.5f, 0.5f) : sum / (float)uv_drag_start_.size();
      }
    }
  }
  switch (uv_drag_) {
    case UvDrag::Pan:
      uv_pan_ += Vec2((float)in.dx(), (float)in.dy());
      u.cursor = platform::Cursor::Hand;
      if (!in.down[uv_pan_button_]) uv_drag_ = UvDrag::None;  // (the button that began it: the middle, or the left with Pan on - task 0265)
      break;
    case UvDrag::Box: {
      Recti box{std::min(uv_press_x_, in.mx), std::min(uv_press_y_, in.my), std::abs(in.mx - uv_press_x_), std::abs(in.my - uv_press_y_)};
      bool moved = box.w > u.px(4) || box.h > u.px(4);
      if (moved) {
        u.canvas.fill_rect(box, Color::hex(0x3A79BB, 40));
        u.canvas.rect_outline(box, Color::hex(0x6FA3DD));
      }
      if (!in.down[0]) {
        bool add = in.shift() || in.ctrl();
        if (!add) std::fill(uv_sel_.begin(), uv_sel_.end(), 0);
        if (moved && uv_select_mode_ == 0) {
          for (size_t f = 0; f < m.face_count(); f++) {
            if (!shown(f)) continue;
            for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++) {
              Vec2 p = to_screen(m.uvs[c]);
              if (box.contains((int)p.x, (int)p.y)) uv_sel_[c] = 1;
            }
          }
        }
        else if (moved) {
          /* Faces (or their islands) whose centre is in the box. */
          for (size_t f = 0; f < m.face_count(); f++) {
            if (!shown(f)) continue;
            Vec2 cen(0, 0);
            for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++) cen += m.uvs[c];
            const Vec2 p = to_screen(cen / (float)m.face_size(f));
            if (box.contains((int)p.x, (int)p.y)) {
              if (uv_select_mode_ == 2) {
                std::vector<uint8_t> keep = uv_sel_;
                uv_select("island", (int)f);
                for (size_t k = 0; k < keep.size() && k < uv_sel_.size(); k++) uv_sel_[k] |= keep[k];
              }
              else
                for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++) uv_sel_[c] = 1;
            }
          }
        }
        else if (uv_select_mode_ != 0) {
          const int f = face_under((float)in.mx, (float)in.my);
          if (f >= 0) {
            bool was = true;
            for (uint32_t k = m.face_offsets[(size_t)f]; k < m.face_offsets[(size_t)f + 1]; k++) was = was && uv_sel_[k];
            std::vector<uint8_t> keep = uv_sel_;
            uv_select(uv_select_mode_ == 2 ? "island" : "face", f);
            if (add) {
              std::vector<uint8_t> picked = uv_sel_;
              uv_sel_ = keep;
              for (size_t k = 0; k < picked.size(); k++)
                if (picked[k]) uv_sel_[k] = was ? 0 : 1;  // Shift toggles
            }
          }
        }
        else {
          int c = nearest_corner((float)in.mx, (float)in.my);
          if (c >= 0) select_shared((uint32_t)c, add ? !uv_sel_[c] : 1);
        }
        uv_sync_to_faces(m);
        uv_drag_ = UvDrag::None;
      }
      break;
    }
    case UvDrag::Move:
    case UvDrag::Rotate:
    case UvDrag::Scale: {
      const Vec2 ps = to_screen(uv_pivot_);
      const Vec2 a{(float)uv_press_x_, (float)uv_press_y_}, b{(float)in.mx, (float)in.my};
      const bool snap = snap_ || in.ctrl();
      const bool stationary = a.x == b.x && a.y == b.y;
      Vec2 delta{};
      float angle = 0, factor = 1;
      if (!stationary && uv_drag_ == UvDrag::Move) {
        delta = {(b.x - a.x) / size, -(b.y - a.y) / size};
        if (uv_axis_ == 1) delta.y = 0;
        if (uv_axis_ == 2) delta.x = 0;
        if (snap) delta = {std::round(delta.x * 64) / 64, std::round(delta.y * 64) / 64};
      }
      else if (!stationary && uv_drag_ == UvDrag::Rotate) {
        angle = std::atan2(-(b.y - ps.y), b.x - ps.x) - std::atan2(-(a.y - ps.y), a.x - ps.x);
        if (snap) angle = std::round(angle * kRad2Deg / 15.0f) * 15.0f * kDeg2Rad;
      }
      else if (!stationary && uv_drag_ == UvDrag::Scale) {
        // At the centre handle the initial radius can be zero. Use the handle's
        // arm as the reference there so a small drag starts at unit scale.
        const float radius = length(a - ps);
        factor = radius <= box * 1.6f ? 1.0f + (b.x - a.x - b.y + a.y) / arm : length(b - ps) / radius;
        if (uv_axis_ == 1 || uv_axis_ == 2) {
          const float from = uv_axis_ == 1 ? a.x - ps.x : a.y - ps.y;
          const float to = uv_axis_ == 1 ? b.x - ps.x : b.y - ps.y;
          factor = std::fabs(from) > 1.0f ? to / from : 1.0f;
        }
        if (snap) factor = std::round(factor * 10) / 10;
      }
      const float cs = std::cos(angle), sn = std::sin(angle);
      bool changed = false;
      Mesh *edited = nullptr;
      for (const auto &[c, start] : uv_drag_start_) {
        if (c >= (*mp)->uvs.size()) continue;
        Vec2 t = start;
        if (uv_drag_ == UvDrag::Move) t = start + delta;
        else if (angle != 0) {
          const Vec2 d = start - uv_pivot_;
          t = uv_pivot_ + Vec2(d.x * cs - d.y * sn, d.x * sn + d.y * cs);
        }
        else if (factor != 1) {
          const Vec2 d = start - uv_pivot_;
          t = uv_pivot_ + Vec2(uv_axis_ == 2 ? d.x : d.x * factor, uv_axis_ == 1 ? d.y : d.y * factor);
        }
        changed |= t.x != start.x || t.y != start.y;
        const Vec2 current = (*mp)->uvs[c];
        if (current.x == t.x && current.y == t.y) continue;
        // A click selects without copying or invalidating the mesh. A drag
        // back to its starting point still restores the preview coordinates.
        if (!edited) edited = &*mesh_make_mutable(*mp);
        edited->uvs[c] = t;
      }
      if (edited) edited->touch();
      if (!in.down[0]) {
        uv_drag_ = UvDrag::None;
        if (changed) mark_changed("UV Transform");
      }
      break;
    }
    default: break;
  }
  /* Keyboard (when the UV editor has focus). */
  if (focused_ == WindowKind::UVEditor && !u.wants_keyboard()) {
    if (in.key_pressed[platform::KEY_A] && (in.chord_mods(platform::KEY_A) & platform::MOD_CTRL))  // (round 548: the chords as their keys went down)
      std::fill(uv_sel_.begin(), uv_sel_.end(), (in.chord_mods(platform::KEY_A) & platform::MOD_SHIFT) ? 0 : 1);
    if (in.key_pressed[platform::KEY_U]) uv_op("unwrap");
    if (in.key_pressed[platform::KEY_L] && hot) {
      /* Select linked: the UV island under the mouse. */
      int c = nearest_corner((float)in.mx, (float)in.my);
      if (c >= 0) {
        std::vector<int> fi;
        uvops::compute_islands(m, nullptr, false, fi);
        uint32_t f0 = 0;
        for (size_t f = 0; f < m.face_count(); f++)
          if ((uint32_t)c >= m.face_offsets[f] && (uint32_t)c < m.face_offsets[f + 1]) f0 = (uint32_t)f;
        for (size_t f = 0; f < m.face_count(); f++)
          if (fi[f] == fi[f0])
            for (uint32_t k = m.face_offsets[f]; k < m.face_offsets[f + 1]; k++) uv_sel_[k] = 1;
      }
    }
    if (in.key_pressed[platform::KEY_F] || in.key_pressed[platform::KEY_HOME]) {
      uv_zoom_ = 1.0f;
      uv_pan_ = Vec2(0, 0);
    }
    /* Arrows nudge the selection by 1/64 (Shift: 1/8), like Blender's UV editor with snapping. */
    bool nudge_shift = in.shift();
    for (const int ak : {platform::KEY_LEFT, platform::KEY_RIGHT, platform::KEY_UP, platform::KEY_DOWN})
      if (in.key_pressed[ak]) nudge_shift = (in.chord_mods(ak) & platform::MOD_SHIFT) != 0;
    const float step = nudge_shift ? 0.125f : 1.0f / 64.0f;
    if (in.key_pressed[platform::KEY_LEFT]) uv_transform("move", -step, 0);
    if (in.key_pressed[platform::KEY_RIGHT]) uv_transform("move", step, 0);
    if (in.key_pressed[platform::KEY_UP]) uv_transform("move", 0, step);
    if (in.key_pressed[platform::KEY_DOWN]) uv_transform("move", 0, -step);
    if (in.key_pressed[platform::KEY_I] && (in.chord_mods(platform::KEY_I) & platform::MOD_CTRL)) uv_select("invert");
    /* The gizmo's tools, as in the Scene view: the keymap's tool actions (task 0255; Unity's W E R Y). */
    if (action_pressed("tool.move")) tool_ = Tool::Move;
    if (action_pressed("tool.rotate")) tool_ = Tool::Rotate;
    if (action_pressed("tool.scale")) tool_ = Tool::Scale;
    if (action_pressed("tool.transform")) tool_ = Tool::Transform;
    if (in.key_pressed[platform::KEY_1] && !(in.chord_mods(platform::KEY_1) & platform::MOD_CTRL)) uv_select_mode_ = 0;
    if (in.key_pressed[platform::KEY_2] && !(in.chord_mods(platform::KEY_2) & platform::MOD_CTRL)) uv_select_mode_ = 1;
    if (in.key_pressed[platform::KEY_3] && !(in.chord_mods(platform::KEY_3) & platform::MOD_CTRL)) uv_select_mode_ = 2;
  }
  /* Island count only changes with the mesh: cache it by mesh + version. */
  static const Mesh *islands_mesh = nullptr;
  static uint64_t islands_version = 0;
  static int islands = 0;
  const Mesh &current = **mp;  // A drag or keyboard edit can replace the mesh.
  if (islands_mesh != &current || islands_version != current.version) {
    std::vector<int> fi;
    islands = uvops::compute_islands(current, nullptr, false, fi);
    islands_mesh = &current;
    islands_version = current.version;
  }
  size_t nsel = std::count(uv_sel_.begin(), uv_sel_.end(), 1);
  u.label({view.x + u.px(8), view.bottom() - u.row_h() - u.px(4), view.w, u.row_h()},
          strprintf("%s  |  %zu faces  |  %d UV islands  |  %zu corners selected  |  1/2/3 vertex/face/island, W/E/R tools, arrows nudge, L linked, U unwrap",
                    g ? g->name.c_str() : "", current.face_count(), islands, nsel),
          u.theme.text_dim);
  u.canvas.pop_clip();
}

/* ---------------------------------------------------- selection and transforms */

/* UV Sync Selection (Edit Mode): faces whose corners are all selected in UV are the selected faces. */
void Editor::uv_sync_to_faces(const Mesh &m) {
  if (!uv_sync_ || !edit_mode_ || !edit_object() || &m != edit_mesh_ptr()->get() || uv_sel_.size() != m.corner_count()) return;
  if (uv_select_mode_ == 0) return;  // vertex picks don't decide faces
  face_sel_.assign(m.face_count(), 0);
  for (size_t f = 0; f < m.face_count(); f++) {
    bool all = true;
    for (uint32_t k = m.face_offsets[f]; k < m.face_offsets[f + 1]; k++) all = all && uv_sel_[k];
    face_sel_[f] = all;
  }
  /* Keep the UV view showing every face (not only the selected ones) while syncing. */
  sync_vert_face_selection(true);
}

/* Task 0186: nothing out of the UV Editor's material slots stays selected (so nothing there moves). */
void Editor::uv_clip_selection(const Mesh &m) {
  if (uv_slots_.empty() || uv_sel_.size() != m.corner_count()) return;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (uv_slot_active(m, f)) continue;
    for (uint32_t k = m.face_offsets[f]; k < m.face_offsets[f + 1]; k++) uv_sel_[k] = 0;
  }
}

/* `uv material <name>` edits that material's slots only, `+<name>` adds them, `all` every face. */
bool Editor::uv_material_command(const std::string &arg) {
  if (to_lower(arg) == "all" || arg.empty()) {
    uv_slots_.clear();
    Log::info("UV Editor: every material");
    return true;
  }
  GameObject *g = nullptr;
  if (!uv_target(&g) || !g || !g->mesh_renderer()) {
    Log::warn("uv material: select an object with a mesh and materials");
    return false;
  }
  const bool add = arg[0] == '+';
  const std::string name = add ? arg.substr(1) : arg;
  std::vector<int> slots;
  const auto &mats = g->mesh_renderer()->materials;
  for (size_t s = 0; s < mats.size(); s++)
    if (mats[s] && to_lower(mats[s]->name) == to_lower(name)) slots.push_back((int)s);
  if (slots.empty()) {
    Log::warn("uv material: %s has no material '%s' (uv material all: every face)", g->name.c_str(), name.c_str());
    return false;
  }
  if (!add) uv_slots_.clear();
  for (int s : slots)
    if (std::find(uv_slots_.begin(), uv_slots_.end(), s) == uv_slots_.end()) uv_slots_.push_back(s);
  Log::info("UV Editor: %s's faces (%zu slot%s)", name.c_str(), uv_slots_.size(), uv_slots_.size() > 1 ? "s" : "");
  return true;
}

/* Materials window > Edit UVs: the UV Editor on the active object's faces of that material. */
void Editor::uv_edit_material(const MaterialPtr &mat) {
  if (!mat) return;
  dock_open(WindowKind::UVEditor);
  uv_material_command(mat->name);
}

bool Editor::uv_select(const std::string &what, int face) {
  MeshPtr *mp = uv_target(nullptr);
  if (!mp || !*mp || !(*mp)->has_uvs()) return false;
  const Mesh &m = **mp;
  if (uv_sel_.size() != m.corner_count()) uv_sel_.assign(m.corner_count(), 0);
  auto face_corners = [&](size_t f, uint8_t v) {
    for (uint32_t k = m.face_offsets[f]; k < m.face_offsets[f + 1]; k++) uv_sel_[k] = v;
  };
  if (what == "all") std::fill(uv_sel_.begin(), uv_sel_.end(), 1);
  else if (what == "none") std::fill(uv_sel_.begin(), uv_sel_.end(), 0);
  else if (what == "invert")
    for (uint8_t &v : uv_sel_) v = !v;
  else if (what == "face") {
    if (face < 0 || (size_t)face >= m.face_count()) return false;
    std::fill(uv_sel_.begin(), uv_sel_.end(), 0);
    face_corners((size_t)face, 1);
  }
  else if (what == "island" || what == "islands") {
    std::vector<int> fi;
    uvops::compute_islands(m, nullptr, false, fi);
    std::vector<uint8_t> want(fi.empty() ? 0 : (size_t)*std::max_element(fi.begin(), fi.end()) + 1, 0);
    if (what == "island") {
      if (face < 0 || (size_t)face >= m.face_count()) return false;
      want[(size_t)fi[(size_t)face]] = 1;
      std::fill(uv_sel_.begin(), uv_sel_.end(), 0);
    }
    else  // grow: every island with anything selected
      for (size_t f = 0; f < m.face_count(); f++)
        for (uint32_t k = m.face_offsets[f]; k < m.face_offsets[f + 1]; k++)
          if (uv_sel_[k]) want[(size_t)fi[f]] = 1;
    for (size_t f = 0; f < m.face_count(); f++)
      if (want[(size_t)fi[f]]) face_corners(f, 1);
  }
  else return false;
  uv_clip_selection(m);
  uv_sync_to_faces(m);
  return true;
}

/* Transforms of the selected UV corners about the selection's bounds centre. */
bool Editor::uv_transform(const std::string &op, float a, float b) {
  MeshPtr *mp = uv_target(nullptr);
  if (!mp || !*mp || !(*mp)->has_uvs()) return false;
  Mesh &m = *mesh_make_mutable(*mp);
  if (uv_sel_.size() != m.corner_count()) return false;
  uv_clip_selection(m);
  Vec2 lo(1e30f, 1e30f), hi(-1e30f, -1e30f);
  size_t n = 0;
  for (size_t k = 0; k < uv_sel_.size(); k++)
    if (uv_sel_[k]) {
      lo = Vec2(std::min(lo.x, m.uvs[k].x), std::min(lo.y, m.uvs[k].y));
      hi = Vec2(std::max(hi.x, m.uvs[k].x), std::max(hi.y, m.uvs[k].y));
      n++;
    }
  if (!n) {
    Log::warn("UV: select something first (1 / 2 / 3: vertices, faces, islands)");
    return false;
  }
  const Vec2 c = (lo + hi) * 0.5f, size = hi - lo;
  auto apply = [&](const std::function<Vec2(Vec2)> &fn) {
    for (size_t k = 0; k < uv_sel_.size(); k++)
      if (uv_sel_[k]) m.uvs[k] = fn(m.uvs[k]);
  };
  if (op == "rotate") {
    const float r = a * kDeg2Rad, cs = std::cos(r), sn = std::sin(r);
    apply([&](Vec2 t) {
      const Vec2 d = t - c;
      return c + Vec2(d.x * cs - d.y * sn, d.x * sn + d.y * cs);
    });
  }
  else if (op == "scale") {
    const float sx = a, sy = b != 0.0f ? b : a;
    apply([&](Vec2 t) { return c + Vec2((t.x - c.x) * sx, (t.y - c.y) * sy); });
  }
  else if (op == "move") apply([&](Vec2 t) { return t + Vec2(a, b); });
  else if (op == "flip_u") apply([&](Vec2 t) { return Vec2(2.0f * c.x - t.x, t.y); });
  else if (op == "flip_v") apply([&](Vec2 t) { return Vec2(t.x, 2.0f * c.y - t.y); });
  else if (op == "center") apply([&](Vec2 t) { return t + Vec2(0.5f, 0.5f) - c; });
  else if (op == "fit") {
    /* Into the 0-1 square, keeping its proportions. */
    const float k = 1.0f / std::max(1e-6f, std::max(size.x, size.y));
    apply([&](Vec2 t) { return Vec2(0.5f, 0.5f) + (t - c) * k; });
  }
  else if (op == "align_left") apply([&](Vec2 t) { return Vec2(lo.x, t.y); });
  else if (op == "align_right") apply([&](Vec2 t) { return Vec2(hi.x, t.y); });
  else if (op == "align_top") apply([&](Vec2 t) { return Vec2(t.x, hi.y); });
  else if (op == "align_bottom") apply([&](Vec2 t) { return Vec2(t.x, lo.y); });
  else if (op == "align_u") apply([&](Vec2 t) { return Vec2(c.x, t.y); });   // a straight vertical line
  else if (op == "align_v") apply([&](Vec2 t) { return Vec2(t.x, c.y); });   // a straight horizontal line
  else return false;
  m.touch();
  mark_changed("UV " + op);
  return true;
}

/* Task 0186: the Material filter - All, or one of the edited object's slots (more with `uv material +<name>`). */
void Editor::draw_uv_material_filter(const Recti &r) {
  auto &u = ui_;
  GameObject *g = nullptr;
  uv_target(&g);
  const MeshRenderer *mr = g ? g->mesh_renderer() : nullptr;
  std::vector<std::string> names{"All materials"};
  if (mr)
    for (size_t s = 0; s < mr->materials.size(); s++) names.push_back(strprintf("%zu: %s", s, mr->materials[s] ? mr->materials[s]->name.c_str() : "(none)"));
  /* Task 0287: a list with a check per slot (several at once, as `uv material +<name>`) and how the others look. */
  const std::string label = uv_slots_.empty() ? std::string("All materials") : uv_slots_.size() == 1 && uv_slots_[0] + 1 < (int)names.size() ? names[(size_t)uv_slots_[0] + 1]
                                                                                                                                                : strprintf("%zu material%s", uv_slots_.size(), uv_slots_.size() == 1 ? "" : "s");
  const ui::Id id = u.id("uv_mat");
  if (u.record_buttons) u.button_rects["uv:materials"] = r;
  if (u.button(r, label)) u.open_popup(id, r);
  u.tooltip("Edit some materials' UVs only: the other faces are dimmed or hidden and out of reach (unwrap, pack, select, move).");
  u.popup(id, u.px(220), [this, names] {
    if (ui_.menu_item(names[0], nullptr, uv_slots_.empty())) uv_slots_.clear();
    for (size_t s = 1; s < names.size(); s++) {
      const int slot = (int)s - 1;
      const auto it = std::find(uv_slots_.begin(), uv_slots_.end(), slot);
      if (!ui_.menu_item(names[s], nullptr, it != uv_slots_.end())) continue;
      if (it != uv_slots_.end()) uv_slots_.erase(it);
      else uv_slots_.push_back(slot);
    }
    ui_.menu_separator();
    if (ui_.menu_item("Others Dimmed", nullptr, !uv_hide_others_)) uv_hide_others_ = false;
    if (ui_.menu_item("Others Hidden", nullptr, uv_hide_others_)) uv_hide_others_ = true;
  });
}

/* Part Unwrap's options (task 0287): what `uv parts <bound> multi|single` and `uv parts semantic on|off` set. */
void Editor::draw_uv_parts_options(const Recti &r) {
  auto &u = ui_;
  const ui::Id id = u.id("uv_parts_opts");
  if (u.record_buttons) u.button_rects["uv:Parts"] = r;
  if (u.button(r, "Parts")) u.open_popup(id, r);
  u.tooltip(strprintf("Part Unwrap's options for its next unwrap: the stretch bound (%.2f), one tile or several, the part tree.", part_tau_));
  u.popup(id, u.px(260), [this] {
    ui_.menu_label("Stretch bound (lower: more charts)");
    for (const char *b : {"1.1", "1.25", "1.5", "2"})
      if (ui_.menu_item(std::string(b) + (std::string(b) == "1.25" ? " (PartUV's)" : ""), nullptr, std::fabs(part_tau_ - std::strtof(b, nullptr)) < 1e-3f))
        uv_parts_settings({"uv", "parts", b});
    ui_.menu_separator();
    if (ui_.menu_item("Several Tiles (UDIM)", nullptr, part_multi_tile_)) uv_parts_settings({"uv", "parts", part_multi_tile_ ? "single" : "multi"});
    if (ui_.menu_item("Part Tree from PartField", nullptr, part_semantic_)) uv_parts_settings({"uv", "parts", "semantic", part_semantic_ ? "off" : "on"});
  });
}

/* The second toolbar row: selection mode and sync, selection, quick transforms. */
int Editor::draw_uv_tool_row(const Recti &bar) {
  auto &u = ui_;
  u.canvas.fill_rect(bar, u.theme.strip);
  int x = bar.x + u.px(6);
  int y = bar.y + u.px(3);
  const int h = bar.h - u.px(6);
  static const char *kModes[] = {"Vertex", "Face", "Island"};
  for (int k = 0; k < 3; k++) {
    const int w = u.font.text_width(kModes[k]) + u.px(14);
    if (u.button({x, y, w, h}, kModes[k], uv_select_mode_ == k)) uv_select_mode_ = k;
    u.tooltip(k == 0 ? "Pick UV vertices (1)." : k == 1 ? "Pick whole faces: click inside one, box by centre (2)." : "Pick whole islands: click any face of one; drag to move it (3).");
    x += w + u.px(2);
  }
  {
    const int pw = u.font.text_width("Pan") + u.px(14);  // (task 0265: a pen has no middle button)
    const Recti pr{x + u.px(4), y, pw, h};
    if (u.record_buttons) u.button_rects["uv:Pan"] = pr;
    if (u.button(pr, "Pan", uv_hand_)) uv_hand_ = !uv_hand_;
    u.tooltip("Pan: while on, a left drag (a pen, a finger) moves the view; the middle button and two fingers always do.");
    x += pw + u.px(6);
  }
  {
    const int w = u.font.text_width("Sync") + u.px(14);
    if (u.button({x + u.px(4), y, w, h}, "Sync", uv_sync_)) uv_sync_ = !uv_sync_;
    u.tooltip("Faces picked here are selected in Edit Mode too (Blender: UV Sync Selection).");
    x += w + u.px(10);
  }
  struct B {
    const char *label;
    std::function<void()> fn;
    const char *tip;
  };
  const B buttons[] = {
      {"All", [this] { uv_select("all"); }, "Select everything (the Edit menu shows the key)."},
      {"None", [this] { uv_select("none"); }, "Deselect (the Edit menu shows the key)."},
      {"Invert", [this] { uv_select("invert"); }, "Invert the selection."},
      {"Islands", [this] { uv_select("islands"); }, "Grow the selection to whole islands (Blender: Select Linked)."},
      {"-90", [this] { uv_transform("rotate", -90); }, "Rotate the selection 90 degrees clockwise."},
      {"+90", [this] { uv_transform("rotate", 90); }, "Rotate the selection 90 degrees counter-clockwise."},
      {"Flip U", [this] { uv_transform("flip_u"); }, "Mirror the selection left to right."},
      {"Flip V", [this] { uv_transform("flip_v"); }, "Mirror the selection top to bottom."},
      {"Fit", [this] { uv_transform("fit"); }, "Scale the selection to fill the 0-1 square (keeps its proportions)."},
      {"Center", [this] { uv_transform("center"); }, "Move the selection to the middle of the 0-1 square."},
  };
  // Use the actual font widths. Trim the gaps before wrapping the numeric
  // controls so that a wider font cannot push Align off the row.
  const int exact_width = 4 * u.px(48) + u.px(54) + u.px(48) + u.px(40);
  const int right = bar.right() - u.px(4);
  int labels = 0, count = 0;
  for (const B &b : buttons) {
    labels += u.font.text_width(b.label) + u.px(12);
    ++count;
  }
  const int room = right - x - u.px(68) - exact_width - u.px(4);
  const int gap = labels + count * u.px(2) <= room ? u.px(2) : u.px(1);
  const bool narrow = bar.w < u.px(760) || labels + count * gap > room;
  const int limit = narrow ? right : right - exact_width - u.px(4);
  int rx = bar.right() - u.px(4) - exact_width, rows = 1;
  Recti row = bar;
  auto new_row = [&] {
    row = {bar.x, row.bottom(), bar.w, bar.h};
    u.canvas.fill_rect(row, u.theme.strip);
    rx = row.x + u.px(6), y = row.y + u.px(3);
    rows++;
  };
  for (const B &b : buttons) {
    const int w = u.font.text_width(b.label) + u.px(12);
    if (x + w > limit) {
      new_row();
      x = rx;
    }
    if (u.button({x, y, w, h}, b.label)) b.fn();
    u.tooltip(b.tip);
    x += w + gap;
  }
  /* Align: one dropdown instead of six buttons. */
  if (x + u.px(68) > limit) {
    new_row();
    x = rx;
  }
  const int align_width = std::min(u.px(80), limit - x);
  if (align_width >= u.px(68)) {
    static const char *kAlign[] = {"Align...", "Left", "Right", "Top", "Bottom", "Straight U", "Straight V"};
    static const char *kOps[] = {"", "align_left", "align_right", "align_top", "align_bottom", "align_u", "align_v"};
    int pick = 0;
    const Recti align{x, y, align_width, h};
    if (u.record_buttons) u.button_rects["uv:Align"] = align;
    if (u.combo(u.id("uv_align"), align, pick, kAlign, 7) && pick > 0) uv_transform(kOps[pick]);
    u.tooltip("Line the selected UVs up on an edge of their bounds, or straighten them into one vertical / horizontal line.");
  }
  /* Exact values: rotate by, scale by, move by. Narrow, they start a row of their own and wrap again if it runs out. */
  if (narrow) new_row();
  auto at = [&](int w) {  // (a control's place; a new row when it would run past the window)
    if (narrow && rx + w > bar.right() - u.px(4)) new_row();
    const Recti r{rx, y, w, h};
    return r;
  };
  auto num = [&](const char *id, float &v, float speed, const char *tip) {
    u.float_field(u.id(id), at(u.px(46)), v, speed, -10000.0f, 10000.0f, "%.3g");
    u.tooltip(tip);
    rx += u.px(48);
  };
  num("uv_rot", uv_rot_field_, 1.0f, "Angle (degrees) for Rotate.");
  const bool rot = u.button(at(u.px(50)), "Rotate");
  u.tooltip("Turn the selected UVs by the angle beside it, around their middle.");
  if (rot) uv_transform("rotate", uv_rot_field_);
  rx += u.px(54);
  num("uv_scl", uv_scale_field_, 0.01f, "Factor for Scale.");
  const bool scl = u.button(at(u.px(44)), "Scale");
  u.tooltip("Scale the selected UVs by the factor beside it, around their middle.");
  if (scl) uv_transform("scale", uv_scale_field_);
  rx += u.px(48);
  num("uv_mu", uv_move_u_, 0.005f, "U offset for Move.");
  num("uv_mv", uv_move_v_, 0.005f, "V offset for Move.");
  const bool mov = u.button(at(u.px(40)), "Move");
  u.tooltip("Move the selected UVs by the U and V offsets beside it.");
  if (mov) uv_transform("move", uv_move_u_, uv_move_v_);
  return rows;
}

}  // namespace bl
