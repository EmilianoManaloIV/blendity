// SPDX-License-Identifier: GPL-2.0-or-later
// Hierarchy (Blender: Outliner), Inspector (Blender: Properties editor),
// Project (Blender: File/Asset Browser), Console (Blender: Info editor),
// Profiler (Blender: Statistics overlay / --debug timings).
#include "editor.h"
#include "raster_display.inl"
#include "../scene/edge_path.h"
#include "../scene/decal_state.h"
#include "../scene/reference_apply.h"
#include "materialwire.h"
#include "artist126/imagewire/a126_imagewire.h"
#include "export_session.h"
#include "../core/project_files.h"
#include "artist126/components/a126_components_picker.h"
#include "ac123/inspector.h"
#include "../core/edit_epoch.h"
#include "../texture/procedural_texture.h"
#include "../texture/surface.h"
#include "../scene/stroke_object.h"
#include "../scene/blockout_protection.h"
#include "../scene/blockout_partition.h"
#include "../scene/blockout_piece_stack.h"  // (round 514: a Blockout piece's modifiers)
#include "../scene/pointcloud_object.h"     // (round 530: a point cloud's icon)

#include "../core/core.h"
#include <cstring>
#include "../core/jobs.h"
#include "../research/research.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <functional>

namespace bl {

ActionAvailability modifier_backend_requirement(const Component &modifier);

using namespace platform;
using ui::Icon;

static void edge_path_preview(ui::Context &u, Recti box, const Curve &old, const edge_path::Review &proposal) {
  if (box.w < 18 || box.h < 18 || old.points.empty()) return;
  Vec3 low = old.points.front().position, high = low;
  auto bounds = [&](Vec3 p) {
    for (int i = 0; i < 3; ++i) {
      low[i] = std::min(low[i], p[i]);
      high[i] = std::max(high[i], p[i]);
    }
  };
  for (auto p : old.points) bounds(p.position);
  for (auto p : proposal.positions) bounds(p);
  const Vec3 span = high - low;
  int a = 0, b = 1;
  if (span.z > std::min(span.x, span.y)) {
    if (span.x >= span.y) b = 2;
    else a = 2;
  }
  const float fit = std::min((box.w - 16) / std::max(1e-8f, span[a]), (box.h - 16) / std::max(1e-8f, span[b]));
  auto project = [&](Vec3 p) {
    return Vec2(box.x + 8 + (p[a] - low[a]) * fit, box.bottom() - 8 - (p[b] - low[b]) * fit);
  };
  auto draw = [&](Vec3 p, Vec3 q, uint32_t col, float width) {
    const Vec2 start = project(p), end = project(q);
    u.canvas.line(start.x, start.y, end.x, end.y, col, width);
    u.canvas.fill_circle(start.x, start.y, width + 1, col);
  };
  u.canvas.push_clip(box);
  for (size_t i = 0; i < old.points.size(); ++i) {
    size_t next = i + 1 < old.points.size() ? i + 1 : old.closed ? 0 : i;
    draw(old.points[i].position, old.points[next].position, 0xFF878787, 4);
  }
  const auto &path = proposal.positions;
  for (size_t i = 0; i < path.size(); ++i) {
    size_t next = i + 1 < path.size() ? i + 1 : proposal.path.closed ? 0 : i;
    draw(path[i], path[next], 0xFF34D0EA, 2);
  }
  u.canvas.pop_clip();
}

static Icon object_icon(const GameObject &g) {
  if (g.get<Camera>()) return Icon::Camera;
  if (g.get<Light>()) return Icon::Light;
  if (g.get<Blockout>()) return Icon::Cube;  // (round 477: the result's mesh - its pieces below show the Subtract below)
  if (const BlockoutPiece *bp = g.get<BlockoutPiece>()) return bp->operation == 1 ? Icon::Close : Icon::Plus;
  if (g.get<MeshFilter>()) return Icon::Cube;
  if (g.get<PointCloudObject>()) return Icon::Vertex;  // (round 530)
  return Icon::Empty;
}

/* ===================================================================== */
/* Hierarchy                                                              */
/* ===================================================================== */

int hier_drop_mode(int ry, int rh) { return ry < rh / 3 ? 1 : (ry > rh - rh / 3 ? 2 : 0); }

void Editor::draw_hierarchy(const Recti &r) {
  auto &u = ui_;
  auto &in = u.in;
  int bh = u.row_h() + u.px(8);  // (round 509: the search field and + a full row high, the strip 2 px taller)
  Recti bar{r.x, r.y, r.w, bh};
  u.canvas.fill_rect(bar, u.theme.bar);
  int h = u.row_h();
  Recti plus{bar.x + u.px(5), bar.y + u.px(4), h + u.px(16), h};
  bool plus_hot = u.hovered(plus);
  u.frame(plus, plus_hot ? u.theme.button_hover : u.theme.button, u.theme.border, u.px(3));
  u.draw_icon(Icon::Plus, {plus.x + u.px(3), plus.y + u.px(3), h - u.px(6), h - u.px(6)}, u.theme.text_bright);
  u.draw_icon(Icon::ArrowDown, {plus.x + h, plus.y + u.px(5), u.px(9), u.px(9)}, u.theme.text);
  ui::Id create_menu = u.id("hier_create");
  if (plus_hot && in.pressed[0]) { u.open_popup(create_menu, plus); u.consume_click(); }
  auto create_body = [this](bool child) {
    auto &u = ui_;
    if (u.menu_item("Create Empty")) create_object("Empty", child);
    u.submenu("3D Object", u.px(170), [this, child] {
      for (const char *k : {"Cube", "Sphere", "Icosphere", "Quad Sphere", "Cylinder", "Capsule", "Cone", "Torus", "Plane", "Quad", "Teapot"})
        if (ui_.menu_item(k, nullptr, false, true, Icon::Cube)) create_object(k, child);
    });
    u.submenu("Blockout", u.px(190), [this, child] { blockout_menu_items(child); });  // (round 477)
    u.submenu("Shapes (Parametric)", u.px(190), [this, child] {
      for (int k = 0; k < kShapeCount; k++)
        if (ui_.menu_item(kShapeNames[k], nullptr, false, true, Icon::Cube)) create_object(std::string("Shape: ") + kShapeNames[k], child);
    });
    u.submenu("Light", u.px(190), [this, child] {
      if (ui_.menu_item("Directional Light", nullptr, false, true, Icon::Light)) create_object("Directional Light", child);
      if (ui_.menu_item("Point Light", nullptr, false, true, Icon::Light)) create_object("Point Light", child);
      if (ui_.menu_item("Spot Light", nullptr, false, true, Icon::Light)) create_object("Spot Light", child);
      if (ui_.menu_item("Area Light", nullptr, false, true, Icon::Light)) create_object("Area Light", child);
      if (ui_.menu_item("Light Probe Group", nullptr, false, true, Icon::Light)) create_object("Light Probe Group", child);
    });
    if (u.menu_item("Camera", nullptr, false, true, Icon::Camera)) create_object("Camera", child);
    u.submenu("Curve", u.px(170), [this, child] {
      for (const char *k : {"Bezier", "Circle", "Path"})
        if (ui_.menu_item(k)) create_object(std::string("Curve: ") + k, child);
    });
    if (u.menu_item("Lattice")) create_object("Lattice", child);
    u.submenu("Point Cloud", u.px(170), [this, child] {  // (round 530)
      if (ui_.menu_item("Points", nullptr, false, true, Icon::Vertex)) create_object("Point Cloud", child);
      if (ui_.menu_item("Gaussian Splats", nullptr, false, true, Icon::Vertex)) create_object("Gaussian Splats", child);
      if (ui_.menu_item("Test Splats", nullptr, false, true, Icon::Vertex)) create_object("Test Splats", child);
    });
    if (u.menu_item("Armature")) create_object("Armature", child);
  };
  u.popup(create_menu, u.px(200), [create_body] { create_body(false); });
  u.text_field(u.id("hier_search"), {plus.right() + u.px(6), bar.y + u.px(4), bar.right() - plus.right() - u.px(12), h},
               hierarchy_search_, nullptr, "Search...");

  /* Flatten the visible tree (only expanded branches; virtualised drawing). Round 506: kept between frames, made again when what it
   * is made from changes - the scene and its structure counter (an object added, deleted, re-parented, renamed, re-ordered,
   * activated), the folds and the search text - and, as the other walks are, on the check interval. */
  uint64_t folds = expanded_.size();
  for (uint64_t id : expanded_) {  // (a sum of a mixed id - splitmix64 - so the set's order doesn't matter and {5,7} is not {4,8})
    uint64_t z = id + 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    folds += z ^ (z >> 31);
  }
  const uint64_t structure = edit_epoch::structure();
  /* Under a search the rows also depend on every name, and a name typed in the Inspector changes with each key without moving the
   * structure counter (it moves when the rename is committed): the names are folded into the key, so the row appears the frame the
   * name starts to match. One pass of hashes, far less than the filter's lower-casing and search; nothing is walked with no search. */
  uint64_t names = 0;
  if (!hierarchy_search_.empty() && view_perf::on(view_perf::Hierarchy))
    scene_->for_each_ordered([&](GameObject &g, int) {
      ++u.panel_visits.hierarchy_names;
      names += (std::hash<std::string>()(g.name) ^ g.id) * 0x9E3779B97F4A7C15ull;
    });
  const bool rows_kept = view_perf::on(view_perf::Hierarchy) && hier_key_.valid && (view_perf::stale(view_perf::Hierarchy) || (hier_key_.scene == scene_.get() && hier_key_.serial == scene_->serial &&
                         hier_key_.structure == structure && hier_key_.folds == folds && hier_key_.names == names && hier_key_.search == hierarchy_search_ &&
                         hash_frame_ >= hier_key_.frame && hash_frame_ - hier_key_.frame < (uint64_t)scene_hash_check_every_));
  if (rows_kept) view_perf::hit(view_perf::Hierarchy);
  else {
    view_perf::miss(view_perf::Hierarchy);
    view_perf::counters.hierarchy_rebuilds++;
    hier_rows_.clear();
    const std::string filter = to_lower(hierarchy_search_);
    if (!filter.empty()) {
      scene_->for_each_ordered([&](GameObject &g, int) {
        ++u.panel_visits.hierarchy_names;
        if (to_lower(g.name).find(filter) != std::string::npos) hier_rows_.push_back({&g, 0});
      });
    }
    else {
      std::function<void(GameObject *, int)> walk = [&](GameObject *g, int d) {
        hier_rows_.push_back({g, d});
        if (expanded_.count(g->id))
          for (GameObject *c : g->children) walk(c, d + 1);
      };
      for (GameObject *g : scene_->roots) walk(g, 0);
    }
    u.panel_visits.hierarchy_built += hier_rows_.size();
    hier_key_ = {scene_.get(), scene_->serial, structure, folds, names, hash_frame_, hierarchy_search_, true};
  }
  const std::vector<HierRow> &rows = hier_rows_;
  const bool filtered = !hierarchy_search_.empty();

  int rh = u.row_h();
  Recti list{r.x, bar.bottom(), r.w, r.h - bh};
  /* Scene header row like Unity ("SampleScene" with its own foldout). */
  Recti head{list.x, list.y, list.w, rh + u.px(2)};
  u.canvas.fill_rect(head, u.theme.pane);
  int a = u.font.line_height() - u.px(2);
  u.draw_icon(Icon::Scene, {head.x + u.px(8), head.y + (head.h - a) / 2, a, a}, u.theme.text);
  u.label({head.x + u.px(14) + a, head.y, head.w - a - u.px(20), head.h}, scene_->name + (scene_dirty_ ? "*" : ""), u.theme.text_bright);
  Recti body{list.x, head.bottom(), list.w, list.bottom() - head.bottom()};

  int content_h = (int)rows.size() * rh + rh * 2;
  ui::Id sid = u.id("hier_scroll");
  hier_scroll_id_ = sid, hier_body_ = body;
  if (scroll_to_active_) {
    for (size_t i = 0; i < rows.size(); i++)
      if (rows[i].g->id == active_) {
        int cur = u.scroll_offset(sid), y = (int)i * rh;
        if (y < cur || y + rh > cur + body.h) u.scroll_to(sid, std::max(0, y - body.h / 2));
        break;
      }
    scroll_to_active_ = false;
  }
  int off = u.begin_scroll(sid, body, content_h);
  int first = std::max(0, off / rh), last = std::min((int)rows.size(), (off + body.h) / rh + 2);
  GameObject *drop_target = nullptr;
  int drop_mode = -1;  // 0 into, 1 before, 2 after
  bool hovered_row = false;
  for (int i = first; i < last; i++) {
    ++u.panel_visits.hierarchy_drawn;
    GameObject *g = rows[i].g;
    Recti row{body.x, body.y + i * rh - off, body.w, rh};
    bool sel = is_selected(g->id);
    bool hot = u.hovered(row);
    if (row.intersect(body).h > 0) drop_rows_.push_back({row.intersect(body), g->id});  // material assets drop here
    if (headless_) hierarchy_rows_[g->name] = row;
    if (sel) u.canvas.fill_rect(row, focused_ == WindowKind::Hierarchy ? u.theme.selection : u.theme.selection_dim);
    else if (hot) u.canvas.fill_rect(row, u.theme.row_hover);
    int x = row.x + u.px(6) + rows[i].depth * u.px(14);
    int arrow = u.font.line_height() - u.px(5);
    if (!g->children.empty() && !filtered) {
      Recti ar{x, row.y, arrow + u.px(4), rh};
      u.draw_icon(expanded_.count(g->id) ? Icon::ArrowDown : Icon::ArrowRight, {x, row.y + (rh - arrow) / 2, arrow, arrow}, u.theme.text_dim);
      if (u.hovered(ar) && in.pressed[0]) {
        if (expanded_.count(g->id)) expanded_.erase(g->id);
        else expanded_.insert(g->id);
        u.consume_click();
      }
    }
    x += arrow + u.px(4);
    int ic = u.font.line_height() - u.px(2);
    bool on = g->active_in_hierarchy();
    u.draw_icon(object_icon(*g), {x, row.y + (rh - ic) / 2, ic, ic}, on ? u.theme.text : u.theme.text_dim);
    x += ic + u.px(5);
    if (rename_id_ == g->id) {
      ui::Id rid = u.id("rename") ^ g->id;
      if (!u.editing(rid)) u.begin_edit(rid, rename_buf_, true);
      bool done = false;
      u.text_field(rid, {x, row.y + 1, row.right() - x - u.px(4), rh - 2}, rename_buf_, &done);
      if (done || !u.editing(rid)) {
        if (!rename_buf_.empty() && rename_buf_ != g->name) {
          g->name = rename_buf_;
          mark_changed("Rename");
        }
        rename_id_ = 0;
      }
    }
    else {
      const bool active = sel && active_ == g->id;
      if (active) u.canvas.fill_rect({row.x, row.y, u.px(3), rh}, u.theme.text_bright);
      const int right = std::min(row.right(), u.canvas.clip().right());  // Scrollbar space is outside the clip.
      const int room = std::max(0, right - x);
      const std::string tag = active || hot ? "#" + std::to_string(g->id) : "";
      const int badge = tag.empty() ? 0 : u.font.text_width(tag) + u.px(8);
      const int reserved = room >= badge + u.px(24) ? badge : 0;
      u.label({x, row.y, room - reserved, rh}, g->name, on ? (sel ? u.theme.text_bright : u.theme.text) : u.theme.text_dim);
      const Recti badge_rect{right - reserved, row.y, reserved, rh};
      if (reserved) u.label(badge_rect, tag, u.theme.text_bright, ui::Align::Center);
      if (hot) {
        u.note_widget(row);
        u.tooltip(tag + " " + g->name + (active ? " (active)" : sel ? " (selected)" : ""));
      }
      if (u.record_buttons) {
        u.button_rects["hierarchy:id:" + std::to_string(g->id)] = row;
        if (active && reserved) u.button_rects["hierarchy:active:" + tag] = badge_rect;
      }
    }
    if (hot) {
      hovered_row = true;
      if (in.pressed[0]) {
        if (in.shift() && last_clicked_) {
          /* Range select in visible order. */
          int a0 = -1, a1 = i;
          for (int k = 0; k < (int)rows.size(); k++)
            if (rows[k].g->id == last_clicked_) a0 = k;
          if (a0 >= 0) {
            if (!in.ctrl()) selection_.clear();
            for (int k = std::min(a0, a1); k <= std::max(a0, a1); k++) select(rows[k].g->id, SEL_ADD);
          }
        }
        else if (in.ctrl()) select(g->id, SEL_TOGGLE);
        else if (!sel) hier_pending_select_ = g->id;  // selected when the button comes up (finish_hierarchy_drag), unless an
                                                      // object field took it: the Inspector then stays on the field's object
                                                      // (Unity selects on press, so its users lock the Inspector first)
        else active_ = g->id;
        last_clicked_ = g->id;
        hier_drag_ = g->id;
        hier_dragging_ = false;
        hier_press_x_ = in.mx;
        hier_press_y_ = in.my;
      }
      if (in.released[0] && !hier_dragging_ && !u.touch_scrolled() && sel && !in.ctrl() && !in.shift() && hier_drag_ == g->id && selection_.size() > 1) select(g->id);
      if (in.double_clicked[0]) frame_selected();
      if (in.pressed[1]) {
        if (!sel) select(g->id);
        u.open_popup(u.id("hier_ctx"), {in.mx, in.my, 0, 0});
      }
      if (hier_dragging_ && hier_drag_ != g->id) {
        int ry = in.my - row.y;
        drop_target = g;
        drop_mode = hier_drop_mode(ry, rh);  // (task 0255: the into-zone is the middle third, a quarter before)
      }
    }
  }
  /* Task 0215: in Tablet Mode a finger scrolls the list and taps rows; dragging rows (reparenting) is the pen's and the
   * mouse's. A finger that scrolled selects nothing either. */
  const bool finger = u.touch_scroll && in.touch;
  if (u.touch_scrolling() || u.touch_scrolled()) hier_pending_select_ = 0;
  if (!finger && hier_drag_ && in.down[0] && std::max(std::abs(in.mx - hier_press_x_), std::abs(in.my - hier_press_y_)) > u.px(5)) hier_dragging_ = true;
  if (hier_dragging_) {
    u.cursor = Cursor::Hand;
    if (drop_target) {
      int i = 0;
      for (int k = first; k < last; k++)
        if (rows[k].g == drop_target) i = k;
      Recti row{body.x, body.y + i * rh - off, body.w, rh};
      if (drop_mode == 0) u.canvas.rect_outline(row, u.theme.focus, u.px(2));
      else u.canvas.fill_rect({row.x + u.px(20), drop_mode == 1 ? row.y : row.bottom() - u.px(2), row.w - u.px(20), u.px(2)}, u.theme.focus);
    }
    if (in.released[0]) {
      auto moving = selected_objects(true);
      if (hier_pending_select_)  // dragged a row that wasn't selected: just it moves (the selection stays as it was)
        if (GameObject *dragged = scene_->find(hier_pending_select_)) moving = {dragged};
      if (drop_target) {
        bool valid = true;
        for (GameObject *mv : moving)
          if (scene_->is_ancestor(mv, drop_target)) valid = false;
        if (valid) {
          for (GameObject *mv : moving) {
            if (drop_mode == 0) {
              scene_->set_parent(mv, drop_target);
              expanded_.insert(drop_target->id);
            }
            else {
              GameObject *p = drop_target->parent;
              auto &sib = p ? p->children : scene_->roots;
              if (mv->parent == p) sib.erase(std::remove(sib.begin(), sib.end(), mv), sib.end());
              int idx = (int)(std::find(sib.begin(), sib.end(), drop_target) - sib.begin()) + (drop_mode == 2 ? 1 : 0);
              if (mv->parent == p) {
                sib.insert(sib.begin() + std::min(idx, (int)sib.size()), mv);
              }
              else scene_->set_parent(mv, p, idx);
            }
          }
          mark_changed("Reparent");
        }
      }
      else if (!hovered_row && u.hovered(body)) {
        for (GameObject *mv : moving) scene_->set_parent(mv, nullptr);  // drop on empty space = unparent
        mark_changed("Unparent");
      }
      else if (scene_rect_.contains(in.mx, in.my)) {
        /* Dragged into the Scene view: drop it onto the surface under the mouse (Unity). */
        drop_objects_on_surface(moving, in.mx, in.my);
      }
    }
  }
  /* (The drag ends in finish_hierarchy_drag, after every window drew: a field drawn after this one takes the drop.) */
  /* Click on empty space clears selection; right-click opens create menu. */
  if (!hovered_row && u.hovered(body) && in.pressed[0] && !edit_mode_) clear_selection();
  if (!hovered_row && u.hovered(body) && in.pressed[1]) u.open_popup(create_menu, {in.mx, in.my, 0, 0});
  u.end_scroll();

  bool has_sel = !selection_.empty();
  u.popup(u.id("hier_ctx"), u.px(220), [this, has_sel, create_body] {
    auto &u = ui_;
    if (u.menu_item("Rename", key("edit.rename").c_str(), false, has_sel)) {
      rename_id_ = active_;
      if (GameObject *g = scene_->find(active_)) rename_buf_ = g->name;
    }
    if (u.menu_item("Duplicate", key("edit.duplicate").c_str(), false, has_sel)) duplicate_selected();
    if (u.menu_item("Delete", key("edit.delete").c_str(), false, has_sel)) delete_selected();
    if (u.menu_item("Frame Selected", key("view.frame").c_str(), false, has_sel)) frame_selected();
    if (has_sel)
      u.submenu("Move into...", u.px(240), [this] {  // (task 0255: reparent without a drag - a finger's way; the first 40 objects)
        auto &u = ui_;
        if (u.menu_item("(the scene's root)")) {
          int moved = 0;
          for (GameObject *g : selected_objects(true))
            if (g->parent) scene_->set_parent(g, nullptr), moved++;
          if (moved) mark_changed("Move to the root");
        }
        int shown = 0;
        const std::vector<GameObject *> moving = selected_objects(true);
        auto under_a_moving = [&](GameObject &t) {  // (a selected object, or inside one: not a place to move into)
          for (GameObject *g : moving)
            if (g == &t || scene_->is_ancestor(g, &t)) return true;
          return false;
        };
        scene_->for_each([&](GameObject &t) {
          if (shown >= 40 || under_a_moving(t)) return;
          shown++;
          if (!u.menu_item(t.name)) return;
          int moved = 0;
          for (GameObject *g : moving)
            if (g->parent != &t) scene_->set_parent(g, &t), moved++;
          if (!moved) return;
          expanded_.insert(t.id);
          mark_changed("Move into " + t.name);
        });
      });
    if (GameObject *ag = scene_->find(active_); ag && ag->camera() && ag->id != scene_->active_camera)
      if (u.menu_item("Set as Active Camera", nullptr, false, true)) set_active_camera(ag);
    if (u.menu_item("Select Children", nullptr, false, has_sel)) {
      /* Unity: Select Children - the selection and everything under it. */
      std::vector<GameObject *> stack = selected_objects(false);
      while (!stack.empty()) {
        GameObject *g = stack.back();
        stack.pop_back();
        for (GameObject *c : g->children) {
          if (!is_selected(c->id)) selection_.push_back(c->id);
          stack.push_back(c);
          expanded_.insert(g->id);
        }
      }
    }
    if (u.menu_item("Clear Parent", nullptr, false, has_sel)) {
      for (GameObject *g : selected_objects(true)) scene_->set_parent(g, nullptr);
      mark_changed("Clear Parent");
    }
    if (u.menu_item("Join", key("object.join").c_str(), false, selection_.size() > 1)) join_selected();
    u.submenu("Boolean", u.px(220), [this] {
      static const char *kOps[] = {"Difference", "Union", "Intersect"};
      for (int op : {1, 0, 2})
        if (ui_.menu_item(kOps[op], nullptr, false, selection_.size() > 1)) boolean_selected(op, true);
      ui_.menu_separator();
      for (int op : {1, 0, 2})
        if (ui_.menu_item(std::string(kOps[op]) + " Modifier", nullptr, false, selection_.size() > 1)) boolean_selected(op, false);
    });
    u.tooltip("The active object (selected last) is cut by the others. Modifier: the cut stays live.");
    if (u.menu_item("Separate By Loose Parts", nullptr, false, has_sel)) separate("loose");
    if (u.menu_item("Export Selection...", nullptr, false, has_sel)) open_export_dialog(export_opts_.format);
    /* As GameObject > Bake Textures, for the object right-clicked (the user asked for it here too). */
    const GameObject *bg = scene_->find(active_);
    const bool bakeable = bg && bg->mesh_filter() && bg->mesh_filter()->mesh;
    u.submenu("Bake Textures", u.px(200), [this, bakeable] {
      for (int size : {512, 1024, 2048, 4096})
        if (ui_.menu_item(strprintf("%d x %d", size, size), nullptr, false, bakeable)) bake_object_textures(size);
    });
    u.tooltip("Bake this object's look (procedural textures, axis materials, every material slot) into one set of images\n"
              "on new UVs, with a material that uses them. Undo restores it.");
    u.menu_separator();
    u.menu_label("Create Child");
    create_body(true);
  });

  /* Keyboard navigation (Unity: arrows move selection, left/right fold). */
  if (focused_ == WindowKind::Hierarchy && !u.wants_keyboard() && !rows.empty()) {
    int cur = -1;
    for (int i = 0; i < (int)rows.size(); i++)
      if (rows[i].g->id == active_) cur = i;
    if (in.key_pressed[KEY_DOWN]) select(rows[std::min((int)rows.size() - 1, cur + 1)].g->id);
    if (in.key_pressed[KEY_UP] && cur > 0) select(rows[cur - 1].g->id);
    if (in.key_pressed[KEY_RIGHT] && cur >= 0) expanded_.insert(rows[cur].g->id);
    if (in.key_pressed[KEY_LEFT] && cur >= 0) expanded_.erase(rows[cur].g->id);
  }
}

/* ===================================================================== */
/* Inspector                                                              */
/* ===================================================================== */

/* One edited Inspector field, so the same edit can be applied to every
 * selected object (Unity's multi-object editing). A typed expression is kept
 * and re-evaluated per object: "+=1" adds 1 to each object's own value. */
struct FieldEdit {
  enum Kind { Float, Int, Bool, Vec, Color, Enum, Text } kind = Float;
  std::string name;
  float f_old = 0, f_new = 0;
  int i_new = 0;
  bool b_new = false;
  Vec3 v_old, v_new;
  std::string s_new;
  std::string expr;    // typed text, empty when dragged / picked
  ui::NumberUnit unit = ui::NumberUnit::Scalar;
  bool all_axes = false;
  int component = -1;  // vec3: which axis was edited (-1: unknown / all)
};

/* Applies a FieldEdit to another object's matching field. */
struct ApplyEditReflector : Reflector {
  const FieldEdit &e;
  int index, count;
  bool use_old;  // evaluate from the recorded old value (the object the edit was made on)
  bool applied = false;
  ApplyEditReflector(const FieldEdit &edit, int i, int n, bool from_old) : e(edit), index(i), count(n), use_old(from_old) {}
  bool match(const char *n, FieldEdit::Kind k) const { return e.kind == k && e.name == n; }
  float eval(float current, float fallback) const {
    double d;
    if (e.expr.empty()) return fallback;
    if (!ui::eval_number(e.expr, d, current, index, count, e.unit)) return current;
    const double limit = e.kind == FieldEdit::Vec ? 1e30 : double(FLT_MAX);
    return (float)std::max(-limit, std::min(limit, d));
  }
  void field(const char *n, float &v, float, float mn, float mx) override {
    if (!match(n, FieldEdit::Float)) return;
    v = clampf(eval(use_old ? e.f_old : v, e.f_new), mn, mx);
    applied = true;
  }
  void field(const char *n, int &v, int mn, int mx) override {
    if (!match(n, FieldEdit::Int)) return;
    const float value = eval(use_old ? e.f_old : (float)v, (float)e.i_new);
    v = value <= (float)mn ? mn : value >= (float)mx ? mx : (int)std::lround(value);
    applied = true;
  }
  void field(const char *n, bool &v) override {
    if (match(n, FieldEdit::Bool)) { v = e.b_new; applied = true; }
  }
  void field(const char *n, Vec3 &v) override {
    if (!match(n, FieldEdit::Vec)) return;
    Vec3 cur = use_old ? e.v_old : v;
    for (int k = 0; k < 3; k++)
      if (e.all_axes || (e.component < 0 ? e.v_new[k] != e.v_old[k] : k == e.component)) v[k] = eval(cur[k], e.v_new[k]);
    applied = true;
  }
  void color(const char *n, Vec3 &v) override {
    if (match(n, FieldEdit::Color)) { v = e.v_new; applied = true; }
  }
  void enumeration(const char *n, int &v, const char *const *, int) override {
    if (match(n, FieldEdit::Enum)) { v = e.i_new; applied = true; }
  }
  void text(const char *n, std::string &v) override {
    if (match(n, FieldEdit::Text)) { v = e.s_new; applied = true; }
  }
  void mesh(const char *, MeshPtr &) override {}
  void texture(const char *, TextureRef &) override {}
};

/* One field edit applied to another selected object's component; a Blockout piece then gets the Inspector's after-edit rules (round 498: a Round window is a circle). */
static void apply_edit_to(Component *oc, const FieldEdit &fe, int index, int count, bool self, int edited_opening = -1) {
  BlockoutPiece *piece = dynamic_cast<BlockoutPiece *>(oc);
  auto *decal = fe.name == "Projection" ? dynamic_cast<SurfaceDecal *>(oc) : nullptr;
  const int old_mode = decal ? decal->mode : 0;
  /* A Style is the words of its own kind (round 499): a door's Revolving is no window's Grid, so the edit does not go to a piece whose Opening is not the edited one's. */
  if (piece && fe.name == "Style" && edited_opening >= 0 && piece->opening != edited_opening) return;
  const int style_before = piece ? piece->style : 0, opening_before = piece ? piece->opening : 2;
  ApplyEditReflector a(fe, index, count, self);
  oc->reflect(a);
  if (decal) decal->projection_edited(old_mode);
  if (piece) blockout_piece_edited(*piece, style_before, opening_before);
}

/* Draws any component through the Reflector interface (Unity's default
 * inspector / Blender's RNA-driven property panels). */
/* Round 335's review: the first component of its type on g (a track "Type.Field" names the first). */
static bool first_of_its_type(const GameObject &g, const Component *c) {
  for (const auto &o : g.components) {
    if (o.get() == c) return true;
    if (!std::strcmp(o->type_name(), c->type_name())) return false;
  }
  return true;
}

/* Round 332: the default value of each field of a thing - a texture layer of its type, a mask effect, a material - for
 * Reset to Default (Blender: Backspace over a field). Read once by a reflector over a new one. */
struct FieldDefaults {
  std::unordered_map<std::string, float> f;
  std::unordered_map<std::string, int> i;  // (numbers and enumerations)
  std::unordered_map<std::string, bool> b;
  std::unordered_map<std::string, Vec3> c;  // (colours)
  std::unordered_map<std::string, Vec3> v;  // (vectors: Tiling, Offset)
};
struct DefaultsReader : Reflector {
  FieldDefaults &d;
  explicit DefaultsReader(FieldDefaults &o) : d(o) {}
  bool all_fields() const override { return true; }
  void field(const char *n, float &v, float, float, float) override { d.f.emplace(n, v); }
  void field(const char *n, int &v, int, int) override { d.i.emplace(n, v); }
  void field(const char *n, bool &v) override { d.b.emplace(n, v); }
  void field(const char *n, Vec3 &v) override { d.v.emplace(n, v); }
  void color(const char *n, Vec3 &v) override { d.c.emplace(n, v); }
  void enumeration(const char *n, int &v, const char *const *, int) override { d.i.emplace(n, v); }
  void text(const char *, std::string &) override {}
  void mesh(const char *, MeshPtr &) override {}
};
const FieldDefaults &layer_defaults(const std::string &type, bool mask_effect) {
  static std::unordered_map<std::string, FieldDefaults> cache;
  const std::string key = (mask_effect ? "mask:" : "") + type;
  const auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  FieldDefaults &d = cache[key];
  std::unique_ptr<TextureLayer> l = create_texture_layer(type);
  if (!l) return d;
  if (mask_effect) make_mask_effect(*l);  // (as Add Effect makes one: it writes the mask's height)
  DefaultsReader r(d);
  l->reflect_common(r, true);
  l->reflect(r);
  l->reflect_mapping(r);
  return d;
}
const FieldDefaults &material_defaults() {
  static const FieldDefaults d = [] {
    FieldDefaults o;
    Material m;
    DefaultsReader r(o);
    m.reflect(r);
    return o;
  }();
  return d;
}

// Use the same registry as Reset Component, once per type. References and
// strings never enter the default maps, so a field reset cannot replace assets.
static const FieldDefaults &component_defaults(const char *type) {
  static std::unordered_map<std::string, FieldDefaults> cache;
  auto entry = cache.try_emplace(type);
  if (entry.second)
    if (auto fresh = create_component(type)) {
      DefaultsReader reader(entry.first->second);
      fresh->reflect(reader);
    }
  return entry.first->second;
}

struct InspectorReflector : Reflector {
  Editor &ed;
  ui::Context &u;
  ui::Layout &lay;
  bool changed = false;
  Material *material = nullptr;  // the material being edited (texture drops touch it)
  ProceduralTexture *edited_texture = nullptr;  // a texture asset being edited (the Textures window)
  std::vector<FieldEdit> edits;  // what changed this frame (for multi-object editing)
  std::string record_prefix;     // a filter effect's "E<i> ": edits carry the name other objects' reflectors see
  const std::set<std::string> *mixed = nullptr;  // fields whose values differ across the materials edited at once (task 0147): drawn as a dash
  const FieldDefaults *defaults = nullptr;       // (round 332: what Reset to Default sets: the layer's or material's)
  int label_w;
  /* Progressive disclosure (task 0190): past `limit` fields (-1: none) the rest aren't drawn, only counted. */
  int limit = -1, seen = 0, hidden = 0;
  bool last_skipped = false;
  bool inspector() const override { return true; }  // (round 406)
  bool multiple_objects = false;
  const char *search_title = nullptr;
  std::string query;
  bool matching = false;
  bool skip(const char *name) {
    if (search_title) {
      last_skipped = !query.empty() && !u.inspector_filter.matches(name, u.panel_visits);
      if (!last_skipped && !matching) {
        u.label(lay.row(), search_title, u.theme.text_bright);
        matching = true;
      }
      return last_skipped;
    }
    last_skipped = limit >= 0 && ++seen > limit;
    seen += limit < 0;  // (counted either way: Show less needs to know there were more than seven)
    hidden += last_skipped;
    return last_skipped;
  }
  /* The label's share of a row. Round 509: in a pane too narrow for both (Tablet Mode's side panes) the field keeps a
   * width a finger can hit and a number can show in - the label gives way, with its ellipsis. */
  InspectorReflector(Editor &e, ui::Context &c, ui::Layout &l) : ed(e), u(c), lay(l) {
    const int w = l.area.w;
    label_w = std::min(std::max(u.px(110), w * 2 / 5), std::max(w * 2 / 5, w - u.px(54)));
  }
  /* Round 435 (ADR 0115): a field written here is an edit the views' scene hash must see - whoever drew the reflector. */
  ~InspectorReflector() override {
    if (changed) edit_epoch::bump();
  }
  ui::Id fid(const char *n) { return u.id(n); }
  Recti field_rect(Recti row) { return {row.x + label_w, row.y, row.w - label_w - u.px(6), row.h}; }
  Recti label_rect(Recti row) { return {row.x + u.px(4), row.y, label_w - u.px(8), row.h}; }
  /* Round 509: where a three-number row's fields go, so each gets four digits: in the field column when it is wide
   * enough; else starting right after the label's word (a 213 px Inspector: the column leaves them 97 px, the word
   * "Position" leaves them 145); only when even that is too narrow on a row of their own under it, at the full width
   * (Tablet Mode's side pane: the label column takes 165 px of 196). A row of its own makes the panel taller, so it is
   * the last resort - every control under it moves down a row. */
  struct VectorRow {
    Recti title, fields, first;
    Recti bounds() const {
      return first.empty() ? fields : Recti{fields.x, first.y, fields.w, fields.bottom() - first.y};
    }
  };
  VectorRow vec3_rect(const Recti &row, const char *label) {
    VectorRow v{label_rect(row), field_rect(row), {}};
    if (v.fields.w >= u.vec3_min_width()) return v;
    const int after_word = u.px(4) + u.font.text_width(label) + u.px(8);
    const Recti beside{row.x + after_word, row.y, row.w - after_word - u.px(6), row.h};
    if (beside.w >= u.vec3_min_width()) {
      v.fields = beside;
      v.title.w = std::max(0, std::min(v.title.w, beside.x - v.title.x - u.px(4)));
      return v;
    }
    const Recti own = lay.row();
    v.fields = {own.x + u.px(2), own.y, own.w - u.px(4), own.h};
    // Wide digits can crowd out the scrub handles even on a full row. Put X
    // beside the title without adding a third row.
    if (v.fields.w < u.vec3_compact_width(3) && v.fields.w >= u.vec3_compact_width(2)) {
      const int width = std::max(u.vec3_compact_width(1), std::min((v.fields.w - u.px(1)) / 2, v.fields.right() - beside.x));
      v.first = {v.fields.right() - width, row.y, width, row.h};
      v.title.w = std::max(0, std::min(v.title.w, v.first.x - v.title.x - u.px(4)));
    }
    return v;
  }
  /* Round 559: where an enumeration's dropdown goes, so its longest word shows whole - as vec3_rect places three numbers:
   * in the field column when it holds it; else starting right after the label's word; only when even that is too narrow
   * on a row of its own under the label, at the full width ("Gaussian Splats" at 1024 x 1.5). A row of its own moves every
   * control under it, so it is the last resort (Linux's wider font sent a narrow Inspector's Style, Opening and Falloff
   * each to a row, and the fields under them off the window). Sized by the longest word, not the chosen one, so picking
   * another does not move the rows under it. */
  Recti enum_rect(const Recti &row, const char *label, const char *const *opts, int count) {
    int widest = 0;
    for (int i = 0; i < count; i++)
      if (ui::Context::combo_choosable(opts[i])) widest = std::max(widest, u.font.text_width(opts[i]));  // (headings and separators never show)
    const Recti f = field_rect(row);
    const int need = widest + f.h + u.px(5);  // (the combo's text room is its width less its arrow column and margin)
    if (f.w >= need) return f;
    const int after_word = u.px(4) + u.font.text_width(label) + u.px(8);
    const Recti beside{row.x + after_word, row.y, row.w - after_word - u.px(6), row.h};
    if (beside.x <= f.x && beside.w >= need) return beside;
    const Recti own = lay.row();
    return {own.x + u.px(2), own.y, own.w - u.px(4), own.h};
  }
  /* The label's rect beside a dropdown placed by enum_rect: it ends where the dropdown begins (its right-click menu too). */
  Recti enum_label_rect(const Recti &row, const Recti &f) {
    Recti lr = label_rect(row);
    if (f.y == row.y) lr.w = std::max(0, std::min(lr.w, f.x - lr.x - u.px(4)));
    return lr;
  }
  FieldEdit &record(FieldEdit::Kind k, const char *n) {
    edits.emplace_back();
    edits.back().kind = k;
    edits.back().name = record_prefix + n;
    return edits.back();
  }
  /* Unity's mixed-value look: a dash over a field whose materials disagree, until it is hovered or edited (then the
   * active one's value shows); a value typed into it lands on all of them. */
  void dash_if_mixed(const char *n, Recti f) {
    if (!mixed || !mixed->count(n) || u.hovered(f) || u.is_active(fid(n)) || u.editing(fid(n))) return;
    u.canvas.fill_rect(f.shrink(u.px(2)), u.theme.field);
    u.label({f.x + u.px(5), f.y, f.w - u.px(8), f.h}, "-", u.theme.text_dim);
  }
  /* Round 332: a right-click on a field's name offers Reset to Default when the thing edited has a default for it; the
   * reset lands when the field is drawn next (the menu's body runs after this frame's fields), recorded as any edit. */
  /* Round 335: keying from the Inspector - the object whose fields these are and the property's start ("Light.",
   * "Material 0."); unset where a field isn't one track (a texture layer's, a filter effect's). */
  GameObject *anim_obj = nullptr;
  std::string anim_prefix;
  GameObject *owner = nullptr;  // (round 338: the object whose component this is - its own objects first in an object field's picker)
  /* A field's menu, on a right-click of its name: Reset to Default when the thing edited has a default for it (round
   * 332; the reset lands when the field is drawn next, recorded as any edit), and Insert / Delete Keyframe when the
   * object is under an animated root (round 335: I over the name inserts too). A diamond after the name marks an
   * animated field - filled on a key's frame. */
  template<class T> bool field_menu(const char *n, const Recti &label, const std::unordered_map<std::string, T> *defs, T &v, int axes = 1) {
    const T *def = nullptr;
    if (defs) {
      const auto it = defs->find(n);
      if (it != defs->end()) def = &it->second;
    }
    const bool keyable = anim_obj && record_prefix.empty() && ed.anim_keyable(anim_obj);
    if (!def && !keyable) return false;
    const ui::Id rid = fid(n) ^ 0x2E5E7ull;
    if (u.record_buttons) u.button_rects["label:" + record_prefix + n] = label;
    const std::string prop = anim_prefix + n;
    const int state = keyable ? ed.anim_property_state(anim_obj, prop) : 0;
    if (state) draw_key_marker(label, state == 2);
    if (keyable && u.hovered(label) && u.in.chord(platform::KEY_I, 0) &&  // (round 548: I's own chord)
         !u.any_editing()) {  // (Shift+I, Ctrl+I stay the keymap's)
      u.in.key_pressed[platform::KEY_I] = false;
      ed.anim_key_property(anim_obj, prop, axes);
    }
    if (u.hovered(label) && u.in.pressed[1]) u.open_popup(rid, {u.in.mx, u.in.my, 0, 0});
    const bool differs = def && (!(*def == v) || multiple_objects || (mixed && mixed->count(n)));  // (the others selected may differ)
    Editor *edp = &ed;
    GameObject *obj = keyable ? anim_obj : nullptr;
    const bool has_def = def != nullptr, on_key = state == 2;
    u.popup(rid, u.px(170), [edp, rid, differs, has_def, obj, prop, axes, on_key] {
      if (has_def && edp->ui_.menu_item("Reset to Default", nullptr, false, differs)) edp->field_reset_ = rid, edp->field_reset_frame_ = edp->ui_.frame_number();
      if (has_def) edp->ui_.tooltip("Restore the value a new instance starts with.");
      if (!obj) return;
      if (edp->ui_.menu_item("Insert Keyframe", "I")) edp->anim_key_property(obj, prop, axes);
      edp->ui_.tooltip("A key of this field at the playhead in the open clip (Blender: I over a field).");
      if (edp->ui_.menu_item("Delete Keyframe", nullptr, false, on_key)) edp->anim_unkey_property(obj, prop, axes);
    });
    if (!def || ed.field_reset_ != rid) return false;
    ed.field_reset_ = 0;
    v = *def;
    return true;
  }
  /* A small diamond at the end of a field's name: an animated field (filled: a key on this frame). */
  void draw_key_marker(const Recti &label, bool on_key) {
    const float s = (float)u.px(4), cx = (float)label.right() - s - (float)u.px(2), cy = (float)label.y + label.h * 0.5f;
    const uint32_t c = on_key ? u.theme.accent : u.theme.text_dim;
    u.canvas.fill_triangle({cx - s, cy}, {cx, cy - s}, {cx + s, cy}, c);
    u.canvas.fill_triangle({cx - s, cy}, {cx + s, cy}, {cx, cy + s}, c);
  }
  /* A number typed into a mixed field that the active material already holds: no change on it, but the others take
   * it (and an expression at the clamp still reaches them), so the edit is recorded anyway. */
  bool mixed_commit(const char *n, FieldEdit::Kind k, float v) {
    std::string expr;
    if ((!multiple_objects && (!mixed || !mixed->count(n))) || !u.number_committed(fid(n), &expr)) return false;
    FieldEdit &e = record(k, n);
    e.f_old = e.f_new = v;
    if (k == FieldEdit::Int) e.i_new = v >= (float)INT32_MAX ? INT32_MAX : (int)std::lround(v);
    e.expr = expr;
    return true;
  }
  void field(const char *n, float &v, float speed, float mn, float mx) override {
    if (skip(n)) return;
    Recti row = lay.row();
    float old = v;
    if (u.record_buttons) u.button_rects["field:" + record_prefix + n] = field_rect(row);  // (task 0251: found by label, as the int field is)
    bool ch = u.drag_label(fid(n) ^ 0xAB, label_rect(row), n, v, speed);
    v = clampf(v, mn, mx);
    ch |= u.float_field(fid(n), field_rect(row), v, speed, mn, mx);
    dash_if_mixed(n, field_rect(row));
    if (ch) {
      FieldEdit &e = record(FieldEdit::Float, n);
      e.f_old = old;
      e.f_new = v;
      u.number_committed(fid(n), &e.expr);
    }
    else ch = mixed_commit(n, FieldEdit::Float, v);
    if (field_menu(n, label_rect(row), defaults ? &defaults->f : nullptr, v)) {
      v = clampf(v, mn, mx);
      FieldEdit &e = record(FieldEdit::Float, n);
      e.f_old = old;
      e.f_new = v;
      ch = true;
    }
    changed |= ch;
  }
  void field(const char *n, int &v, int mn, int mx) override {
    if (skip(n)) return;
    Recti row = lay.row();
    u.label(label_rect(row), n);
    int old = v;
    (edited_texture ? ed.texture_ui_rects_ : ed.inspector_menu_rects_)["field:" + record_prefix + n] = field_rect(row);  // tests type into it
    if (u.record_buttons) u.button_rects["field:" + record_prefix + n] = field_rect(row);  // (and find it outside the Inspector: the Materials window)
    bool ch = u.int_field(fid(n), field_rect(row), v, mn, mx);
    dash_if_mixed(n, field_rect(row));
    if (ch) {
      FieldEdit &e = record(FieldEdit::Int, n);
      e.f_old = (float)old;
      e.i_new = v;
      u.number_committed(fid(n), &e.expr);
    }
    else ch = mixed_commit(n, FieldEdit::Int, (float)v);
    if (field_menu(n, label_rect(row), defaults ? &defaults->i : nullptr, v)) {
      v = std::max(mn, std::min(mx, v));
      FieldEdit &e = record(FieldEdit::Int, n);
      e.f_old = (float)old;
      e.i_new = v;
      ch = true;
    }
    changed |= ch;
  }
  /* Sample counts and decal resolution share the power-of-two picker. */
  void samples(const char *n, int &v, int mn, int mx) override {
    if (skip(n)) return;
    const bool resolution = std::strcmp(n, "Resolution") == 0;
    Recti row = lay.row();
    Recti label = label_rect(row);
    Recti f = field_rect(row);
    const int bw = u.px(24), gap = u.px(2);
    const int digits = u.font.text_width(std::to_string(mx));
    const int number_width = digits + u.px(10);
    const int combo_width = std::max(u.font.text_width("Custom"), digits) + f.h + u.px(5);
    const int controls_width = 2 * bw + 2 * gap + combo_width;
    // At high UI scales the buttons and preset used to consume the entire field.
    // Give the number a separate row from the presets when the column is narrow.
    if (f.w < number_width) {
      label.w = row.w - u.px(8);
      f = lay.row();
      f.w -= u.px(6);
    }
    u.label(label, n);
    Recti number = f;
    if (f.w < number_width + gap + controls_width) {
      f = lay.row();
      f.w -= u.px(6);
    }
    else {
      number.w = f.w - gap - controls_width;
      f.x = number.right() + gap;
      f.w = controls_width;
    }
    if (u.record_buttons) u.button_rects["field:" + record_prefix + n] = number;
    int old = v;
    bool ch = u.int_field(fid(n), number, v, mn, mx);
    if (resolution) u.tooltip("Enter the texture size in pixels per side (16 to 4096).");
    const int button_width = std::min(bw, (f.w - gap) / 2);
    Recti half{f.x, f.y, button_width, f.h}, dbl{half.right() + gap, f.y, button_width, f.h};
    if (u.button(half, "/2")) { v = std::max(mn, v / 2); ch = true; }
    u.tooltip(resolution ? "Halve the texture resolution per side (minimum 16 pixels)." :
                           "Halve the samples (about 1.4x more noise, twice as fast).");
    if (u.button(dbl, "x2")) { v = std::min(mx, v * 2); ch = true; }
    u.tooltip(resolution ? "Double the texture resolution per side (maximum 4096 pixels)." :
                           "Double the samples (about 30% less noise, twice as long).");
    static const char *const presets[] = {"1",   "2",   "4",    "8",    "16",   "32",    "64",    "128",  "256",
                                          "512", "1024", "2048", "4096", "8192", "16384", "32768", "65536"};
    const int first = resolution ? 4 : 0;
    const int count = resolution ? 9 : 17;
    int pi = -1;
    for (int k = 0; k < count; k++)
      if (v == (1 << (first + k))) pi = k;
    int sel = pi;
    ui::Id cid = fid(n) ^ 0x5A5Aull;
    Recti cr{dbl.right() + gap, f.y, f.right() - dbl.right() - gap, f.h};
    if (cr.w < combo_width) {
      cr = lay.row();
      cr.w -= u.px(6);
    }
    if (u.combo(cid, cr, sel, presets + first, count)) { v = 1 << (first + sel); ch = true; }
    if (sel < 0) {
      /* Not a power of two: show "Custom" over the dropdown. */
      u.label({cr.x + u.px(5), cr.y, cr.w - cr.h - u.px(5), cr.h}, "Custom", u.theme.text_dim);
    }
    u.tooltip(resolution ? "Choose a texture resolution in pixels per side." :
                           "Power-of-two presets: each step doubles the samples.");
    ch |= field_menu(n, label, defaults ? &defaults->i : nullptr, v);
    v = std::max(mn, std::min(mx, v));
    if ((ch && (v != old || multiple_objects)) || (multiple_objects && u.number_committed(fid(n)))) {
      FieldEdit &e = record(FieldEdit::Int, n);
      e.f_old = (float)old;
      e.i_new = v;
      u.number_committed(fid(n), &e.expr);
      changed = true;
    }
  }
  void field(const char *n, bool &v) override {
    if (skip(n)) return;
    Recti row = lay.row();
    /* Round 559: a box is small, so a name longer than the label column ("Front Faces Only" at 1024 x 1.5) takes the
     * room it needs and the box moves after it, rather than the name ending in "...". */
    Recti fr = field_rect(row), lr = label_rect(row);
    const int need = u.font.text_width(n) + u.px(8);
    const int keep = std::min(row.h, u.font.line_height()) + u.px(2);  // (the box checkbox draws, and a little room around it)
    if (need > lr.w && fr.w > keep) {
      const int shift = std::min(need - lr.w, fr.w - keep);
      lr.w += shift, fr.x += shift, fr.w -= shift;
    }
    if (u.record_buttons) u.button_rects["field:" + record_prefix + n] = fr;  // (task 0251: found by label, as the int field is)
    u.label(lr, n);
    const bool toggled = u.checkbox(fr, v);
    if (u.record_buttons && !u.controls.empty()) u.controls.back().label = record_prefix + n;
    if (toggled || field_menu(n, lr, defaults ? &defaults->b : nullptr, v)) {
      record(FieldEdit::Bool, n).b_new = v;
      changed = true;
    }
    if (mixed && mixed->count(n) && !u.hovered(fr)) {  // the box as checkbox draws it, with a dash instead of a tick
      const int sz = std::min(row.h, u.font.line_height()) - u.px(1);
      const Recti box{fr.x, row.y + (row.h - sz) / 2, sz, sz};
      u.frame(box, u.theme.field, u.theme.field_border, u.px(2));
      u.label(box, "-", u.theme.text_dim, ui::Align::Center);
    }
  }
  void field(const char *n, Vec3 &v) override {
    if (skip(n)) return;
    Recti row = lay.row();
    /* The fields first: beside a short label they may start inside the label's column, and the label - its right-click
     * menu, its key diamond, I to key it - must end where they begin. */
    const auto cells = vec3_rect(row, n);
    const Recti lr = cells.title;
    u.label(lr, n);
    Vec3 old = v;
    if (u.vec3_field(fid(n), cells.fields, v, 0.05f, ui::NumberUnit::Scalar, cells.first) || (multiple_objects && u.number_committed(fid(n)))) {
      FieldEdit &e = record(FieldEdit::Vec, n);
      e.v_old = old;
      e.v_new = v;
      u.number_committed(fid(n), &e.expr, &e.component);
      changed = true;
    }
    if (field_menu(n, lr, defaults ? &defaults->v : nullptr, v, 3)) {
      FieldEdit &e = record(FieldEdit::Vec, n);
      e.all_axes = true;
      e.v_old = old;
      e.v_new = v;
      changed = true;
    }
  }
  void color(const char *n, Vec3 &v) override {
    if (skip(n)) return;
    Recti row = lay.row();
    if (u.record_buttons) u.button_rects["field:" + record_prefix + n] = field_rect(row);  // (task 0251: found by label, as the int field is)
    u.label(label_rect(row), n);
    if (u.color_field(fid(n), field_rect(row), v) || field_menu(n, label_rect(row), defaults ? &defaults->c : nullptr, v, 3)) {
      record(FieldEdit::Color, n).v_new = v;
      changed = true;
    }
    dash_if_mixed(n, field_rect(row));
  }
  void color_alpha(const char *n, Vec3 &v, const char *alpha_name, float &a) override {
    if (skip(n)) return;
    Recti row = lay.row();
    u.label(label_rect(row), n);
    const Vec3 old_rgb = v;
    const float old_a = a;
    bool ch = u.color_field(fid(n), field_rect(row), v, &a);
    const bool reset = field_menu(n, label_rect(row), defaults ? &defaults->c : nullptr, v, 3);
    if (reset) {  // (the colour and its alpha, as a new one has them)
      const auto da = defaults->f.find(alpha_name);
      if (da != defaults->f.end()) a = da->second;
      ch = true;
    }
    if (ch) {
      /* Recorded as the two fields they are saved as, so multi-object editing works too. */
      if (v != old_rgb || (reset && multiple_objects)) record(FieldEdit::Color, n).v_new = v;
      if (a != old_a || (reset && multiple_objects && defaults->f.count(alpha_name))) {
        FieldEdit &e = record(FieldEdit::Float, alpha_name);
        e.f_old = old_a;
        e.f_new = a;
      }
      changed = true;
    }
    if (mixed && (mixed->count(n) || mixed->count(alpha_name))) dash_if_mixed(mixed->count(n) ? n : alpha_name, field_rect(row));
  }
  int last_interp = 1;  // (round 329: a ramp's Interpolation, read just before it, for its preview)
  /* Round 329: Blender's ColorRamp - the bar, then the picked stop's position and colour. */
  void ramp(const char *n, std::vector<RampStop> &stops) override {
    if (skip(n)) return;
    static std::unordered_map<ui::Id, int> picked;
    int &sel = picked[fid(n)];
    std::vector<RampStop> st = stops;
    Recti row = lay.row(u.row_h() + u.px(12));
    u.label(label_rect(row), n);
    const Recti bar = field_rect(row);
    (edited_texture ? ed.texture_ui_rects_ : ed.inspector_menu_rects_)["ramp:" + record_prefix + n] = bar;
    if (u.record_buttons) u.button_rects["ramp:" + record_prefix + n] = bar;
    bool ch = u.color_ramp(fid(n), bar, st, last_interp, sel);
    sel = std::max(0, std::min((int)st.size() - 1, sel));
    Recti row2 = lay.row();
    u.label(label_rect(row2), strprintf("Stop %d of %zu", sel + 1, st.size()), u.theme.text_dim);
    const Recti f = field_rect(row2);
    const int pw = f.w / 3;
    float pos = st[(size_t)sel].pos;
    (edited_texture ? ed.texture_ui_rects_ : ed.inspector_menu_rects_)["ramppos:" + record_prefix + n] = {f.x, f.y, pw - u.px(4), f.h};  // (tests type into it)
    if (u.float_field(u.id(std::string(n) + "#pos"), {f.x, f.y, pw - u.px(4), f.h}, pos, 0.005f, 0.0f, 1.0f)) {
      st[(size_t)sel].pos = pos, ch = true;
      /* in order, the edited stop still the picked one past a neighbour (review 329: the neighbour took the drag) */
      while (sel > 0 && st[(size_t)sel].pos < st[(size_t)sel - 1].pos) std::swap(st[(size_t)sel], st[(size_t)sel - 1]), sel--;
      while (sel + 1 < (int)st.size() && st[(size_t)sel].pos > st[(size_t)sel + 1].pos) std::swap(st[(size_t)sel], st[(size_t)sel + 1]), sel++;
    }
    u.tooltip("The picked stop's place along the ramp (0-1).");
    if (u.color_field(u.id(std::string(n) + "#col"), {f.x + pw, f.y, f.w - pw, f.h}, st[(size_t)sel].color)) ch = true;
    if (!ch) return;
    stops = st;
    record(FieldEdit::Text, n).s_new = ramp_to_text(st);
    changed = true;
  }
  /* Round 329: a curve in a square box. */
  void curve(const char *n, std::vector<Vec2> &pts) override {
    if (skip(n)) return;
    static std::unordered_map<ui::Id, int> picked;
    std::vector<Vec2> p = pts;
    Recti row = lay.row(u.row_h() * 5);
    u.label(label_rect(row), n);
    const Recti f = field_rect(row);
    const Recti box{f.x, f.y + u.px(2), std::min(f.w, row.h - u.px(4)), row.h - u.px(4)};
    (edited_texture ? ed.texture_ui_rects_ : ed.inspector_menu_rects_)["curve:" + record_prefix + n] = box;
    if (u.record_buttons) u.button_rects["curve:" + record_prefix + n] = box;
    if (!u.curve_field(fid(n), box, p, picked[fid(n)])) return;
    pts = p;
    record(FieldEdit::Text, n).s_new = curve_to_text(p);
    changed = true;
  }
  void enumeration(const char *n, int &v, const char *const *opts, int count) override {
    if (std::string(n) == "Interpolation") last_interp = v;
    if (skip(n)) return;
    Recti row = lay.row();
    if (dim) {  // (a field with no effect now: its value shown, not editable; the help says why)
      const Recti f = enum_rect(row, n, opts, count);  // (round 559: placed as the editable one is, so greying it moves nothing)
      u.label(enum_label_rect(row, f), n, u.theme.text_dim);
      u.frame(f, u.theme.field, u.theme.field_border, u.px(2));
      u.label({f.x + u.px(5), f.y, f.w - u.px(8), f.h}, opts[std::max(0, std::min(count - 1, v))], u.theme.text_dim);
      if (u.record_buttons) u.button_rects["greyed:" + record_prefix + n] = f;
      return;
    }
    const Recti f = enum_rect(row, n, opts, count);
    const Recti lr = enum_label_rect(row, f);
    u.label(lr, n);
    if (u.combo(fid(n), f, v, opts, count) || field_menu(n, lr, defaults ? &defaults->i : nullptr, v)) {
      record(FieldEdit::Enum, n).i_new = v;
      if (material && std::strcmp(n, "Toon Style") == 0) apply_toon_style(*material, v);  // (task 0148: the preset's fields, picked again too)
      changed = true;
    }
  }
  /* An axis material's part: a button with the material's name that opens the material picker, and a clear button.
   * The pick lands at the end of the frame (the popup), through Editor::set_material_ref. */
  void material_ref(const char *n, std::string &v) override {
    if (skip(n)) return;
    if (!material) {
      text(n, v);
      return;
    }
    Recti row = lay.row();
    u.label(label_rect(row), n);
    const Recti f = field_rect(row);
    const Recti b{f.x, f.y, f.w - f.h - u.px(2), f.h};
    MaterialPtr cur = v.empty() ? nullptr : material_asset(v);
    const std::string label = v.empty() ? std::string("(this material's own maps)") : cur ? cur->name : "Missing: " + v;
    const ui::Id pid = fid(n) ^ 0x5A5Aull;
    ed.inspector_menu_rects_[std::string("matref:") + n] = b;
    if (u.button(b, label, false)) u.open_popup(pid, b);
    u.tooltip(v.empty() ? "Pick a material asset for this part." : v);
    Editor *edp = &ed;
    Material *mat = material;
    const std::string field = n;
    ed.material_picker_popup(pid, nullptr, [edp, mat, field](const MaterialPtr &m) { edp->set_material_ref(mat, field, m); });  // (the popup runs this frame)
    const Recti xb{b.right() + u.px(2), f.y, f.h, f.h};
    if (!v.empty() && u.icon_button(xb, Icon::Close, false, "Use this material's own maps for this part")) {
      v.clear();
      record(FieldEdit::Text, n).s_new = v;
      changed = true;
    }
  }
  void text(const char *n, std::string &v) override {
    if (skip(n)) return;
    Recti row = lay.row();
    u.label(label_rect(row), n);
    if (group_field(n, row, v)) return;
    if (anchor_field(n, row, v)) return;
    if (u.text_field(fid(n), field_rect(row), v)) {
      record(FieldEdit::Text, n).s_new = v;
      changed = true;
    }
  }
  /* Task 0289: a modifier's Vertex Group or Thickness Group as a dropdown of the mesh's own groups (typed names were
   * the only way); a mesh without groups keeps the typed field. */
  bool group_field(const char *n, const Recti &row, std::string &v) {
    if (std::strcmp(n, "Vertex Group") != 0 && std::strcmp(n, "Thickness Group") != 0) return false;
    const std::vector<std::string> items = ed.group_choices(v);
    if (items.size() < 2) return false;
    int cur = 0;
    for (size_t i = 1; i < items.size(); i++)
      if (items[i] == v) cur = (int)i;
    std::vector<const char *> names;
    for (const std::string &s : items) names.push_back(s.c_str());
    const Recti f = field_rect(row);
    if (u.record_buttons) u.button_rects[std::string("group:") + n] = f;
    if (!u.combo(fid(n), f, cur, names.data(), (int)names.size())) return true;
    v = cur == 0 ? std::string() : items[(size_t)cur];
    record(FieldEdit::Text, n).s_new = v;
    changed = true;
    return true;
  }
  /* Task 0291: an Anchor effect's Layer as a dropdown of the texture's named layers (typed names were the only way). */
  bool anchor_field(const char *n, const Recti &row, std::string &v) {
    if (std::strcmp(n, "Layer") != 0 || !edited_texture) return false;
    std::vector<std::string> items{"(none)"};
    for (const std::string &name : ed.anchor_layer_names(*edited_texture)) items.push_back(name);
    if (!v.empty() && std::find(items.begin() + 1, items.end(), v) == items.end()) items.push_back(v);
    if (items.size() < 2) return false;  // (no named layer yet: the typed field, with its help)
    int cur = 0;
    for (size_t i = 1; i < items.size(); i++)
      if (items[i] == v) cur = (int)i;
    std::vector<const char *> names;
    for (const std::string &s : items) names.push_back(s.c_str());
    const Recti f = field_rect(row);
    if (u.record_buttons) u.button_rects["anchor:Layer"] = f;
    if (!u.combo(fid(n), f, cur, names.data(), (int)names.size())) return true;
    v = cur == 0 ? std::string() : items[(size_t)cur];
    record(FieldEdit::Text, n).s_new = v;
    changed = true;
    return true;
  }
  /* Unity's object field: type the name, or drag the object here from the Hierarchy (of the field's type). */
  void object(const char *n, std::string &v, const char *type) override {
    if (skip(n)) return;
    Recti row = lay.row();
    u.label(label_rect(row), n);
    if (!ed.object_field(n, field_rect(row), v, type, owner)) return;
    record(FieldEdit::Text, n).s_new = v;
    changed = true;
  }
  /* An asset field: the file dragged here from the Project window, or picked. */
  void asset(const char *n, std::string &p, const char *ext, const char *kind) override {
    if (skip(n)) return;
    Recti row = lay.row();
    u.label(label_rect(row), n);
    if (!ed.asset_field(n, field_rect(row), p, ext, kind)) return;
    record(FieldEdit::Text, n).s_new = p;
    changed = true;
  }
  void mesh(const char *n, MeshPtr &m) override {
    if (search_title && skip(n)) return;
    last_skipped = false;
    Recti row = lay.row();
    u.label(label_rect(row), n);
    Recti f = field_rect(row);
    u.frame(f, u.theme.field, u.theme.field_border, u.px(3));
    int a = u.font.line_height() - u.px(4);
    u.draw_icon(Icon::Mesh, {f.x + u.px(4), f.y + (f.h - a) / 2, a, a}, u.theme.text);
    u.label({f.x + a + u.px(8), f.y, f.w - a - u.px(10), f.h}, m ? m->name : "None (Mesh)");
    if (m) {
      Recti info = lay.row();
      u.label({info.x + label_w, info.y, info.w - label_w, info.h},
              strprintf("%zu verts, %zu faces, %zu tris", m->vert_count(), m->face_count(), m->render_mesh().tri_count()), u.theme.text_dim);
    }
  }
  void help(const char *t) override {
    if (!last_skipped) u.tooltip(t);
  }
  bool dim = false;  // (round 478: greyed(), the fields between are drawn but not editable)
  void greyed(bool on) override { dim = on; }

  /* A collapsible group (task 0145): a foldout row, its fields indented under it and skipped while it is closed. The
   * state is kept by the group's name - per material for a material's groups (an axis material's Axis Material
   * group opens by its own default, a plain one's stays closed), by name alone for a component's. */
  std::vector<bool> groups_open;
  std::string group_key(const char *n) const { return "grp_" + (material ? std::to_string((uintptr_t)material) : std::string()) + n; }
  bool group(const char *n, bool open_by_default) override {
    if (search_title) return true;  // Inspect closed groups without changing their saved state.
    if (skip(n)) {  // (a group past the essentials: closed, its fields counted as hidden)
      groups_open.push_back(false);
      return false;
    }
    lay.space(u.px(2));
    Recti row = lay.row(u.row_h() + u.px(2));
    bool &open = ed.foldouts_.emplace(group_key(n), open_by_default).first->second;
    u.foldout({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, n, open);
    (edited_texture ? ed.texture_ui_rects_ : ed.inspector_menu_rects_)["group:" + std::string(n)] = row;  // tests click it
    if (open) lay.indent += u.px(10);
    groups_open.push_back(open);
    return open;
  }
  void group_end() override {
    if (groups_open.empty()) return;
    if (groups_open.back()) lay.indent -= u.px(10);
    groups_open.pop_back();
  }

  void texture_copy(const char *slot, const TextureRef &ref, const TexturePtr &tex) {
    using namespace artist126;
    using settings::Scope;
    if (ref.empty() || !ed.artist_ready_[0] || !material) return;
    bool &open = ed.foldouts_.emplace(group_key(slot) + "_copy", false).first->second;
    u.push_id(slot);
    u.foldout(lay.row(), "Texture copy", open);
    if (open) {
      const char *scopes[] = {"Shared", "Desktop", "Standalone VR", "Quest", "Mobile", "Android", "iOS"};
      const char *platforms[] = {"", "desktop", "standalone_vr", "quest", "mobile", "android", "ios"};
      if (ed.texture_target_revision_ != ed.texture_settings_revision_) {
        project_settings::Store project;
        if (project.load(ed.artist_raw_[0])) {
          ed.texture_target_ = project.get("target_platform");
          ed.texture_target_revision_ = ed.texture_settings_revision_;
        }
      }
      if (ed.texture_target_revision_ == ed.texture_settings_revision_) {
        const char *targets[] = {"Unset", "Desktop", "Standalone VR", "Quest", "Mobile", "Android", "iOS", "Web"};
        const char *ids[] = {"", "desktop", "standalone_vr", "quest", "mobile", "android", "ios", "web"};
        const auto &active = ed.texture_target_;
        int target = 0;
        for (int i = 1; i < 8; ++i)
          if (active == ids[i]) target = i;
        const auto row = lay.row();
        u.label(label_rect(row), "Project target");
        if (u.combo(u.id("project_target"), field_rect(row), target, targets, 8)) {
          project_settings::Store project;
          const bool valid = project.load(ed.artist_raw_[0]) &&
              (target ? project.set("target_platform", ids[target]) : project.reset("target_platform"));
          const auto bytes = project.save();
          if (valid && !ed.version_control_save_blocked() &&
              project_files::save_artist_settings(ed.project_root_, ed.artist_raw_[0], bytes)) {
            ed.artist_raw_[0] = bytes;
            ++ed.texture_settings_revision_;
          } else ed.toast(LogLevel::Warning, "Could not change the project target. Check project access.");
        }
      }
      const auto scope_row = lay.row();
      u.label(label_rect(scope_row), "Edit for");
      u.combo(u.id("copy_scope"), field_rect(scope_row), ed.texture_edit_platform_, scopes, 7);
      const auto id = export_session::texture_id(ref.path, platforms[ed.texture_edit_platform_]);
      u.push_id(scopes[ed.texture_edit_platform_]);
      auto save = [&](const char *key, const std::string &value) {
        if (ed.version_control_save_blocked() ||
            !ed.edit_artist_setting(Scope::Texture, id, key, value, value.empty() || value == "auto"))
          ed.toast(LogLevel::Warning, "Could not save texture settings. Check project access.");
      };
      auto setting = [&](const char *key) { return ed.artist_project_.get(Scope::Texture, id, key); };
      auto select = [&](const char *key, const char *label, const char *const *names,
                        const char *const *values, int count) {
        const auto value = setting(key);
        int index = 0;
        while (index < count - 1 && value != values[index]) ++index;
        const auto row = lay.row();
        u.label(label_rect(row), label);
        if (u.combo(u.id(key), field_rect(row), index, names, count))
          save(key, values[index]);
      };
      const char *formats[] = {"Inherit", "PNG", "JPEG", "EXR"};
      const char *values[] = {"auto", "png", "jpeg", "exr"};
      const char *modes[] = {"Inherit", "Automatic", "Enforce", "Export only"};
      const char *mode_ids[] = {"", "automatic", "enforce", "export_only"};
      const auto policy = ed.artist_project_.get(Scope::Project, "", "import_mode");
      int project_mode = policy == "enforce" ? 1 : policy == "export_only" ? 2 : 0;
      const auto policy_row = lay.row();
      u.label(label_rect(policy_row), "Project import");
      if (u.combo(u.id("project_import"), field_rect(policy_row), project_mode, modes + 1, 3) &&
          (ed.version_control_save_blocked() ||
           !ed.edit_artist_setting(Scope::Project, "", "import_mode", mode_ids[project_mode + 1])))
        ed.toast(LogLevel::Warning, "Could not save the project import mode. Check project access.");
      u.tooltip("Applies to all textures without an override. Automatic keeps manual engine settings.");
      select("import_mode", "Texture import", modes, mode_ids, 4);
      u.tooltip("Inherit uses shared settings, then the project. Enforce reapplies settings. Export only sends pixels.");
      select("format", "Live Link", formats, values, 4);
      const char *sizes[] = {"Inherit", "Original", "256", "512", "1024", "2048", "4096", "8192", "Custom"};
      const char *edges[] = {"auto", "original", "256", "512", "1024", "2048", "4096", "8192", "1536"};
      select("resolution", "Long edge", sizes, edges, 9);
      auto request = imagewire::preferences(ed.artist_project_, id, imagewire::role(slot, ref.non_color));
      if (request.custom_edge) {
        const auto row = lay.row();
        u.label(label_rect(row), "Pixels");
        if (u.int_field(u.id("pixels"), field_rect(row), request.custom_edge, 1, 8192))
          save("resolution", std::to_string(request.custom_edge));
      }
      const bool jpeg = request.requested == image::Format::JPEG;
      const bool floating = tex && !tex->levels.empty() && !tex->levels.front().pxf.empty();
      if (request.requested == image::Format::EXR || (floating && request.requested == image::Format::Auto))
        u.label(lay.row(), "EXR uses lossless ZIP for float pixels.");
      else {
        auto row = lay.row();
        u.label(label_rect(row), jpeg ? "JPEG quality" : "PNG effort");
        if (u.int_field(u.id("compression"), field_rect(row), request.compression, -1, 100))
          save("compression", request.compression < 0 ? "auto" : std::to_string(request.compression));
        u.tooltip(jpeg ? "Automatic at -1. Quality 0 maps to 1. JPEG loses color detail." :
                         "Automatic at -1. Effort 0 to 100 maps to PNG level 0 to 9 for transfers and PNG exports.");
      }
      if (tex && !tex->levels.empty()) {
        const auto &level = tex->levels.front();
        const auto size = image::resolve(level.w, level.h, request.preset, request.custom_edge);
        auto estimate = image::estimate(size, 0, 0, floating ? 16 : 4);
        if (estimate.valid)
          u.label(lay.row(), strprintf("%d x %d up to %.2f MiB with mips", size.width, size.height,
                                       double(estimate.gpu_bytes) / 1048576.0));
        u.tooltip("Estimated GPU storage before receiver limits. Assumes RGBA8 or RGBA32F and a full mip chain.");
        if (floating && (jpeg || request.requested == image::Format::PNG))
          u.label(lay.row(), "Precision loss. Choose EXR to send.", u.theme.error);
        else if (!floating && request.requested == image::Format::EXR)
          u.label(lay.row(), "Byte image. Choose PNG to send.", u.theme.error);
        else if (jpeg)
          u.label(lay.row(), "JPEG needs opaque color. PNG keeps alpha and data.");
      }
      u.label(lay.row(), "Unsupported copies stay on hold.");
      if (ed.livelink_) {
        const auto lines = ed.livelink_->texture_results(ref.path, ref.non_color, ed.texture_settings_revision_);
        for (const auto &line : lines)
          for (const auto &span : u.wrap_lines(line, std::max(1, lay.area.w - lay.indent)))
            u.label(lay.row(), line.substr(span.first, span.second - span.first));
      }
      u.pop_id();
    }
    u.pop_id();
  }

  /* Texture slot: thumbnail + name; click for a picker (Unity's object field /
   * Blender's image browse menu). Popup results arrive on the next frame. */
  void texture(const char *n, TextureRef &t) override {
    if (skip(n)) return;
    static std::unordered_map<ui::Id, TextureRef> results;
    ui::Id pid = u.id(n) ^ 0x7E7E7ull;
    auto res = results.find(pid);
    if (res != results.end()) {
      t = res->second;
      results.erase(res);
      changed = true;
      invalidate_material_textures();
    }
    Recti row = lay.row(u.row_h() + u.px(4));
    u.label(label_rect(row), n);
    Recti f = field_rect(row);
    Recti thumb{f.x, f.y, f.h, f.h};
    /* What the renderers use: an image file, a generated image, or a procedural texture's output (a .ptex
     * reference such as Bricks.ptex#albedo is no file: loading it as one showed it missing). */
    const TexturePtr tex = resolve_texture_ref(t);
    const bool procedural = texture_ref_is_procedural(t);
    draw_texture_thumb(u, tex, thumb);
    Recti name{f.x + f.h + u.px(4), f.y, f.w - f.h - u.px(4), f.h};
    ed.drop_textures_.push_back({f, &t, material});  // an image dragged from the Project window lands here
    bool hot = u.hovered(name) || u.hovered(thumb);
    u.frame(name, u.theme.field, hot ? u.theme.field_hover : u.theme.field_border, u.px(3));
    std::string label = texture_ref_label(t);
    if (!t.empty() && !tex) label += "  (missing)";
    if (t.non_color && !t.empty() && !procedural) label += "  [Non-Color]";  // a .ptex output's colour space is its own
    u.label({name.x + u.px(5), name.y, name.w - u.px(8), name.h}, label, tex || t.empty() ? u.theme.text : u.theme.error);
    u.mark_widget(f);
    if (u.record_buttons) {
      auto &control = u.controls.back();
      control.kind = "texture";
      control.label = n;
      control.tab_stop = true;
    }
    const int focus = u.focus_stop(pid, f);
    const std::string hint = t.empty() ? "Choose an image from Assets or drop one onto the window." : t.path;
    u.tooltip(hint);
    if (focus) u.keyboard_help(f, std::string(n) + ". Enter opens the image list. " + hint);
    if (focus == ui::Context::kActivated || (hot && u.in.pressed[0])) {
      u.open_popup(pid, name);
      if (focus == ui::Context::kActivated) u.focus_enter_popup();
      else u.consume_click();
    }
    TextureRef cur = t;
    Editor *e = &ed;
    const int list_width = std::min(u.canvas.width(), std::max(name.w, u.px(320)));
    u.popup(pid, list_width, [uc = &u, pid, cur, e] {
      auto pick = [&](const std::string &path, bool non_color) {
        results[pid] = TextureRef{path, non_color};
        uc->redraw = true;
      };
      if (uc->menu_item("None")) pick("", cur.non_color);
      if (uc->menu_item("UV Grid (generated)", nullptr, cur.path == "generated:UV Grid")) pick("generated:UV Grid", false);
      if (uc->menu_item("Color Grid (generated)", nullptr, cur.path == "generated:Color Grid")) pick("generated:Color Grid", false);
      if (!cur.empty() && !texture_ref_is_procedural(cur) &&
          uc->menu_item(cur.non_color ? "Color Space: Non-Color (click for sRGB)" : "Color Space: sRGB (click for Non-Color)"))
        pick(cur.path, !cur.non_color);
      /* The procedural textures (Window > Textures) and their outputs. */
      const auto &ptex = e->texture_asset_paths();
      if (!ptex.empty()) {
        uc->menu_separator();
        uc->menu_label("Procedural textures");
        for (const std::string &p : ptex)
          for (int o = 0; o < (int)TextureOutput::Count; o++) {
            const std::string ref = p + "#" + texture_output_name(o);
            if (uc->menu_item(fs::stem(p) + " (" + texture_output_name(o) + ")", nullptr, ref == cur.path)) pick(ref, o != (int)TextureOutput::Albedo);
          }
      }
      uc->menu_separator();
      const auto &imgs = e->image_assets();
      if (imgs.empty()) uc->menu_label("No images in Assets yet - drop some onto the window");
      for (const std::string &p : imgs) {
        if (uc->menu_item(p, nullptr, p == cur.path, true, Icon::Eye)) pick(p, cur.non_color);
        uc->tooltip(p);
      }
    });
    texture_copy(n, t, tex);
  }

  /* Unity's MeshRenderer > Materials array + inline material inspectors. */
  void material_list(const char *n, std::vector<MaterialPtr> &mats) override {
    last_skipped = false;
    struct Pick {
      MaterialPtr m;
      bool none = false;
    };
    static std::unordered_map<ui::Id, Pick> results;
    Recti row = lay.row();
    u.label(label_rect(row), strprintf("%s  (%zu slot%s)", n, mats.size(), mats.size() == 1 ? "" : "s"));
    Recti f = field_rect(row);
    if (u.button({f.right() - u.px(50), f.y, u.px(24), f.h}, "+")) {
      mats.push_back(mats.empty() || !mats.back() ? make_material("Material", Vec3(0.8f)) : mats.back());
      changed = true;
    }
    u.tooltip("Add a material slot. Faces choose slots by material index (Edit Mode > Assign).");
    if (!mats.empty() && u.button({f.right() - u.px(24), f.y, u.px(24), f.h}, "-")) {
      mats.pop_back();
      changed = true;
    }
    u.tooltip("Remove the last slot. Each slot's x removes that one; faces on it move to the slot before.");
    GameObject *owner = ed.active_object();
    int remove_slot = -1;
    if (owner && mats.size() > 1) {
      Recti ur = lay.row();
      if (u.button({ur.x + label_w, ur.y, ur.w - label_w - u.px(6), ur.h}, "Remove Unused Slots")) {
        ed.remove_unused_material_slots(owner);
        return;
      }
      u.tooltip("Remove every slot no face uses (Blender: Material Specials > Remove Unused Slots).");
    }
    for (size_t i = 0; i < mats.size(); i++) {
      ui::Id pid = u.id((uint64_t)i * 977 + 13) ^ 0x3A7Eull;
      auto res = results.find(pid);
      if (res != results.end()) {
        mats[i] = res->second.none ? nullptr : res->second.m;
        results.erase(res);
        changed = true;
      }
      Recti r = lay.row();
      u.label(label_rect(r), strprintf("  Element %zu", i), u.theme.text_dim);
      Recti fr = field_rect(r);
      if (owner) {
        /* An x per slot (Blender's "-" on the selected slot), and a drop target for material assets. */
        Recti xr{fr.right() - fr.h, fr.y, fr.h, fr.h};
        if (u.icon_button(xr, Icon::Close, false, "Remove this material slot")) remove_slot = (int)i;
        fr.w -= fr.h + u.px(2);
        ed.drop_slots_.push_back({fr, owner->id, (int)i});
      }
      bool hot = u.hovered(fr);
      u.frame(fr, u.theme.field, hot ? u.theme.field_hover : u.theme.field_border, u.px(3));
      int a = u.font.line_height() - u.px(4);
      Vec3 sw = mats[i] ? mats[i]->base_color : Vec3(0.8f);
      u.canvas.fill_round_rect({fr.x + u.px(4), fr.y + (fr.h - a) / 2, a, a}, u.px(2), Color::from(Vec3(linear_to_srgb(sw.x), linear_to_srgb(sw.y), linear_to_srgb(sw.z))));
      u.label({fr.x + a + u.px(10), fr.y, fr.w - a - u.px(14), fr.h}, mats[i] ? mats[i]->name : "None (Default-Material)");
      if (hot && u.in.pressed[0]) {
        u.open_popup(pid, fr);
        u.consume_click();
      }
      Editor *e = &ed;
      MaterialPtr cur = mats[i];
      u.popup(pid, std::max(fr.w, u.px(240)), [uc = &u, pid, e, cur] {
        /* Unity: a new material is an asset (Assets/Materials/<name>.mat) from the start. */
        if (uc->menu_item("New Material", nullptr, false, true, Icon::Plus)) {
          results[pid] = {e->new_slot_material(cur, ""), false};
          uc->redraw = true;
        }
        uc->tooltip("A new material, saved as an asset in Assets/Materials (a copy of this slot's material, if it has one).");
        uc->submenu("New Material of Type", uc->px(200), [uc, pid, e] {
          const std::string p = e->material_preset_menu();  // (round 332: by group - Basic, Glass, Metal, Stylized, Volume)
          if (p.empty()) return;
          results[pid] = {e->new_slot_material(nullptr, p), false};
          uc->redraw = true;
        });
        if (uc->menu_item("None")) {
          results[pid] = {nullptr, true};
          uc->redraw = true;
        }
        if (cur && cur->asset_path.empty() && uc->menu_item("Save as Material Asset", nullptr, false, true, Icon::File)) {
          /* Unity: drag a material into the Project window. The slot (and every
           * other slot sharing it) now uses the asset. */
          if (MaterialPtr a = e->new_material_asset(cur, true)) results[pid] = {a, false};
          uc->redraw = true;
        }
        uc->tooltip("Write this material to Assets/Materials as a .mat you can drag onto other objects.");
        uc->menu_separator();
        uc->menu_label("Material assets");
        for (const std::string &path : e->material_asset_paths()) {
          /* Folders show as a prefix: "Bricks/Red" for Assets/Materials/Bricks/Red.mat. */
          std::string shown = path.substr(0, path.size() - 4);
          if (starts_with(shown, "Assets/Materials/")) shown = shown.substr(17);
          else if (starts_with(shown, "Assets/")) shown = shown.substr(7);
          if (uc->menu_item(shown, nullptr, cur && cur->asset_path == path)) {
            if (MaterialPtr a = material_asset(path)) results[pid] = {a, false};
            uc->redraw = true;
          }
        }
        uc->menu_separator();
        uc->menu_label("Materials in this scene");
        for (const MaterialPtr &m : e->scene_materials())
          if (uc->menu_item(m->name, nullptr, m == cur)) {
            results[pid] = {m, false};
            uc->redraw = true;
          }
      });
    }
    if (remove_slot >= 0 && owner) {
      ed.remove_material_slot(owner, remove_slot);
      return;
    }
    /* Inline editors, one per distinct material (shared slots edit once). With several objects selected, an edit
     * reaches the others' materials in the same slot that show the field (task 0147), as component edits do. */
    std::vector<Material *> seen;
    const std::vector<GameObject *> selected = ed.selected_objects(false);
    for (size_t slot = 0; slot < mats.size(); slot++) {
      const MaterialPtr &m = mats[slot];
      if (!m || std::find(seen.begin(), seen.end(), m.get()) != seen.end()) continue;
      seen.push_back(m.get());
      lay.space(u.px(4));
      Recti h = lay.row(u.row_h() + u.px(4));
      u.canvas.fill_rect(h, Color::hex(0x333740));
      bool &open = ed.foldouts_.emplace("mat_" + std::to_string((uintptr_t)m.get()), true).first->second;
      u.foldout({h.x + u.px(4), h.y, h.w - u.px(8), h.h}, "Material  " + m->name, open, Icon::Eye);
      u.tooltip("Blender: Material Properties (Principled BSDF). Unity: the material inspector at the bottom of the Inspector.");
      if (!open) continue;
      /* The other selected objects' materials in this slot (a material in two slots is gathered from its first). */
      std::vector<MaterialPtr> others;
      if (selected.size() > 1)
        for (GameObject *o : selected)
          if (const MeshRenderer *omr = o->get<MeshRenderer>(); omr && slot < omr->materials.size() && omr->materials[slot] &&
              std::find(others.begin(), others.end(), omr->materials[slot]) == others.end())
            others.push_back(omr->materials[slot]);
      const std::set<std::string> mixed = others.size() > 1 ? ed.mixed_material_fields(m.get(), others) : std::set<std::string>();
      if (others.size() > 1) {
        u.label(lay.row(), strprintf("Editing %zu materials (slot %zu of the selected objects): a change reaches the ones that have the field", others.size(), slot + 1),
                u.theme.accent);
        u.tooltip("A dash: their values differ; what you type lands on all (+=0.1 moves each from its own value).");
      }
      u.push_id((uint64_t)(uintptr_t)m.get());
      InspectorReflector sub(ed, u, lay);
      sub.label_w = label_w;
      sub.material = m.get();
      sub.defaults = &material_defaults();  // (round 332's review: Reset to Default here too, where most materials are edited)
      sub.anim_obj = anim_obj, sub.anim_prefix = strprintf("Material %zu.", slot);  // (round 335: a slot's fields keyable)
      if (others.size() > 1) sub.mixed = &mixed;
      m->reflect(sub);
      u.pop_id();
      if (sub.changed) {
        m->touch();
        if (others.size() > 1) ed.apply_material_edits(sub.edits, m.get(), others);
        if (anim_obj) ed.anim_record_fields(anim_obj, sub.anim_prefix, sub.edits);  // (round 335: Record keys a slot's field too)
        changed = true;
      }
    }
  }

  static void draw_texture_thumb(ui::Context &u, const TexturePtr &t, const Recti &r) {
    if (!t || t->levels.empty()) {
      int c = std::max(2, r.w / 4);
      for (int y = 0; y < r.h; y += c)
        for (int x = 0; x < r.w; x += c)
          u.canvas.fill_rect({r.x + x, r.y + y, std::min(c, r.w - x), std::min(c, r.h - y)}, ((x + y) / c) & 1 ? Color::hex(0x3A3A3A) : Color::hex(0x2A2A2A));
      u.canvas.rect_outline(r, u.theme.border);
      return;
    }
    int lv = 0;
    while (lv + 1 < (int)t->levels.size() && t->levels[lv + 1].w >= r.w) lv++;
    const Texture::Level &L = t->levels[lv];
    Recti c = r.intersect(u.canvas.clip());
    Image *img = u.canvas.target();
    for (int y = c.y; y < c.bottom(); y++)
      for (int x = c.x; x < c.right(); x++) {
        int sx = (x - r.x) * L.w / std::max(1, r.w), sy = (y - r.y) * L.h / std::max(1, r.h);
        Vec4 v = t->fetch(lv, sx, sy, TexWrap::Extend);
        img->row(y)[x] = to_display_pixel(v.xyz(), ViewTransform::Standard, 0.0f);
      }
    u.canvas.rect_outline(r, u.theme.border);
  }
  /* A camera's filter stack (ADR 0008), like Unity's post-processing profile: each effect a
   * foldout with its toggle and a menu (Move Up / Down, Reset, Remove), then Add Filter by
   * category. Menus run at the end of the frame: they edit the stack through filter_stack_op,
   * by object id. */
  /* A texture's layer stack (task 0028), like a camera's filter stack: each layer a foldout with its checkbox and a
   * menu (Move Up / Down, Reset, Remove), then Add Layer by category. Menus edit through texture_stack_op at the
   * end of the frame, by the asset's path. */
  int layer_depth = 0, layer_outer = -1;  // (task 0244: a layer's mask stack or a group's children are drawn one level in)
  void layer_list(const char *list_name, TextureLayerList &layers, const char *item_prefix) override {
    if (!edited_texture) return;
    const std::string path = edited_texture->asset_path;
    const bool nested = layer_depth > 0;
    const std::string which = nested ? std::string(list_name) : std::string();
    const int outer = nested ? layer_outer : -1;
    if (layer_depth > 1) {  // (a mask inside a group's child: the console's surface commands edit it)
      Recti er = lay.row();
      u.label({er.x + u.px(8), er.y, er.w - u.px(16), er.h}, strprintf("%s: %zu (the surface commands edit it)", list_name, layers.size()), u.theme.text_dim);
      return;
    }
    const std::string key = nested ? strprintf("%s%d_", item_prefix, outer) : std::string();  // (the rects' names: "M3_layer0" a mask effect, "C3_layer0" a child; the top level keeps its own)
    const std::string outer_prefix = record_prefix;
    const int n = (int)layers.size();
    if (layers.empty() && !nested) {
      Recti er = lay.row();
      u.label({er.x + u.px(8), er.y, er.w - u.px(16), er.h}, "No layers. Add Layer starts the stack (a generator first).", u.theme.text_dim);
    }
    if (nested && n > 0) {
      Recti hr = lay.row();
      u.label({hr.x + u.px(8), hr.y, hr.w - u.px(16), hr.h}, which == "Mask" ? "Mask: the effects below shape this layer's own mask" : "In the group", u.theme.text_dim);
    }
    for (int i = 0; i < n; i++) {
      TextureLayer &l = *layers[(size_t)i];
      u.push_id((uint64_t)i + (!nested ? 9000 : which == "Mask" ? 12000 : 15000));
      lay.space(u.px(2));
      Recti h = lay.row(u.row_h() + u.px(4));
      h.x += u.px(4);
      h.w -= u.px(8);
      u.canvas.fill_round_rect(h, u.px(3), u.theme.header);
      const int a = u.font.line_height() - u.px(4);
      Recti fr{h.x, h.y, a + u.px(6), h.h};
      if (u.hovered(fr) && u.in.pressed[0]) l.ui_expanded = !l.ui_expanded;
      u.draw_icon(l.ui_expanded ? Icon::ArrowDown : Icon::ArrowRight, {h.x + u.px(2), h.y + (h.h - a) / 2, a, a}, u.theme.text);
      const Recti cb{fr.right(), h.y, a + u.px(4), h.h};
      ed.texture_ui_rects_[key + "layer_enabled" + std::to_string(i)] = cb;
      if (u.checkbox(cb, l.enabled)) {
        record(FieldEdit::Bool, (std::string(item_prefix) + std::to_string(i) + " Enabled").c_str()).b_new = l.enabled;
        changed = true;
      }
      const TextureLayerInfo *info = find_texture_layer_info(l.type_name());
      Recti tr{fr.right() + a + u.px(8), h.y, h.w - (fr.right() - h.x) - a - u.px(36), h.h};
      const std::string title = l.name.empty() ? std::string(l.type_name()) : l.name + "  (" + l.type_name() + ")";
      const std::string why = which == "Mask" ? std::string() : texture_layer_no_effect(l);  // (a mask effect always shapes the mask)
      if (!why.empty()) {  // (round 332: a layer that changes nothing says why, at the row's end)
        const int ww = u.font.text_width(why) + u.px(8);
        u.label({tr.right() - ww, h.y, ww, h.h}, why, u.theme.warning);
        tr.w -= ww;
      }
      const bool upto = !nested && ed.texture_upto_.first == path && ed.texture_upto_.second == i;
      if (upto) u.canvas.rect_outline(h, u.theme.accent);
      u.label(tr, title, l.enabled ? u.theme.text_bright : u.theme.text_dim);
      if (!nested && u.hovered(tr) && u.in.pressed[0] && u.in.alt()) {  // (round 332: Alt+click - the preview up to this layer, Substance's solo)
        ed.texture_upto_ = upto ? std::make_pair(std::string(), -1) : std::make_pair(path, i);
        u.consume_click();
      }
      if (u.hovered(tr) && u.in.pressed[0]) l.ui_expanded = !l.ui_expanded;
      if (!path.empty() && !nested) ed.stack_drag_item("layers:" + path, i, tr, h, &l.ui_expanded);  // (an unsaved texture can't move)
      if (u.record_buttons) u.button_rects[key + "layer_head" + std::to_string(i)] = tr;  // (tests)
      if (info) u.tooltip(texture_layer_group(info->name) + " > " + info->name + "\n" + info->help + (nested ? "" : "\nAlt+click: the preview shows the stack up to this layer."));
      const int bs = h.h - u.px(4);
      Recti mr{h.right() - u.px(2) - bs, h.y + u.px(2), bs, bs};
      ui::Id mid = u.id("layer_menu");
      ed.texture_ui_rects_[key + "layer" + std::to_string(i)] = mr;
      if (u.icon_button(mr, Icon::Menu, false, nested ? "Move, reset or remove this effect" : "Move, reset or remove this layer")) u.open_popup(mid, mr);
      Editor *edp = &ed;
      const bool is_group = std::string(l.type_name()) == "Group";
      const ProceduralTexturePtr owner = path.empty() ? nullptr : texture_asset(path);
      const bool on_surface = owner && owner->surface;
      u.popup(mid, u.px(200), [edp, path, i, n, outer, which, is_group, on_surface] {
        auto &uu = edp->ui_;
        if (uu.menu_item("Move Up", nullptr, false, i > 0)) edp->texture_stack_op(path, "move", i, i - 1, "", outer, which);
        if (uu.menu_item("Move Down", nullptr, false, i + 1 < n)) edp->texture_stack_op(path, "move", i, i + 1, "", outer, which);
        if (uu.menu_item("Reset")) edp->texture_stack_op(path, "reset", i, 0, "", outer, which);
        if (outer < 0) {  // (round 332: Alt+click's preview up to this layer, for a pen)
          const bool shown = edp->texture_upto_.first == path && edp->texture_upto_.second == i;
          if (uu.menu_item(shown ? "Preview All Layers" : "Preview Up to Here")) edp->texture_upto_ = shown ? std::make_pair(std::string(), -1) : std::make_pair(path, i);
        }
        uu.menu_separator();
        if (uu.menu_item(which == "Mask" ? "Remove Effect" : "Remove Layer")) edp->texture_stack_op(path, "remove", i, 0, "", outer, which);
        if (outer >= 0) return;  // (task 0273: what follows is for a top-level layer)
        uu.menu_separator();
        if (on_surface)  // (the presets read the surface's mesh maps: flat grey anywhere else)
          uu.submenu("Mask Preset", uu.px(200), [edp, path, i] {
            for (const std::string &p : surface_mask_presets())
              if (edp->ui_.menu_item(p)) edp->texture_layer_op(path, "preset", i, p);
          });
        if (uu.menu_item("Clear Mask")) edp->texture_layer_op(path, "clearmask", i, "");
        if (uu.menu_item("Group with the Layer Below", nullptr, false, i + 1 < n)) edp->texture_layer_op(path, "group", i, "");
        if (uu.menu_item("Save as Smart Material...", nullptr, false, is_group)) edp->texture_layer_op(path, "smat", i, "");
        if (on_surface)  // (round 392: Substance's ID mask - one material slot's faces; last, so the pointer's way to Mask Preset's list crosses no other submenu)
          uu.submenu("Material ID Mask", uu.px(200), [edp, path, i] {
            GameObject *g = edp->active_object();
            const ProceduralTexturePtr own = g ? edp->surface_of(g, nullptr) : nullptr;
            const MeshRenderer *mr = own && own->asset_path == path ? g->get<MeshRenderer>() : nullptr;  // (review 392: the surface's own object's slots)
            if (!mr) edp->ui_.menu_item("Select the surface's object first", nullptr, false, false);
            const size_t slots = mr ? std::min<size_t>(mr->materials.size(), 256) : 0;  // (the ID map holds 256)
            for (size_t k = 0; k < slots; k++) {
              const std::string label = strprintf("Slot %zu: %s", k, mr->materials[k] ? mr->materials[k]->name.c_str() : "(none)");
              if (edp->ui_.menu_item(label)) edp->texture_layer_op(path, "matid", i, std::to_string(k));
            }
          });
      });
      if (l.ui_expanded) {
        lay.indent += u.px(10);
        record_prefix = outer_prefix + item_prefix + std::to_string(i) + " ";
        layer_depth++;
        layer_outer = i;
        const FieldDefaults *outer_defaults = defaults;
        defaults = &layer_defaults(l.type_name(), which == "Mask");
        l.reflect_common(*this, false);
        l.reflect(*this);
        l.reflect_mapping(*this);
        defaults = outer_defaults;
        layer_depth--;
        layer_outer = outer;
        record_prefix = outer_prefix;
        lay.indent -= u.px(10);
      }
      u.pop_id();
    }
    if (!nested) {
      int from = 0, to = 0;
      if (ed.stack_drag_end("layers:" + path, from, to)) ed.texture_stack_op(path, "move", from, to);
    }
    lay.space(u.px(4));
    Recti ar = lay.row(u.row_h() + u.px(4));
    Recti ab{ar.x + u.px(4), ar.y, std::min(ar.w - u.px(8), u.px(200)), ar.h};
    ui::Id add = u.id(!nested ? "add_layer" : which == "Mask" ? "add_effect" : "add_child");
    ed.texture_ui_rects_[key + "add_layer"] = ab;
    const char *add_label = !nested ? "Add Layer" : which == "Mask" ? "Add Effect" : "Add to Group";
    if (u.button(ab, add_label, false, Icon::Plus)) {
      ed.add_layer_search_.clear();
      u.open_popup(add, ab);
    }
    u.tooltip(!nested ? "Add a generator (a pattern) or a filter (changes what is below) to the top of the stack."
                      : which == "Mask" ? "Add an effect to this layer's mask: a generator's values, a Mesh Map through levels, Levels, Blur, an Anchor to another layer's mask."
                                        : "Add a layer inside the group.");
    Editor *edp = &ed;
    u.popup(add, u.px(240), [edp, path, outer, which] {  // (round 332: a search, and Blender's node groups)
      auto &uu = edp->ui_;
      const Recti sr = uu.popup_row(uu.row_h() + uu.px(6));
      const ui::Id sid = uu.id("add_layer_search");
      if (!uu.editing(sid) && edp->add_layer_search_.empty()) uu.begin_edit(sid, "", false);
      uu.text_field(sid, sr.shrink(uu.px(3)), edp->add_layer_search_, nullptr, "Search layers");
      if (uu.in.key_pressed[platform::KEY_ESCAPE]) {  // (the search keeps the focus: Esc is the menu's to close, as the Wheel picker's)
        uu.in.key_pressed[platform::KEY_ESCAPE] = false;
        uu.stop_editing();
        return uu.close_popups();
      }
      const std::string f = to_lower(edp->add_layer_search_);
      const bool enter = uu.in.key_pressed[platform::KEY_ENTER] && !f.empty();
      int shown = 0;
      for (const std::string &group : texture_layer_groups()) {
        bool labelled = false;
        for (const TextureLayerInfo &li : texture_layer_infos()) {
          if (texture_layer_group(li.name) != group) continue;
          if (!f.empty() && to_lower(li.name).find(f) == std::string::npos && to_lower(group).find(f) == std::string::npos) continue;
          if (!labelled) uu.menu_label(group), labelled = true;
          const bool first_by_enter = ++shown == 1 && enter;  // (Enter: the first match)
          if (first_by_enter) uu.in.key_pressed[platform::KEY_ENTER] = false;
          if (uu.menu_item(li.name) || first_by_enter) {
            uu.stop_editing();  // (the search is done with: the next click is the user's, not the field's end)
            edp->texture_stack_op(path, "add", 0, 0, li.name, outer, which);
            if (first_by_enter) return uu.close_popups();
          }
          uu.tooltip(li.help);
        }
      }
      if (!shown) uu.menu_label("No layer matches");
    });
  }
  void filter_effects(const char *, FilterEffectList &effects) override {
    GameObject *g = ed.active_object();
    if (!g) return;
    last_skipped = false;
    const int keep_limit = limit;  // (the filter stack is one field: its effects' own fields are never cut)
    limit = -1;
    filter_effects_rows(g, effects);
    limit = keep_limit;
  }
  void filter_effects_rows(GameObject *g, FilterEffectList &effects) {
    const uint64_t gid = g->id;
    const int n = (int)effects.size();
    if (effects.empty()) {
      Recti er = lay.row();
      u.label({er.x + u.px(8), er.y, er.w - u.px(16), er.h}, "No filters. Add Filter to start a stack.", u.theme.text_dim);
    }
    for (int i = 0; i < n; i++) {
      FilterEffect &e = *effects[(size_t)i];
      u.push_id((uint64_t)i + 7000);
      lay.space(u.px(2));
      Recti h = lay.row(u.row_h() + u.px(4));
      h.x += u.px(4);
      h.w -= u.px(8);
      u.canvas.fill_round_rect(h, u.px(3), u.theme.header);
      const int a = u.font.line_height() - u.px(4);
      Recti fr{h.x, h.y, a + u.px(6), h.h};
      if (u.hovered(fr) && u.in.pressed[0]) e.ui_expanded = !e.ui_expanded;
      u.draw_icon(e.ui_expanded ? Icon::ArrowDown : Icon::ArrowRight, {h.x + u.px(2), h.y + (h.h - a) / 2, a, a}, u.theme.text);
      if (u.checkbox({fr.right(), h.y, a + u.px(4), h.h}, e.enabled)) {
        record(FieldEdit::Bool, ("E" + std::to_string(i) + " Enabled").c_str()).b_new = e.enabled;
        changed = true;
      }
      const FilterEffectInfo *info = find_filter_effect_info(e.type_name());
      Recti tr{fr.right() + a + u.px(8), h.y, h.w - (fr.right() - h.x) - a - u.px(36), h.h};
      u.label(tr, e.type_name(), e.enabled ? u.theme.text_bright : u.theme.text_dim);
      if (u.hovered(tr) && u.in.pressed[0]) e.ui_expanded = !e.ui_expanded;
      ed.stack_drag_item("filters:" + std::to_string(gid), i, tr, h, &e.ui_expanded);
      if (u.record_buttons) u.button_rects["filter_head" + std::to_string(i)] = tr;  // (tests)
      if (info) u.tooltip(info->category + " > " + info->name + "\n" + info->help);
      const int bs = h.h - u.px(4);
      Recti mr{h.right() - u.px(2) - bs, h.y + u.px(2), bs, bs};
      ui::Id mid = u.id("filter_menu");
      ed.inspector_menu_rects_["filter" + std::to_string(i)] = mr;
      if (u.icon_button(mr, Icon::Menu, false, "Move, reset or remove this filter")) u.open_popup(mid, mr);
      Editor *edp = &ed;
      u.popup(mid, u.px(200), [edp, gid, i, n] {
        auto &uu = edp->ui_;
        if (uu.menu_item("Move Up", nullptr, false, i > 0)) edp->filter_stack_op(gid, "move", i, i - 1);
        if (uu.menu_item("Move Down", nullptr, false, i + 1 < n)) edp->filter_stack_op(gid, "move", i, i + 1);
        if (uu.menu_item("Reset")) edp->filter_stack_op(gid, "reset", i);
        uu.menu_separator();
        if (uu.menu_item("Remove Filter")) edp->filter_stack_op(gid, "remove", i);
      });
      if (e.ui_expanded) {
        lay.indent += u.px(10);
        record_prefix = "E" + std::to_string(i) + " ";  // shown as "Width", applied to other cameras as "E0 Width"
        e.reflect(*this);
        record_prefix.clear();
        lay.indent -= u.px(10);
      }
      u.pop_id();
    }
    int from = 0, to = 0;
    if (ed.stack_drag_end("filters:" + std::to_string(gid), from, to)) ed.filter_stack_op(gid, "move", from, to);
    /* Add Filter, by category. */
    lay.space(u.px(4));
    Recti ar = lay.row(u.row_h() + u.px(4));
    Recti ab{ar.x + u.px(4), ar.y, std::min(ar.w - u.px(8), u.px(200)), ar.h};
    ui::Id add = u.id("add_filter");
    ed.inspector_menu_rects_["add_filter"] = ab;
    if (u.button(ab, "Add Filter", false, Icon::Plus)) u.open_popup(add, ab);
    u.tooltip("Add an effect to this camera's stack (Unity: Add Effect in a post-processing profile).");
    Editor *edp = &ed;
    std::vector<uint64_t> targets{gid};
    for (GameObject *o : ed.selected_objects(false))
      if (o->id != gid && o->get<CameraFilters>()) targets.push_back(o->id);
    u.popup(add, u.px(240), [edp, targets] {
      auto &uu = edp->ui_;
      std::string category;
      for (const FilterEffectInfo &fi : filter_effect_infos()) {
        if (fi.category != category) {
          category = fi.category;
          uu.menu_label(category);
        }
        if (uu.menu_item(fi.name))
          for (uint64_t id : targets) edp->filter_stack_op(id, "add", 0, 0, fi.name);
        uu.tooltip(fi.help);
      }
      uu.menu_label("Looks");
      for (const std::string &look : filter_looks()) {
        if (uu.menu_item(look))
          for (uint64_t id : targets) edp->filter_stack_op(id, "look", 0, 0, look);
        uu.tooltip(look == "Anime" ? "One effect: ink lines, a little more saturation and contrast, a soft bloom."
                                   : "One effect: greys, halftone dots, ink lines and paper - a printed manga page.");
      }
    });
  }
};

/* Task 0235: the components' fold state as one switch. A component's key is its type name and index (the section's). */
bool Editor::inspector_any_open(GameObject *g) const {
  if (!g) return false;
  for (size_t ci = 0; ci < g->components.size(); ci++) {
    const Component *c = g->components[ci].get();
    if (c->is_modifier()) continue;
    auto it = foldouts_.find(std::string(c->type_name()) + std::to_string(ci));
    if (it == foldouts_.end() || it->second) return true;
  }
  auto mods = foldouts_.find("ModifierStack");
  return mods == foldouts_.end() ? false : mods->second;
}

/* Round 546 (ADR 0150): what a door's or window's modifiers do, under its Modifiers section - its Array and Mirror repeat the whole
 * opening, the rest reshape its hole; Width, Head and Sill stay one opening's size; repeats run after the others whatever their order;
 * and why its copies were refused, when they were. */
/* `adjust`: Adjust Last Operation's shortcut as the keymap has it (F9; Ctrl+F9 in Maya's preset), empty when unbound. */
static bool room_has_fittings(const GameObject &root) {
  for (auto *child : root.children) {
    if (child->get<Blockout>()) continue;
    const auto *piece = child->get<BlockoutPiece>();
    if ((piece && piece->is_styled_opening()) || room_has_fittings(*child)) return true;
  }
  return false;
}

static void draw_opening_modifier_rows(ui::Context &u, ui::Layout &lay, const GameObject &g, const std::string &adjust) {
  auto row = [&](const std::string &text, bool warn, const std::string &tip) {
    Recti nr = lay.row();
    u.label({nr.x + u.px(8), nr.y, nr.w - u.px(16), nr.h}, text, warn ? u.theme.warning : u.theme.text_dim);
    u.tooltip(tip);
  };
  std::string why;
  const size_t copies = blockout_opening_placements(g, &why).size();
  bool repeats = false, repeat_above = false;
  for (const auto &c : g.components) {
    if (!c->is_modifier() || !c->enabled) continue;
    if (blockout_opening_repeat(*c)) repeats = true;
    else if (repeats && blockout_piece_modifier_refusal(c->type_name()).empty()) repeat_above = true;  // (a reshaping modifier below a repeat: it still runs first)
  }

  row(copies > 1 ? strprintf("Array and Mirror repeat the whole opening: %zu copies. The others reshape its hole.", copies)
                 : std::string("Array and Mirror repeat the whole opening; the others reshape its hole."),
      false,
      "Each copy is the whole door or window - its hole, frame, glass, sill board and a door's leaf - placed in the opening's own axes "
      "(an Array steps along them in multiples of its size, a Mirror mirrors across its middle). Bevel and the others reshape the hole only; "
      "the frame, glass and leaf take modifiers of their own.");
  row("Width, Head and Sill are one opening's size, before its modifiers.", false,
      adjust.empty() ? std::string("Its handles set the first opening's size; the copies follow it.")
                     : "Its handles and " + adjust + " set the first opening's size; the copies follow it.");
  if (repeat_above) row("Array and Mirror run after the others, whatever their order here.", true, "The hole is reshaped first, then repeated.");
  if (!why.empty()) row("Its copies: " + why + ".", true, "The Blockout's status says the same.");
}

void Editor::inspector_fold_all(GameObject *g, bool open) {
  if (!g) return;
  for (size_t ci = 0; ci < g->components.size(); ci++) {
    const Component *c = g->components[ci].get();
    if (!c->is_modifier()) foldouts_[std::string(c->type_name()) + std::to_string(ci)] = open;
  }
  foldouts_["ModifierStack"] = open;
  save_prefs();
  ui_.redraw = true;
}

// Same prerequisites in the popup and at the later component copy. A
// Blockout operand can own a modifier stack without owning a MeshFilter.
static std::string modifier_copy_refusal(GameObject &target, const char *type) {
  return artist126::components::check_choice(target, type, false).reason;
}

// A piece contributes to the evaluated mesh of its nearest owning Blockout.
// Ordinary meshes only participate when the user explicitly selected them.
struct BlockoutColliderSelection {
  std::vector<uint64_t> roots, meshes;
  bool redirected = false;
};

static BlockoutColliderSelection blockout_collider_selection(const std::vector<GameObject *> &selected) {
  BlockoutColliderSelection result;
  if (std::none_of(selected.begin(), selected.end(), [](const GameObject *g) {
        return g->get<BlockoutPiece>() || (g->components.empty() && !g->children.empty());
      })) return result;

  std::unordered_set<uint64_t> seen, visited;
  auto add_root = [&](GameObject *root, bool indirect) {
    if (!root || !root->active_in_hierarchy()) return;
    const auto *blockout = root->get<Blockout>();
    const auto *renderer = root->mesh_renderer();
    if (!blockout || !blockout->enabled || !root->mesh_filter() || (renderer && !renderer->enabled)) return;
    result.redirected |= indirect;
    if (seen.insert(root->id).second) result.roots.push_back(root->id);
  };
  std::vector<GameObject *> pending;
  for (auto *target : selected) {
    if (target->mesh_filter() && !target->get<Blockout>() && !target->get<BlockoutPiece>()) {
      if (!blockout_uses_as_piece(*target)) result.meshes.push_back(target->id);
      continue;
    }
    if (!target->active_in_hierarchy()) continue;
    pending.push_back(target);
    while (!pending.empty()) {
      auto *g = pending.back();
      pending.pop_back();
      if (!g->active) continue;
      if (g->get<Blockout>()) add_root(g, g != target);
      else if (auto *piece = g->get<BlockoutPiece>()) {
        if (piece->enabled) add_root(blockout_of_piece(*g), true);
      }
      else if (g->components.empty() && visited.insert(g->id).second) {
        // Empty hierarchy folders can nest. Stop at an actual result, mesh,
        // piece or other component rather than gathering its children.
        pending.insert(pending.end(), g->children.rbegin(), g->children.rend());
      }
    }
  }
  return result;
}

void Editor::draw_inspector(const Recti &r) {
  auto &u = ui_;
  inspector_menu_rects_.clear();
  /* A menu choice not applied by the next frame (nothing selected, a folded section, an undo in
   * between) is dropped rather than kept for later. */
  if (inspector_action_.obj && u.frame_number() > inspector_action_.frame + 2) inspector_action_ = {};
  expire_field_reset();
  if (volumes_.open) return vg124::draw_editor(*this, u, r);
  GameObject *g = inspector_object();
  if (!g) {
    /* Project file selected? Show file info, like Unity's asset inspector. */
    if (!project_selected_.empty()) {
      ui::Layout lay{r.shrink(u.px(8)), r.y + u.px(8)};
      lay.row_h = u.row_h();
      u.label(lay.row(), fs::filename(project_selected_), u.theme.text_bright);
      std::string ext = fs::extension(project_selected_);
      u.label(lay.row(), "Type: " + (ext.empty() ? std::string("folder") : ext), u.theme.text_dim);
      u.label(lay.row(), project_selected_, u.theme.text_dim);
      if (ext == ".mat") {
        /* Unity's material asset inspector: edit the shared material itself. */
        if (MaterialPtr m = material_asset(make_asset_relative(project_selected_))) {
          lay.space(u.px(6));
          u.label(lay.row(), "Material asset - drag it from the Project window onto an object, a face or a slot", u.theme.accent);
          ui::Id sid = u.id("mat_asset_scroll");
          static int content_h = 0;
          Recti area{r.x, lay.y, r.w, r.bottom() - lay.y};
          const int off = u.begin_scroll(sid, area, content_h);
          ui::Layout ml{{r.x + u.px(6), area.y, r.w - u.px(18), area.h}, area.y + u.px(4) - off};
          ml.row_h = u.row_h();
          /* Several .mat files selected (task 0147): the edit reaches each of them that shows the field. */
          std::vector<MaterialPtr> others;
          for (const std::string &p : project_multi_.items)
            if (fs::extension(p) == ".mat")
              if (MaterialPtr om = material_asset(make_asset_relative(p)); om && std::find(others.begin(), others.end(), om) == others.end()) others.push_back(om);
          u.push_id((uint64_t)(uintptr_t)m.get());
          draw_material_fields(ml, m, others.size() > 1 ? &others : nullptr);
          u.pop_id();
          content_h = ml.y + off - area.y + u.px(20);
          u.end_scroll();
          return;
        }
      }
      if (u.button(lay.row(u.row_h() + u.px(4)), "Open with System Viewer")) fs::open_external(project_selected_);
      return;
    }
    u.label({r.x, r.y + u.px(20), r.w, u.row_h()}, "Select a GameObject to inspect it.", u.theme.text_dim, ui::Align::Center);
    u.label({r.x, r.y + u.px(20) + u.row_h(), r.w, u.row_h()}, "(Blender: the Properties editor)", u.theme.text_dim, ui::Align::Center);
    return;
  }
  ui::Id sid = u.id("insp_scroll");
  int &last_content_h = inspector_content_h_;  // (per window: task 0232)
  int off = u.begin_scroll(sid, r, last_content_h);
  ui::Layout lay{{r.x + u.px(6), r.y, r.w - u.px(18), r.h}, r.y + u.px(6) - off};
  lay.row_h = u.row_h();
  u.push_id(g->id);

  /* Header: active toggle + name (Unity) */
  Recti hr = lay.row(u.row_h() + u.px(6));
  int ic = u.row_h();
  u.draw_icon(object_icon(*g), {hr.x, hr.y + u.px(3), ic, ic}, u.theme.text);
  bool active = g->active;
  if (u.checkbox({hr.x + ic + u.px(6), hr.y, ic, hr.h}, active)) {
    g->active = active;
    mark_changed("Toggle Active");
  }
  u.tooltip("Active: inactive objects are not drawn or updated.\nBlender: Disable in Viewports (monitor icon).");
  /* The pin (task 0232; Unity's lock): this Inspector keeps showing one object while the selection moves on - a
   * second Inspector on a drawing tablet shows the one being worked on. */
  const int pin_w = u.px(60), fold_w = u.px(64);
  /* Round 509: the name keeps at least 90 px; when Pin and Fold would leave it less they go on a row of their own under it
   * (at 1024x640 they sat on the name field). */
  const int name_x = hr.x + ic * 2 + u.px(12);
  const bool buttons_below = hr.right() - name_x - pin_w - fold_w - u.px(12) < u.px(90);
  /* (The name is drawn first, so the keyboard reaches it before the buttons whichever row they are on.) */
  std::string name = g->name;
  bool committed = false;
  const int name_w = buttons_below ? hr.right() - name_x : hr.right() - name_x - pin_w - fold_w - u.px(12);
  if (u.text_field(u.id("name"), {name_x, hr.y + u.px(2), name_w, hr.h - u.px(4)}, name, &committed)) {
    g->name = name;
    if (committed) mark_changed("Rename");
  }
  const Recti bar = buttons_below ? lay.row(u.row_h() + u.px(6)) : hr;
  const Recti pb{bar.right() - pin_w, bar.y + u.px(2), pin_w, bar.h - u.px(4)};
  if (u.button(pb, inspector_lock_ ? "Pinned" : "Pin", inspector_lock_ != 0)) inspector_lock_ = inspector_lock_ ? 0 : g->id;
  u.tooltip(inspector_lock_ ? "Pinned: this Inspector keeps this object while the selection changes. Click to follow the selection again."
                            : "Pin this Inspector to the object shown (a second Inspector can then follow the selection).");
  /* Task 0235: every component folded to its header line, or opened, with one button; the folds are kept. */
  const bool any_open = inspector_any_open(g);
  if (artist126::ui126::draw_accessible_control(u, {pb.x - fold_w - u.px(4), pb.y, fold_w, pb.h},
       {"inspector.fold", any_open ? "Fold" : "Unfold", "Fold or expand all components except Transform. Blendity remembers the folds."}))
    inspector_fold_all(g, !any_open);
  const ui::Id query_id = u.id("find_properties");
  if (ui_.inspector_find) {
    Recti search = lay.row();
    const int close = u.font.text_width("Clear") + u.px(16);
    const Recti input{search.x, search.y, std::max(1, search.w - close - u.px(4)), search.h};
    if (u.record_buttons) u.button_rects["inspector:search"] = input;
    u.text_field(query_id, input, ui_.inspector_query, nullptr, "Find properties");
    u.tooltip("Filter Transform and component properties by name. Clear restores your sections.");
    const Recti clear{search.right() - close, search.y, close, search.h};
    if (u.record_buttons) u.button_rects["inspector:clear"] = clear;
    if (u.button(clear, "Clear")) {
      ui_.inspector_find = false;
      ui_.inspector_query.clear();
      u.scroll_to(sid, 0);
    }
  }
  const std::string query = to_lower(ui_.inspector_query);
  u.inspector_filter.begin(query);
  const bool searching = !query.empty();
  bool any_match = false;
  /* Unity-style multi-object editing: every selected object, in selection order. */
  std::vector<GameObject *> multi;
  for (uint64_t id : selection_)
    if (GameObject *o = scene_->find(id)) multi.push_back(o);
  if (inspector_lock_ || g != active_object()) multi = {g};  // (pinned: this Inspector edits its object, not the selection; task 0232)
  if (multi.size() > 1) {
    u.label(lay.row(), strprintf("%zu objects selected: edits apply to all of them", multi.size()), u.theme.text_dim);
    u.tooltip("Type +=1, -=1, *=2 or /=2 to change each object relative to its own value,\n"
              "L(0,10) to spread values evenly across the selection, R(0,1) for random values.\n"
              "Any expression works: 2*pi, sqrt(2), max(1,2).");
  }
  lay.space(u.px(4));


  auto section = [&](const std::string &title, const std::string &key, bool *enabled, Icon icon, const std::string &tip,
                     std::function<void()> menu) {
    Recti h = lay.row(u.row_h() + u.px(4));
    u.canvas.fill_rect({r.x, h.y, r.w, h.h}, u.theme.header);
    u.canvas.hline(r.x, r.right(), h.y, u.theme.border);
    bool &open = foldouts_.emplace(key, true).first->second;
    int a = u.font.line_height() - u.px(4);
    Recti fr{h.x, h.y, a + u.px(4), h.h};
    if (u.hovered(fr) && u.in.pressed[0]) open = !open;
    u.draw_icon(open ? Icon::ArrowDown : Icon::ArrowRight, {h.x, h.y + (h.h - a) / 2, a, a}, u.theme.text);
    int x = h.x + a + u.px(6);
    u.draw_icon(icon, {x, h.y + (h.h - a) / 2, a, a}, u.theme.text);
    x += a + u.px(6);
    if (enabled) {
      if (u.checkbox({x, h.y, a + u.px(2), h.h}, *enabled)) mark_changed("Toggle Component");
      x += a + u.px(8);
    }
    Recti tr{x, h.y, h.right() - x - u.row_h() - u.px(4), h.h};
    u.label(tr, title, u.theme.text_bright);
    if (u.hovered(tr) && u.in.pressed[0]) open = !open;
    u.tooltip(tip);
    if (menu) {
      Recti kr{h.right() - u.row_h() - u.px(2), h.y + u.px(2), u.row_h(), h.h - u.px(4)};  // (round 509: a row wide, not 18 px)
      ui::Id mid = u.id(key + "_menu");
      inspector_menu_rects_[key] = kr;
      if (u.icon_button(kr, Icon::Menu, false, "Component menu")) u.open_popup(mid, kr);
      u.popup(mid, u.px(200), menu);
    }
    return open;
  };

  /* Transform (always first, like Unity) */
  const bool match_transform = std::string("transform").find(query) != std::string::npos;
  auto matches = [&](const char *name) { return match_transform || u.inspector_filter.matches(name, u.panel_visits); };
  if ((searching && (matches("Position") || matches("Rotation") || matches("Scale"))) ||
      (!searching && section("Transform", "Transform", nullptr, Icon::Move,
              "Position / Rotation / Scale relative to the parent.\nBlender: Object Properties > Transform (Location, Rotation, Scale).\nTheory: FoCG ch. 7, GEA Vol. I ch. 5.3.",
              [this, gid = g->id, query_id, sid] {
                if (ui_.menu_item("Reset"))
                  if (GameObject *o = scene_->find(gid)) {  // by id: the object may be gone by the end of the frame
                    o->set_local(Transform());
                    mark_changed("Reset Transform");
                  }
                if (ui_.menu_item("Find Properties")) {
                  ui_.inspector_find = true;
                  ui_.scroll_to(sid, 0);
                  ui_.begin_edit(query_id, ui_.inspector_query, true);
                  ui_.redraw = true;
                }
              }))) {
    if (searching) u.label(lay.row(), "Transform", u.theme.text_bright);
    any_match = true;
    InspectorReflector ir(*this, u, lay);
    ir.multiple_objects = multi.size() > 1;
    static const std::unordered_map<std::string, Vec3> defaults{
        {"Position", Transform{}.position}, {"Rotation", Transform{}.euler_hint}, {"Scale", Transform{}.scale}};
    auto edit = [&](const char *name, const char *key, Vec3 value, float speed, ui::NumberUnit unit, const char *tip) {
      if (!matches(name)) return;
      Recti row = lay.row();
      const auto cells = ir.vec3_rect(row, name);
      const Recti label = cells.title;
      u.label(label, name);
      if (u.record_buttons) u.button_rects[std::string("transform:") + name] = cells.bounds();
      FieldEdit fe;
      fe.kind = FieldEdit::Vec;
      fe.name = name;
      fe.unit = unit;
      fe.v_old = value;
      u.defer_scrubs = true;  // (0851: a preview must not dirty the scene, clear Redo or key animation)
      bool changed = u.vec3_field(u.id(key), cells.fields, value, speed, unit, cells.first);
      u.defer_scrubs = false;
      u.tooltip(tip);
      const bool typed = u.number_committed(u.id(key), &fe.expr, &fe.component);
      fe.all_axes = ir.field_menu(name, label, &defaults, value, 3);
      if (!changed && !fe.all_axes && !(typed && ir.multiple_objects)) return;
      fe.v_new = value;
      bool applied = false;
      auto apply = [&](GameObject *obj, int index) {
        const auto &local = obj->local();
        const Vec3 old = unit == ui::NumberUnit::Metres ? local.position :
                         unit == ui::NumberUnit::Degrees ? local.euler_hint : local.scale;
        Vec3 next = old;
        ApplyEditReflector replay(fe, index, (int)multi.size(), false);
        replay.field(name, next);
        if (old == next) return;
        if (unit == ui::NumberUnit::Metres) obj->set_local_position(next);
        else if (unit == ui::NumberUnit::Degrees) obj->set_local_euler(next);
        else obj->set_local_scale(next);
        applied = true;
      };
      if (ir.multiple_objects) {
        for (size_t i = 0; i < multi.size(); ++i) apply(multi[i], (int)i);
      } else {
        fe.expr.clear();  // the widget already evaluated the single value, including R()
        apply(g, 0);
      }
      if (applied) mark_changed(ir.multiple_objects ? "Transform (multiple objects)" : "Transform");
    };
    edit("Position", "pos", g->local().position, 0.05f, ui::NumberUnit::Metres,
         "Local position in metres. Try +=25cm, 1ft + 2in or 5mm. Alt drags finely, Shift faster.");
    edit("Rotation", "rot", g->local().euler_hint, 0.5f, ui::NumberUnit::Degrees,
         "Euler angles in degrees, applied Z, X, then Y. Try 90deg or 1.57rad.");
    edit("Scale", "scl", g->local().scale, 0.01f, ui::NumberUnit::Scalar,
         "Local scale. Right-click a property name to reset it. Escape cancels a numeric edit.");
    /* Set Origin (Blender: Object > Set Origin): pick where the pivot goes. */
    if (!searching && g->get<MeshFilter>()) {
      Recti row;
      row = lay.row(u.row_h() + u.px(2));
      Recti fr = ir.field_rect(row);
      int bw = u.font.text_width("Apply") + u.px(16);
      /* Round 509: the dropdown and Apply share the field's column; where that leaves the dropdown no width (Tablet Mode's
       * narrow Inspector), the column starts right after the word "Origin". */
      const int lw = fr.w - bw - u.px(4) < u.px(48) ? std::min(fr.x - row.x, u.font.text_width("Origin") + u.px(12)) : fr.x - row.x;
      fr = {row.x + lw, fr.y, fr.right() - row.x - lw, fr.h};
      u.label({row.x + u.px(4), row.y, lw - u.px(8), row.h}, "Origin");
      u.combo(u.id("origin_mode"), {fr.x, fr.y, fr.w - bw - u.px(4), fr.h}, origin_mode_, kOriginModes, kOriginModeCount);
      origin_hover_ = u.hovered(row) || u.popup_open(u.id("origin_mode"));
      u.tooltip("Where the object's origin (pivot) goes. The mesh moves the other way, so nothing\n"
                "moves on screen. Volume uses the enclosed volume's centre of mass (surface for open meshes).\n"
                "Blender: Object > Set Origin. Unity: ProBuilder's Center Pivot.");
      if (u.button({fr.right() - bw, fr.y, bw, fr.h}, "Apply")) set_origin(origin_mode_, origin_target_);
      if (!edit_mode_) {
        row = lay.row(u.row_h() + u.px(2));
        /* Round 509: the whole row (the field's column left it 22 px at 1.5x in the narrowest Inspector). */
        const Recti handles{row.x + u.px(4), row.y, row.w - u.px(8), row.h};
        const char *caption = origin_edit_ ? "Done Editing Origin (Esc)" : "Edit Origin with Handles...";
        if (u.font.text_width(caption) + 2 * u.px(4) > handles.w) caption = origin_edit_ ? "Done (Esc)" : "Edit Origin";
        if (u.button(handles, caption, origin_edit_, Icon::Move)) origin_edit_ = !origin_edit_;
        u.tooltip("Move or rotate only the origin with the gizmo (the mesh stays put), or click a vertex,\n"
                  "an edge (its midpoint) or a face (its centre) in the Scene view to snap the origin there.\n"
                  "Blender: Options > Affect Only > Origins.");
      }
      else {
        row = lay.row(u.row_h() + u.px(2));
        if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, "Origin to Selected Elements", false, Icon::Vertex)) set_origin(6);
        u.tooltip("The origin moves to the centre of the selected vertices, edges or faces.\n"
                  "Blender: Shift+S > Cursor to Selected, then Set Origin > Origin to 3D Cursor.");
      }
      if (origin_mode_ == 5) {
        row = lay.row();
        const auto cells = ir.vec3_rect(row, "  Point (world)");
        u.label(cells.title, "  Point (world)");
        u.vec3_field(u.id("origin_pt"), cells.fields, origin_target_, 0.05f, ui::NumberUnit::Scalar, cells.first);
        origin_hover_ = origin_hover_ || u.hovered(row);
        u.tooltip("The world position the origin moves to. Expressions work, e.g. \"+=1\".");
      }
    }
  }

  /* Components. A menu choice made last frame (see InspectorAction) is applied first. */
  int remove_idx = -1, move_up = -1, reset_idx = -1;
  if (inspector_action_.obj && inspector_action_.obj != g->id) inspector_action_ = {};  // chosen on another object
  if (inspector_action_.obj == g->id && inspector_action_.act >= kCompRemove) {
    for (size_t ci = 0; ci < g->components.size(); ci++)
      if (g->components[ci].get() == inspector_action_.comp) {
        const auto *compound = dynamic_cast<CompoundColliderComponent *>(g->components[ci].get());
        if (compound && compound->managed_trigger && inspector_action_.act != kCompMoveUp) break;
        if (inspector_action_.act == kCompRemove) remove_idx = (int)ci;
        if (inspector_action_.act == kCompMoveUp) move_up = (int)ci;
        if (inspector_action_.act == kCompReset) reset_idx = (int)ci;
      }
    inspector_action_ = {};
  }
  if (reset_idx >= 0)
    if (auto fresh = create_component(g->components[reset_idx]->type_name())) {
      fresh->owner = g;
      if (auto *mf = dynamic_cast<MeshFilter *>(g->components[reset_idx].get())) static_cast<MeshFilter *>(fresh.get())->mesh = mf->mesh;
      g->components[reset_idx] = std::move(fresh);
      mark_changed("Reset Component");
    }
  if (remove_idx >= 0 && !std::strcmp(g->components[remove_idx]->type_name(), IKConstraint::kName)) {
    remove_ik(g);  // (its target and pole go with it, task 0067)
    remove_idx = -1;
  }
  if (remove_idx >= 0) {
    g->components.erase(g->components.begin() + remove_idx);
    mark_changed("Remove Component");
    remove_idx = -1;
  }
  if (move_up > 0) {
    std::swap(g->components[move_up], g->components[move_up - 1]);
    mark_changed("Reorder Components");
    move_up = -1;
  }
  decal_inspector(*g, lay);
  if (blockout_partition_group(*g)) draw_blockout_pair(*g, lay);
  for (size_t ci = 0; ci < g->components.size(); ci++) {
    Component *c = g->components[ci].get();
    if (dynamic_cast<seam::Protection *>(c)) continue;  // drawn with the paired mesh
    if (dynamic_cast<edge_path::Link *>(c)) continue;  // shown above curve points
    if (dynamic_cast<reference_apply::Marker *>(c)) continue;
    if (c->is_modifier()) continue;  // drawn together in the Modifiers stack below
    const ComponentInfo *info = find_component_info(c->type_name());
    std::string tip = info ? info->help + "\nBlender: " + info->blender : std::string();
    Icon icon = std::string(c->type_name()) == "Camera" ? Icon::Camera : (std::string(c->type_name()) == "Light" ? Icon::Light : (c->is_modifier() ? Icon::Gear : Icon::File));
    if (std::string(c->type_name()) == "MeshFilter" || std::string(c->type_name()) == "MeshRenderer") icon = Icon::Mesh;
    u.push_id((uint64_t)ci + 1000);
    bool en = c->enabled;
    size_t idx = ci;
    const auto *compound = dynamic_cast<CompoundColliderComponent *>(c);
    const bool managed = compound && compound->managed_trigger;
    bool open = searching || section(c->type_name(), std::string(c->type_name()) + std::to_string(ci), &en, icon, tip, [this, gid = g->id, c, idx, managed] {
      auto choose = [&](int act) {
        inspector_action_ = {gid, c, act, ui_.frame_number()};
        ui_.redraw = true;
      };
      if (ui_.menu_item("Remove Component", nullptr, false, !managed)) choose(kCompRemove);
      if (ui_.menu_item("Move Up", nullptr, false, idx > 0)) choose(kCompMoveUp);
      if (ui_.menu_item("Reset", nullptr, false, !managed)) choose(kCompReset);
    });
    if (en != c->enabled) c->enabled = en;
    if (open) {
      InspectorReflector ir(*this, u, lay);
      ir.defaults = &component_defaults(c->type_name());
      ir.multiple_objects = multi.size() > 1;
      if (searching) {
        ir.search_title = c->type_name();
        if (!u.inspector_filter.matches(ir.search_title, u.panel_visits)) ir.query = query;
      } else ir.limit = essentials_limit(c->type_name());
      ir.anim_obj = first_of_its_type(*g, c) ? g : nullptr, ir.anim_prefix = std::string(c->type_name()) + ".";  // (round 335: its fields keyable - a second of a type isn't: a track names the first)
      ir.owner = g;
      BlockoutPiece *edited_piece = dynamic_cast<BlockoutPiece *>(c);
      // Room fields consume the entire Essentials allowance before the first sphere control.
      const bool sphere = edited_piece && !edited_piece->is_preset() && !edited_piece->opening && edited_piece->shape == 2;
      if (sphere) ir.limit = -1;
      /* Round 503: the piece Adjust Last (F9) is about, when it is selected and F9 is the newest step - and its hash now, before the edit: F9 follows the edit only if the piece
       * changed (below). Asked before the edit and before mark_changed, after which the step is not the one F9 was made in. */
      const uint64_t f9_piece = edited_piece && f9_is_about_selection() ? obj_last_.obj : 0;
      uint64_t f9_before = 0;
      if (f9_piece)
        if (GameObject *fg = scene_->find(f9_piece))
          if (BlockoutPiece *fp = fg->get<BlockoutPiece>()) f9_before = hash_component(*fp);
      const int style_before = edited_piece ? edited_piece->style : 0, opening_before = edited_piece ? edited_piece->opening : 2;
      u.defer_scrubs = true;  // (0851: a preview must not dirty the scene, clear Redo or key animation)
      if (dynamic_cast<Curve *>(c) && !searching && multi.size() <= 1)
        if (auto *link = g->get<edge_path::Link>()) {
          auto *source = edge_path::source_of(*link);
          u.label(lay.row(), source ? "Edges of " + source->name : "Source missing", source ? u.theme.text_dim : u.theme.warning);
          if (u.button(lay.row(), "Make Independent")) {
            edge_path::detach(*g);
            mark_changed("Detach Curve");
          }
          else if (source) {
            if (u.button(lay.row(), "Preview Edge Repair") && !edge_path::preview(*g))
              Log::warn("No unique path. Keep the last curve, detach it or reselect the edges.");
            if (auto proposal = link->preview.p) {
              edge_path_preview(u, lay.row(u.px(100)), *g->curve(), *proposal);
              u.label(lay.row(), strprintf("%zu to %zu points", g->curve()->points.size(), proposal->positions.size()), u.theme.text_dim);
              if (u.button(lay.row(), "Apply Edge Repair")) {
                if (edge_path::accept(*g)) mark_changed("Repair Curve");
                else Log::warn("Path changed. Review it again.");
              }
              else if (u.button(lay.row(), "Cancel Repair")) link->preview.p.reset();
            }
          }
        }
      c->reflect(ir);
      u.defer_scrubs = false;
      if (edited_piece && ir.changed) blockout_piece_edited(*edited_piece, style_before, opening_before);  // (round 498: a Round window is a circle; round 499: a door keeps its style, Door <-> Window starts at Opening Only; the same undo step)
      if (!searching && !sphere) draw_show_more(lay, c->type_name(), ir.hidden, ir.seen);
      if (ir.changed) {
        mark_changed(std::string("Edit ") + c->type_name());
        if (ir.anim_obj) anim_record_fields(g, ir.anim_prefix, ir.edits);
      }
      /* Multi-object editing: the same field of the same component (the nth
       * of its type) on every other selected object. */
      if (ir.changed && multi.size() > 1) {
        int nth = 0;
        for (size_t k = 0; k < ci; k++) nth += std::string(g->components[k]->type_name()) == c->type_name();
        for (const FieldEdit &fe : ir.edits)
          for (size_t i = 0; i < multi.size(); i++) {
            GameObject *o = multi[i];
            bool self = o == g;
            if (self && fe.expr.empty()) continue;  // the active object already has the value
            int seen = 0;
            Component *oc = nullptr;
            for (auto &cc : o->components)
              if (std::string(cc->type_name()) == c->type_name() && seen++ == nth) {
                oc = cc.get();
                break;
              }
            if (!oc) continue;
            apply_edit_to(oc, fe, (int)i, (int)multi.size(), self, edited_piece ? edited_piece->opening : -1);
          }
      }
      /* An Inspector edit that changed the piece F9 is about leaves F9 showing its new numbers, as `blockout set` does. The refresh comes after the edit has gone to every
       * selected piece and any expression has been applied, or F9 would copy the old value and write it back at its next edit. A piece the edit did not change (a Style edited
       * on a door while F9 is on a window, a field the other kind has not) leaves F9 alone, and its step is no longer the newest, so the panel closes as before round 503. */
      if (f9_piece && ir.changed) {
        GameObject *fg = scene_->find(f9_piece);
        BlockoutPiece *fp = fg ? fg->get<BlockoutPiece>() : nullptr;
        if (fp && hash_component(*fp) != f9_before) refresh_blockout_last();
      }
      if (searching) {
        any_match |= ir.matching;
        u.pop_id();
        continue;
      }
      if (auto *vs = dynamic_cast<ViewAngleShapes *>(c)) draw_view_shapes_extras(*g, *vs, lay);  // (round 339)
      if (auto *rp = dynamic_cast<ReflectionProbeComponent *>(c)) {
        if (multi.size() == 1) draw_reflection_settings(*g, *rp, lay);
        else u.label(lay.row(), "Select one probe to refresh it.");
      }
      if (dynamic_cast<PlanarReflection *>(c)) {
        u.label(lay.row(), "Flat opaque XZ mesh. CPU deferred views.");
        u.tooltip("Rotate the object for a wall mirror. At most two visible surfaces per view. Other paths keep ordinary shading.");
        for (int pane = 0; pane < 2; ++pane) {
          const auto &st = planar_stats_[pane];
          u.label(lay.row(), strprintf("%s: %d captures, %d px, %.2f ms", pane ? "Game" : "Scene", st.captures, st.max_edge, st.ms));
          u.tooltip(strprintf("Last deferred draw. %zu visible pixels. Peak capture target %.2f MiB, excluding renderer scratch.",
                              st.pixels, st.peak_target_bytes / 1048576.0));
        }
      }
      if (auto *pg = dynamic_cast<LightProbeGroupComponent *>(c)) draw_probe_group_extras(*g, *pg, lay);  // (round 455)
      if (dynamic_cast<Armature *>(c)) draw_puppet_controls_extras(*g, lay);  // (round 347: the analysis' problems)
      if (auto *bo = dynamic_cast<Blockout *>(c)) draw_blockout_extras(*g, *bo, lay);  // (round 477: its status lines)
      if (auto *bj = dynamic_cast<Blockout *>(c)) draw_blockout_join_row(*g, *bj, lay);  // (round 501: "touches 'Name'" and Join Blockouts)
      if (auto *bk = dynamic_cast<BlockoutBaked *>(c)) draw_blockout_baked_extras(*g, *bk, lay);  // (round 482: Unbake)
      if (auto *bpc = dynamic_cast<BlockoutPiece *>(c)) draw_blockout_piece_extras(*g, *bpc, lay);  // (round 496: Apply Scale to Size)
      if (auto *bl = dynamic_cast<BlockoutLeaf *>(c)) draw_blockout_leaf_extras(*g, *bl, lay);  // (round 515: "Made by Door ...")
      if (auto *ikc = dynamic_cast<IKConstraint *>(c)) {  // (round 348: FK / IK without a jump)
        const Recti row = lay.row(u.row_h() + u.px(2));
        const int bw = (row.w - u.px(16)) / 3;
        const bool fk = ik_off(*ikc);
        if (u.button({row.x + u.px(4), row.y, bw, row.h}, "Switch to FK", fk)) ik_switch(*g, 0);
        u.tooltip("Weight 0: turn the bones by hand - the pose the IK left stays (keyed with Record on).");
        if (u.button({row.x + u.px(8) + bw, row.y, bw, row.h}, "Switch to IK", !fk)) ik_switch(*g, 1);
        u.tooltip("Weight 1: the target and the pole move to where the bones are, so the pose stays (keyed with Record on).");
        if (u.button({row.x + u.px(12) + bw * 2, row.y, bw, row.h}, "Match Handles")) ik_switch(*g, 2);
        u.tooltip("The target and the pole to the bones' pose, the Weight as it is.");
      }
      /* Camera: an eyedropper for the focus distance (Blender: the Focus Distance
       * eyedropper; Unity HDRP: Focus Distance). */
      if (dynamic_cast<Camera *>(c)) {
        Recti row = lay.row(u.row_h() + u.px(2));
        const bool picking = focus_pick_cam_ == g->id;
        if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, picking ? "Click a point in the Scene view... (Esc cancels)" : "Pick Focus Point",
                     picking, Icon::Eye))
          focus_pick_cam_ = picking ? 0 : g->id;
        u.tooltip("Eyedropper: click a surface in the Scene view and the focus distance becomes that point's\n"
                  "distance from this camera (along its view). Turns Depth of Field on.");
        row = lay.row(u.row_h() + u.px(2));
        const int hw = (row.w - u.px(12)) / 2;
        const bool piloting = pilot_cam_ == g->id;
        if (u.button({row.x + u.px(4), row.y, hw, row.h}, piloting ? "Stop Piloting (Esc)" : "Pilot Camera", piloting, Icon::Camera)) toggle_pilot_camera();
        u.tooltip("Look through this camera in the Scene view and frame the shot by navigating: orbit, pan, fly and the wheel\n"
                  "move the camera itself, Ctrl + wheel changes its field of view (its lens). Blender: Lock Camera to View.");
        if (u.button({row.x + u.px(8) + hw, row.y, hw, row.h}, "Align to View")) align_camera_to_view();
        u.tooltip("Move this camera to where the Scene view is looking from (Unity: GameObject > Align With View).");
        row = lay.row(u.row_h() + u.px(2));
        const bool is_active = scene_->active_camera == g->id;
        if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, is_active ? "Active Camera (the Game view and renders use it)" : "Set as Active Camera",
                     is_active, Icon::Camera) &&
            !is_active)
          set_active_camera(g);
        u.tooltip("The Game view, F12 and the Scene view's filters use the scene's Active Camera (Blender: Ctrl+Numpad0, the\n"
                  "scene camera; Unity: the MainCamera tag). Without one, \"Main Camera\" by name, else the first camera.");
      }
      /* Light: the same eyedropper aims it (Blender: Track To / Point At; Unity: LookAt). */
      if (auto *lc = dynamic_cast<Light *>(c)) {
        Recti row = lay.row(u.row_h() + u.px(2));
        const bool picking = focus_pick_cam_ == g->id;
        const char *label = lc->type == 1 ? "Pick Point to Reach (sets Range)" : "Aim at Point";
        if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, picking ? "Click a point in the Scene view... (Esc cancels)" : label,
                     picking, Icon::Light))
          focus_pick_cam_ = picking ? 0 : g->id;
        u.tooltip("Eyedropper: click a surface in the Scene view and the light turns to shine at that point\n"
                  "(its range grows to reach it if needed). Like the camera's Pick Focus Point.");
        draw_light_aim_point(lay, *g);  // (task 0287: the point by numbers)
      }
      if (dynamic_cast<MeshRenderer *>(c)) draw_blend_shapes(lay, *g);  // (task 0289; round 406: Unity's BlendShapes foldout)
      /* Mesh tools (Blender's Edit Mode operators, object-level). */
      if (edited_piece && g->blockout_peer && !g->mesh_filter()) draw_blockout_pair(*g, lay);
      if (auto *mf = dynamic_cast<MeshFilter *>(c)) {
        if (g->blockout_peer || g->get<Blockout>()) draw_blockout_pair(*g, lay);
        lay.space(u.px(4));
        u.label(lay.row(), "Mesh Tools (Blender operators)", u.theme.accent);
        /* Round 509: a pair goes side by side when both labels fit so, one under the other when they do not. */
        auto two = [&](const char *a, const char *opa, const char *ta, const char *b, const char *opb, const char *tb) {
          const std::vector<Recti> cells = u.button_cells(lay, {a, b ? b : ""}, u.row_h() + u.px(2));
          if (u.button(cells[0], a)) mesh_op(opa);
          u.tooltip(ta);
          if (b && !std::strcmp(opb, "apply_modifiers")) {
            const auto apply = apply_modifiers_availability(g);
            if (u.button_enabled(cells[1], b, apply.enabled(), apply.explanation().c_str())) mesh_op(opb);
          }
          else if (b && u.button(cells[1], b)) mesh_op(opb);
          if (b) u.tooltip(tb);
        };
        two("Subdivide", "subdivide", "Catmull-Clark subdivision (each face -> quads).\nBlender: Subdivision Surface / Subdivide Smooth.",
            "Subdivide Simple", "subdivide_simple", "Split faces without smoothing.");
        two("Smooth", "smooth", "Laplacian smoothing, one iteration (FoCG ch. 12).\nBlender: Smooth Vertices.",
            "Triangulate", "triangulate", "Convert n-gons to triangles (ear clipping).\nBlender: Ctrl+T.");
        two("Merge by Distance", "merge", "Weld vertices closer than the threshold (spatial hash).\nBlender: M > By Distance.",
            "Flip Normals", "flip", "Reverse face winding.\nBlender: Alt+N > Flip.");
        two(mf->mesh && mf->mesh->smooth ? "Shade Flat" : "Shade Smooth", mf->mesh && mf->mesh->smooth ? "shade_flat" : "shade_smooth",
            "Per-face vs interpolated vertex normals (Gouraud, FoCG ch. 9).", "Apply Modifiers", "apply_modifiers",
            "Bake the modifier stack into the mesh.\nBlender: Ctrl+A > Apply modifier.");
        if (mf->mesh) {
          /* Hard edges at UV seams: Unity users expect a seam to split the
           * shading; Blender keeps the two apart (Mark Sharp). */
          InspectorReflector sr(*this, u, lay);
          bool hard = mf->mesh->seams_sharp;
          sr.field("Seams Are Hard Edges", hard);
          u.tooltip("Smooth shading stops at UV seams as well as at edges marked sharp.\n"
                    "Blender keeps these separate: seams only cut UVs, Mark Sharp makes hard edges.");
          if (hard != mf->mesh->seams_sharp) {
            Mesh &mm = *mesh_make_mutable(mf->mesh);
            mm.seams_sharp = hard;
            mm.touch();
            mark_changed("Seams Are Hard Edges");
          }
        }
        if (mf->mesh) {
          /* Vertex groups and Weight Paint live in the Rigging window (task 0052): one row leads there. */
          Recti wrow = lay.row(u.row_h() + u.px(2));
          const size_t ng = mf->mesh->vertex_groups.size();
          const std::string label = ng ? strprintf("Vertex Groups (%zu), Weight Paint: Rigging...", ng) : std::string("Vertex Groups, Weight Paint: Rigging...");
          /* Task 0525: Vertex Paint shares the row when both buttons' words fit it (round 559: else it takes the next row). */
          /* Round 559: each button is as wide as its words (and icon) need; when the two don't fit one row (1024 x 1.5) the
           * Vertex Paint toggle takes a row under the Rigging one, instead of both ending in "...". */
          const int icon_room = wrow.h - u.px(6) + u.px(4) + u.px(8);  // (a button's icon, its gap and its margins)
          const int vpw = std::max(u.px(120), u.font.text_width("Exit Vertex Paint") + icon_room);
          const int rig_need = u.font.text_width(label) + icon_room;
          const bool one_row = wrow.w - vpw - u.px(12) >= rig_need;
          const int rigw = one_row ? wrow.w - vpw - u.px(12) : wrow.w - u.px(8);
          /* Even a row to itself can be too narrow for the words (a 180 px Inspector at x1.5): the button then grows by the lines
           * the words wrap to, and the words are drawn over it, centered. */
          const std::vector<std::pair<size_t, size_t>> lines = u.wrap_lines(label, rigw - u.px(8));
          const bool wrapped = !one_row && lines.size() > 1 && u.font.text_width(label) + icon_room > rigw;
          const int lh = u.font.line_height();
          Recti rig_r{wrow.x + u.px(4), wrow.y, rigw, wrow.h};
          if (wrapped) {
            rig_r.h += ((int)lines.size() - 1) * lh;
            lay.space(((int)lines.size() - 1) * lh);
          }
          const bool rig_hit = u.button(rig_r, wrapped ? std::string() : label, weight_paint_ && wp_obj_ == g->id, wrapped ? Icon::None : Icon::Vertex);
          if (wrapped) {
            /* The button drew no words (they are drawn wrapped below), so its record is put back under its own name: the sweep
             * and the tests read the label, and an unnamed "" entry would be left in button_rects. */
            if (u.record_buttons) {
              u.button_rects.erase(std::string());
              u.button_rects[label] = rig_r;
              if (!u.controls.empty() && u.controls.back().label.empty()) u.controls.back().label = label;
            }
            for (size_t i = 0; i < lines.size(); i++) {
              std::string line = label.substr(lines[i].first, lines[i].second - lines[i].first);
              while (!line.empty() && line.back() == ' ') line.pop_back();  // (the break's space, which would tip the centering)
              u.label({rig_r.x + u.px(4), rig_r.y + u.px(3) + (int)i * lh, rig_r.w - u.px(8), lh}, line, u.theme.text_bright, ui::Align::Center);
            }
          }
          if (rig_hit) dock_open(WindowKind::Rigging);
          u.tooltip("Opens the Rigging window: skeletons, skins, vertex groups, Weight Paint and IK (Window > Rigging).");
          if (one_row) draw_vertex_paint_controls(g, mf, lay, {wrow.x + wrow.w - vpw - u.px(4), wrow.y, vpw, wrow.h});
          else {
            const Recti vrow = lay.row(u.row_h() + u.px(2));
            draw_vertex_paint_controls(g, mf, lay, {vrow.x + u.px(4), vrow.y, vrow.w - u.px(8), vrow.h});
          }
        }
        Recti row = lay.row(u.row_h() + u.px(2));
        const bool edit_hit = u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, with_key(edit_mode_ ? "Exit Edit Mode" : "Enter Edit Mode", "mode.edit_toggle"), edit_mode_, Icon::Vertex);
        u.tooltip(edit_mode_ ? "Back to whole objects." : "Edit the mesh's vertices, edges and faces (Blender: Edit Mode; Unity ProBuilder's element modes).");
        if (edit_hit) edit_mode_ ? exit_edit_mode() : enter_edit_mode();
        if (edit_mode_ && g->id == edit_obj_) {
          draw_edit_tools(lay);
        }
        auto &feats = research::features();
        if (!feats.empty()) {
          lay.space(u.px(2));
          u.label(lay.row(), "From Papers (Learn > References)", u.theme.accent);
          for (auto &f : feats) {
            Recti fr = lay.row(u.row_h() + u.px(2));
            if (u.button({fr.x + u.px(4), fr.y, fr.w - u.px(8), fr.h}, f.name, false, Icon::Flask)) mesh_op("research:" + f.id);
            u.tooltip(f.description + "\nSource: " + f.citation);
          }
        }
      }
    }
    u.pop_id();
  }
  if (remove_idx >= 0) {
    g->components.erase(g->components.begin() + remove_idx);
    mark_changed("Remove Component");
  }
  if (move_up > 0) {
    std::swap(g->components[move_up], g->components[move_up - 1]);
    mark_changed("Reorder Components");
  }

  if (searching) {
    if (!any_match) u.label(lay.row(), "No matching properties", u.theme.text_dim);
    lay.space(u.px(30));
    u.pop_id();
    last_content_h = lay.y + off - r.y;
    u.end_scroll();
    return;
  }

  /* The modifier stack (Blender's Modifier Properties): applied top to
   * bottom, each with Blender's header toggles and menu. Round 514 (ADR 0138): a Blockout piece has one too - run on its own shape. */
  const BlockoutPiece *mod_piece = g->get<BlockoutPiece>();
  const bool mod_light = light_stack_owner(*g);
  if (g->get<MeshFilter>() || mod_piece || mod_light) {
    std::vector<size_t> mods;
    for (size_t ci = 0; ci < g->components.size(); ci++)
      if (g->components[ci]->is_modifier()) mods.push_back(ci);
    const std::string title = mods.empty() ? std::string("Modifiers") : strprintf("Modifiers (%zu)", mods.size());
    // Keep the first modifier reachable without drawing an empty stack header.
    if (mods.empty() || section(title, "ModifierStack", nullptr, Icon::Gear,
                mod_light ? "Place lights from top to bottom. Add Array above Curve for a row along a path." :
                "Non-destructive changes to the mesh, applied from the top down (Blender: Modifier Properties).\n"
                "Edit the mesh underneath any time; Apply makes a modifier's result permanent.",
                nullptr)) {
      /* Add Modifier, by Blender's categories. */
      Recti ar2 = lay.row(u.row_h() + u.px(4));
      const int half = mod_light ? ar2.w - u.px(8) : (ar2.w - u.px(12)) / 2;
      const bool first_mesh_modifier = mods.empty() && !mod_piece && !mod_light && !g->get<Blockout>();
      Recti ab2{ar2.x + u.px(4), ar2.y, first_mesh_modifier ? ar2.w - u.px(8) : half, ar2.h};
      ui::Id add_mod = u.id("add_modifier");
      if (u.button(ab2, "Add Modifier", false, Icon::Plus)) u.open_popup(add_mod, ab2);
      u.tooltip("Blender: Modifier Properties > Add Modifier (Edit / Generate / Deform).");
      /* Round 502 (task 0486): Apply on a Blockout is refused with the way on - its mesh is rebuilt from its pieces, so what Apply
       * wrote would go at the next rebuild; baked, the object is an ordinary mesh with the same stack still on it. */
      const bool on_blockout = g->get<Blockout>() != nullptr || mod_piece;  // (a piece's stack runs at every build too: Apply is refused there as well)
      bool apply_all = false;  // (run after the rows are drawn: it takes the modifiers off the list the rows walk - round 502's test engineer: a crash when the last component was a modifier)
      const bool fitted_room = g->get<Blockout>() && g->get<ArrayModifier>() && room_has_fittings(*g);
      auto refuse_apply_on_blockout = [this, g, mod_piece](const std::string &what) {
        // The pinned Inspector can show a different Blockout. The command acts on
        // the selection, so never attach it to a refusal about an unselected owner.
        if (g != active_object())
          return refuse(what + ": select the pinned Blockout before using Bake to Mesh.", "", "");
        if (mod_piece)
          return refuse(what + ": '" + g->name + "' is a Blockout piece - it has no mesh of its own, its modifiers run over its shape at every build. "
                               "Bake the Blockout to Mesh to keep the result as a mesh (the pieces keep their modifiers)",
                        "blockout bake", "Bake to Mesh");
        refuse(what + ": '" + g->name + "' is a Blockout - its mesh is rebuilt from its pieces, so what Apply wrote would go at the next rebuild. "
                      "Bake to Mesh first (the modifiers stay on the baked mesh)",
               "blockout bake", "Bake to Mesh");
      };
      // A live Blockout stack has an existing refusal that offers Bake to Mesh.
      const auto apply = on_blockout && !mods.empty() ? ActionAvailability{} : apply_modifiers_availability(g);
      if (!mods.empty() && !mod_light && u.button_enabled({ab2.right() + u.px(4), ar2.y, half, ar2.h}, "Apply All", apply.enabled(),
                           apply.explanation().c_str(), false, Icon::Check)) {
        if (on_blockout) refuse_apply_on_blockout("Apply All");
        else apply_all = true;
      }
      if (mod_light && !mods.empty()) {
        u.label(lay.row(), "Array above Curve follows a path.", u.theme.text_dim);
        u.tooltip("One unit of Relative Offset equals one local unit. Radial uses the offset as its first spoke. Up to 1000 lights per stack.");
      } else if (!mods.empty()) u.tooltip(mod_piece ? "Refused on a Blockout piece: Bake the Blockout to Mesh to keep the result as a mesh."
                : on_blockout ? "Refused on a Blockout: Bake to Mesh first (Mesh > Bake Blockout to Mesh), then Apply works on the baked mesh."
                            : "Bake the whole stack into the mesh (Blender: Ctrl+A on each, top first).");
      if (!mods.empty() && mod_piece && mod_piece->opening != 0) draw_opening_modifier_rows(u, lay, *g, shortcut_text("edit.adjust_last"));  // (round 546: a door's or window's own lines)
      else if (!mods.empty() && mod_piece) {  // (round 514: what a piece's stack does, or why this piece takes none - on screen, not only in the console)
        const std::string why = blockout_piece_stack_refusal(*mod_piece);
        const bool live = mods.empty() || blockout_piece_stack_live(*g);  // (no modifiers yet: nothing to warn of)
        Recti nr = lay.row();
        u.label({nr.x + u.px(8), nr.y, nr.w - u.px(16), nr.h},
                !why.empty() ? "This piece takes no modifiers: " + why + "." : live ? std::string("Runs on this piece's own shape before it is added or cut.")
                                                                            : std::string("Its modifiers do nothing yet - the Blockout's status says why."),
                why.empty() && live ? u.theme.text_dim : u.theme.warning);
        u.tooltip(!why.empty() ? "Modifiers on a room, a preset or an Intersect piece are not built yet: a stack put on one stays on it and does nothing."
                  : live ? "The modifiers run on this piece's shape, in its own axes (a Mirror mirrors across its planes, an Array steps along them), and the piece then builds "
                           "as a mesh: slower and less exact than its numbers, and its Blend radius is not used - nor that of the pieces it touches. The other pieces keep "
                           "their numbers. Moving the piece does not run them again; changing a number or a modifier does."
                         : "None of this piece's modifiers runs: each is off, or of a kind a piece does not take. The Blockout's status names each and why.");
      }
      if (on_blockout && !mod_piece && !mods.empty()) {
        Recti nr = lay.row();
        u.label({nr.x + u.px(8), nr.y, nr.w - u.px(16), nr.h}, "Live over the Blockout's result: runs again when a piece moves.", u.theme.text_dim);
        u.tooltip("The modifiers take the mesh the pieces make and run again, on a background worker, each time a piece moves or changes. "
                  "The handles and the Draw Piece tool keep working on the pieces. Apply needs Bake to Mesh first.");
      }
      u.popup(add_mod, u.px(230), [this, for_piece = mod_piece != nullptr, mod_light] {
        auto &u = ui_;
        struct Item { const char *label, *type; };
        static const Item kEdit[] = {{"Weld", "WeldModifier"}};
        static const Item kGenerate[] = {{"Array", "ArrayModifier"},           {"Bevel", "BevelModifier"},
                                         {"Boolean", "BooleanModifier"},       {"Decimate", "DecimateModifier"},
                                         {"Mirror", "MirrorModifier"},         {"Screw", "ScrewModifier"},
                                         {"Solidify", "SolidifyModifier"},     {"Subdivision Surface", "SubdivisionSurface"},
                                         {"Triangulate", "TriangulateModifier"}, {"Wireframe", "WireframeModifier"}};
        static const Item kDeform[] = {{"Cast", "CastModifier"}, {"Curve", "CurveModifier"}, {"Displace", "DisplaceModifier"}, {"Lattice", "LatticeModifier"}, {"Mesh Deform", "MeshDeformModifier"}, {"Armature (Skin)", "SkinModifier"},
                                       {"Simple Deform", "SimpleDeformModifier"}, {"Smooth", "SmoothModifier"},
                                       {"Smooth Normals", "SmoothNormalsModifier"}, {"Normal Transfer", "NormalTransferModifier"}};
        auto group = [&](const char *name, const Item *items, size_t n) {
          u.menu_label(name);
          for (size_t i = 0; i < n; i++) {
            const std::string no = for_piece ? blockout_piece_modifier_refusal(items[i].type) : std::string();  // (round 514: off for a piece, with the reason)
            if (u.menu_item(items[i].label, nullptr, false, no.empty(), Icon::Gear)) request_components(items[i].type, inspector_lock_);
            if (!no.empty()) u.tooltip("Off for a Blockout piece: " + no + ".");
            else if (const ComponentInfo *info = find_component_info(items[i].type)) u.tooltip(info->help + "\nBlender: " + info->blender);
          }
        };
        if (mod_light) {
          static const Item lights[] = {{"Array", "ArrayModifier"}, {"Curve", "CurveModifier"}, {"Mirror", "MirrorModifier"}};
          group("Light placement", lights, 3);
          return;
        }
        group("Edit", kEdit, 1);
        group("Generate", kGenerate, sizeof(kGenerate) / sizeof(kGenerate[0]));
        group("Deform", kDeform, sizeof(kDeform) / sizeof(kDeform[0]));
      });
      enum Act { None, Apply, Duplicate, CopyToSelected, Up, Down, First, Last, Remove, Reset, DragTo };
      Act act = None;
      size_t act_ci = 0, act_to = 0;
      if (inspector_action_.obj == g->id && inspector_action_.act > None && inspector_action_.act < kCompRemove) {
        for (size_t ci = 0; ci < g->components.size(); ci++)
          if (g->components[ci].get() == inspector_action_.comp) act = (Act)inspector_action_.act, act_ci = ci;
        inspector_action_ = {};
      }
      for (size_t k = 0; k < mods.size(); k++) {
        const size_t ci = mods[k];
        Component *c = g->components[ci].get();
        u.push_id((uint64_t)ci + 5000);
        /* Header: fold arrow, name, the three toggles, menu, delete. */
        lay.space(u.px(2));
        Recti h = lay.row(u.row_h() + u.px(4));
        h.x += u.px(4);
        h.w -= u.px(8);
        u.canvas.fill_round_rect(h, u.px(3), u.theme.header);
        const int a = u.font.line_height() - u.px(4);
        Recti fr{h.x, h.y, a + u.px(6), h.h};
        if (u.hovered(fr) && u.in.pressed[0]) c->ui_expanded = !c->ui_expanded;
        u.draw_icon(c->ui_expanded ? Icon::ArrowDown : Icon::ArrowRight, {h.x + u.px(2), h.y + (h.h - a) / 2, a, a}, u.theme.text);
        std::string name = c->type_name();
        if (name.size() > 8 && name.compare(name.size() - 8, 8, "Modifier") == 0) name.resize(name.size() - 8);
        std::string pretty;
        for (size_t i = 0; i < name.size(); i++) {
          if (i && std::isupper((unsigned char)name[i]) && !std::isupper((unsigned char)name[i - 1])) pretty += ' ';
          pretty += name[i];
        }
        const int bs = h.h - u.px(4);
        int bx = h.right() - u.px(2) - bs;
        auto icon_at = [&](Icon ic, bool on, const char *tip) {
          Recti br{bx, h.y + u.px(2), bs, bs};
          bx -= bs + u.px(2);
          return u.icon_button(br, ic, on, tip);
        };
        if (icon_at(Icon::Close, false, "Delete (Blender: X, Ctrl+X)")) act = Remove, act_ci = ci;
        Recti mr{bx, h.y + u.px(2), bs, bs};
        bx -= bs + u.px(6);
        ui::Id mid = u.id("mod_menu");
        inspector_menu_rects_["mod" + std::to_string(ci)] = mr;
        if (u.icon_button(mr, Icon::Menu, false, "Apply, duplicate, copy to selected, move")) u.open_popup(mid, mr);
        // Fittings are real child objects shared between Scene and Game.
        const bool linked = fitted_room && dynamic_cast<ArrayModifier *>(c);
        const char *link_tip = "Room fittings share one hierarchy. This switches the Array in both Viewport and Renders.\n"
                               "Use Array first. Radial fittings need upright Y rotation and uniform scale. Up to 256 placements per opening.";
        if (linked && u.record_buttons) u.button_rects["room_array_render"] = {bx, h.y + u.px(2), bs, bs};
        if (icon_at(Icon::Camera, c->show_in_render, linked ? link_tip : "Show in Renders (the Game view and Render Image)")) {
          c->show_in_render = !c->show_in_render;
          if (linked) c->enabled = c->show_in_render;
          mark_changed("Modifier: Render");
        }
        if (linked && u.record_buttons) u.button_rects["room_array_view"] = {bx, h.y + u.px(2), bs, bs};
        if (icon_at(Icon::Eye, c->enabled, linked ? link_tip : "Show in Viewport")) {
          c->enabled = !c->enabled;
          if (linked) c->show_in_render = c->enabled;
          mark_changed("Modifier: Viewport");
        }
        if (!mod_light && icon_at(Icon::Vertex, c->show_in_editmode, "Show in Edit Mode (the result is drawn while you edit the mesh)")) {
          c->show_in_editmode = !c->show_in_editmode;
          mark_changed("Modifier: Edit Mode");
        }
        Recti tr{fr.right() + u.px(2), h.y, bx + bs - fr.right(), h.h};
        if (linked && c->enabled != c->show_in_render) pretty += " - click eye to match renders";
        u.label(tr, pretty, c->enabled ? u.theme.text_bright : u.theme.text_dim);
        if (u.hovered(tr) && u.in.pressed[0]) c->ui_expanded = !c->ui_expanded;
        stack_drag_item("mods:" + std::to_string(g->id), (int)k, tr, h, &c->ui_expanded);
        if (u.record_buttons) u.button_rects["mod_head" + std::to_string(k)] = tr;  // (tests)
        if (const ComponentInfo *info = find_component_info(c->type_name())) u.tooltip(info->help + "\nBlender: " + info->blender);
        const size_t kk = k;
        u.popup(mid, u.px(210), [this, gid = g->id, c, kk, mod_light, on_blockout, nmods = mods.size(), type = std::string(c->type_name())] {
          auto &u = ui_;
          auto choose = [&](Act a) {
            inspector_action_ = {gid, c, (int)a, u.frame_number()};
            u.redraw = true;
          };
          if (!mod_light) {
            const auto backend = on_blockout ? ActionAvailability{} : modifier_backend_requirement(*c);
            if (u.menu_item("Apply", nullptr, false, backend.enabled(), Icon::None, backend.explanation().c_str())) choose(Apply);
            if (backend.enabled()) u.tooltip("Bake this modifier into the mesh and remove it (Blender: Apply).");
          }
          if (u.menu_item("Duplicate")) choose(Duplicate);
          std::string why = "Select the source and another mesh, light or supported Blockout piece.";
          if (selection_.size() > 1 && is_selected(gid)) {
            for (GameObject *target : selected_objects(false)) {
              if (target->id == gid) continue;
              why = modifier_copy_refusal(*target, type.c_str());
              if (why.empty()) break;
            }
          }
          if (u.menu_item("Copy to Selected", nullptr, false, why.empty(), Icon::None, why.c_str())) choose(CopyToSelected);
          u.menu_separator();
          if (u.menu_item("Move Up", nullptr, false, kk > 0)) choose(Up);
          if (u.menu_item("Move Down", nullptr, false, kk + 1 < nmods)) choose(Down);
          if (u.menu_item("Move to First", nullptr, false, kk > 0)) choose(First);
          if (u.menu_item("Move to Last", nullptr, false, kk + 1 < nmods)) choose(Last);
          u.menu_separator();
          if (u.menu_item("Reset")) choose(Reset);
        });
        if (c->ui_expanded) {
          lay.indent += u.px(10);
          InspectorReflector ir(*this, u, lay);
          ir.limit = essentials_limit(c->type_name());
          ir.anim_obj = first_of_its_type(*g, c) ? g : nullptr, ir.anim_prefix = std::string(c->type_name()) + ".";  // (round 335: its fields keyable - not a second of a type)
          c->reflect(ir);
          draw_show_more(lay, c->type_name(), ir.hidden, ir.seen);
          if (ir.changed) {
            mark_changed(std::string("Edit ") + c->type_name());
            if (ir.anim_obj) anim_record_fields(g, ir.anim_prefix, ir.edits);
          }
          lay.indent -= u.px(10);
          if (auto *bm = dynamic_cast<BooleanModifier *>(c); bm && !bm->last_error.empty()) {
            Recti er = lay.row();
            u.label({er.x + u.px(14), er.y, er.w - u.px(18), er.h}, bm->last_error, u.theme.warning);
          }
          if (dynamic_cast<SkinModifier *>(c)) draw_skin_bind_buttons(g, lay);  // (task 0047; inpainted, task 0057)
          if (auto *md = dynamic_cast<MeshDeformModifier *>(c)) {
            /* Bind / Unbind (Blender's button), and why it does nothing when it can't. */
            Recti br = lay.row(u.row_h() + u.px(2));
            if (u.button({br.x + u.px(14), br.y, br.w - u.px(18), br.h}, md->bound() ? "Unbind" : "Bind", md->bound()))
              mesh_deform_bind(g, md, !md->bound());
            u.tooltip(md->bound() ? "Forget the cage's shape: the mesh goes back to its own shape."
                                  : "Remember the cage's shape now: moving its vertices afterwards moves this mesh.");
            if (!md->last_error.empty()) {
              Recti er = lay.row();
              u.label({er.x + u.px(14), er.y, er.w - u.px(18), er.h}, md->last_error, u.theme.warning);
            }
          }
        }
        u.pop_id();
      }
      int drag_from = 0, drag_to = 0;  // a header dragged to another place (task 0071)
      if (stack_drag_end("mods:" + std::to_string(g->id), drag_from, drag_to) && (size_t)drag_from < mods.size())
        act = DragTo, act_ci = mods[(size_t)drag_from], act_to = (size_t)drag_to;
      if (apply_all) {
        mesh_op("apply_modifiers");
        act = None;  // (the list is another now: an action chosen in the same frame has nothing to act on)
      }
      /* Apply the chosen action after drawing (it changes the component list). */
      if (act != None && act_ci < g->components.size()) {
        auto it = std::find(mods.begin(), mods.end(), act_ci);
        const size_t pos = (size_t)(it - mods.begin());
        auto move_to = [&](size_t target_pos) {
          std::unique_ptr<Component> c = std::move(g->components[act_ci]);
          g->components.erase(g->components.begin() + (long)act_ci);
          /* Recompute where the target modifier sits now. */
          std::vector<size_t> now;
          for (size_t i = 0; i < g->components.size(); i++)
            if (g->components[i]->is_modifier()) now.push_back(i);
          size_t at = target_pos < now.size() ? now[target_pos] : (now.empty() ? g->components.size() : now.back() + 1);
          g->components.insert(g->components.begin() + (long)at, std::move(c));
        };
        switch (act) {
          case Apply: {
            if (on_blockout) {
              refuse_apply_on_blockout(std::string("Apply ") + g->components[act_ci]->type_name());
              break;
            }
            if (blockout_refuses_edit_mode(g)) break;  // (round 477: a piece has no mesh to apply to)
            const auto backend = modifier_backend_requirement(*g->components[act_ci]);
            if (!backend.enabled()) {
              Log::warn("Apply Modifier: %s", backend.explanation().c_str());
              break;
            }
            auto *mf = g->get<MeshFilter>();
            if (mf && mf->mesh) {
              bool first = true;
              for (size_t i = 0; i < pos; i++) first = first && !g->components[mods[i]]->enabled;
              if (!first) Log::warn("Applied a modifier that isn't first in the stack: the ones above it are skipped (as in Blender)");
              Mesh m = *mf->mesh;
              run_modifier(*g->components[act_ci], m);  // its vertex group, and the groups carried (ADR 0024)
              m.touch();
              mf->mesh = std::make_shared<Mesh>(std::move(m));
              Log::info("Applied %s", g->components[act_ci]->type_name());
              g->components.erase(g->components.begin() + (long)act_ci);
              mark_changed("Apply Modifier");
            }
            break;
          }
          case Duplicate: {
            auto copy = g->components[act_ci]->clone();
            copy->owner = g;
            g->components.insert(g->components.begin() + (long)act_ci + 1, std::move(copy));
            mark_changed("Duplicate Modifier");
            break;
          }
          case CopyToSelected: {
            if (selection_.size() < 2 || !is_selected(g->id)) break;
            request_components(g->components[act_ci]->type_name(), 0, g->id, act_ci);
            break;
          }
          case Up: if (pos > 0) move_to(pos - 1); mark_changed("Move Modifier"); break;
          case Down: move_to(pos + 1); mark_changed("Move Modifier"); break;
          case First: move_to(0); mark_changed("Move Modifier"); break;
          case Last: move_to(mods.size()); mark_changed("Move Modifier"); break;
          case DragTo: move_to(act_to); mark_changed("Move Modifier"); break;
          case Remove:
            g->components.erase(g->components.begin() + (long)act_ci);
            mark_changed("Remove Modifier");
            break;
          case Reset:
            if (auto fresh = create_component(g->components[act_ci]->type_name())) {
              fresh->owner = g;
              g->components[act_ci] = std::move(fresh);
              mark_changed("Reset Modifier");
            }
            break;
          default: break;
        }
      }
    }
  }

  /* Add Component (Unity's searchable menu). */
  lay.space(u.px(10));
  Recti ar = lay.row(u.row_h() + u.px(6));
  Recti ab{ar.x + ar.w / 2 - u.px(110), ar.y, u.px(220), ar.h};
  ui::Id add_id = u.id("add_component");
  if (u.button(ab, "Add Component")) {
    add_component_search_.clear();
    u.open_popup(add_id, ab);
  }
  u.tooltip("Blender equivalent: Add Modifier / Add Constraint / Physics tab.");
  Recti er{ab.right() + u.px(8), ab.y, std::min(u.px(120), ar.right() - ab.right() - u.px(8)), ab.h};
  if (er.w > u.px(60)) {
    if (u.button(er, "All Fields", !inspector_essentials_)) {
      inspector_essentials_ = !inspector_essentials_;
      save_prefs();
    }
    u.tooltip("Every field of every component (off: each shows its first seven, the rest under Show more).");
  }
  u.popup(add_id, u.px(220), [this, add_id] {
    auto &u = ui_;
    Recti sr = u.popup_row(u.row_h() + u.px(6));
    ui::Id fid = u.id("add_comp_search");
    if (!u.editing(fid) && add_component_search_.empty()) u.begin_edit(fid, "", false);
    u.text_field(fid, sr.shrink(u.px(3)), add_component_search_, nullptr, "Search");
    std::string f = to_lower(add_component_search_);
    if (auto *target = inspector_object()) {
      const auto extras = artist126::components::picker_extras(*target, f);
      if (!extras.empty()) u.menu_label("Presets and setup");
      for (const auto &choice : extras) {
        if (u.menu_item(choice)) request_components(choice, inspector_lock_);
        u.tooltip(choice == "Physics Door" ? "Fit a box and add a kinematic Rigidbody to a door leaf." :
                  "Open setup. Preview shapes before applying them.");
      }
    }
    if (f.empty() && !add_component_recent_.empty()) {  // (task 0189: the last ones added first, as Unity's search shows)
      u.menu_label("Recent");
      for (const std::string &name : std::vector<std::string>(add_component_recent_))
        if (u.menu_item(name)) request_components(name, inspector_lock_);
    }
    std::string last_cat;
    for (auto &ci : component_registry()) {
      if (ci.name == seam::Protection::kName) continue;
      if (ci.name == edge_path::Link::kName) continue;
      if (ci.name == CompoundColliderComponent::kName || ci.name == BlockoutLeaf::kName || ci.name == BlockoutBaked::kName) continue;
      if (!f.empty() && to_lower(ci.name + " " + ci.category).find(f) == std::string::npos) continue;
      /* Another stage's components (task 0055) show only when searched for by name. */
      if (f.empty() && ci.category == "Rigging" && !shows(FocusRig)) continue;  // (task 0256: the Rendering components in every layout)
      if (ci.category != last_cat) {
        u.menu_label(ci.category);
        last_cat = ci.category;
      }
      if (u.menu_item(ci.name)) request_components(ci.name, inspector_lock_);
      u.tooltip(ci.help + "\nBlender: " + ci.blender);
    }
    (void)add_id;
  });
  if (u.button(lay.row(), "Volume Groups")) vg124::open_editor(*this);
  u.tooltip("Open the Volume Groups browser to inspect triggers and edit their profiles.");
  const auto targets = inspector_lock_ || g != active_object() || playing_ || edit_mode_ ?
                       BlockoutColliderSelection{} : blockout_collider_selection(multi);
  const bool setup_open = setup_scene_ == scene_->serial && setup_selection_.size() == multi.size() &&
      std::equal(multi.begin(), multi.end(), setup_selection_.begin(), [](const GameObject *o, uint64_t id) { return o->id == id; });
  const bool basic_pending = compound_preview_.owner == g->id && !compound_preview_.parts.empty() &&
                             compound_revision_ == notice_revision_;
  const bool batch_pending = multi.size() > 1 && !auto_colliders_.batch.rows().empty();
  if (setup_open && !basic_pending && !batch_pending && !auto_colliders_.busy() && !auto_colliders_.pending(g->id) &&
      u.button(lay.row(), "Close Auto Collider Setup")) setup_selection_.clear();
  if ((setup_open || basic_pending || batch_pending || auto_colliders_.pending(g->id) || g->get<CompoundColliderComponent>() || g->get<ColliderComponent>()) &&
      section("Auto Colliders", "AutoColliders", nullptr, Icon::Gear,
              "Preview collision shapes on the evaluated mesh. Check openings before applying.", nullptr)) {
    if (edit_mode_ || playing_) u.label(lay.row(), "Exit Edit Mode and Play to preview.");
    else if (targets.redirected) {
      const auto n = targets.roots.size();
      u.label(lay.row(), "Whole results, including cuts");
      u.label(lay.row(), strprintf("%zu Blockout%s and %zu selected meshes", n, n == 1 ? "" : "s", targets.meshes.size()));
      if (u.button(lay.row(), n == 1 ? "Select Blockout Result" : "Select Blockout Results")) {
        clear_selection();
        for (auto id : targets.meshes) select(id, SEL_ADD);
        for (auto id : targets.roots) select(id, SEL_ADD);
        setup_scene_ = scene_->serial;
        setup_selection_.clear();
        for (auto *item : selected_objects(false)) setup_selection_.push_back(item->id);
        u.redraw = true;
      }
      u.tooltip("Select each completed Blockout once, including all its pieces and openings. "
                "Keep selected meshes. Preview and apply colliders separately.");
    }
    else if (multi.size() > 1) {
      // Batch preview lists incompatible objects before a single checked Apply.
      std::vector<GameObject *> candidates;
      candidates.reserve(multi.size());
      for (auto *item : multi) {
        const auto *saved = item->get<CompoundColliderComponent>();
        const bool locked = saved && saved->managed_trigger;
        const auto eligibility = artist126::components::check_choice(*item, "Auto Colliders", locked);
        if (eligibility.allowed()) candidates.push_back(item);
        else {
          const auto text = item->name + " (#" + std::to_string(item->id) + ")  " + eligibility.reason;
          u.label(lay.row(), text, u.theme.warning);
          u.tooltip(text);
        }
      }
      if (!candidates.empty() || batch_pending || auto_colliders_.busy())
        ac123::draw_batch_inspector(*this, u, lay, candidates);
    }
    else draw_compound_tools(*g, lay);
  }

  lay.space(u.px(30));
  u.pop_id();
  last_content_h = lay.y + off - r.y;
  u.end_scroll();
}

/* ===================================================================== */
/* Project                                                                */
/* ===================================================================== */

/* ===================================================================== */
/* Console                                                                */
/* ===================================================================== */

void Editor::draw_notices(const Recti &list) {
  auto &u = ui_;
  const int rh = u.row_h() + u.px(4), count = (int)notices_.size();
  if (!count) {
    u.label(list, "No recent actions or jobs", u.theme.text_dim, ui::Align::Center);
    return;
  }
  const int off = u.begin_scroll(u.id("console_actions"), list, rh * count);
  for (int i = off / rh; i < count && i * rh - off < list.h; ++i) {
    Notice &n = notices_[count - i - 1];
    Recti row{list.x + u.px(4), list.y + i * rh - off + u.px(2), std::max(0, list.w - u.px(24)), u.row_h()};
    const bool action = n.end == NoticeEnd::Action;
    const bool ready = action && notice_ready(n);
    if (action && !ready) n.command = nullptr;  // A stale capability never revives.
    const char *state = "";
    switch (n.end) {
      case NoticeEnd::Action: state = ready ? "Available" : "Closed"; break;
      case NoticeEnd::Applied: state = "Applied"; break;
      case NoticeEnd::Cancelled: state = "Cancelled"; break;
      case NoticeEnd::Failed: state = "Failed"; break;
      case NoticeEnd::Superseded: state = "Superseded"; break;
      case NoticeEnd::CancelRequested: state = "Cancel requested"; break;
      case NoticeEnd::Ended: state = "Ended"; break;
    }
    if (ready) {
      const int width = std::min(row.w, u.font.text_width("Run") + u.px(22));
      u.push_id(n.id);  // A newly arrived row must never receive a press made on its predecessor.
      const Recti button{row.right() - width, row.y, width, row.h};
      if (u.record_buttons) u.button_rects["notice:" + std::to_string(n.id)] = button;
      if (u.button(button, "Run")) notice_request(n.id);
      u.tooltip(n.title);
      u.pop_id();
      row.w = std::max(0, row.w - width - u.px(6));
    }
    std::string line = std::string(n.title) + " - " + state;
    if (n.ref.target) line += "  #" + std::to_string(n.ref.target);
    u.label(row, line, n.end == NoticeEnd::Failed ? u.theme.error : u.theme.text);
    u.tooltip(line + (action && !ready ? ". Check the current selection and try from the original control." :
                      n.end == NoticeEnd::Ended ? ". See the log for details." : ""));
  }
  u.end_scroll();
}

void Editor::restore_console_history() {
  if (log_seen_ && Log::restore_prefix(log_gen_, log_seen_, log_)) {
    toast_seen_ += log_seen_;
    log_seen_ = 0;
  }
}

void Editor::draw_console(const Recti &r) {
  auto &u = ui_;
  auto &in = u.in;
  int bh = u.row_h() + u.px(8);  // (round 509: its buttons a full row high, so the strip is 2 px taller)
  Recti bar{r.x, r.y, r.w, bh};
  u.canvas.fill_rect(bar, u.theme.bar);
  int h = u.row_h(), x = bar.x + u.px(6), y = bar.y + u.px(4);
  if (u.button({x, y, u.px(56), h}, "Clear")) {
    if (console_actions_) notices_.clear();
    else Log::clear();
  }
  x += u.px(60);
  const int actions = u.font.text_width("Actions") + u.px(18);
  if (u.button({x, y, actions, h}, console_actions_ ? "Log" : "Actions", console_actions_)) {
    console_actions_ = !console_actions_;
    u.scroll_to(u.id("console_actions"), 0);
  }
  u.tooltip(console_actions_ ? "Show the Console log." : "Show recent actions and job outcomes in this session.");
  x += actions + u.px(4);
  if (!console_actions_) {
    if (u.button({x, y, u.px(72), h}, "Collapse", collapse_)) collapse_ = !collapse_;
    u.tooltip("Merge identical consecutive messages (Unity console).");
    x += u.px(76);
    restore_console_history();
    size_t ni = 0, nw = 0, ne = 0;
    for (auto &e : log_) (e.level == LogLevel::Info ? ni : e.level == LogLevel::Warning ? nw : ne)++;
    const int bw = std::max(u.px(32), std::min(u.px(64), (bar.right() - x - u.px(12)) / 3));
    if (bar.right() - x < 3 * bw + u.px(12)) {
      y += bh;
      bar.h += bh;
      u.canvas.fill_rect({bar.x, bar.y + bh, bar.w, bh}, u.theme.bar);
    }
    int rx = bar.right() - bw * 3 - u.px(12);
    if (u.button({rx, y, bw, h}, std::to_string(ni), show_info_, Icon::Info)) show_info_ = !show_info_;
    if (u.button({rx + bw + u.px(2), y, bw, h}, std::to_string(nw), show_warn_, Icon::Warning)) show_warn_ = !show_warn_;
    if (u.button({rx + 2 * (bw + u.px(2)), y, bw, h}, std::to_string(ne), show_error_, Icon::Error)) show_error_ = !show_error_;
  }

  /* Command line (Blender has a Python console; this is a tiny command shell). */
  int ch = u.row_h() + u.px(6);
  Recti cmd{r.x + u.px(4), r.bottom() - ch + u.px(2), r.w - u.px(8), ch - u.px(4)};
  Recti list{r.x, bar.bottom(), r.w, std::max(0, r.h - bar.h - ch)};
  if (console_actions_) draw_notices(list);
  else {
    struct Line { const LogEntry *e; int count; };
    std::vector<Line> lines;
    for (auto &e : log_) {
      if ((e.level == LogLevel::Info && !show_info_) || (e.level == LogLevel::Warning && !show_warn_) || (e.level == LogLevel::Error && !show_error_)) continue;
      if (collapse_ && !lines.empty() && lines.back().e->text == e.text && lines.back().e->level == e.level) { lines.back().count++; continue; }
      lines.push_back({&e, 1});
    }
    int rh = u.row_h();
    ui::Id sid = u.id("console_scroll");
    int content = (int)lines.size() * rh;
    static size_t last_count = 0;
    if (lines.size() != last_count && console_autoscroll_) u.scroll_to(sid, std::max(0, content - list.h));
    last_count = lines.size();
    int off = u.begin_scroll(sid, list, content);
    console_autoscroll_ = off >= content - list.h - rh;
    int first = std::max(0, off / rh), last = std::min((int)lines.size(), (off + list.h) / rh + 2);
    for (int i = first; i < last; i++) {
      Recti row{list.x, list.y + i * rh - off, list.w, rh};
      const LogEntry &e = *lines[i].e;
      if (console_sel_ == i) u.canvas.fill_rect(row, u.theme.selection);
      else if (i % 2) u.canvas.fill_rect(row, u.theme.stripe);
      Icon ic = e.level == LogLevel::Error ? Icon::Error : (e.level == LogLevel::Warning ? Icon::Warning : Icon::Info);
      uint32_t col = e.level == LogLevel::Error ? u.theme.error : (e.level == LogLevel::Warning ? u.theme.warning : u.theme.text_dim);
      int a = u.font.line_height() - u.px(4);
      u.draw_icon(ic, {row.x + u.px(6), row.y + (rh - a) / 2, a, a}, col);
      std::string ts = strprintf("[%02d:%02d] ", (int)(e.time / 60) % 60, (int)e.time % 60);
      u.label({row.x + u.px(12) + a, row.y, row.w - a - u.px(60), rh}, ts + e.text, e.level == LogLevel::Info ? u.theme.text : col);
      if (lines[i].count > 1) u.label({row.x, row.y, row.w - u.px(10), rh}, std::to_string(lines[i].count), u.theme.text_dim, ui::Align::Right);
      if (u.hovered(row) && in.pressed[0]) console_sel_ = i;
      if (u.hovered(row) && in.double_clicked[0] && u.clipboard_set) {
        u.clipboard_set(e.text);
        Log::info("Copied message to clipboard");
      }
    }
    u.end_scroll();
  }
  u.canvas.hline(r.x, r.right(), cmd.y - u.px(2), u.theme.border);
  bool done = false;
  ui::Id cid = u.id("console_cmd");
  u.text_field(cid, cmd, console_input_, &done, "Type a command (help) and press Enter");
  if (u.editing(cid) && (u.in.key_pressed[KEY_UP] || u.in.key_pressed[KEY_DOWN])) {  // (task 0260: the history, as every shell's)
    console_recall(u.in.key_pressed[KEY_UP] ? -1 : 1);
    u.begin_edit(cid, console_input_, false);
    u.in.key_pressed[KEY_UP] = u.in.key_pressed[KEY_DOWN] = false;
  }
  if (done && !console_input_.empty()) {
    if (console_input_.find("blendity:join:") == std::string::npos)
      console_history_.push_back(console_input_);
    console_hist_pos_ = -1;
    std::string c = console_input_;
    console_input_.clear();
    run_console_command(c);
    u.begin_edit(cid, "", false);  // keep focus for the next command
  }
}

/* Up (-1) steps back through the commands typed this session, Down (+1) forward; past the newest the field is empty. */
void Editor::console_recall(int dir) {
  const int n = (int)console_history_.size();
  if (n == 0 || (console_hist_pos_ < 0 && dir > 0)) return;  // (Down at the bottom leaves what is typed, as a shell does)
  const int from = console_hist_pos_ < 0 ? n : console_hist_pos_;
  console_hist_pos_ = std::max(0, std::min(n, from + dir));
  console_input_ = console_hist_pos_ < n ? console_history_[(size_t)console_hist_pos_] : std::string();
  if (console_hist_pos_ >= n) console_hist_pos_ = -1;
}

/* ===================================================================== */
/* Profiler                                                               */
/* ===================================================================== */

/* Task 0159: what the card itself did in the frame, against the time the frame spent in the GPU path. The views'
 * pass times come from the raster device's timestamp queries, F12's and the Camera Preview's from the path tracer's;
 * the read-back is the CPU's timer around the copy. A card without timestamps shows "n/a" beside the wall time. */
void Editor::draw_profiler_gpu(const FrameProfile &fp, const std::function<void(const std::string &, const std::string &)> &stat) {
  const bool views_on_card = fp.gpu_views > 0 || scene_on_gpu_;  // (a frame whose views were all reused still shows the block)
  /* Task 0163: why a view drew on the CPU instead; a slot's last view keeps its reason until the device is chosen again.
   * Listed ahead of the early return: a view the card refused adds nothing to gpu_views, and that is the case it is for. */
  for (int k = 0; k < gpu::Raster::kSlots; k++) {
    if (gpu_slot_reason_[k].empty()) continue;
    const RenderTarget *rt = gpu_slot_rt_[k];
    const char *view = rt == &scene_rt_ ? "Scene view" : rt == &game_rt_ ? "Game view" : rt == &cam_preview_rt_ ? "Camera Preview" : "A view";
    stat(strprintf("%s on the CPU", view), gpu_slot_reason_[k]);
  }
  if (!views_on_card && !rendering_ && !cam_preview_rendered_) return;
  if (views_on_card) draw_profiler_gpu_views(fp, stat);
  if (rendering_ && render_job_ && render_job_->traced) draw_profiler_gpu_tracer(strprintf("%s render", key("render.image").c_str()).c_str(), render_stats(), render_time_ * 1000.0, "the render so far", stat);  // (round 412: the worker's published copy)
  if (cam_preview_rendered_) draw_profiler_gpu_tracer("Camera Preview", cam_preview_pt_.stats(), frame_ms_, "the frame", stat);
}

void Editor::draw_profiler_gpu_views(const FrameProfile &fp, const std::function<void(const std::string &, const std::string &)> &stat) {
  const double busy = fp.gpu_busy_ms(), wait = std::max(0.0, fp.ms_gpu - busy - fp.ms_gpu_readback);
  const bool stamps = busy > 0.0 || fp.ms_gpu == 0.0;
  stat("GPU views: the GPU path (wall)", strprintf("%.2f ms", fp.ms_gpu));
  stat("GPU views: busy (shadow / g-buffer / lighting)", stamps ? strprintf("%.2f ms (%.2f / %.2f / %.2f)", busy, fp.ms_gpu_shadow, fp.ms_gpu_gbuffer, fp.ms_gpu_lighting) : std::string("n/a (no timestamps)"));
  stat("GPU views: copies out + fence / wait", strprintf("%.2f ms / %.2f ms", fp.ms_gpu_readback, wait));  // (the wait: the GPU path's rest - gathering, uploads, the CPU's recording)
  stat("GPU busy in the frame", stamps && frame_ms_ > 0.0 ? strprintf("%.0f %% of %.2f ms", 100.0 * busy / frame_ms_, frame_ms_) : std::string("n/a"));
  stat("GPU views: the CPU's share (instances / corners / see-through / the render call)",  // (round 415, ADR 0109)
       strprintf("%.2f / %.2f / %.2f / %.2f ms", fp.ms_gpu_instances, fp.ms_gpu_corners, fp.ms_gpu_see, fp.ms_gpu_render));
  stat("GPU views: instance arrays kept / gathered; meshes left waiting this frame / in the queue", strprintf("%llu / %llu; %llu / %zu", (unsigned long long)fp.instances_kept, (unsigned long long)fp.instances_built, (unsigned long long)fp.mesh_deferred, mesh_queue_));  // (round 458)
  stat("GPU views: corner blocks sent / held; lights left out of the views", strprintf("%llu / %.1f MB; %llu", (unsigned long long)fp.gpu_corner_uploads, (double)gpu_corner_floats_ * 4.0 / 1048576.0, (unsigned long long)fp.lights_culled));
  if (fp.filters_on_card) stat("GPU views: camera filters run on the card", strprintf("%llu view(s)", (unsigned long long)fp.filters_on_card));  // (round 416, ADR 0110)
  for (int k = 0; k < gpu::Raster::kSlots; k++) {  // (round 414, ADR 0108: what the card drew differently from the CPU, per view)
    if (gpu_slot_approx_[k].empty() || !gpu_view_) continue;
    const RenderTarget *rt = gpu_slot_rt_[k];
    const char *view = rt == &scene_rt_ ? "Scene view" : rt == &game_rt_ ? "Game view" : rt == &cam_preview_rt_ ? "Camera Preview" : "A view";
    stat(strprintf("%s approximated on the card", view), gpu_slot_approx_[k]);
  }
  if (fp.gpu_approximated) stat("GPU views: instances approximated", strprintf("%llu (%s stays exact)", (unsigned long long)fp.gpu_approximated, key("render.image").empty() ? "Render Image" : key("render.image").c_str()));
}

/* A path tracer's card time: busy and wait inside its submissions, and the busy share of `wall_ms` (the whole render
 * for F12, the frame for the Camera Preview) - the card sits idle between submissions, which the submissions' own
 * wait never shows. */
void Editor::draw_profiler_gpu_tracer(const char *what, const PTStats &s, double wall_ms, const char *of_what, const std::function<void(const std::string &, const std::string &)> &stat) {
  const std::string key = strprintf("%s: GPU busy / wait in its submissions", what);
  if (s.gpu_busy_ms < 0.0) {
    stat(key, s.render_ms > 0.0 ? "n/a (the CPU, or no timestamps)" : "-");
    return;
  }
  stat(key, strprintf("%.0f ms / %.0f ms", s.gpu_busy_ms, s.gpu_wait_ms));
  const double cards = (double)std::max<size_t>(1, s.gpu_samples.size());  // (the busy is every card's, summed: a share per card)
  if (wall_ms > 0.0) stat(strprintf("%s: GPU busy over %s%s", what, of_what, cards > 1 ? " (a card's average)" : ""), strprintf("%.0f %% of %.0f ms", 100.0 * s.gpu_busy_ms / (wall_ms * cards), wall_ms));
}

/* Round 468 (task 0444): where the last frame's posing went - the skin, the constraints, the clip, Record, the undo step
 * and the rest of what a rig costs a frame. Shown only when a frame in the last second did posing work, so a scene
 * without rigs shows nothing new. The parts nest in each other and in the frame (not to add up); a row is listed when it
 * is not zero. `perf status` and `--windowed-check` print the same lists. */
void Editor::draw_profiler_posing(const std::function<void(const std::string &, const std::string &)> &stat) {
  if (clock_now() - pose_work_at_ > 1.0) return;
  stat("Posing (the last frame)", "parts nest in each other: not to add up");
  for (const auto &[name, ms] : posing_parts(prof_last_, pose_last_, mesh_last_)) {
    const std::string n = name;
    if (ms <= 0.0 || n == "scene view" || n == "game view" || n == "gpu path" || n == "ui" || n.rfind("window ", 0) == 0) continue;  // (the frame's own rows are above)
    stat("Posing: " + n, strprintf("%.2f ms", ms));
  }
  for (const auto &[name, v] : posing_counts(prof_last_, pose_last_, mesh_last_))
    if (v > 0.0) stat(std::string("Posing count: ") + name, strprintf("%.0f", v));
}

void Editor::draw_profiler(const Recti &r) {
  auto &u = ui_;
  ui::Id sid = u.id("prof_scroll");
  static int content_h = 0;
  int off = u.begin_scroll(sid, r, content_h);
  ui::Layout lay{{r.x + u.px(10), r.y, r.w - u.px(30), r.h}, r.y + u.px(8) - off};
  lay.row_h = u.row_h();
  u.label(lay.row(), "CPU time (ms) - editor frame (blue) and raster pass (orange)", u.theme.text_bright);
  Recti graph = lay.row(u.px(120));
  u.frame(graph, u.theme.canvas_bg, u.theme.border, u.px(3));
  float maxv = 33.3f;
  for (float v : frame_history_) maxv = std::max(maxv, v * 1.1f);
  auto plot = [&](const std::vector<float> &hist, uint32_t col, bool raster) {
    for (size_t i = 1; i < hist.size(); i++) {
      // The history stores zero when the frame supplies no raster timing.
      if (raster && (hist[i - 1] <= 0 || hist[i] <= 0)) continue;
      float x0 = graph.x + (i - 1) * graph.w / 240.0f, x1 = graph.x + i * graph.w / 240.0f;
      float y0 = graph.bottom() - hist[i - 1] / maxv * graph.h, y1 = graph.bottom() - hist[i] / maxv * graph.h;
      u.canvas.line(x0, y0, x1, y1, col, 1.5f);
    }
  };
  for (float ref : {16.67f, 33.3f}) {
    int yy = graph.bottom() - (int)(ref / maxv * graph.h);
    u.canvas.hline(graph.x, graph.right(), yy, Color::hex(0x555555));
    const int ty = yy - u.font.line_height() < graph.y + u.px(2) ? yy + u.px(2) : yy - u.font.line_height();  // (task 0293: inside the graph, under its title)
    u.canvas.text(u.font, graph.x + u.px(4), ty, ref < 20 ? "60 FPS" : "30 FPS", u.theme.text_dim);
  }
  plot(frame_history_, Color::hex(0x5AA0E6), false);
  plot(raster_history_, u.theme.accent, true);
  lay.space(u.px(8));
  draw_budget(lay);  // (round 355: what the scene or the selection costs against a target; below the graph - review 355)

  const RasterStats &s = scene_stats_;
  lay.space(u.px(6));
  u.label(lay.row(), "Scene view render breakdown (last frame)", u.theme.text_bright);
  auto stat = [&](const std::string &k, const std::string &v, const char *tip = nullptr) {
    Recti row = lay.row();
    if (u.record_buttons) u.button_rects[k] = row;  // (tests find a row by its name, as a button by its label)
    u.label({row.x, row.y, row.w / 2, row.h}, k, u.theme.text_dim);
    u.label({row.x + row.w / 2, row.y, row.w / 2, row.h}, v);
    if (!tip) return;
    u.mark_widget(row);  // (round 509: the row is the control; what it measures is its tooltip)
    u.tooltip(tip);
  };
  stat("Vertex stage", raster_display::stage_time(s, s.ms_vertex), "Moving every vertex to clip space and lighting it, on the CPU.");
  stat("Clip / cull / bin", raster_display::stage_time(s, s.ms_setup), "Clipping triangles to the view, dropping the ones that face away or are off screen, and sorting the rest into screen tiles.");
  stat("  of it binning (CPU, all threads)", raster_display::stage_time(s, s.ms_bin), "The part of that spent sorting triangles into tiles, shared across all the worker threads.");
  stat("Raster (tiles)", raster_display::stage_time(s, s.ms_raster), "Filling each tile's pixels: coverage, depth and shading, one tile per worker at a time.");
  stat("Total 3D", raster_display::stage_time(s, s.ms_total));
  stat("Editor frame (incl. UI)", strprintf("%.2f ms", frame_ms_));
  if (raster_display::measured(s)) {
    stat("Triangles submitted / rasterized", strprintf("%zu / %zu", s.tris_submitted, s.tris_rasterized));
    stat("Objects submitted / frustum-culled", strprintf("%d / %d", s.objects_submitted, s.objects_culled));
  } else {
    stat("Triangles submitted", strprintf("%zu", s.tris_submitted));
    stat("Objects submitted", strprintf("%d", s.objects_submitted));
  }
  stat("Worker threads", strprintf("%d", JobSystem::global().thread_count()));
  stat("Scene memory (approx.)", format_bytes(scene_->memory_bytes()));
  stat("Undo steps", strprintf("%zu", undo_.size()));

  /* Where the last frame went, and what the render caches saved (ADR 0009). */
  lay.space(u.px(6));
  u.label(lay.row(), "Editor frame breakdown (last frame)", u.theme.text_bright);
  const FrameProfile &fp = prof_last_;
  stat("Scene view 3D (of it overlays)", strprintf("%.2f ms (%.2f ms)", fp.ms_scene3d, fp.ms_overlays));
  stat("Game view / Camera Preview", strprintf("%.2f ms / %.2f ms", fp.ms_game, fp.ms_preview));
  stat("Shadow map", fp.shadow_renders ? strprintf("%.2f ms (rendered)", fp.ms_shadow) : std::string("reused"));
  stat("UI / present", strprintf("%.2f ms / %.2f ms", fp.ms_ui, fp.ms_present));
  stat("Views rendered / reused", strprintf("%llu / %llu", (unsigned long long)fp.view_renders, (unsigned long long)fp.view_cache_hits));
  draw_profiler_gpu(fp, stat);
  /* Task 0083: what the frames are really apart (the rate the screen sees, cap and timer included), and the parts
   * an Edit Mode drag pays for. */
  if (frame_stamps_.size() >= 2) {
    std::vector<double> gaps;
    for (size_t k = 1; k < frame_stamps_.size(); k++) gaps.push_back((frame_stamps_[k] - frame_stamps_[k - 1]) * 1000.0);
    double mean = 0;
    for (double g : gaps) mean += g;
    mean /= (double)gaps.size();
    std::sort(gaps.begin(), gaps.end());
    const size_t p95 = std::min(gaps.size() - 1, (size_t)std::ceil(0.95 * (double)gaps.size()) - 1);  // (nearest rank)
    stat("Between frames (last second)", strprintf("%.1f ms on average, 95%% within %.1f ms", mean, gaps[p95]));
  }
  stat("Draw items / scene hashes", strprintf("%.2f ms / %.2f ms (%llu)", fp.ms_collect, fp.ms_hash, (unsigned long long)fp.scene_hashes));
  stat("Scene hashes kept / missed", strprintf("%llu / %llu", (unsigned long long)fp.scene_hash_reuses, (unsigned long long)fp.scene_hash_misses));  // (round 435, ADR 0115)
  stat("Edit Mode: operator / mesh writes / overlap check", strprintf("%.2f ms / %.2f ms / %.2f ms", fp.ms_edit_op, fp.ms_edit_apply, fp.ms_overlap));
  stat("Lighting key / snapping", strprintf("%.2f ms (%llu) / %.2f ms", fp.ms_lighting_key, (unsigned long long)fp.lightmap_key_hashes, fp.ms_snap_pick));
  const MeshCounts &mc = mesh_last_;
  stat("Mesh copies / render meshes built / moved in place",
       strprintf("%llu (%.1f ms) / %llu (%.1f ms) / %llu (%.1f ms)", (unsigned long long)mc.copies, mc.ms_copies, (unsigned long long)mc.full_builds,
                 mc.ms_full_builds, (unsigned long long)mc.in_place, mc.ms_in_place));
  stat("Tangents / edge tables built", strprintf("%llu (%.1f ms) / %llu (%.1f ms)", (unsigned long long)mc.tangent_builds, mc.ms_tangents,
                                                   (unsigned long long)mc.edge_builds, mc.ms_edges));
  draw_profiler_posing(stat);
  lay.space(u.px(6));
  u.label(lay.row(), "Last completed lighting bake (this session)", u.theme.text_bright);
  const BakeTimes &bake = last_bake_times_;
  if (bake.total_ms > 0 || bake.texels) {
    stat("Worker elapsed", strprintf("%.1f ms", bake.total_ms), "Time on the bake worker, including waits and saving. Device times may overlap.");
    stat("Apply on editor thread", strprintf("%.1f ms", bake.land_ms));
    const std::string split = strprintf("%zu CPU / %zu GPU", bake.texels - std::min(bake.texels, bake.gpu_texels), bake.gpu_texels);
    const std::string tip = "Lightmap texels processed by each path. " + split +
                            (bake.gpu_cards.empty() ? "" : "\n" + bake.gpu_cards);
    stat("Lightmap texels", split, tip.c_str());
  }
  else u.label(lay.row(), "No completed bake yet", u.theme.text_dim);

  lay.space(u.px(6));
  draw_performance_settings(&lay);

  lay.space(u.px(6));
  u.label(lay.row(), "Renderer options (toggle to see the cost of each optimization)", u.theme.text_bright);
  u.toggle_row(lay.row(), "Multithreaded tiles (GEA Vol. I ch. 4)", raster_opt_.multithreaded);
  u.toggle_row(lay.row(), "Back-face culling (FoCG ch. 9.4)", raster_opt_.backface_culling);
  u.toggle_row(lay.row(), "Frustum culling (FoCG ch. 9.4 / GEA Vol. II 11.5)", raster_opt_.frustum_culling);
  u.toggle_row(lay.row(), "Uniform materials once per triangle", raster_opt_.uniform_shading);
  u.toggle_row(lay.row(), "8 pixels at a time (AVX2)", raster_opt_.simd_shading);
  Recti tr = lay.row();
  u.label({tr.x, tr.y, tr.w / 2, tr.h}, "Tile size (px)");
  static const char *tiles[] = {"16", "32", "64", "128", "256"};
  int ti = raster_opt_.tile_size <= 16 ? 0 : raster_opt_.tile_size <= 32 ? 1 : raster_opt_.tile_size <= 64 ? 2 : raster_opt_.tile_size <= 128 ? 3 : 4;
  if (u.combo(u.id("tile"), {tr.x + tr.w / 2, tr.y, u.px(100), tr.h}, ti, tiles, 5)) raster_opt_.tile_size = std::atoi(tiles[ti]);

  lay.space(u.px(6));
  u.label(lay.row(), "Live stress test", u.theme.text_bright);
  Recti sr = lay.row(u.row_h() + u.px(2));
  u.label({sr.x, sr.y, u.px(70), sr.h}, "Count");
  u.int_field(u.id("stress_n"), {sr.x + u.px(70), sr.y, u.px(90), sr.h}, stress_count_, 1, 200000);
  static const char *kinds[] = {"Sphere", "Cube", "Icosphere", "Torus"};
  u.combo(u.id("stress_kind"), {sr.x + u.px(170), sr.y, u.px(110), sr.h}, stress_kind_, kinds, 4);
  if (u.button({sr.x + u.px(290), sr.y, u.px(90), sr.h}, "Spawn")) spawn_stress_grid(stress_count_, kinds[stress_kind_]);
  u.tooltip("Creates a grid of objects that share one mesh, then watch the graph.\nFull headless suite: blendity_stress (see README).");
  if (u.button({sr.x + u.px(388), sr.y, u.px(110), sr.h}, "Benchmark")) run_console_command("report bench 20");
  u.tooltip("Renders the Scene view 20x with each optimization disabled in turn; the results open in a report.");
  lay.space(u.px(20));
  content_h = lay.y + off - r.y;
  u.end_scroll();
}

/* ===================================================================== */
/* Render window (Blender: Render Result + Render/Output/World properties;
 * Unity: Lighting window + Recorder)                                     */
/* ===================================================================== */

// A clipped camera name or output path is still available in full on hover.
static void output_row(ui::Context &u, ui::Layout &lay, const std::string &text) {
  const Recti r = lay.row();
  u.label(r, text, u.theme.text_dim);
  u.tooltip(text);
}

/* Unity's Lighting window (Window > Rendering > Lighting): Generate Lighting, the baked data, and the
 * settings it bakes with (task 0012). */
void Editor::draw_lighting_window(const Recti &r) {
  auto &u = ui_;
  u.canvas.fill_rect(r, u.theme.pane);
  static int content_h = 0;
  int off = u.begin_scroll(u.id("lighting_window"), r, content_h);
  ui::Layout lay{{r.x + u.px(8), r.y, r.w - u.px(20), r.h}, r.y + u.px(8) - off};
  lay.row_h = u.row_h();
  auto header = [&](const char *t) {
    Recti h = lay.row(u.row_h() + u.px(4));
    u.canvas.fill_rect({r.x, h.y, r.w, h.h}, u.theme.header);
    u.label({h.x + u.px(4), h.y, h.w, h.h}, t, u.theme.text_bright);
  };
  const bool can_add_probe = !playing_ && !baking_ && !collaboration_view_only();
  if (u.button_enabled(lay.row(), "Add Reflection Probe", can_add_probe,
                       "Adding a reflection probe requires an editable scene outside playback and baking."))
    create_object("Reflection Probe");
  if (can_add_probe) u.tooltip("Add a reflection probe to capture the surroundings for reflective surfaces.");
  /* Round 509: the two buttons go side by side when their labels fit so, one under the other when they do not. */
  const std::vector<Recti> bc = u.button_cells(lay, {baking_ ? "Cancel" : "Generate Lighting", "Clear Baked Data"}, u.row_h() + u.px(8), 0, u.row_h() + u.px(6));
  const Recti &gen_r = bc[0], &clear_r = bc[1];
  if (baking_) {
    if (u.button(gen_r, "Cancel", true, Icon::Pause)) bake_cancel();
  }
  else if (u.button_enabled(gen_r, "Generate Lighting", !playing_ && scene_->lighting.baked_gi && !unity_lighting_job_,
                            playing_ ? "Not while playing: stop Play first." : unity_lighting_job_ ? "Not while Unity reads its lightmaps." : "Baked Global Illumination is off (the Lightmapping Settings below).", false, Icon::Lightbulb))
    bake_start();
  if (baking_) u.tooltip("Stop this bake and keep the existing lightmaps. Finished Light Volumes and Reflection Probes can still apply.");
  else u.tooltip("Bakes the Baked and Mixed lights, the sky and their bounces into lightmaps for objects marked\n"
            "Contribute GI (MeshRenderer). Saved next to the scene, in a folder with the scene's name.");
  if (u.button_enabled(clear_r, "Clear Baked Data", !lighting_data_.empty() || !probes_.empty(), "Nothing baked.", false, Icon::Close)) bake_clear();
  u.tooltip("Removes the lightmaps (to the trash) and goes back to realtime ambient light.");
  if (!unity_lighting_scene_.empty()) {  // (round 400: a scene from Unity - its own bake, read by Unity)
    Recti ur = lay.row(u.row_h() + u.px(4));
    const bool running = unity_lighting_job_ != nullptr;
    const int bw = std::min(gen_r.w, (ur.w - u.px(8)) / 2);  // (half the row at most: the note beside it stays on the panel when the pair above is stacked)
    if (u.button_enabled({ur.x, ur.y, bw, ur.h}, running ? "Reading Unity's..." : "Use Unity's Lightmaps", !running && !baking_ && !playing_,
                         running ? "Unity is reading them in the background." : baking_ ? "Not while baking." : "Not while playing.", false, Icon::Lightbulb))
      read_unity_lighting_cmd(false);
    u.tooltip("Shows the lightmaps Unity baked for this scene: your installed Unity opens it in a scratch project and reports\n"
              "each object's lightmap; Generate Lighting replaces them with Blendity's own bake.");
    u.label({ur.x + bw + u.px(8), ur.y, bw, ur.h}, lighting_from_unity_ ? "Shown: Unity's bake" : "", u.theme.text_dim);
  }
  if (baking_) {
    Recti pr = lay.row(u.px(6));
    u.canvas.fill_round_rect(pr, u.px(3), u.theme.well);
    u.canvas.fill_round_rect({pr.x, pr.y, (int)(pr.w * baker_.progress()), pr.h}, u.px(3), u.theme.accent);
    u.redraw = true;
  }
  {
    /* Task 0020: Update Lighting and the rough preview. */
    std::string update_label = lighting_update_requested_ ? std::string("Updating...") : with_key("Update Lighting", "lighting.update");
    const bool pv = scene_->lighting.preview;
    const std::string preview_label = pv ? "Preview Lighting: On" : "Preview Lighting: Off";
    if (!lighting_update_requested_ && u.font.text_width(update_label) > lay.area.w - lay.indent - u.px(8))
      update_label = "Update Lighting";
    const std::string update_key = key("lighting.update");
    std::string update_help = lighting_update_requested_ ? "A lighting update is already queued"
                                                         : "Refresh realtime lightmaps and live probes";
    if (!update_key.empty()) update_help += " (" + update_key + ")";
    const auto action = workspace_controls(lay, "lighting", {
      {"update", update_label, update_help + ".", false, lighting_update_requested_, !lighting_update_requested_},
      {"preview", preview_label, "Preview a rough bake while editing. This preview is never saved.", false, pv},
      {"render", "Open Render", "Inspect the camera output and render settings.", true}});
    if (action == "update") lighting_update();
    if (action == "preview") command(pv ? "lighting preview off" : "lighting preview on");
    if (action == "render") dock_open(WindowKind::Render);
    std::string status = lighting_manual() ? "Manual lighting updates (lighting stays as last computed until you update)"
                                           : "Automatic lighting updates (Realtime GI follows every change)";
    const bool preview_baking = pv && preview_running_;
    if (pv) {
      if (preview_baking) status += strprintf("  -  Preview: baking %d samples", preview_stage_ <= 0 ? 32 : preview_stage_ == 1 ? 64 : 256);
      else if (preview_samples_) status += strprintf("  -  Preview: %d samples", preview_samples_);
      else status += "  -  Preview: waiting";
    }
    // The tooltip's dwell timer keys off its text. Keep the changing percentage on the row.
    u.label(lay.row(), preview_baking ? status + strprintf(" (%.0f%%)", preview_baker_.progress() * 100.0) : status,
            u.theme.text_dim);
    u.tooltip(status);
  }
  // Keep the counts beside the update status, ahead of output paths and transient bake messages.
  {
    size_t contributing = 0;
    scene_->for_each([&](GameObject &g) {
      if (auto *mr = g.get<MeshRenderer>())
        if (mr->enabled && mr->contribute_gi && g.active_in_hierarchy()) contributing++;
    });
    int side = lighting_data_.pages.empty() ? 0 : lighting_data_.pages[0].width;
    const std::string summary = strprintf("Contribute GI: %zu objects   Lightmaps: %zu x %d px   Baked: %zu objects", contributing,
                                          lighting_data_.pages.size(), side, lighting_data_.entries.size());
    u.label(lay.row(), summary, u.theme.text_dim);
    u.tooltip(summary);
  }
  const std::string dir = lighting_dir();
  output_row(u, lay, dir.empty() ? "Bake output: save the scene to keep it" : "Bake output: " + dir);
  output_row(u, lay, strprintf("Current data: %zu lightmaps, %zu probes", lighting_data_.pages.size(), probes_.probe_count()));
  if (baking_ && bake_job_ && bake_job_->phase.load() == 5)
    u.label(lay.row(), strprintf("Uploading lightmaps to GPU (%.0f%%)", 100.0f * bake_job_->progress.load()), u.theme.accent);
  else if (baking_ && bake_job_ && bake_job_->phase.load() == 4)
    u.label(lay.row(), "Waiting to apply baked lighting", u.theme.accent);
  else if (!bake_status_.empty()) u.label(lay.row(), bake_status_, baking_ ? u.theme.accent : u.theme.text_dim);
  if (!baking_ && lighting_out_of_date())
    u.label(lay.row(), lighting_manual() ? "Lighting out of date: the last lighting stays up until Generate Lighting (moved objects keep their maps)."
                                         : "Lighting out of date: objects changed since the bake keep realtime ambient.",
            u.theme.warning);
  else if (!baking_ && frozen_out_of_date())
    u.label(lay.row(), "Realtime GI out of date: Update Lighting (" + key("lighting.update") + ") brings it up to date.", u.theme.warning);
  {
    std::string why;
    const bool live = live_gi_needed(&why);
    if (live && scene_stats_.ms_gi > 0.0) why += strprintf("  -  %.1f ms a Scene view render", scene_stats_.ms_gi);
    if (live && !gi_gpu_name_.empty() && !gi_gpu_failed_) why += "  -  gathers on " + gi_gpu_name_;
    u.label(lay.row(), why, live ? u.theme.text : u.theme.text_dim);
    u.tooltip("Realtime GI only traces what the bake doesn't hold: no bake, objects or lights changed since it\n"
              "(Auto Generate re-bakes), or a Realtime Directional Light. Otherwise the views cost what a bake does.");
  }
  lay.space(u.px(6));
  header("Lightmapping Settings");
  {
    InspectorReflector ir(*this, u, lay);
    u.push_id("lighting");
    scene_->lighting.reflect(ir);
    u.pop_id();
    if (ir.changed) mark_changed("Lighting Settings");
    u.label(lay.row(), "Emissive meshes: sampled at every texel, like lights (task 0157)", u.theme.text_dim);
  }
  lay.space(u.px(6));
  header("Environment");
  {
    InspectorReflector ir(*this, u, lay);
    u.push_id("lighting_world");
    scene_->environment.reflect(ir);
    u.pop_id();
    if (ir.changed) {
      mark_changed("World Settings");
    }
  }
  lay.space(u.px(6));
  u.label(lay.row(), "Light Mode is on each Light; Contribute GI on each MeshRenderer.", u.theme.text_dim);
  lay.space(u.px(16));
  content_h = lay.y + off - r.y;
  u.end_scroll();
}

void Editor::draw_render_window(const Recti &r) {
  auto &u = ui_;
  int lw = std::min(u.px(340), r.w * 2 / 5);
  Recti left{r.x, r.y, lw, r.h};
  Recti right{r.x + lw + 1, r.y, r.w - lw - 1, r.h};
  u.canvas.fill_rect(left, u.theme.pane);
  u.canvas.vline(left.right(), left.y, left.bottom(), u.theme.border);

  /* ---- settings column ---- */
  static int content_h = 0;
  int off = u.begin_scroll(u.id("render_settings"), left, content_h);
  ui::Layout lay{{left.x + u.px(8), left.y, left.w - u.px(20), left.h}, left.y + u.px(8) - off};
  lay.row_h = u.row_h();
  // Reserve space for Restart even before rendering so the controls stay in place.
  const auto cells = u.button_cells(lay, {"Restart", "Preview", "Stop", "Save..."}, u.row_h() + u.px(8));
  if (u.button(cells[0], rendering_ && !render_preview_ ? "Restart" : "Render", false, Icon::Camera)) start_final_render();  // (F12 renders in Play too: no reason to refuse here)
  u.tooltip("Render Image (" + key("render.image") + ") from the camera shown below. If none is enabled, Render uses the Scene view.");
  if (u.button(cells[1], "Preview", render_preview_ && render_has_result_, Icon::Eye)) start_final_render(true);
  u.tooltip(strprintf("A quick look before rendering: %d%% of the resolution, %d samples (Preview settings below).\n"
                      "Turn on Live Preview to update it whenever the scene changes.",
                      scene_->render.preview_percent, scene_->render.preview_samples));
  if (u.button_enabled(cells[2], "Stop", rendering_, "Nothing is rendering.", false, Icon::Pause) && rendering_) render_stop();
  if (u.button_enabled(cells[3], "Save...", render_has_result_ && render_img_.width > 0, ("Nothing rendered yet: Render first (" + key("render.image") + ").").c_str(), false, Icon::File)) defer([this] { save_render(); });
  u.tooltip("Choose a file to save the displayed image. The suggested folder is Renders/.");
  GameObject *active = nullptr;
  int image_w, image_h;
  render_size(scene_->render, main_camera(*scene_, &active), false, image_w, image_h);
  output_row(u, lay, "Next camera: " + render_source_name(active));
  output_row(u, lay, strprintf("Full render: %dx%d - Save to Renders/ or choose a folder", image_w, image_h));
  if (rendering_ && !render_prefetch_) output_row(u, lay, "Running: " + render_source_);
  else if (render_has_result_ && render_partial_) output_row(u, lay, "Partial image: " + render_source_);
  output_row(u, lay, last_completed_render_.empty() ? "Last completed: none" : "Last completed: " + last_completed_render_);
  {
    /* Camera sequence: a shot list rendered one camera after another. */
    const std::vector<GameObject *> cams = sequence_cameras();
    Recti sr = lay.row(u.row_h() + u.px(6));
    const std::string count = seq_.active ? strprintf("%zu / %zu", std::min(seq_.index + 1, seq_.cams.size()), seq_.cams.size())
                                          : strprintf("%zu camera%s", cams.size(), cams.size() == 1 ? "" : "s");
    const std::string action = seq_.active ? "Stop" : "Render";
    std::string caption = action + " Camera Sequence (" + count + ")";
    if (u.font.text_width(caption) + 2 * u.px(4) > sr.w) caption = action + " Sequence (" + count + ")";
    if (u.font.text_width(caption) + 2 * u.px(4) > sr.w) caption = action + " Sequence";
    if (u.button(sr, caption, seq_.active, seq_.active ? Icon::Pause : Icon::Camera)) {
      if (seq_.active) stop_render_sequence();
      else start_render_sequence(seq_folder_.empty() ? std::string() : fs::join(project_root_, seq_folder_));
    }
    u.tooltip(count + "\nRender the scene from every camera with Render in Sequence on (Camera Inspector), in Sequence Order,\n"
              "each saved as NN_<camera>.<format> with these settings, in the Sequence Folder (or Renders/<scene>_sequence_<time>).");
    path_picker_row(lay, "Sequence Folder", "render:seqfolder", seq_folder_, PickKind::Folder, {}, [this](const std::string &p) { seq_folder_ = p; });  // (task 0288)
    u.tooltip("Where Render Camera Sequence saves (a relative folder is inside the project); empty: Renders/<scene>_sequence_<time>.");
    draw_render_animation_button(lay);
    if (!cams.empty() && !seq_.active) {
      std::string names;
      for (size_t k = 0; k < cams.size() && k < 6; k++) names += (k ? ", " : "") + cams[k]->name;
      if (cams.size() > 6) names += strprintf(" and %zu more", cams.size() - 6);
      u.label(lay.row(), "Order: " + names, u.theme.text_dim);
    }
  }
  if (!render_status_.empty()) {
    u.label(lay.row(), render_status_, rendering_ ? u.theme.accent : u.theme.text_dim);
    u.tooltip(render_status_);
  }
  if (const float t = render_progress(); t >= 0.0f) {
    Recti pr = lay.row(u.px(6));
    u.canvas.fill_round_rect(pr, u.px(3), u.theme.well);
    u.canvas.fill_round_rect({pr.x, pr.y, (int)(pr.w * t), pr.h}, u.px(3), u.theme.accent);
    u.redraw = true;
  }
  lay.space(u.px(6));
  auto header = [&](const char *t) {
    Recti h = lay.row(u.row_h() + u.px(4));
    u.canvas.fill_rect({left.x, h.y, left.w, h.h}, u.theme.header);
    u.label({h.x + u.px(4), h.y, h.w, h.h}, t, u.theme.text_bright);
  };
  header("Render Settings");
  {
    /* Resolution presets (Blender: Format presets), with the image's size in
     * megapixels so high resolutions are one click away. */
    struct Res { int w, h; const char *name; };
    static const Res kRes[] = {{640, 360, "nHD"},           {1280, 720, "HD 720p"},        {1920, 1080, "Full HD 1080p"},
                               {2560, 1440, "QHD 1440p"},   {3840, 2160, "4K UHD"},        {4096, 2160, "DCI 4K"},
                               {5120, 2880, "5K"},          {7680, 4320, "8K UHD"},        {1080, 1080, "Square 1:1"},
                               {1080, 1350, "Portrait 4:5"}, {1080, 1920, "Vertical 9:16"}, {2048, 2048, "2K texture"},
                               {4096, 4096, "4K texture"},  {3000, 2000, "Photo 3:2"},     {6000, 4000, "24 MP photo"},
                               {3508, 2480, "A4 at 300 dpi"}, {7016, 4961, "A2 at 300 dpi"}};
    constexpr int kResCount = (int)(sizeof(kRes) / sizeof(kRes[0]));
    static std::vector<std::string> labels;
    static std::vector<const char *> ptrs;
    if (labels.empty()) {
      labels.push_back("Presets...");
      for (const Res &r : kRes) labels.push_back(strprintf("%d x %d  %s  (%.1f MP)", r.w, r.h, r.name, r.w * (double)r.h / 1e6));
      for (const std::string &l : labels) ptrs.push_back(l.c_str());
    }
    RenderSettings &rs0 = scene_->render;
    InspectorReflector pr(*this, u, lay);
    Recti row = lay.row(u.row_h() + u.px(2));
    u.label(pr.label_rect(row), "Resolution Preset");
    int pick = 0;
    for (int k = 0; k < kResCount; k++)
      if (kRes[k].w == rs0.width && kRes[k].h == rs0.height) pick = k + 1;
    if (u.combo(u.id("res_preset"), pr.field_rect(row), pick, ptrs.data(), kResCount + 1) && pick > 0) {
      rs0.width = kRes[pick - 1].w;
      rs0.height = kRes[pick - 1].h;
      rs0.percent = 100;
      mark_changed("Resolution Preset");
    }
    u.tooltip("Common render sizes. MP = megapixels (width x height / 1,000,000):\n"
              "memory and render time grow with it.");
    const int fw = rs0.width * rs0.percent / 100, fh = rs0.height * rs0.percent / 100;
    u.label(lay.row(), strprintf("Output %d x %d = %.2f MP (%.0f MB of float pixels)", fw, fh, fw * (double)fh / 1e6,
                                 fw * (double)fh * 12.0 / (1024.0 * 1024.0)),
            u.theme.text_dim);
  }
  {
    InspectorReflector ir(*this, u, lay);
    u.push_id("rs");
    scene_->render.reflect(ir);
    u.pop_id();
    if (ir.changed) mark_changed("Render Settings");
  }
  lay.space(u.px(6));
  /* Blender: Preferences > System > Cycles Render Devices. Machine-specific,
   * so the ticks live in the editor prefs, not the scene. */
  header("Render Devices");
  {
    const auto *cards = headless_ ? &gpu::devices() : gpu::devices_async();
    static const std::vector<gpu::DeviceInfo> pending;
    const auto &devs = cards ? *cards : pending;
    RenderSettings &rs = scene_->render;
    /* Task 0256: every device choice read in one place, Auto defined once (the fields mirrored keep their own homes too). */
    u.label(lay.row(), "Auto: the GPU when there is one, else the CPU -", u.theme.text_dim);
    u.label(lay.row(), "for the views, the GI and the denoiser alike.", u.theme.text_dim);
    static const char *const kDeviceNames[] = {"Auto", "CPU", "GPU"};
    auto device_combo = [&](const char *id, const char *label, int value, const char *tip) {  // (a row that fits the pane; -1 unchanged)
      Recti row = lay.row(u.row_h() + u.px(4));
      const int lw = std::min(u.px(150), row.w / 2);
      u.label({row.x + u.px(4), row.y, lw, row.h}, label);
      if (u.record_buttons) u.button_rects[std::string("render:") + label] = row;
      int v = value;
      const bool changed = u.combo(u.id(id), {row.x + lw + u.px(4), row.y + u.px(2), std::max(u.px(60), row.w - lw - u.px(12)), row.h - u.px(4)}, v, kDeviceNames, 3);
      u.tooltip(tip);
      return changed ? v : -1;
    };
    const int vd = device_combo("render_viewdev", "Viewport Device", viewport_device_, "Where the Scene and Game views draw (the same setting as Preferences > Viewport Device).");
    if (vd >= 0) {
      set_viewport_device(vd);
      save_prefs();
    }
    const int gd = device_combo("render_gidev", "GI Device", scene_->lighting.gi_device,
                                "Where Realtime GI, realtime lightmaps and live probes run (the Lighting window's field). Generate Lighting uses the render Device above.");
    if (gd >= 0) {
      scene_->lighting.gi_device = gd;
      mark_changed("GI Device");
    }
    const bool gpu_mode = rs.device >= 1;
    auto device_row = [&](const std::string &title, const std::string &detail, bool on, bool enabled) {
      Recti row = lay.row(u.row_h() * 2);
      bool v = on;
      bool clicked = enabled && u.checkbox({row.x + u.px(4), row.y + u.px(2), u.row_h() - u.px(4), u.row_h() - u.px(4)}, v);
      u.label({row.x + u.row_h() + u.px(6), row.y, row.w - u.row_h() - u.px(6), u.row_h()}, title, enabled ? u.theme.text_bright : u.theme.text_dim);
      u.label({row.x + u.row_h() + u.px(6), row.y + u.row_h() - u.px(3), row.w - u.row_h() - u.px(6), u.row_h()}, detail, u.theme.text_dim);
      return clicked;
    };
    if (device_row("CPU", strprintf("%d threads, %s", JobSystem::global().thread_count(), PathTracer::embree_available() && rs.use_embree ? "Embree" : "Blendity BVH"),
                   !gpu_mode || rs.gpu_with_cpu || rs.device == 2, rs.device == 1)) {  // (Auto always uses it)
      rs.gpu_with_cpu = !rs.gpu_with_cpu;
      mark_changed("Render Devices");
    }
    u.tooltip(rs.device == 2 ? "GPU + CPU: the CPU always renders alongside the GPUs, each as fast as it can."
              : gpu_mode     ? "Tick to render on the CPU alongside the GPUs (combined rendering)."
                             : "Set Device to GPU Compute to use the GPUs.");
    for (const gpu::DeviceInfo &d : devs) {
      bool on = !render_devices_off_.count(d.name);
      std::string detail = strprintf("%s, %s, %llu MB, %s", d.vendor.c_str(), d.type.c_str(), (unsigned long long)d.memory_mb,
                                     d.hardware_rt ? (rs.hardware_rt ? "ray tracing hardware" : "ray tracing hardware (off)") : "compute (no RT hardware)");
      if (device_row(d.name, detail, on && gpu_mode, gpu_mode)) {
        if (on) render_devices_off_.insert(d.name);
        else render_devices_off_.erase(d.name);
        save_prefs();
      }
    }
    if (!cards) {
      u.label(lay.row(), "Checking GPU devices...", u.theme.text_dim);
      const double wake = u.time + 0.05;
      u.next_wakeup = u.next_wakeup > 0 ? std::min(u.next_wakeup, wake) : wake;
    }
    else if (devs.empty()) u.label(lay.row(), gpu::compiled_in() ? "No Vulkan GPU found - rendering on the CPU" : "This build has no GPU rendering", u.theme.text_dim);
    else if (!gpu_mode) u.label(lay.row(), "Device is CPU: set it to GPU Compute above to use these", u.theme.text_dim);
    if (const std::string e = render_gpu_error(); !e.empty()) u.label(lay.row(), e, u.theme.warning);
    if (const std::string n = render_gpu_note(); !n.empty()) u.label(lay.row(), "On the CPU: " + n, u.theme.warning);  // (round 331: a fog)
  }
  lay.space(u.px(6));
  header("Environment");
  {  /* Task 0256: one place for the Environment - the Lighting window; this row points there instead of a second copy. */
    Recti row = lay.row(u.row_h() + u.px(4));
    const int bw = u.px(110);
    u.label({row.x + u.px(4), row.y, row.w - bw - u.px(12), row.h}, "Sky, fog, ambient: the Lighting window.", u.theme.text_dim);
    if (u.button({row.right() - bw - u.px(4), row.y + u.px(2), bw, row.h - u.px(4)}, "Open Lighting", false, Icon::Lightbulb)) dock_open(WindowKind::Lighting);
    u.tooltip("The Environment section of the Lighting window: one set of fields, read by the views and the renders alike.");
  }
  lay.space(u.px(6));
  GameObject *owner = nullptr;
  main_camera(*scene_, &owner);
  u.label(lay.row(), owner ? "Camera: " + owner->name : "No camera - rendering from the Scene view", u.theme.text_dim);
  u.label(lay.row(), "Tip: select a camera and switch its Camera Preview to Rendered to preview the path tracer live.", u.theme.text_dim);
  lay.space(u.px(16));
  content_h = lay.y + off - left.y;
  u.end_scroll();

  draw_render_image(right);
}

/* The Render window's picture (task 0188: also alone, in a render-only window): a checker behind, wheel zoom,
 * drag pan (left or middle), double-click fit. */
void Editor::draw_render_image(const Recti &right, int margin) {
  auto &u = ui_;
  if (margin < 0) margin = u.px(20);
  u.canvas.push_clip(right);
  /* Transparency-style checker behind the image. */
  for (int y = right.y; y < right.bottom(); y += u.px(16))
    for (int x = right.x; x < right.right(); x += u.px(16))
      u.canvas.fill_rect({x, y, u.px(16), u.px(16)}, ((x - right.x) / u.px(16) + (y - right.y) / u.px(16)) & 1 ? Color::hex(0x2A2A2A) : Color::hex(0x303030));
  if (!render_has_result_ || render_img_.width == 0) {
    u.label(right, rendering_ ? "Waiting for the first image" : "Press Render (" + key("render.image") + ") or Preview for a quick look",
            u.theme.text_dim, ui::Align::Center);
    u.canvas.pop_clip();
    return;
  }
  const int iw = render_img_.width, ih = render_img_.height;
  float fit = std::min((right.w - margin) / (float)iw, (right.h - margin) / (float)ih);
  if (u.hovered(right) && u.in.wheel_y != 0) {
    if (render_zoom_ <= 0) render_zoom_ = fit;
    render_zoom_ = clampf(render_zoom_ * std::pow(1.2f, u.in.wheel_y), 0.05f, 16.0f);
  }
  if (u.hovered(right) && u.in.pressed[0] && !u.any_active()) render_pan_drag_ = true;  // (task 0257: a left drag that begins on the image pans - a pen has no middle button)
  if (!u.in.down[0]) render_pan_drag_ = false;
  if ((u.hovered(right) && u.in.down[2]) || render_pan_drag_) render_pan_ += Vec2((float)u.in.dx(), (float)u.in.dy());
  if (u.hovered(right) && u.in.double_clicked[0]) { render_zoom_ = 0; render_pan_ = Vec2(0, 0); }
  float sc = render_zoom_ > 0 && margin > 0 ? render_zoom_ : fit;  // (render-only, no margin: always fitted)
  int dw = (int)(iw * sc), dh = (int)(ih * sc);
  int ox = right.x + (right.w - dw) / 2 + (int)render_pan_.x, oy = right.y + (right.h - dh) / 2 + (int)render_pan_.y;
  Recti dst = Recti{ox, oy, dw, dh}.intersect(right);
  render_picture_rect_ = {ox, oy, dw, dh};
  Image *fb = u.canvas.target();
  for (int y = dst.y; y < dst.bottom(); y++) {
    int sy = std::min(ih - 1, (int)((y - oy) / sc));
    const uint32_t *src = render_img_.row(sy);
    uint32_t *drow = fb->row(y);
    if (!render_transparent_)
      for (int x = dst.x; x < dst.right(); x++) drow[x] = src[std::min(iw - 1, (int)((x - ox) / sc))];
    else
      for (int x = dst.x; x < dst.right(); x++) {  // Film > Transparent: over a checkerboard, as Blender's Image Editor
        const uint32_t c = src[std::min(iw - 1, (int)((x - ox) / sc))], a = c >> 24;
        const uint32_t chk = (((x - ox) / u.px(8)) + ((y - oy) / u.px(8))) & 1 ? 0x99u : 0x66u;
        auto mix = [&](uint32_t v) { return (v * a + chk * (255 - a) + 127) / 255; };
        drow[x] = 0xFF000000u | mix(c >> 16 & 255) << 16 | mix(c >> 8 & 255) << 8 | mix(c & 255);
      }
  }
  u.canvas.rect_outline({ox - 1, oy - 1, dw + 2, dh + 2}, Color::hex(0x101010));
  if (render_preview_) {
    Recti badge{right.x + u.px(8), right.y + u.px(8), u.font.text_width("PREVIEW") + u.px(12), u.row_h()};
    u.canvas.fill_round_rect(badge, u.px(3), Color::hex(0xE87D0D, 220));
    u.label(badge, "PREVIEW", 0xFF000000u, ui::Align::Center);
  }
  u.label({right.x + u.px(8), right.bottom() - u.row_h() - u.px(4), right.w, u.row_h()},
          strprintf("%d x %d  |  %.0f%%  |  wheel zoom, drag pan, double-click fit", iw, ih, sc * 100.0f), u.theme.text_dim);
  u.canvas.pop_clip();
}

/* File > Export's options: the side panel of Blender's export dialogs. Drawn
 * inside the Export popup; its height is measured for the next frame. */
void Editor::draw_export_options() {
  auto &u = ui_;
  Recti area = u.popup_row(std::max(export_panel_h_, u.row_h()));
  ui::Layout lay{{area.x + u.px(6), area.y, area.w - u.px(12), area.h}, area.y + u.px(2)};
  lay.row_h = u.row_h();
  InspectorReflector ir(*this, u, lay);
  const ExportOptions before = export_opts_;
  export_opts_.reflect(ir);
  if (export_opts_.format != before.format) {
    /* A new format starts from its own defaults (Blender remembers these per format). */
    ExportOptions o = export_defaults(export_opts_.format);
    o.selection_only = before.selection_only;
    o.apply_modifiers = before.apply_modifiers;
    o.scale = before.scale;
    o.keep_transforms = before.keep_transforms;  // (review 375: GLB and glTF both keep it)
    export_opts_ = o;
  }
  const auto warning = export_loss_summary(export_opts_);
  const auto row = lay.row();
  u.label(row, warning, u.theme.warning);
  u.mark_widget(row);
  u.tooltip(warning);
  export_panel_h_ = lay.y - area.y + u.px(2);
}


/* Edit Mode's Dimensions (Blender's Transform panel, N): the selected vertices' size, X / Y / Z, in the world's axes or
 * the object's. Typing one scales the selection about its median to that size (the redoable operator `dimensions`, so
 * F9 re-runs it); dragging a field amends one operator instead of starting one a frame. */
void Editor::draw_edit_dimensions(ui::Layout &lay) {
  auto &u = ui_;
  GameObject *g = edit_object();
  MeshPtr *mp = edit_mesh_ptr();
  if (!g || !mp || !*mp) return;
  if (!u.in.down[0]) dims_drag_ = dims_refused_ = false;
  const EditDims &d = edit_dimensions(*g, **mp);
  const bool any = d.count > 0;
  const Vec3 size = dims_local_ ? d.local_size : d.global_size;  // (a copy: the cache is rebuilt by the edit below)
  u.push_id("dimensions");
  Recti hr = lay.row(u.row_h() + u.px(2));
  u.label({hr.x + u.px(4), hr.y, hr.w / 2 - u.px(8), hr.h}, "Dimensions", u.theme.accent);
  static const char *kFrames[] = {"Global", "Local"};
  int frame = dims_local_ ? 1 : 0;
  if (u.combo(u.id("frame"), {hr.x + hr.w / 2, hr.y, hr.w / 2 - u.px(6), hr.h}, frame, kFrames, 2)) dims_local_ = frame == 1;
  const std::string adjust = shortcut_text("edit.adjust_last");  // (F9; Ctrl+F9 in Maya's preset, whose F9 is Vertex mode)
  u.tooltip(std::string("The size of the selected vertices. Global: along the world's axes, in world units. Local: along the object's own\n"
                        "axes, in the object's units (Blender: the Transform panel's Global / Local switch). Type a size to scale the\n"
                        "selection to it about its median, as S does; Adjust Last Operation") +
            (adjust.empty() ? std::string() : " (" + adjust + ")") + " re-runs it.");
  static const char *kAxes[] = {"X", "Y", "Z"};
  for (int k = 0; k < 3; k++) {
    Recti row = lay.row();
    const int lw = row.w * 2 / 5;
    u.label({row.x + u.px(4), row.y, lw - u.px(8), row.h}, kAxes[k]);
    const Recti f{row.x + lw, row.y, row.w - lw - u.px(6), row.h};
    if (u.record_buttons) u.button_rects[std::string("field:Dimensions ") + kAxes[k]] = f;
    if (!any) {  // nothing selected: a greyed field with a dash, and nothing to change
      u.frame(f, u.theme.field, u.theme.field_border, u.px(2));
      u.label(f, "-", u.theme.text_dim, ui::Align::Center);
      continue;
    }
    float v = size[k];
    if (u.float_field(u.id(kAxes[k]), f, v, 0.01f, 0.0f, 1e30f)) apply_dimensions_edit(size, k, v);
    u.tooltip(strprintf("The selection's size along %s. Typing a number scales it to that size (0 flattens it); a selection with\n"
                        "no size along this axis (a flat face, one vertex) can't be scaled along it.", kAxes[k]));
  }
  u.pop_id();
}

/* One Dimensions field changed to `v`: the other two axes keep the size they have. */
void Editor::apply_dimensions_edit(Vec3 size, int axis, float v) {
  if (dims_refused_ && ui_.in.down[0]) return;  // (a drag of a field that was refused: said once, not every frame)
  const int orientation = dims_local_ ? 1 : 0;
  const bool amend = dims_drag_ && ui_.in.down[0] && last_op_valid() && last_op_.op == "dimensions" && last_op_.orientation == orientation;
  if (amend) {
    last_op_.size[axis] = v;
    last_op_.dims_keep &= ~(1u << axis);
    run_last_op(false);
    return;
  }
  size[axis] = v;
  edit_dimensions_op(size, 7u & ~(1u << axis), orientation);
  dims_drag_ = ui_.in.down[0] && last_op_valid() && last_op_.op == "dimensions";
  dims_refused_ = ui_.in.down[0] && !dims_drag_;
}

/* Edit Mode's tools: selection mode, n-gon / knife / drawing, the mode's settings and
 * operators. Shared by the Inspector and the Modeling Tools window. */
void Editor::draw_edit_tools(ui::Layout &lay) {
  auto &u = ui_;
      InspectorReflector er(*this, u, lay);
      /* Selection mode, then only that mode's operators and their settings
       * (ProBuilder's Vertex / Edge / Face actions). */
      {
        Recti mr = lay.row(u.row_h() + u.px(4));
        static const char *kModes[] = {"Vertex (1)", "Edge (2)", "Face (3)"};
        const Icon kIcons[] = {Icon::Vertex, Icon::Grid, Icon::Face};
        int w3m = (mr.w - u.px(16)) / 3;
        for (int k = 0; k < 3; k++) {
          if (u.button({mr.x + u.px(4) + k * (w3m + u.px(4)), mr.y, w3m, mr.h}, kModes[k], (int)elem_ == k, kIcons[k]))
            set_edit_element((EditElement)k);
          u.tooltip(k == 0 ? "Vertex select mode: vertex operations." : k == 1 ? "Edge select mode: edge operations." : "Face select mode: face operations.");
        }
      }
      {
        /* SketchUp-style n-gon editing. */
        Recti nr = lay.row(u.row_h() + u.px(2));
        const int nw = (nr.w - u.px(16)) / 3;
        if (u.button({nr.x + u.px(4), nr.y, nw * 2 + u.px(4), nr.h}, ngon_mode_ ? "N-gon Mode: On" : "N-gon Mode: Off", ngon_mode_, Icon::Face))
          set_ngon_mode(!ngon_mode_);
        u.tooltip(ngon_mode_ ? "Connected flat faces with the same material act as one face. Turn this off to edit inner edges."
                             : "Group connected flat faces for selection and Push/Pull. The mesh and material boundaries stay intact.");
        if (u.button({nr.x + u.px(12) + 2 * nw, nr.y, nw, nr.h}, knife_.active ? std::string("Knife (on)") : with_key("Knife", "mesh.knife"), knife_.active))
          edit_tool("knife");
        u.tooltip("Split a face along a line between two points on its edges or corners.\nSketchUp: Line tool. Blender: Knife (K).");
      }
      {
        /* Drawing tools (UModeler / SketchUp): shapes drawn onto the mesh with snapping. */
        Recti dr = lay.row(u.row_h() + u.px(2));
        u.label({dr.x + u.px(4), dr.y, u.px(40), dr.h}, "Draw", u.theme.accent);
        /* Two rows of three, so the names fit. */
        const int per = 3, x0 = dr.x + u.px(44), dw = (dr.right() - x0 - u.px(4) - (per - 1) * u.px(3)) / per;
        for (int k = 0; k < kDrawShapeCount; k++) {
          if (k == per) dr = lay.row(u.row_h() + u.px(2));
          const bool on = draw_.active && draw_.shape == k;
          if (u.button({x0 + (k % per) * (dw + u.px(3)), dr.y, dw, dr.h}, kDrawShapes[k], on)) {
            if (on) draw_.active = false;
            else draw_begin(k);
          }
          u.tooltip("Draw onto the mesh (or the ground) with snapping to corners, midpoints, edges, faces and the grid.\n"
                    "A closed shape inside a face is cut into it, ready for Push/Pull; a line between edges splits the face;\n"
                    "anything else becomes new faces or wire edges. UModeler: drawing tools. SketchUp: Line, Rectangle, Circle, Arc, Polygon.");
        }
        if (draw_.active) {
          static const char *kAxes[] = {"Local (face / object)", "Global (world)"};
          int ax = draw_global_axes_ ? 1 : 0;
          er.enumeration("Snap Axes", ax, kAxes, 2);
          if (ax != (draw_global_axes_ ? 1 : 0)) {
            draw_global_axes_ = ax == 1;
          }
          u.tooltip("The red / green axes drawing snaps to (and rectangles line up with):\n"
                    "Local follows the face's edges or the object's rotation; Global uses the world's X / Y / Z.\n"
                    "Edges of the mesh (parallel / perpendicular) and guides snap either way.");
        }
        if (draw_.active) {
          er.field("Perpendicular Snap", draw_perp_snap_);
          u.tooltip("Snap onto an edge where the line from the last point meets it at 90 degrees (Plasticity).");
          {
            Recti gr = lay.row();
            u.label({gr.x + u.px(4), gr.y, gr.w - u.px(8), gr.h}, "Guides: X / Y / Z along that axis, Ctrl+click along an edge", u.theme.text_dim);
          }
          u.tooltip("Construction lines like Plasticity's: X, Y or Z lays one along that axis (Local or Global, as Snap Axes\n"
                    "says) through the last point, or through the point under the mouse before the first click. Ctrl+click\n"
                    "on an edge lays one along it. Drawing snaps to guides, where they cross and where they pierce the plane;\n"
                    "a polyline can follow one off the plane, which makes a 3D path for Follow.");
        }
        if (draw_.active && draw_.shape == 1) {
          er.enumeration("Rectangle From", draw_rect_mode_, kRectModes, 3);
          u.tooltip("Corner: two opposite corners. Center: the middle, then a corner (grows evenly both ways).\n"
                    "3 Points: one side at any angle, then the width (Plasticity's rectangle modes).");
          er.field("Square", draw_uniform_);
          u.tooltip("Keep the sides equal (Plasticity: hold for a square).");
        }
        if (draw_.active && (draw_.shape == 1 || draw_.shape == 2 || draw_.shape == 4)) {
          er.field("Start at Face Center", draw_face_center_);
          u.tooltip("Centre-based shapes (Center rectangles, circles and polygons from their centre) start at the exact\n"
                    "centre of the face you click, wherever on it you click (Plasticity). The centre also snaps (orange) when the\n"
                    "mouse is near it, with this off.");
        }
        if (draw_.active && (draw_.shape == 2 || draw_.shape == 4)) {
          er.enumeration("Circle From", draw_circle_mode_, kCircleModes, 3);
          u.tooltip("Center: the middle, then the radius. 2 Points: across its diameter. 3 Points: any three points on it\n"
                    "(Plasticity's circle modes).");
        }
        if (draw_.active && (draw_.shape == 2 || draw_.shape == 3)) er.field("Circle / Arc Segments", draw_segments_, 3, 256);
        if (draw_.active && draw_.shape == 4) er.field("Polygon Sides", draw_sides_, 3, 64);
        {
          /* Construction lines (Plasticity's lines / SketchUp's guides) to line drawings up with. */
          Recti gr = lay.row(u.row_h() + u.px(2));
          const int gw = (gr.w - u.px(12)) / 3;
          if (u.button({gr.x + u.px(4), gr.y, gw, gr.h}, "Guides from Edges")) guides_from_selected_edges();
          u.tooltip("A construction line along each selected edge, to draw against.");
          if (u.button({gr.x + u.px(6) + gw, gr.y, gw, gr.h}, show_guides_ ? "Hide Guides" : "Show Guides", show_guides_)) show_guides_ = !show_guides_;
          u.tooltip("The construction lines drawn or hidden (they stay, and still snap, when hidden).");
          if (u.button({gr.x + u.px(8) + 2 * gw, gr.y, gw, gr.h}, strprintf("Clear Guides (%zu)", scene_->guides.size()))) {
            scene_->guides.clear();
            mark_changed("Clear Guides");
          }
          draw_guide_by_numbers(lay);
        }
        if (draw_.active && draw_.shape != 2 && draw_.shape != 3 && draw_.shape != 5) {
          er.field("Corner Radius", draw_fillet_, 0.005f, 0.0f, 1000.0f);
          u.tooltip("Round the corners of rectangles, polygons and closed polylines (Plasticity: Fillet Curve). 0 keeps them sharp.");
        }
      }
      /* Only switches that change how tools behave live here; each tool's own numbers (thickness,
       * angle, distance, segments...) are in its helper - Adjust Last Operation (F9) at the bottom
       * left of the Scene view, or the drag helper - and are kept for next time. */
      if (elem_ == EditElement::Face) {
        er.field("Push/Pull Each Face", pp_individual_);
        u.tooltip(std::string("On: Push/Pull (") + key("mesh.push_pull") + ") moves every selected face along its own normal (a box's sides all out at once).\n"
                  "Off: each connected group of selected faces moves along its own normal; separate groups move together.");
        er.field("Inset Individual", inset_individual_);
        u.tooltip("On: each selected face is inset on its own. Off: the selection is inset as one face\n"
                  "(its outline moves in, edges between selected faces stay). Blender: Inset > Individual.");
        er.field("Auto Fuse on Contact", auto_fuse_);
        u.tooltip("Faces extruded or moved onto another face of the mesh merge into it\n(the touching area becomes an opening): bridging by extrusion.");
      }
      else if (elem_ == EditElement::Edge) {
        er.field("Auto Smooth", auto_smooth_);
        u.tooltip("Rounded results (bevels with 2+ segments, pulled circles...) are shaded smooth, with edges sharper than\n"
                  "the angle kept hard (Blender: Shade Auto Smooth). Only on meshes not shaded per face.");
        if (auto_smooth_) er.field("Auto Smooth Angle", auto_smooth_angle_, 0.5f, 1.0f, 180.0f);
        er.field("Sharp Angle", seam_angle_, 0.5f, 0.0f, 180.0f);
        u.tooltip("Seams from Sharp and Select Sharp Edges use edges whose faces meet at more than this (Blender: 30).");
      }
      {
        Recti nr = lay.row();
        const std::string adjust = key("edit.adjust_last");  // (round 571: with no key bound, no key and no empty bracket)
        u.label({nr.x + u.px(4), nr.y, nr.w - u.px(8), nr.h}, "Each tool's settings are in its helper" + (adjust.empty() ? std::string() : " (" + adjust + ")") + " when you use it.", u.theme.text_dim);
        u.tooltip(std::string("Thickness, angle, distance, segments, count and the like show in Adjust Last Operation (") + (adjust.empty() ? std::string() : adjust + ", ") + "bottom left\n"
                  "of the Scene view) after a tool runs, and in the drag helper while Bevel, Inset, Array, Grid, Pipe, Taper\n"
                  "or Recess is dragged. Changing them re-runs the tool, and they are kept for its next use.");
      }
      draw_edit_dimensions(lay);
      {
        /* The tools in groups, Select first (one place for every way of selecting); each
         * group shows what this selection mode can use. Mark / Clear and similar pairs
         * share one cell. */
        std::vector<std::vector<const EditOpInfo *>> groups(kEditGroupCount);
        for (const EditOpInfo &op : edit_op_table()) {
          if (std::string(op.op) == "extrude_individual") continue;  // Extrude's Individual switch
          if (!edit_op_available(op.op)) continue;
          groups[(size_t)edit_op_group(op.op)].push_back(&op);
        }
        for (int gi = 0; gi < kEditGroupCount; gi++) {
          auto &list = groups[(size_t)gi];
          if (list.empty() && gi != 0) continue;
          Recti hr = lay.row(u.row_h() + u.px(2));
          bool &open = foldouts_.emplace(std::string("edit_grp_") + kEditGroups[gi], true).first->second;
          const int ah = u.font.line_height() - u.px(4);
          u.draw_icon(open ? Icon::ArrowDown : Icon::ArrowRight, {hr.x + u.px(2), hr.y + (hr.h - ah) / 2, ah, ah}, u.theme.text_dim);
          u.label({hr.x + ah + u.px(6), hr.y, hr.w, hr.h}, kEditGroups[gi], u.theme.accent);
          if (u.hovered(hr) && u.in.pressed[0]) {
            open = !open;
            u.consume_click();
          }
          if (!open) continue;
          /* Cells: single operators, or a pair as two half buttons. */
          struct Cell {
            const EditOpInfo *a = nullptr, *b = nullptr;
            const EditOpPair *pair = nullptr;
          };
          std::vector<Cell> cells;
          std::vector<const EditOpInfo *> done;
          if (gi == 0) cells.push_back(Cell{});  // All / None
          for (const EditOpInfo *o : list) {
            if (std::find(done.begin(), done.end(), o) != done.end()) continue;
            // These two choices need their full labels even in narrow Modeling docks.
            if (std::string(o->op) == "edge_curve" || std::string(o->op) == "edge_copy") {
              if (u.button(lay.row(), o->label)) {
                edit_tool(o->op);
                return;
              }
              u.tooltip(o->tip);
              continue;
            }
            Cell c;
            c.a = o;
            for (const EditOpPair &p : edit_op_pairs())
              if (std::string(p.a) == o->op || std::string(p.b) == o->op) {
                const EditOpInfo *other = nullptr;
                for (const EditOpInfo *q : list)
                  if (q != o && (std::string(q->op) == p.a || std::string(q->op) == p.b)) other = q;
                if (other) {
                  c.pair = &p;
                  c.a = std::string(o->op) == p.a ? o : other;
                  c.b = std::string(o->op) == p.a ? other : o;
                  done.push_back(other);
                }
              }
            done.push_back(o);
            cells.push_back(c);
          }
          for (size_t i = 0; i < cells.size(); i += 3) {
            Recti row = lay.row(u.row_h() + u.px(2));
            const int bw3 = (row.w - u.px(16)) / 3;
            for (size_t k = i; k < std::min(cells.size(), i + 3); k++) {
              const Cell &c = cells[k];
              const int x = row.x + u.px(4) + (int)(k - i) * (bw3 + u.px(4));
              if (!c.a) {  // Select All / None
                const int hw = (bw3 - u.px(2)) / 2;
                if (u.button({x, row.y, hw, row.h}, "All")) edit_select_all(true);
                u.tooltip("Select everything (" + key("edit.select_all") + ").");
                if (u.button({x + hw + u.px(2), row.y, bw3 - hw - u.px(2), row.h}, "None")) edit_select_all(false);
                u.tooltip("Deselect everything (" + key("edit.select_none") + ").");
                continue;
              }
              if (c.pair) {
                const int lw = u.font.text_width(c.pair->label) + u.px(8);
                u.label({x, row.y, lw, row.h}, c.pair->label, u.theme.text_dim);
                const int hw = (bw3 - lw - u.px(2)) / 2;
                if (u.button({x + lw, row.y, hw, row.h}, c.pair->label_a)) edit_tool(c.a->op);
                u.tooltip(op_keys(*c.a).empty() ? std::string(c.a->tip) : strprintf("%s (%s)", c.a->tip, op_keys(*c.a).c_str()));
                if (u.button({x + lw + hw + u.px(2), row.y, bw3 - lw - hw - u.px(2), row.h}, c.pair->label_b)) edit_tool(c.b->op);
                u.tooltip(op_keys(*c.b).empty() ? std::string(c.b->tip) : strprintf("%s (%s)", c.b->tip, op_keys(*c.b).c_str()));
                continue;
              }
              std::string label = c.a->label;
              if (gi == 0 && starts_with(label, "Select ")) label = label.substr(7);  // in the Select group the word is implied
              if (u.button({x, row.y, bw3, row.h}, label)) edit_tool(c.a->op);
              u.tooltip(op_keys(*c.a).empty() ? std::string(c.a->tip) : strprintf("%s (%s)", c.a->tip, op_keys(*c.a).c_str()));
            }
          }
          if (gi == 1 && elem_ == EditElement::Face) {
            Recti tr = lay.row(u.row_h() + u.px(2));
            if (u.button({tr.x + u.px(4), tr.y, tr.w - u.px(8), tr.h}, extrude_individual_ ? "Extrude: Individual Faces" : "Extrude: Region",
                         extrude_individual_))
              extrude_individual_ = !extrude_individual_;
            u.tooltip("Region: the selected faces extrude together (shared sides stay inside).\n"
                      "Individual: each face on its own, with its own walls. Blender: Extrude Individual Faces.");
          }
        }
      }
      static const char *kAxesXYZ[] = {"X", "Y", "Z", "View"};
      if (elem_ != EditElement::Face) {
        er.field("Spin Angle", spin_angle_, 1.0f, -3600.0f, 3600.0f);
        er.field("Spin Steps", spin_steps_, 1, 512);
        er.enumeration("Spin Axis", spin_axis_, kAxesXYZ, 3);
        u.tooltip("Spin / Lathe turns round this axis of the object, through its origin.");
      }
      er.enumeration("Slice Axis", slice_axis_, kAxesXYZ, 4);
      static const char *kClear[] = {"Keep Both Sides", "Remove Above", "Remove Below"};
      er.enumeration("Slice Keeps", slice_clear_, kClear, 3);
      er.field("Proportional Editing", proportional_);
      if (proportional_) {
        er.field("Proportional Radius", prop_radius_, 0.01f, 0.001f, 10000.0f);
        static const char *kFalloff[] = {"Smooth", "Sphere", "Root", "Sharp", "Linear", "Constant"};
        er.enumeration("Falloff", prop_falloff_, kFalloff, 6);
      }
      if (elem_ == EditElement::Face) {  // materials go on faces
        /* The material itself (Unity's object picker): the selected faces' material, click for every material. */
        Recti rm = lay.row(u.row_h() + u.px(2));
        u.label({rm.x + u.px(4), rm.y, er.label_w - u.px(8), rm.h}, "Face Material");
        Recti fr{rm.x + er.label_w, rm.y, rm.w - er.label_w - u.px(4), rm.h};
        MaterialPtr cur;
        bool any_face = false;
        {
          GameObject *eo = edit_object();
          const Mesh &em = **edit_mesh_ptr();
          auto *mr = eo ? eo->get<MeshRenderer>() : nullptr;
          for (size_t f = 0; f < face_sel_.size() && f < em.face_count() && !cur; f++)
            if (face_sel_[f] && mr) {
              any_face = true;
              const int s = em.material_of(f);
              if (s >= 0 && s < (int)mr->materials.size()) cur = mr->materials[(size_t)s];
              if (!cur) break;
            }
        }
        const bool hot = u.hovered(fr);
        u.frame(fr, u.theme.field, hot ? u.theme.field_hover : u.theme.field_border, u.px(3));
        const int sw = u.font.line_height() - u.px(4);
        const Vec3 c = cur ? cur->base_color : Vec3(0.8f);
        u.canvas.fill_circle((float)(fr.x + u.px(4) + sw / 2), (float)(fr.y + fr.h / 2), sw * 0.5f, Color::from(Vec3(linear_to_srgb(c.x), linear_to_srgb(c.y), linear_to_srgb(c.z))));
        u.label({fr.x + sw + u.px(10), fr.y, fr.w - sw - u.px(14), fr.h}, cur ? cur->name : any_face ? "None (Default-Material)" : "Select faces, then pick a material");
        const ui::Id pid = u.id("face_mat_pick");
        if (hot && u.in.pressed[0]) {
          material_pick_search_.clear();
          u.open_popup(pid, fr);
          u.consume_click();
        }
        u.tooltip("Pick the material itself for the selected faces: its slot is found or added for you.\n"
                  "You can also drag a material from the Materials or Project window onto a face.");
        material_picker_popup(pid, edit_object(), [this](const MaterialPtr &m) { assign_material_to_selected_faces(m); });
        const int height = u.row_h() + u.px(2), pad = u.px(4);
        const Recti row = lay.row(height);
        const int slot_width = std::min(u.px(60), row.w - er.label_w - pad);
        const Recti slot{row.x + er.label_w, row.y, slot_width, height};
        u.label({row.x + pad, row.y, er.label_w - 2 * pad, height}, "Material Slot");
        if (u.record_buttons) u.button_rects["field:Material Slot"] = slot;
        u.int_field(u.id("assign_slot"), slot, assign_slot_, 0, 63);
        // Leave the button's text padding on both sides at the current UI scale.
        const int x = slot.right() + u.px(6);
        Recti assign{x, row.y, row.right() - pad - x, height};
        if (assign.w < u.font.text_width("Assign to Faces") + 2 * pad) {
          const Recti next = lay.row(height);
          assign = {next.x + pad, next.y, next.w - 2 * pad, height};
        }
        if (u.button(assign, "Assign to Faces")) assign_material_to_faces(assign_slot_);
        u.tooltip("Blender: Material Properties > Assign. Unity: sub-mesh per material.");
      }
}

/* A material's fields anywhere (the Materials window, a .mat's inspector). */
bool Editor::draw_texture_fields(ui::Layout &lay, const ProceduralTexturePtr &t) {
  if (!t) return false;
  const bool wrote_emission = t->surface && surface_stack_writes_emission(*t);
  const std::string before = save_texture_text(*t);  // (small: the undo step keeps it if a field changes)
  const float size_before = t->physical_size;
  InspectorReflector ir(*this, ui_, lay);
  ir.edited_texture = t.get();
  t->reflect(ir);
  if (ir.changed) {
    if (t->physical_size != size_before) retile_texture_users(t->asset_path, size_before, t->physical_size);  // (task 0072)
    bool noted = false;
    for (const auto &kv : texture_before_) noted = noted || kv.path == t->asset_path;
    if (!noted && !t->asset_path.empty()) texture_before_.push_back({t->asset_path, before, wrote_emission});
    if (ui_.in.down[0]) {
      /* A drag: the objects using the texture follow every frame (task 0031), its images evaluated at 256 at
       * most until the release brings back the set size. */
      procedural_texture_set_preview(t->asset_path, true);
      t->touch();
      texture_touch_pending_ = true;
    }
    else t->touch();
    mark_changed("Edit Texture " + t->name);
  }
  return ir.changed;
}

void Editor::draw_material_fields(ui::Layout &lay, const MaterialPtr &m, const std::vector<MaterialPtr> *others) {
  if (!m) return;
  auto &u = ui_;
  const bool many = others && others->size() > 1;
  std::set<std::string> mixed;
  if (many) {
    mixed = mixed_material_fields(m.get(), *others);
    u.label(lay.row(), strprintf("Editing %zu materials: a change reaches the ones that have the field", others->size()), u.theme.accent);
    u.tooltip("Unity's multi-object editing for materials (task 0147): a toon field reaches the toon materials among them, an\n"
              "axis field the axis ones, Shading Model all of them. A dash: their values differ; what you type lands on all.\n"
              "+=0.1 or *=2 changes each from its own value. Console: matset <Field> <value>.");
  }
  if (!many && m->live_link_token().empty()) {
    u.label(lay.row(), "Live Link paused for conflicting material IDs", u.theme.warning);
  } else if (!many && artist126::material::unsupported_effects(*m)) {
    using namespace artist126::material;
    using artist126::settings::Scope;
    const std::string id(m->live_link_token());
    const auto preference = artist_project_.get(Scope::Material, id, "unsupported");
    int pick = preference == "ask" ? 1 : preference == "editable" ? 2 : 0;
    const char *labels[] = {"Auto Bake", "Ask", "Closest Native"};
    u.label(lay.row(), "Live Link unsupported effects", u.theme.accent);
    if (u.combo(u.id("material_fallback"), lay.row(), pick, labels, 3)) {
      if (!edit_artist_setting(Scope::Material, id, "unsupported", std::string(unsupported_effect_options[pick].setting)))
        Log::error("Could not save the Live Link material setting.");
      else if (livelink_) livelink_->material_policy_changed();
    }
    EffectRevision shown;
    if (pick == 1 && livelink_ && livelink_->material_prompt(id, shown)) {
      u.push_id(shown.binding_generation);
      u.push_id(shown.source_revision);
      if (u.button(lay.row(), "Bake for Live Link")) livelink_->material_prompt(id, shown, 1);
      if (u.button(lay.row(), "Cancel Bake")) livelink_->material_prompt(id, shown, -1);
      u.pop_id();
      u.pop_id();
    }
    const auto preview = decide_effects(*m, true, unsupported_effect_options[pick].setting, {id, 1, 1});
    if ((preview.action == EffectAction::Bake || preview.action == EffectAction::Ask) && !can_bake_uv(*m))
      u.label(lay.row(), "This effect needs a custom bake. Choose Closest Native to transfer.", u.theme.warning);
    else if (!preview.limitation.empty()) u.label(lay.row(), preview.limitation, u.theme.warning);
  }
  const std::string note = volume_mesh_note(m);
  if (!note.empty()) {
    u.label(lay.row(), note, u.theme.warning);
    u.tooltip("Fog fills the inside of a closed mesh: a ray that enters stays in it until it leaves by the far side.\n"
              "Close the holes with Make Faces (Close Holes) in the Tools window, or find them with Select Non-Manifold.");
  }
  InspectorReflector ir(*this, ui_, lay);
  ir.material = m.get();
  ir.defaults = &material_defaults();
  if (many) ir.mixed = &mixed;
  m->reflect(ir);
  if (ir.changed) {
    m->touch();
    const size_t n = many ? apply_material_edits(ir.edits, m.get(), *others) : 0;
    mark_changed(n ? strprintf("Edit %zu Materials", n + 1) : "Edit Material " + m->name);  // an asset is written back when the edit finishes
  }
}

/* Record (round 335): the Inspector's edits of g's fields keyed at the playhead, one undo step - any field, not only
 * those already animated (FieldEdit is this file's). */
void Editor::anim_record_fields(GameObject *g, const std::string &prefix, const std::vector<FieldEdit> &edits) {
  if (!anim_.record || !anim_.preview || playing_ || edits.empty() || !anim_keyable(g)) return;
  const std::string path = anim_path(*anim_root(), *g);
  const float frame = std::round(anim_.frame);
  anim_edit_keys("Record", [&](AnimationClip &c) {
    for (const FieldEdit &fe : edits) {
      const std::string prop = prefix + fe.name;
      const int axes = fe.kind == FieldEdit::Vec || fe.kind == FieldEdit::Color ? 3 : 1;
      const int interp = anim_value_stepped(*g, prop) ? AnimConstant : AnimAuto;  // (a switch, a list: no blend between)
      for (int a = 0; a < axes; a++) {
        float v = 0.0f;
        if (read_anim_value(*g, prop, a, v)) c.track(path, prop, a).set_key(frame, v, interp);  // (a field that is no track of its own reads nothing)
      }
    }
  });
}

std::string Editor::volume_mesh_note(const MaterialPtr &m) {
  if (!m || !m->volume()) return "";
  GameObject *g = inspector_object();
  const MeshRenderer *mr = g ? g->get<MeshRenderer>() : nullptr;
  const MeshFilter *mf = g ? g->get<MeshFilter>() : nullptr;
  if (!mr || !mf || !mf->mesh || std::find(mr->materials.begin(), mr->materials.end(), m) == mr->materials.end()) return "";
  /* Counted again when the faces change, not when vertices move (an Edit Mode drag on a big mesh). */
  const uint64_t topology = (uint64_t)mf->mesh->face_count() * 1000003ull ^ (uint64_t)mf->mesh->corner_verts.size();
  if (volume_note_mesh_ != mf->mesh.get() || volume_note_version_ != topology) {
    volume_note_mesh_ = mf->mesh.get(), volume_note_version_ = topology;
    volume_note_open_ = meshops::open_edge_count(*mf->mesh);
  }
  if (volume_note_open_ == 0) return "";
  return strprintf("This mesh is open (%zu open edges): fog needs a closed mesh", volume_note_open_);
}

/* The edits made on `source`, applied to every other target that shows the field: Material::reflect's own
 * conditions (a toon field only on a Toon material, the axis fields only with an Axis Mode) decide what applies.
 * A typed expression is evaluated from each target's own value (index / count over the targets). */
size_t Editor::apply_material_edits(const std::vector<FieldEdit> &edits, const Material *source, const std::vector<MaterialPtr> &targets) {
  size_t n = 0;
  for (size_t i = 0; i < targets.size(); i++) {
    const MaterialPtr &t = targets[i];
    if (!t || t.get() == source) continue;
    bool took = false;
    for (const FieldEdit &fe : edits) {
      if (fe.kind == FieldEdit::Text && fe.name == "Name") continue;  // a name is the material's own (its file's): renaming all would collide
      ApplyEditReflector a(fe, (int)i, (int)targets.size(), false);
      t->reflect(a);
      if (a.applied && fe.kind == FieldEdit::Enum && fe.name == "Toon Style") apply_toon_style(*t, fe.i_new);  // the preset's fields on each (task 0148)
      took = took || a.applied;
    }
    if (!took) continue;
    t->touch();
    n++;
  }
  return n;
}

/* Every shown field as text, by name: the materials are compared through it. */
namespace {
struct ValuesReflector : Reflector {
  std::map<std::string, std::string> values;
  void field(const char *n, float &v, float, float, float) override { values[n] = strprintf("%g", v); }
  void field(const char *n, int &v, int, int) override { values[n] = std::to_string(v); }
  void field(const char *n, bool &v) override { values[n] = v ? "1" : "0"; }
  void field(const char *n, Vec3 &v) override { values[n] = strprintf("%g %g %g", v.x, v.y, v.z); }
  void color(const char *n, Vec3 &v) override { values[n] = strprintf("%g %g %g", v.x, v.y, v.z); }
  void enumeration(const char *n, int &v, const char *const *, int) override { values[n] = std::to_string(v); }
  void text(const char *n, std::string &v) override { values[n] = v; }
  void mesh(const char *, MeshPtr &) override {}
  void texture(const char *n, TextureRef &t) override { values[n] = t.path; }
};
}  // namespace

std::set<std::string> Editor::mixed_material_fields(const Material *source, const std::vector<MaterialPtr> &targets) {
  std::set<std::string> mixed;
  if (!source) return mixed;
  /* Once per change: the same materials at the same versions give the cached answer (a Ctrl+A over hundreds of
   * imported materials would otherwise reflect them all every frame). */
  uint64_t key = (uint64_t)(uintptr_t)source * 1099511628211ull + source->version;
  for (const MaterialPtr &t : targets) key = (key ^ (uint64_t)(uintptr_t)t.get()) * 1099511628211ull + (t ? t->version : 0);
  if (key == mixed_cache_.key && mixed_cache_.key) return mixed_cache_.fields;
  ValuesReflector mine;
  const_cast<Material *>(source)->reflect(mine);  // (reflect isn't const; ValuesReflector only reads)
  for (const MaterialPtr &t : targets) {
    if (!t || t.get() == source) continue;
    ValuesReflector theirs;
    t->reflect(theirs);
    for (const auto &kv : mine.values) {
      auto it = theirs.values.find(kv.first);
      if (it != theirs.values.end() && it->second != kv.second) mixed.insert(kv.first);
    }
  }
  mixed_cache_.key = key;
  mixed_cache_.fields = mixed;
  return mixed;
}

/* The editor's frame rate cap, with what it costs measured on this machine.
 * Blendity draws on the CPU, so frames are not free: the notes say what each
 * setting trades (smoothness, CPU and battery, path-tracing samples). */
void Editor::draw_performance_settings(ui::Layout *lay) {
  auto &u = ui_;
  auto row = [&](int h = -1) {
    if (lay) return lay->row(h);
    Recti r = u.popup_row(h);
    return Recti{r.x + u.px(12), r.y, r.w - u.px(24), r.h};
  };
  /* How many rows a sentence takes word-wrapped to `w` (the same rule as `text` below, nothing drawn; not for a "- " bullet, whose later lines are indented). */
  auto wrapped_rows = [&](const std::string &t, int w) {
    int rows = 0;
    std::string line, word;
    for (size_t i = 0; i <= t.size(); i++) {
      if (i < t.size() && t[i] != ' ') {
        word += t[i];
        continue;
      }
      const std::string next = line.empty() ? word : line + " " + word;
      if (!line.empty() && u.font.text_width(next) > w) rows++, line = word;
      else line = next;
      word.clear();
    }
    return rows + (line.empty() ? 0 : 1);
  };
  /* `widest` (round 573): a measured sentence's longest form. The sentence takes that form's rows whatever its numbers are now, so the rows below it do not jump as the numbers change. */
  auto text = [&](const std::string &t, uint32_t c, const std::string &widest = std::string()) {
    /* Word-wrapped to the row's width (continuation lines indented under a "- " bullet). */
    Recti r = row();
    const bool bullet = t.size() > 2 && t[0] == '-' && t[1] == ' ';
    const int indent = bullet ? u.font.text_width("- ") : 0;
    const int keep = widest.empty() ? 0 : wrapped_rows(widest, r.w);
    int drawn = 0;
    std::string line, word;
    bool first = true;
    auto flush = [&] {
      u.label({r.x + (first ? 0 : indent), r.y, r.w - (first ? 0 : indent), r.h}, line, c);
      first = false;
      drawn++;
      line.clear();
    };
    for (size_t i = 0; i <= t.size(); i++) {
      if (i < t.size() && t[i] != ' ') {
        word += t[i];
        continue;
      }
      const std::string next = line.empty() ? word : line + " " + word;
      if (!line.empty() && u.font.text_width(next) > r.w - (first ? 0 : indent)) {
        flush();
        r = row();
        line = word;
      }
      else line = next;
      word.clear();
    }
    if (!line.empty()) flush();
    for (int k = std::max(1, drawn); k < keep; k++) row();  // (the rows the widest form would take, left empty)
  };
  /* Pen and touch (tasks 0216-0218): what a 2-in-1 needs. */
  {
    Recti ph = row(u.row_h() + u.px(4));
    u.label(ph, "Pen and touch", u.theme.text_bright);
    static const char *kNav[] = {"In Tablet Mode", "Always"};
    int ni = nav_buttons_always_ ? 1 : 0;
    Recti p1 = row(u.row_h() + u.px(4));
    u.label({p1.x, p1.y, u.px(150), p1.h}, "Navigation buttons");
    if (u.combo(u.id("pref_navbuttons"), {p1.x + u.px(150), p1.y + u.px(2), u.px(160), p1.h - u.px(4)}, ni, kNav, 2)) {
      nav_buttons_always_ = ni == 1;
      save_prefs();
    }
    u.tooltip("The hand (drag to pan) and the magnifier (drag to zoom) under the Scene Gizmo, for a pen without a\n"
              "keyboard or middle button. Dragging the Scene Gizmo itself orbits. Blender shows them always.");
    static const char *kTablet[] = {"Auto (follow the laptop)", "On", "Off"};
    int ti = tablet_pref_;
    Recti p2 = row(u.row_h() + u.px(4));
    u.label({p2.x, p2.y, u.px(150), p2.h}, "Tablet Mode");
    if (u.combo(u.id("pref_tabletmode"), {p2.x + u.px(150), p2.y + u.px(2), u.px(200), p2.h - u.px(4)}, ti, kTablet, 3)) set_tablet_pref(ti);
    u.tooltip("Auto: the main window's targets grow and fingers navigate when the keyboard is folded away or detached\n"
              "(Windows' tablet posture), and go back when it returns. The tab menu's Tablet Mode still switches it by hand.");
  }
  /* Quality tier, viewport scale and CPU threads (task 0050): what the minimum machine (4 cores / 8 threads, a GTX
   * 1050 Ti, 8 GB) needs, one choice away. */
  {
    Recti qh = row(u.row_h() + u.px(4));
    u.label(qh, "Quality", u.theme.text_bright);
    static const char *kTiers[] = {"Low (4 cores, GTX 1050 Ti)", "Medium", "High", "Custom"};
    int ti = std::max(0, std::min(3, quality_tier_ < 0 ? (int)TierCustom : quality_tier_));
    Recti q1 = row(u.row_h() + u.px(4));
    u.label({q1.x, q1.y, u.px(150), q1.h}, "Quality tier");
    if (u.combo(u.id("pref_tier"), {q1.x + u.px(150), q1.y + u.px(2), u.px(220), q1.h - u.px(4)}, ti, kTiers, 4)) set_quality_tier(ti);
    u.tooltip("Low: the Scene and Game views drawn at 67 % and scaled up, a 1024 shadow map, lighter Realtime GI, 60 fps.\n"
              "Medium: views at 85 %, a 2048 shadow map. High: no limits. Renders (" + key("render.image") + ") always use the scene's own settings.\n"
              "Recommended here: " + std::string(recommended_tier() == TierLow ? "Low" : "High") + ".");
    Recti q2 = row(u.row_h() + u.px(4));
    u.label({q2.x, q2.y, u.px(150), q2.h}, "Viewport resolution");
    static const char *kScales[] = {"50 %", "67 %", "75 %", "85 %", "100 %"};
    static const float kScaleValues[] = {0.5f, 0.67f, 0.75f, 0.85f, 1.0f};
    int si = 4;
    for (int k = 0; k < 5; k++)
      if (std::fabs(kScaleValues[k] - view_scale_) < 0.01f) si = k;
    if (u.combo(u.id("pref_vscale"), {q2.x + u.px(150), q2.y + u.px(2), u.px(120), q2.h - u.px(4)}, si, kScales, 5)) {
      set_view_scale(kScaleValues[si]);
      quality_tier_ = TierCustom;
    }
    u.tooltip("The Scene and Game views draw their 3D this much smaller and scale it up: 75 % draws about half the pixels.\n"
              "Lines, gizmos and text stay sharp, and clicks still pick exactly.");
    Recti q3 = row(u.row_h() + u.px(4));
    u.label({q3.x, q3.y, u.px(150), q3.h}, "CPU threads");
    std::vector<std::string> opts{"All (" + std::to_string(sys::hardware_threads()) + ")"};
    std::vector<int> vals{0};
    for (int n : {2, 4, 6, 8, 12, 16, 24, 32})
      if (n < sys::hardware_threads()) opts.push_back(std::to_string(n)), vals.push_back(n);
    std::vector<const char *> cs;
    for (const std::string &o : opts) cs.push_back(o.c_str());
    int ci0 = 0;
    for (size_t k = 0; k < vals.size(); k++)
      if (vals[k] == cpu_threads_) ci0 = (int)k;
    if (u.combo(u.id("pref_threads"), {q3.x + u.px(150), q3.y + u.px(2), u.px(120), q3.h - u.px(4)}, ci0, cs.data(), (int)cs.size()))
      set_cpu_threads(vals[(size_t)ci0]);
    u.tooltip("How many threads Blendity works on (rendering, modeling, baking). Fewer leaves room for other programs.");
  }
  Recti head = row(u.row_h() + u.px(4));
  u.label(head, "Editor frame rate", u.theme.text_bright);
  static const char *kCaps[] = {"30 fps", "60 fps", "90 fps", "120 fps", "144 fps", "165 fps", "240 fps", "Unlimited"};
  static const int kCapValues[] = {30, 60, 90, 120, 144, 165, 240, 0};
  int ci = 3;
  for (int k = 0; k < 8; k++)
    if (kCapValues[k] == max_fps_) ci = k;
  Recti r1 = row(u.row_h() + u.px(4));
  u.label({r1.x, r1.y, u.px(150), r1.h}, "Frame rate cap");
  if (u.combo(u.id("pref_fps"), {r1.x + u.px(150), r1.y + u.px(2), u.px(120), r1.h - u.px(4)}, ci, kCaps, 8)) max_fps_ = kCapValues[ci];
  u.tooltip("The most frames per second the editor draws (Unity: Preferences > General > Interaction Mode).");
  static const char *kRedraw[] = {"When something changes", "Always"};
  int ri = always_redraw_ ? 1 : 0;
  Recti r2 = row(u.row_h() + u.px(4));
  u.label({r2.x, r2.y, u.px(150), r2.h}, "Redraw");
  if (u.combo(u.id("pref_redraw"), {r2.x + u.px(150), r2.y + u.px(2), u.px(200), r2.h - u.px(4)}, ri, kRedraw, 2)) always_redraw_ = ri == 1;
  u.tooltip("When something changes: idle costs nothing (the default). Always: a steady rate at the cap even when idle.");
  /* Task 0096: where the views' 3D is drawn. */
  static const char *kDevices[] = {"Auto (GPU when there is one)", "CPU", "GPU"};
  int di = viewport_device_;
  Recti r3 = row(u.row_h() + u.px(4));
  u.label({r3.x, r3.y, u.px(150), r3.h}, "Viewport Device");
  if (u.combo(u.id("pref_viewdev"), {r3.x + u.px(150), r3.y + u.px(2), u.px(220), r3.h - u.px(4)}, di, kDevices, 3)) {
    set_viewport_device(di);
    save_prefs();
  }
  u.tooltip("Where the Scene view, Game view and Camera Preview draw their 3D. The GPU is many times faster, and on Windows and Linux\n"
            "it shows the window too; the little it doesn't draw yet (realtime GI's per-pixel light, a retro filter's snapped vertices,\n"
            "a live procedural seen very close) draws on the CPU, as before. With no GPU everything draws on the CPU. " + key("render.image") + " renders stay on the CPU.");
  text("Now: " + gpu_view_status(), u.theme.text_dim);
  /* Round 543 (task 0523): shadows traced on the card, as Blender 5.3's Workbench - greyed out where the card can't. */
  if (rt_shadows_available()) {
    bool on = rt_shadows_;
    if (u.toggle_row(row(u.row_h()), "Ray-Traced Shadows", on)) set_rt_shadows(on);
    u.tooltip("On: the views drawn on the graphics card trace each pixel's shadows with its ray tracing (Vulkan ray queries) in place\n"
              "of the sun's shadow map - exact at any distance, and every light with Shadows on casts them (the map has the sun\n"
              "alone). Hard-edged; see-through surfaces keep the map. Off (the default): the shadow map.");
  } else {
    text(std::string("Ray-Traced Shadows: ") + (rt_shadows_ ? "on, " : "off, ") + "not available here", u.theme.text_dim);
    u.tooltip(gpu_view_ ? "This graphics card has no ray tracing (Vulkan ray queries): the views use the shadow map."
                        : "The views draw on the CPU: ray-traced shadows need a graphics card with ray tracing (Vulkan ray queries).");
  }
  /* Task 0199: each window - its views' device and who shows it. */
  /* (While a secondary window draws, its state is the members' and its entry holds the main window's, swapped.) */
  auto label = [&](int id) { return id == 0 ? std::string("Main window: ") : strprintf("Window %d: ", id); };
  text(label(active_window_) + window_device_status(card_present_ || card_views_shown_.size() > 0, card_win_, card_reason_), u.theme.text_dim);
  for (const auto &w : windows_)
    if (w && w->os)
      text(label(w->id == active_window_ ? 0 : w->id) + window_device_status(w->card_present, w->card_win, w->card_reason), u.theme.text_dim);
  /* Task 0103: the other views during a drag. */
  if (u.toggle_row(row(u.row_h()), "Other Views Follow Drags", other_views_follow_)) save_prefs();
  u.tooltip("Off (the default): while you drag in the Scene view, the Game view and the Camera Preview keep their last picture and\n"
            "draw once when you let go, so the drag itself stays fast (Blender's sculpt mode does the same). On: they follow\n"
            "every frame of the drag. Play mode always draws every frame.");
  /* Task 0104: cheaper CPU frames while moving. */
  if (u.toggle_row(row(u.row_h()), "Simpler While Moving", simpler_while_moving_)) save_prefs();
  u.tooltip("On (the default): while you drag or orbit, the views drawn on the CPU render the sun's shadow map at half size with a\n"
            "softer 2 x 2 filter, and draw exactly again the moment you stop (Blender lowers its viewport's quality while you\n"
            "navigate the same way). Off: every frame exact.");
  /* Measured: the last 60 frames' cost. */
  float avg = 0, worst = 0;
  const size_t n = std::min<size_t>(60, frame_history_.size());
  for (size_t k = frame_history_.size() - n; k < frame_history_.size(); k++) {
    avg += frame_history_[k];
    worst = std::max(worst, frame_history_[k]);
  }
  avg = n ? avg / (float)n : 0.0f;
  const float reachable = avg > 0.01f ? 1000.0f / avg : 0.0f;
  /* Round 573 (task 0555): these two sentences are measured each frame. Each keeps the rows of its longest form (four digits everywhere), and the budget sentence is there whenever a cap
   * is set: when a frame's cost hovered at the budget, "Over budget" and "Within budget" wrapped to different numbers of rows and every row below jumped up and down with no input. */
  static const char *kNow = "Now: %.0f fps; a frame costs %.1f ms on average (worst %.1f ms) at %d x %d";
  static const char *kOver = "Over budget: %d fps leaves %.1f ms a frame, this machine needs ~%.1f ms here, so it tops out near %.0f fps.";
  static const char *kWithin = "Within budget: %d fps leaves %.1f ms a frame; this machine could draw about %.0f fps here.";
  const auto shown = [](float v) { return std::min(v, 9999.0f); };  // (no number printed longer than the widest form's: a ten-second stall among the 60 frames reads 9999.0 ms)
  text(strprintf(kNow, shown(measured_fps_), shown(avg), shown(worst), fb_.width, fb_.height), u.theme.text, strprintf(kNow, 8888.0f, 8888.8f, 8888.8f, 88888, 88888));
  const float budget = max_fps_ > 0 ? 1000.0f / (float)max_fps_ : 0.0f;
  const std::string widest_budget = strprintf(kOver, 8888, 8888.8f, 8888.8f, 8888.0f);  // (the longer of the two forms)
  if (max_fps_ > 0 && avg > budget) text(strprintf(kOver, max_fps_, budget, shown(avg), reachable), u.theme.warning, widest_budget);
  else if (max_fps_ > 0 && avg > 0.01f) text(strprintf(kWithin, max_fps_, budget, shown(reachable)), u.theme.text_dim, widest_budget);
  else if (max_fps_ > 0) text(strprintf("Within budget: %d fps leaves %.1f ms a frame; no frame measured yet.", max_fps_, budget), u.theme.text_dim, widest_budget);
  const uint32_t dim = u.theme.text_dim;
  text("What it costs:", u.theme.text);
  text(gpu_view_wanted() && gpu_view_ ? "- The views' 3D and overlays are drawn on the GPU, which shows the window; the UI and picking on the CPU."
                 : "- Every frame is drawn on the CPU, so a bigger window, more triangles or Shaded views cost more per frame.",
       dim);
  if (max_fps_ == 0)
    text("- Unlimited: a CPU core runs flat out while anything moves; fans and battery suffer, and frames beyond the monitor's refresh rate are never seen.", dim);
  else if (max_fps_ > 144)
    text("- Above 144 fps: smoother only on a high-refresh monitor; elsewhere it is CPU and battery for frames you can't see.", dim);
  else if (max_fps_ <= 30)
    text("- 30 fps: about half the CPU of 60 while you drag, but the mouse feels up to 33 ms behind and orbiting looks steppy.", dim);
  else
    text(strprintf("- %d fps: dragging and orbiting draw up to %d frames a second; idle costs nothing unless Redraw is Always.", max_fps_, max_fps_), dim);
  text("- A Rendered Camera Preview: editor frames share the CPU with sampling; a lower cap leaves more for samples.", dim);
  if (always_redraw_) text("- Always redraw: the cap's CPU cost continues while idle (handy with the Profiler; otherwise wasted power).", u.theme.warning);
}

namespace {

/* Whether `g` is of the field's kind: has a component of that type name (none: any object). */
bool has_type(const GameObject &g, const char *type) {
  if (!type) return true;
  for (const auto &c : g.components)
    if (!std::strcmp(c->type_name(), type)) return true;
  return false;
}

/* What the field says it holds: "Transform" for any object (Unity's), "Mesh" for a MeshFilter (plainer than Unity's
 * "Mesh Filter"), else the component's name. */
std::string type_label(const char *type) {
  if (!type) return "Transform";
  if (!std::strcmp(type, "MeshFilter")) return "Mesh";
  return type;
}

/* The kind's icon at the field's left. */
Icon type_icon(const char *type) {
  if (!type) return Icon::Transform;
  if (!std::strcmp(type, "Camera")) return Icon::Camera;
  if (!std::strcmp(type, "Light")) return Icon::Light;
  if (!std::strcmp(type, "Armature") || !std::strcmp(type, "Bone")) return Icon::Move;
  return Icon::Cube;
}

}  // namespace

/* Unity's object picker button: a small target (a ring and a dot) at a field's right. */
bool Editor::picker_button(const Recti &r) {
  auto &u = ui_;
  const bool hit = u.button(r, "");
  const float cx = (float)r.x + (float)r.w * 0.5f, cy = (float)r.y + (float)r.h * 0.5f, rad = (float)std::min(r.w, r.h) * 0.3f;
  const uint32_t col = u.hovered(r) ? u.theme.text_bright : u.theme.text;
  u.canvas.fill_circle(cx, cy, rad, col);
  u.canvas.fill_circle(cx, cy, rad - (float)u.px(1) - 0.5f, u.theme.button);
  u.canvas.fill_circle(cx, cy, rad * 0.35f, col);
  return hit;
}

/* The field's face (Unity's ObjectField): a box with what it holds ("Robot (Armature)", "None (Armature)"; yellow when
 * missing or of the wrong kind). A click, or typing, edits the name as text. True when the text changed. */
bool Editor::object_field_box(ui::Id id, const Recti &box, std::string &v, const std::string &shown, const std::string &none, bool bad,
                              Icon icon) {
  auto &u = ui_;
  if (u.editing(id) || (u.hovered(box) && u.in.pressed[0])) return u.text_field(id, box, v, nullptr, none.c_str());
  u.frame(box, u.theme.field, u.theme.field_border, u.px(3));
  const uint32_t col = v.empty() ? u.theme.text_dim : bad ? u.theme.warning : u.theme.text;
  const int is = box.h - u.px(6);
  u.draw_icon(icon, {box.x + u.px(4), box.y + u.px(3), is, is}, col);
  const std::string text = v.empty() ? none : shown;
  u.label({box.x + is + u.px(8), box.y, box.w - is - u.px(10), box.h}, text, col);
  if (u.record_buttons) u.button_rects["shown:" + text] = box;  // (tests read what a field says)
  return false;
}

bool Editor::object_field_picked(ui::Id id, std::string &v) {
  if (field_pick_.field != id || field_pick_.age > 1) return false;
  field_pick_.field = 0;
  if (v == field_pick_.value) return false;
  v = field_pick_.value;
  return true;
}

// Stored cube preview and a refresh scoped to this Inspector's owner.
void Editor::draw_reflection_settings(GameObject &g, ReflectionProbeComponent &probe, ui::Layout &lay) {
  auto &u = ui_;
  const Vec3 pos = g.world_position();
  u.label(lay.row(), strprintf("Capture at %.2f, %.2f, %.2f m", pos.x, pos.y, pos.z));
  const auto found = reflection_probe_bakes_.find(g.id);
  if (found == reflection_probe_bakes_.end()) u.label(lay.row(), "No stored capture.");
  else {
    const auto &b = found->second;
    const bool stale = b.has_capture && (length(b.capture_eye - pos) >= 1e-5f || std::clamp(probe.resolution, 16, 512) != b.size ||
        std::max(0.01f, probe.near_clip) != b.capture_near || std::max(1.0f, probe.far_clip) != b.capture_far);
    const char *status = stale ? "Capture settings changed" : b.from_unity ? "Unity capture" :
                         b.has_capture ? "Capture settings match" : "Capture origin unknown";
    u.label(lay.row(), strprintf("%s (%d px)", status, b.size), stale ? u.theme.warning : u.theme.text);
    u.tooltip("Only position, resolution and clipping are compared. Refresh after changing the room, materials or lights.");
    const auto labels = lay.row();
    u.label(labels, "Faces: +X  -X  +Y  -Y  +Z  -Z");
    const int side = std::max(1, std::min(lay.row_h * 2, labels.w / 6));
    const auto row = lay.row(side);
    for (int f = 0; f < 6; ++f) {
      if (b.size <= 0 || b.faces[f].size() != (size_t)b.size * b.size) continue;
      for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
          Vec3 color = b.faces[f][(size_t)(y * b.size / side) * b.size + x * b.size / side];
          u.canvas.fill_rect({row.x + f * side + x, row.y + y, 1, 1}, to_display_pixel(color, ViewTransform::Standard, 0));
        }
    }
  }
  if (probe.resolution > 512) u.label(lay.row(), "Native capture capped at 512 px.", u.theme.warning);
  std::string reason;
  if (!g.active_in_hierarchy() || !probe.enabled) reason = "Enable this probe and its object first.";
  else if (probe.mode == 2) reason = "Custom uses its own cubemap.";
  else if (!scene_->lighting.baked_gi) reason = "Enable Baked Global Illumination first.";
  else if (baking_ || unity_lighting_job_ || playing_) reason = "Stop Play or wait for lighting to finish.";
  if (u.button_enabled(lay.row(), "Refresh This Probe", reason.empty(), reason.c_str())) bake_start(g.id);
  u.tooltip("Path trace only this probe using Contribute GI geometry. Save the scene to keep it. Other captures and lightmaps stay unchanged.");
}

/* Round 455 (ADR 0119): a Light Probe Group's Inspector - a count (not a row a probe) and the buttons that change it; the
 * probes themselves are moved in the Scene view (click one, drag the gizmo). */
void Editor::draw_probe_group_extras(GameObject &g, LightProbeGroupComponent &pg, ui::Layout &lay) {
  auto &u = ui_;
  const int selected = pt_obj_ == g.id ? (int)pt_sel_.size() : 0;
  Recti row = lay.row(u.row_h() + u.px(2));
  const std::string line = strprintf("Probes: %zu%s", pg.positions.size(), selected ? strprintf(" (%d selected)", selected).c_str() : "");
  u.label({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, line, u.theme.text_dim);
  if (u.record_buttons) u.button_rects["shown:" + line] = row;  // (tests read the line)
  /* Round 509: three across when the labels fit, else two and one, else one a row. */
  const std::vector<Recti> bc = u.button_cells(lay, {"Add Probe", "Delete Selected", "Select All"}, u.row_h() + u.px(2));
  if (u.button(bc[0], "Add Probe")) probe_group_add(&g);
  u.tooltip("A probe at the middle of the group's probes (then move it with the gizmo).");
  if (u.button_enabled(bc[1], "Delete Selected", selected > 0, "Click probes in the Scene view first (Shift adds).")) {
    std::vector<int> idx = pt_sel_;
    probe_group_delete(&g, idx);
  }
  u.tooltip("Remove the selected probes.");
  if (u.button(bc[2], "Select All")) probe_group_select_all(&g);
  u.tooltip("Select every probe of this group, to move them together.");
  row = lay.row(u.row_h() + u.px(2));
  if (!pg.enabled) {
    u.label({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, "Off: its probes are grey, can't be clicked in the Scene view, and aren't baked.", u.theme.warning);
    row = lay.row(u.row_h() + u.px(2));
  }
  const char *note = lighting_from_unity_ ? "Unity's lightmaps are shown: Generate Lighting bakes these probes in their place."
                                          : "Generate Lighting bakes at these probes instead of the automatic grid.";
  u.label({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, note, u.theme.text_dim);
}

/* Round 339: View Angle Shapes' live line - where the Game camera is as its reference sees it and what the rows give
 * there - and a row added at that angle. */
void Editor::draw_view_shapes_extras(GameObject &g, ViewAngleShapes &vs, ui::Layout &lay) {
  auto &u = ui_;
  GameObject *cam_obj = nullptr;
  const Camera *cam = main_camera(*scene_, &cam_obj);
  Recti row = lay.row(u.row_h() + u.px(2));
  if (!cam || !cam_obj) {
    u.label({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, "No camera: the angles are the Game camera's", u.theme.text_dim);
    return;
  }
  float yaw = 0.0f, pitch = 0.0f;
  view_angle_of(view_shapes_reference(g, vs)->world_matrix(), cam_obj->world_position(), cam_obj->world_rotation().rotate({0, 0, 1}), cam->orthographic, yaw, pitch);
  std::vector<std::pair<std::string, float>> w;
  const MeshFilter *mf = g.get<MeshFilter>();  // (the keys the object's mesh has, as the views take them; on a root, any)
  view_angle_weights(vs, yaw, pitch, [mf](const std::string &k) { return !mf || !mf->mesh || mf->mesh->find_shape(k) >= 0; }, w);
  std::string line = strprintf("Game camera at yaw %.0f, pitch %.0f", yaw, pitch);
  for (const auto &[key, v] : w) line += strprintf("%s %s %.2f", &key == &w.front().first ? ":" : ",", key.c_str(), v);
  if (w.empty()) line += ": no row";
  u.label({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, line, u.theme.text_dim);
  if (u.record_buttons) u.button_rects["shown:" + line] = row;  // (tests read the line)
  row = lay.row(u.row_h() + u.px(2));
  const bool room = vs.rows.size() < 16;
  const bool add = u.button_enabled({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, "Add Row at the Game Camera's Angle", room, "16 rows at most");
  u.tooltip("A row at the angle the Game camera sees the reference from: set its Shape Key, then its Range and Falloff.");
  if (!add) return;
  ViewAngleRow r;
  r.yaw = std::round(yaw), r.pitch = std::round(pitch);
  vs.rows.push_back(r);
  mark_changed("Add View Angle Row");
}

/* An object field (Unity's ObjectField): a name typed in, an object of its kind dropped on it from the Hierarchy (one
 * of another kind is refused: the field turns red), or one chosen with the picker at its right. True when the name
 * changed. `name` keys it among the fields drawn this frame. */
bool Editor::object_field(const char *name, const Recti &f, std::string &v, const char *type, const GameObject *near) {
  auto &u = ui_;
  const ui::Id id = u.id(name);
  if (u.record_buttons) u.button_rects[std::string("field:") + name] = f;  // (tests drop onto a field by its name)
  const std::string label = type_label(type);
  const Recti box{f.x, f.y, f.w - f.h, f.h}, pick{box.right(), f.y, f.h, f.h};
  const GameObject *held = v.empty() ? nullptr : scene_->find_by_name(v);
  bool changed = object_field_picked(id, v);
  /* The picker: None and the scene's objects of the kind. */
  const ui::Id pid = u.id(std::string("pick:") + name);
  if (picker_button(pick)) u.open_popup(pid, {pick.x, pick.bottom(), 0, 0});
  u.tooltip("Select " + label + ": the scene's objects that can go here");
  u.popup(pid, u.px(220), [this, id, type, near] {
    if (ui_.menu_item("None")) field_pick_ = {id, ""};
    /* Round 338: the object's own first (a character's bones for its Camera Flatten or IK), then the rest. */
    auto below = [near](const GameObject &g) {
      for (const GameObject *o = &g; near && o; o = o->parent)
        if (o == near) return true;
      return false;
    };
    for (int pass = near ? 0 : 1; pass < 2; pass++) {
      if (pass == 1 && near) ui_.menu_separator();
      scene_->for_each_ordered([&](GameObject &g, int) {
        if (has_type(g, type) && below(g) == (pass == 0) && ui_.menu_item(g.name)) field_pick_ = {id, g.name};
      });
    }
  });
  changed = object_field_box(id, box, v, v + " (" + label + ")", "None (" + label + ")", !held || !has_type(*held, type), type_icon(type)) || changed;
  if (u.editing(id)) u.note_widget(box);  // (the field's own help tooltip goes on the box; a text field being edited has recorded itself)
  else u.mark_widget(box);
  const GameObject *g = hierarchy_drag_object();
  if (!g || !u.hovered(f)) return changed;
  const bool fits = has_type(*g, type);
  u.canvas.rect_outline(f, fits ? u.theme.focus : u.theme.error, u.px(2));
  if (!u.in.released[0]) return changed;
  object_field_took_drop();  // (the Hierarchy then leaves the selection as it was)
  if (u.editing(id)) u.stop_editing();  // (the edit buffer would write the old text back)
  if (!fits) {
    Log::warn("'%s' isn't a %s: the %s field takes an object with a %s component", g->name.c_str(), label.c_str(), name, type);
    return changed;
  }
  if (scene_->find_by_name(g->name) != g) Log::warn("Two objects are named '%s': the field finds the other one first. Rename one of them.", g->name.c_str());
  if (v == g->name) return changed;
  v = g->name;
  return true;
}

/* Whether an asset field's file is there, looked at once a second (not a disk check every frame). */
bool Editor::asset_file_exists(const std::string &path) {
  auto it = asset_exists_cache_.find(path);
  if (it != asset_exists_cache_.end() && now_seconds() - it->second.second < 1.0) return it->second.first;
  const bool there = fs::exists(resolve_asset_path(path));
  if (asset_exists_cache_.size() > 256) asset_exists_cache_.clear();
  asset_exists_cache_[path] = {there, now_seconds()};
  return there;
}

/* The project's files of one kind (".anim"), project-relative with '/' (the asset fields' pickers). */
std::vector<std::string> Editor::asset_paths_with_ext(const std::string &ext) {
  std::vector<std::string> out, dirs{assets_dir_};
  while (!dirs.empty()) {
    const std::string d = dirs.back();
    dirs.pop_back();
    for (const DirEntry &de : fs::list(d)) {
      const std::string p = fs::join(d, de.name);
      if (de.is_dir) dirs.push_back(p);
      else if (to_lower(fs::extension(de.name)) == ext) out.push_back(make_asset_relative(p));
    }
  }
  for (std::string &p : out) std::replace(p.begin(), p.end(), '\\', '/');
  std::sort(out.begin(), out.end());
  return out;
}

/* An asset field: "Walk (Animation Clip)", a file of its kind dragged from the Project window (another kind is
 * refused), or one chosen with the picker. True when the path changed. */
bool Editor::asset_field(const char *name, const Recti &f, std::string &path, const char *ext, const char *kind) {
  auto &u = ui_;
  const ui::Id id = u.id(name);
  if (u.record_buttons) u.button_rects[std::string("field:") + name] = f;
  const Recti box{f.x, f.y, f.w - f.h, f.h}, pick{box.right(), f.y, f.h, f.h};
  const bool there = !path.empty() && asset_file_exists(path);
  bool changed = object_field_picked(id, path);
  const ui::Id pid = u.id(std::string("pick:") + name);
  if (picker_button(pick)) {
    asset_pick_files_ = asset_paths_with_ext(ext);  // (the disk walked once, as the list opens)
    u.open_popup(pid, {pick.x, pick.bottom(), 0, 0});
  }
  u.tooltip(std::string("Select ") + kind + ": the project's " + ext + " files");
  u.popup(pid, u.px(260), [this, id] {
    if (ui_.menu_item("None")) field_pick_ = {id, ""};
    for (const std::string &p : asset_pick_files_)
      if (ui_.menu_item(fs::stem(p))) field_pick_ = {id, p};
  });
  changed = object_field_box(id, box, path, fs::stem(path) + " (" + kind + ")", std::string("None (") + kind + ")", !there, Icon::File) || changed;
  if (u.editing(id)) u.note_widget(box);  // (as above: not recorded twice)
  else u.mark_widget(box);
  AssetDrag &d = asset_drag_;
  if (!d.dragging || d.mat || !u.hovered(f)) return changed;
  const bool fits = to_lower(fs::extension(d.path)) == ext;
  u.canvas.rect_outline(f, fits ? u.theme.focus : u.theme.error, u.px(2));
  if (!u.in.released[0]) return changed;
  const std::string dropped = d.path;
  d = AssetDrag{};  // (taken here: nothing else acts on the drop)
  if (u.editing(id)) u.stop_editing();
  if (!fits) {
    Log::warn("%s isn't a %s: the %s field takes %s files", fs::filename(dropped).c_str(), kind, name, ext);
    return changed;
  }
  std::string rel = make_asset_relative(dropped);
  std::replace(rel.begin(), rel.end(), '\\', '/');
  if (rel == path) return changed;
  path = rel;
  return true;
}

/* The end of a Hierarchy press, once a frame after every window drew (so a field drawn after the Hierarchy took its
 * drop first). A row pressed while unselected is selected now - a click, a wobbly click, a reparent, a drop in the
 * Scene view - unless an object field took it; then the drag state goes. */
void Editor::finish_hierarchy_drag() {
  const ui::Input &in = ui_.in;
  if (in.released[0] && !in.cancelled && hier_pending_select_ && !hier_field_took_drop_ && scene_->find(hier_pending_select_)) select(hier_pending_select_);
  if (!in.down[0]) {
    hier_drag_ = 0;
    hier_dragging_ = false;
    hier_pending_select_ = 0;
    hier_field_took_drop_ = false;
  }
}

/* A component's (or any reflected) fields with the Inspector's widgets, outside the Inspector (task 0052: the Rigging
 * window). True when one changed this frame. */
bool Editor::draw_reflected(const std::function<void(Reflector &)> &fields, ui::Layout &lay) {
  InspectorReflector ir(*this, ui_, lay);
  fields(ir);
  return ir.changed;
}

/* The automasking options (task 0519, Blender 5.3; shared by Weight and Vertex Paint since task 0525): they hold parts
 * of the mesh back from the brush, and multiply. */
static void reflect_automask(Reflector &br, PaintAutomaskFields &a) {
  if (br.group("Automasking", false)) {
    br.field("Topology", a.am_topology);
    br.help("Only the connected piece the stroke starts on.");
    br.field("Mesh Boundary", a.am_boundary);
    br.help("Keeps the brush off the mesh's open edges, fading in over Propagation Steps edges.");
    if (a.am_boundary) br.field("Propagation Steps", a.am_boundary_steps, 1, 20);
    br.enumeration("Cavity", a.am_cavity, kWeightCavityModes, 3);
    br.help("Cavity paints the hollows more than the ridges; Inverted the ridges more than the hollows.");
    if (a.am_cavity != 0) {
      br.field("Cavity Factor", a.am_cavity_factor, 0.01f, 0.0f, 5.0f);
      br.field("Cavity Blur", a.am_cavity_blur, 0, 25);
    }
    br.field("View Normal", a.am_view_normal);
    br.help("Only the faces turned towards you, up to Limit degrees.");
    if (a.am_view_normal) {
      br.field("View Limit", a.am_view_limit, 1.0f, 0.0f, 180.0f);
      br.field("View Falloff", a.am_view_falloff, 0.01f, 0.0001f, 1.0f);
    }
    br.field("Area Normal", a.am_area_normal);
    br.help("Only the faces turned the way the surface faced where the stroke began.");
    if (a.am_area_normal) {
      br.field("Area Limit", a.am_area_limit, 1.0f, 0.0f, 180.0f);
      br.field("Area Falloff", a.am_area_falloff, 0.01f, 0.0001f, 1.0f);
    }
  }
  br.group_end();
}

/* Weight Paint's toggle and, while painting `g`, the brush (task 0046; in the Rigging window since task 0052). */
void Editor::draw_weight_paint_controls(GameObject *g, MeshFilter *mf, ui::Layout &lay) {
  auto &u = ui_;
  if (!mf || !mf->mesh) return;
  Recti wrow = lay.row(u.row_h() + u.px(2));
  const bool painting = weight_paint_ && wp_obj_ == g->id;
  if (u.button({wrow.x + u.px(4), wrow.y, wrow.w - u.px(8), wrow.h}, painting ? "Exit Weight Paint" : "Weight Paint", painting, Icon::Vertex))
    set_weight_paint(!painting);
  u.tooltip("Paint the chosen group's weights with a brush (Blender: Weight Paint mode). Blue is 0, green 0.5, red 1.");
  if (!painting) return;
  InspectorReflector br(*this, u, lay);
  br.enumeration("Brush", wp_brush_.mode, kWeightBrushModes, 4);
  brush_banks_sync();  // (round 540: the Radius and Strength below are this brush's)
  br.help("Add Weight raises (Ctrl, or the pen's eraser end, lowers instead), Subtract lowers, Set Weight moves towards Weight (Ctrl: towards 1 - Weight), Blur evens out with the neighbours.");
  br.field("Radius", wp_brush_.radius, 1.0f, 1.0f, 500.0f);
  br.field("Strength", wp_brush_.strength, 0.01f, 0.0f, 1.0f);
  br.field("Unified Size", wp_bank_.unified_size);
  br.field("Unified Strength", wp_bank_.unified_strength);
  brush_banks_sync();  // (a switch just ticked takes effect in this frame)
  br.field("Weight", wp_brush_.weight, 0.01f, 0.0f, 1.0f);
  br.enumeration("Falloff", wp_brush_.falloff, kWeightFalloffs, 6);
  br.field("Mirror X", wp_brush_.mirror_x);
  br.field("Front Faces Only", wp_brush_.front_only);
  reflect_automask(br, wp_brush_);
  br.field("Clean Below", wp_clean_below_, 0.005f, 0.0f, 1.0f);  // (task 0287: Clean's threshold)
  const int hw = (lay.area.w - u.px(16)) / 2;
  Recti brow = lay.row(u.row_h() + u.px(2));
  if (u.button({brow.x + u.px(4), brow.y, hw, brow.h}, "Normalize All")) command("wpnormalize");
  u.tooltip("Each vertex's weights over all groups add up to 1 (Blender: Normalize All).");
  const Recti cb{brow.x + u.px(8) + hw, brow.y, hw, brow.h};
  if (u.record_buttons) u.button_rects["wp:Clean"] = cb;
  if (u.button(cb, "Clean")) weight_paint_command({"wpclean", strprintf("%g", wp_clean_below_)});
  u.tooltip(strprintf("Weights at or under %g (Clean Below) become 0 (Blender: Clean).", wp_clean_below_));
}

/* Vertex Paint's toggle and, while painting `g`, the layer and the brush (task 0525, ADR 0152; in the Inspector's
 * MeshFilter, under the Rigging row). */
void Editor::draw_vertex_paint_controls(GameObject *g, MeshFilter *mf, ui::Layout &lay, Recti toggle) {
  auto &u = ui_;
  if (!g || !mf || !mf->mesh) return;
  const bool painting = vertex_paint_ && vp_obj_ == g->id;
  if (u.record_buttons) u.button_rects["vp:Toggle"] = toggle;
  if (u.button(toggle, painting ? "Exit Vertex Paint" : "Vertex Paint", painting, Icon::Vertex)) set_vertex_paint(!painting);
  u.tooltip("Paint the mesh's color attribute with a brush (Blender: Vertex Paint mode). Games read it as the vertex colors.");
  if (!colors_dropped_note_.empty() && colors_dropped_obj_ == g->id) {  // (ADR 0152: paint is never lost silently)
    Recti note = lay.row(u.row_h() + u.px(2));
    const int okw = u.px(40);
    u.label({note.x + u.px(4), note.y, note.w - okw - u.px(12), note.h}, "A color layer was dropped by the last edit (Undo brings it back)", u.theme.warning);
    u.tooltip(colors_dropped_note_);
    if (u.record_buttons) u.button_rects["vp:DroppedOK"] = {note.x + note.w - okw - u.px(4), note.y, okw, note.h};
    if (u.button({note.x + note.w - okw - u.px(4), note.y, okw, note.h}, "OK")) colors_dropped_note_.clear();
  }
  if (!painting) return;
  const Mesh &m = *mf->mesh;
  std::vector<const char *> names;
  for (const ColorAttribute &c : m.color_attributes) names.push_back(c.name.c_str());
  InspectorReflector br(*this, u, lay);
  if (!names.empty()) {
    int active = std::max(0, std::min(m.active_color, (int)names.size() - 1));
    const int was = active;
    br.enumeration("Layer", active, names.data(), (int)names.size());
    const bool point = m.color_attributes[(size_t)was].domain == ColorAttribute::Domain::Point;
    br.help(point ? "One color per vertex (Blender: Point)." : "One color per face corner, so a seam can change color (Blender: Face Corner).");
    if (active != was) {
      /* The name directly (it may hold spaces); the command copies the mesh, so `m` is not read after it. */
      const std::string name = m.color_attributes[(size_t)active].name;
      color_attribute_command({"colorattr", "active", name});
      return;
    }
  }
  br.enumeration("Brush", vp_brush_.tool, kVertexPaintTools, 4);
  br.help("Draw paints the color (Ctrl: the inverse, or Add and Subtract swapped), Blur evens out with the neighbours, Average with the whole brush, Smear drags color along the stroke.");
  if (vp_brush_.tool == 0) br.enumeration("Blend", vp_brush_.blend, kVertexPaintBlends, 6);
  br.color("Color", vp_brush_.color);
  br.field("Alpha", vp_brush_.alpha, 0.01f, 0.0f, 1.0f);
  br.field("Radius", vp_brush_.radius, 1.0f, 1.0f, 500.0f);
  br.field("Strength", vp_brush_.strength, 0.01f, 0.0f, 1.0f);
  br.enumeration("Falloff", vp_brush_.falloff, kWeightFalloffs, 6);
  br.field("Mirror X", vp_brush_.mirror_x);
  br.field("Front Faces Only", vp_brush_.front_only);
  reflect_automask(br, vp_brush_);
  /* Round 559: two buttons side by side, or one under the other when a row cannot hold both words (1024 x 1.5). */
  const std::vector<Recti> cells = u.button_cells(lay, {"New Point Layer", "New Corner Layer"}, u.row_h() + u.px(2), 2);
  int k = 1;
  while (m.find_color(strprintf("Color.%03d", k)) >= 0) k++;
  if (u.button(cells[0], "New Point Layer")) command(strprintf("colorattr add Color.%03d point", k));
  u.tooltip("A new white layer, one color per vertex.");
  if (u.button(cells[1], "New Corner Layer")) command(strprintf("colorattr add Color.%03d corner", k));
  u.tooltip("A new white layer, one color per face corner (sharp color changes across edges).");
}

}  // namespace bl

namespace bl {

/* ---- the Inspector's essentials (task 0190, ADR 0060 amended: progressive disclosure) ---- */

/* How many fields a component shows before Show more (-1: all of them - the preference off, or opened). */
int Editor::essentials_limit(const std::string &type) const {
  // The decal's channels and advanced settings already have their own foldouts.
  if (type == CameraFilters::kName || type == SurfaceDecal::kName) return -1;
  return inspector_essentials_ && !inspector_more_.count(type) ? kEssentialFields : -1;
}

void Editor::draw_show_more(ui::Layout &lay, const std::string &type, int hidden, int seen) {
  auto &u = ui_;
  if (!inspector_essentials_) return;
  const bool opened = inspector_more_.count(type) > 0 && seen > kEssentialFields;
  if (hidden <= 0 && !opened) return;
  Recti row = lay.row();
  const std::string label = opened ? "Show less" : strprintf("Show %d more", hidden);
  if (!u.button({row.x + u.px(4), row.y, std::min(row.w - u.px(8), u.px(140)), row.h}, label)) return;
  if (opened) inspector_more_.erase(type);
  else inspector_more_.insert(type);
}

/* Paint Mode's toggle and brush (task 0245), in the Modeling Tools window's Paint section. */
/* A labelled dropdown row in a tool section (task 0264); its rectangle recorded for the tests under `key`. */
bool Editor::tool_combo_row(ui::Layout &lay, const char *label, const char *key, int &cur, const std::vector<std::string> &items) {
  auto &u = ui_;
  const Recti r = lay.row(u.row_h() + u.px(2));
  u.label({r.x + u.px(4), r.y, u.px(92), r.h}, label);
  std::vector<const char *> names;
  for (const std::string &s : items) names.push_back(s.c_str());
  const Recti c{r.x + u.px(98), r.y + u.px(1), r.w - u.px(102), r.h - u.px(2)};
  if (u.record_buttons) u.button_rects[key] = c;
  return u.combo(u.id(key), c, cur, names.data(), (int)names.size());
}

/* Task 0264: what Scatter can copy - every mesh object in the scene but the one being painted on and the scattered
 * instances themselves (children of a Scatter object). */
std::vector<std::string> Editor::scatter_source_choices() const {
  std::vector<std::string> out;
  std::unordered_set<std::string> seen;  // (round 418: a find per object over the names so far was 112 ms a frame on 10,000 objects)
  const GameObject *target = active_object();
  scene_->for_each([&](GameObject &g) {
    if (&g == target || !g.mesh_filter() || !g.mesh_filter()->mesh) return;
    if (g.parent && g.parent->name.rfind("Scatter", 0) == 0) return;
    if (seen.insert(g.name).second) out.push_back(g.name);
  });
  return out;
}

/* Task 0264: the mask's choices - None, then each layer of the painted object's surface by its place and name. */
std::vector<std::string> Editor::scatter_mask_choices() {
  std::vector<std::string> out{"None"};
  std::string why;
  const ProceduralTexturePtr pt = active_object() ? surface_of(active_object(), &why) : nullptr;
  if (!pt) return out;
  for (size_t i = 0; i < pt->layers.size(); i++) {
    const TextureLayer &l = *pt->layers[i];
    out.push_back(strprintf("%zu: %s", i, l.name.empty() ? l.type_name() : l.name.c_str()));  // (an unnamed layer by its type, as the Textures window shows it)
  }
  return out;
}

/* Task 0272: a row of equal buttons; `hit` the one pressed. Each recorded as <prefix>:<label> for the tests. */
bool Editor::row_buttons(ui::Layout &lay, const char *prefix, const std::vector<const char *> &labels, int &hit) {
  auto &u = ui_;
  const Recti row = lay.row(u.row_h() + u.px(2));
  const int n = std::max(1, (int)labels.size()), w = (row.w - u.px(8)) / n;
  hit = -1;
  for (int i = 0; i < n; i++) {
    const Recti b{row.x + u.px(4) + i * w, row.y, w - u.px(2), row.h};
    if (u.record_buttons) u.button_rects[std::string(prefix) + ":" + labels[(size_t)i]] = b;
    if (u.button(b, labels[(size_t)i])) hit = i;
  }
  return hit >= 0;
}

/* The Scatter section (task 0248): the source, the density and the randomness, the mask. */
void Editor::draw_scatter_tools(ui::Layout &lay) {
  auto &u = ui_;
  const GameObject *g = active_object();
  const bool mesh = g && g->mesh_filter() && g->mesh_filter()->mesh;
  Recti row = lay.row(u.row_h() + u.px(2));
  if (u.button_enabled({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, scatter_ ? "Exit Scatter" : "Scatter", scatter_ || (mesh && !playing_), playing_ ? "Not while playing: stop Play first." : "Select a mesh object to scatter onto.", scatter_, ui::Icon::Vertex)) set_scatter(!scatter_);
  u.tooltip("Paint instances of an object onto surfaces (rocks, tufts, props): name the source below, then dab; the pen's eraser end removes.");
  /* Task 0264: the source and the mask by name, not typed: an Unreal user picks an asset from a list. */
  const std::vector<std::string> sources = scatter_source_choices();
  int si = -1;
  for (size_t i = 0; i < sources.size(); i++)
    if (sources[i] == scatter_brush_.source) si = (int)i;
  if (sources.empty()) {
    row = lay.row(u.row_h() + u.px(2));
    u.label({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, "Source: add another mesh to copy (a rock, a tuft)", u.theme.text_dim);
  }
  else if (tool_combo_row(lay, "Source", "scatter:source", si, sources) && si >= 0) scatter_brush_.source = sources[(size_t)si];
  const std::vector<std::string> masks = scatter_mask_choices();
  std::vector<std::string> masks_shown = masks;
  int mi = scatter_brush_.mask_layer + 1;
  if (mi >= (int)masks.size()) masks_shown.push_back(strprintf("%d: (not in this surface)", scatter_brush_.mask_layer)), mi = (int)masks_shown.size() - 1;  // (still set: said so)
  if (masks_shown.size() > 1 && tool_combo_row(lay, "Mask Layer", "scatter:mask", mi, masks_shown) && mi < (int)masks.size()) scatter_brush_.mask_layer = mi - 1;
  InspectorReflector br(*this, u, lay);
  br.field("Density", scatter_brush_.density, 0.1f, 0.0f, 10000.0f);
  br.field("Radius", scatter_brush_.radius, 0.05f, 0.01f, 1000.0f);
  br.field("Scale Min", scatter_brush_.scale_min, 0.01f, 0.001f, 100.0f);
  br.field("Scale Max", scatter_brush_.scale_max, 0.01f, 0.001f, 100.0f);
  br.field("Rotate", scatter_brush_.rotate, 1.0f, 0.0f, 180.0f);
  static const char *aligns[] = {"Surface Normal", "World Up"};
  br.enumeration("Align", scatter_brush_.align, aligns, 2);
  const int seed_shown = (int)std::min<uint32_t>(scatter_brush_.seed, 1000000u);  // (task 0286: another arrangement of the same dab)
  int seed = seed_shown;
  br.field("Seed", seed, 0, 1000000);
  if (seed != seed_shown) scatter_brush_.seed = (uint32_t)std::max(0, seed);
  br.field("Tint", scatter_brush_.tint);
  if (scatter_brush_.tint) br.color("Tint Color", scatter_brush_.tint_color);
  br.help("Density: instances a square metre of the dab's disc, jittered from the seed (a dab is repeatable). Mask Layer: a Paint layer\n"
          "of the surface's stack, chosen by name above, whose painted texels keep instances off (a path; the list shows once the object has a surface). The instances are children of one Scatter object:\n"
          "select, move or delete them as usual; scatter merge joins them into one mesh for export.");
  row = lay.row(u.row_h() + u.px(2));
  if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, "Merge Instances", false)) scatter_merge();
  u.tooltip("The scattered copies joined into one mesh (fewer objects to draw; they stop being separate copies).");
}

/* The names an Anchor can read (task 0291): the texture's named top-level layers - the ones the stack makes anchors of
 * (src/texture/surface.cpp); an Anchor reads one below its own layer, so the list runs bottom to top. */
std::vector<std::string> Editor::anchor_layer_names(const ProceduralTexture &t) const {
  std::vector<std::string> out;
  for (const auto &l : t.layers)
    if (l && !l->name.empty() && std::find(out.begin(), out.end(), l->name) == out.end()) out.push_back(l->name);
  return out;
}

/* A group field's choices (task 0289): the whole mesh, the Inspector object's vertex groups, and a typed name the mesh
 * hasn't kept as it is; a mesh without groups gets none (its field stays typed). */
std::vector<std::string> Editor::group_choices(const std::string &current) {
  std::vector<std::string> out{"(the whole mesh)"};
  const GameObject *g = inspector_object();  // (the Inspector's: pinned, or the selection)
  const MeshFilter *mf = g ? g->mesh_filter() : nullptr;
  if (!mf || !mf->mesh || mf->mesh->vertex_groups.empty()) return out;  // (no groups: the typed field stays)
  for (const VertexGroup &vg : mf->mesh->vertex_groups) out.push_back(vg.name);
  if (!current.empty() && std::find(out.begin() + 1, out.end(), current) == out.end()) out.push_back(current);
  return out;
}

/* Task 0289: shape keys added and removed in the Inspector (MeshRenderer), what `shape add` and `shape remove` did. */
void Editor::draw_shape_key_buttons(ui::Layout &lay, GameObject &g) {
  auto &u = ui_;
  const MeshFilter *mf = g.mesh_filter();
  if (!mf || !mf->mesh) return;
  Recti row = lay.row(u.row_h() + u.px(2));
  const int hw = (row.w - u.px(12)) / 2;
  const Recti add{row.x + u.px(4), row.y, hw, row.h}, rem{row.x + u.px(8) + hw, row.y, hw, row.h};
  if (u.record_buttons) u.button_rects["shape:Add"] = add, u.button_rects["shape:Remove"] = rem;
  const bool selected = &g == active_object();  // (a pinned Inspector shows another object: the keys are the selection's)
  if (u.button_enabled(add, "Add Shape Key", selected, "The Inspector is pinned to another object: select this one first.")) {
    std::string name = "Key 1";
    for (int k = 2; mf->mesh->find_shape(name) >= 0; k++) name = strprintf("Key %d", k);
    shape_command({"shape", "add", name});
  }
  u.tooltip("A shape key (Unity's blend shape): the mesh pushed out a little along its normals, to sculpt or edit; its weight is the\n"
            "BlendShape field above, and animates.");
  const ui::Id id = u.id("shape_remove");
  if (u.button_enabled(rem, "Remove...", selected && !mf->mesh->shape_keys.empty(), selected ? "No shape keys yet." : "The Inspector is pinned to another object: select this one first."))
    u.open_popup(id, rem);
  u.tooltip("Pick a shape key to remove (Undo brings it back).");
  draw_shape_key_problems(lay, *mf->mesh);  // (round 356: a key that moves nothing, a duplicate, the visemes missing)
  u.popup(id, u.px(220), [this, &g] {
    const MeshFilter *f = g.mesh_filter();
    if (!f || !f->mesh) return;
    std::vector<std::string> names;
    for (const ShapeKey &k : f->mesh->shape_keys) names.push_back(k.name);
    for (const std::string &n : names)
      if (ui_.menu_item(n)) shape_command({"shape", "remove", n});
  });
}

/* Round 406 (task 0383): the MeshRenderer's BlendShapes as Unity's Skinned Mesh Renderer shows them - a foldout, a row a
 * shape with its name, a slider and a number in 0-100 (stored 0-1), a filter box from eight shapes on, the name tinted
 * when the open clip animates the shape (blue) or has a key at the playhead (red), an Edit toggle (Blender's active
 * shape key) - then the key tools. */
void Editor::draw_blend_shapes(ui::Layout &lay, GameObject &g) {
  auto &u = ui_;
  const MeshFilter *mf = g.mesh_filter();
  if (!mf || !mf->mesh) return;
  MeshRenderer *mr = g.get<MeshRenderer>();
  const Mesh &m = *mf->mesh;
  if (m.shape_keys.empty()) return draw_shape_key_buttons(lay, g);  // (as Unity: no foldout without blend shapes - Add alone)
  const Recti head = lay.row(u.row_h() + u.px(2));
  if (u.record_buttons) u.button_rects["shape:BlendShapes"] = head;
  u.foldout({head.x + u.px(4), head.y, head.w - u.px(8), head.h}, strprintf("BlendShapes (%zu)", m.shape_keys.size()), blend_shapes_open_);
  u.tooltip("The mesh's shape keys (Unity: the Skinned Mesh Renderer's BlendShapes; Blender: Shape Keys), 0-100 as Unity shows\n"
            "them. Right-click a row for its keyframe; Edit opens the shape for Edit Mode and Sculpt.");
  if (!blend_shapes_open_) return;
  if (m.shape_keys.size() >= 8) {
    const Recti fr = lay.row(u.row_h() + u.px(2));
    if (u.record_buttons) u.button_rects["shape:Filter"] = fr;
    u.text_field(u.id("shape_filter"), {fr.x + u.px(4), fr.y, fr.w - u.px(8), fr.h}, blend_shape_filter_, nullptr, "Filter shapes");
  }
  const std::string f = m.shape_keys.size() >= 8 ? to_lower(blend_shape_filter_) : std::string();  // (no box: no filter)
  for (const ShapeKey &k : m.shape_keys) {
    if (!f.empty() && to_lower(k.name).find(f) == std::string::npos) continue;
    if (!mr) mr = g.add<MeshRenderer>();
    draw_blend_shape_row(lay, g, *mr, k.name);
  }
  draw_blend_shape_tools(lay, g);
}

void Editor::draw_blend_shape_row(ui::Layout &lay, GameObject &g, MeshRenderer &mr, const std::string &name) {
  auto &u = ui_;
  const Recti row = lay.row(u.row_h() + u.px(2));
  if (u.record_buttons) u.button_rects["shape:row:" + name] = row;
  const std::string prop = "MeshRenderer.BlendShape/" + name;
  const int state = anim_keyable(&g) ? anim_property_state(&g, prop) : 0;  // (2: a key at the playhead - red; 1: animated - blue)
  const uint32_t tint = state == 2 ? u.theme.warning : state ? u.theme.focus : u.theme.text;
  const int label_w = std::max(u.px(60), row.w * 2 / 5), num_w = u.px(44), edit_w = u.px(34);
  const Recti label{row.x + u.px(4), row.y, label_w - u.px(8), row.h};
  u.label(label, name, tint);
  if (u.hovered(label)) u.tooltip(state == 2 ? "Keyed at the playhead." : state ? "Animated by the open clip." : "The shape's name (right-click: Add Key, Reset, Copy Name).");
  const bool editing = mr.edit_shape == name;
  float pct = mr.shape_weight(name) * 100.0f;
  const float before = pct;
  const Recti sr{row.x + label_w, row.y + u.px(2), row.w - label_w - num_w - edit_w - u.px(12), row.h - u.px(4)};
  const Recti nr{sr.right() + u.px(4), row.y, num_w, row.h};
  u.slider(u.id("shape_slider:" + name), sr, pct, 0.0f, 100.0f);
  u.float_field(u.id("shape_num:" + name), nr, pct, 0.5f, 0.0f, 100.0f, "%.0f");
  if (pct != before) {
    mr.set_shape_weight(name, pct / 100.0f);
    mark_changed("Shape Key Weight");
  }
  const Recti er{nr.right() + u.px(4), row.y, edit_w, row.h};
  if (u.record_buttons) u.button_rects["shape:edit:" + name] = er;
  if (u.button(er, "Edit", editing)) set_edit_shape(g, editing ? "" : name);
  u.tooltip(editing ? "Editing this shape: Edit Mode and Sculpt move it, not the basis. Click again to fold the edit into the shape."
                    : "Edit this shape (Blender: the active shape key): Edit Mode and Sculpt then shape it, the basis stays.");
  const ui::Id rid = u.id("shape_menu:" + name);
  if (u.hovered(row) && u.in.pressed[1]) u.open_popup(rid, {u.in.mx, u.in.my, 0, 0});
  GameObject *gp = &g;
  MeshRenderer *mrp = &mr;
  u.popup(rid, u.px(170), [this, gp, mrp, name, prop] {
    if (ui_.menu_item("Add Key", nullptr, false, anim_keyable(gp))) anim_key_property(gp, prop, 1);
    ui_.tooltip("A key of this shape's weight at the playhead in the open clip (Unity: the row's key menu).");
    if (ui_.menu_item("Reset to 0")) mrp->set_shape_weight(name, 0.0f), mark_changed("Shape Key Weight");
    if (ui_.menu_item("Copy Name") && ui_.clipboard_set) ui_.clipboard_set(name);
  });
}

/* The key tools under the rows: Add and Remove (task 0289), Rename, Duplicate, New from Mix (round 406), the problems. */
void Editor::draw_blend_shape_tools(ui::Layout &lay, GameObject &g) {
  auto &u = ui_;
  draw_shape_key_buttons(lay, g);
  const MeshFilter *mf = g.mesh_filter();
  if (!mf || !mf->mesh || mf->mesh->shape_keys.empty()) return;
  const bool selected = &g == active_object();
  /* Round 509: three across when the labels fit, else wrapped ("Duplicate" was cut at 1.5x). */
  const std::vector<Recti> cells = u.button_cells(lay, {"Rename...", "Duplicate", "New from Mix"}, u.row_h() + u.px(2));
  const Recti ren = cells[0], dup = cells[1], mix = cells[2];
  if (u.record_buttons) u.button_rects["shape:Rename"] = ren, u.button_rects["shape:Duplicate"] = dup, u.button_rects["shape:Mix"] = mix;
  const ui::Id rid = u.id("shape_rename");
  if (u.button_enabled(ren, "Rename...", selected, "The Inspector is pinned to another object: select this one first.")) u.open_popup(rid, ren);
  u.tooltip("Rename a shape key: the clips' BlendShape tracks and the visemes that name it follow.");
  if (u.button_enabled(dup, "Duplicate", selected, "The Inspector is pinned to another object: select this one first.")) {
    const std::string first = mf->mesh->shape_keys.front().name;
    const MeshRenderer *mr = g.get<MeshRenderer>();
    shape_command({"shape", "duplicate", mr && !mr->edit_shape.empty() ? mr->edit_shape : first});
  }
  u.tooltip("A copy of the shape being edited (its edit folded first; else the first key) as a new key, to vary.");
  if (u.button_enabled(mix, "New from Mix", selected, "The Inspector is pinned to another object: select this one first.")) shape_command({"shape", "mix"});
  u.tooltip("A new shape key of the current mix of weights (Blender: New Shape from Mix): the pose you dialled in as one shape.");
  u.popup(rid, u.px(240), [this, &g] {
    const MeshFilter *f = g.mesh_filter();
    if (!f || !f->mesh) return;
    for (const ShapeKey &k : f->mesh->shape_keys)
      if (ui_.menu_item(k.name, nullptr, blend_shape_rename_ == k.name)) blend_shape_rename_ = k.name;
    if (blend_shape_rename_.empty()) return;
    const Recti r = ui_.popup_row(ui_.row_h() + ui_.px(6));
    const ui::Id tid = ui_.id("shape_rename_text");
    bool committed = false;
    if (!ui_.editing(tid)) ui_.begin_edit(tid, blend_shape_rename_, true), blend_shape_rename_text_ = blend_shape_rename_;
    ui_.text_field(tid, r.shrink(ui_.px(3)), blend_shape_rename_text_, &committed, "New name, Enter");
    if (!committed || blend_shape_rename_text_.empty() || blend_shape_rename_text_ == blend_shape_rename_) return;
    shape_command({"shape", "rename", blend_shape_rename_, blend_shape_rename_text_});
    blend_shape_rename_.clear();
    ui_.close_popups();
  });
}

/* Round 406: Edit this shape. The key's delta goes onto the positions (the basis kept here), so Edit Mode and Sculpt
 * shape the key; clearing it (the toggle, leaving Edit Mode or Sculpt, a save) folds the positions back into the
 * key's delta and restores the basis. A topology edit in between loses the key's edit (said). */
void Editor::set_edit_shape(GameObject &g, const std::string &name) {
  fold_edit_shape();
  MeshFilter *mf = g.mesh_filter();
  MeshRenderer *mr = g.get<MeshRenderer>();
  if (!mf || !mf->mesh || name.empty()) return;
  const int i = mf->mesh->find_shape(name);
  if (i < 0) return Log::warn("shape edit: no key '%s'", name.c_str());
  if (!mr) mr = g.add<MeshRenderer>();
  Mesh &m = *mesh_make_mutable(mf->mesh);
  const ShapeKey &k = m.shape_keys[(size_t)i];
  if (k.delta.size() != m.vert_count()) return Log::warn("shape edit: '%s' doesn't fit the mesh any more (remove and add it again)", name.c_str());
  m.edit_basis = m.positions;  // (in the mesh: undo and redo carry it with the positions; exporters fold by it)
  m.edit_shape = name;
  m.edit_show_full = edit_mode_ || sculpt_;  // (in those modes the key shows in full - the edit is what is worked on)
  for (size_t v = 0; v < m.positions.size(); v++) m.positions[v] = m.positions[v] + k.delta[v];
  mr->edit_shape = name;
  m.touch();
  mark_changed("Edit Shape Key");
  Log::info("Editing shape '%s' on %s: Edit Mode and Sculpt now shape it; Edit again (or leave the mode) folds it back", name.c_str(), g.name.c_str());
}

void Editor::show_edit_shape_full(GameObject &g) {
  MeshFilter *mf = g.mesh_filter();
  if (!mf || !mf->mesh || mf->mesh->edit_shape.empty() || mf->mesh->edit_show_full) return;
  Mesh &m = *mesh_make_mutable(mf->mesh);
  m.edit_show_full = true;
  m.touch();
}

/* Every shape open for editing folds (one is open at a time, but undo can bring an open one back). */
void Editor::fold_edit_shape() {
  if (!scene_) return;
  std::vector<GameObject *> open;
  scene_->for_each([&](GameObject &g) {
    const MeshRenderer *mr = g.get<MeshRenderer>();
    const MeshFilter *mf = g.mesh_filter();
    if ((mr && !mr->edit_shape.empty()) || (mf && mf->mesh && !mf->mesh->edit_shape.empty())) open.push_back(&g);
  });
  for (GameObject *g : open) fold_edit_shape_of(*g);
}

void Editor::fold_edit_shape_of(GameObject &g) {
  MeshFilter *mf = g.mesh_filter();
  MeshRenderer *mr = g.get<MeshRenderer>();
  if (!mf || !mf->mesh) return;
  if ((!mr || mr->edit_shape.empty()) && mf->mesh->edit_shape.empty()) return;  // (nothing open: no step, nothing touched)
  const std::string name = mr && !mr->edit_shape.empty() ? mr->edit_shape : mf->mesh->edit_shape;
  if (mr) mr->edit_shape.clear();
  Mesh &m = *mesh_make_mutable(mf->mesh);
  m.edit_shape.clear();
  m.edit_show_full = false;
  const int i = m.find_shape(name);
  if (i >= 0 && m.vert_count() == m.edit_basis.size()) {
    ShapeKey &k = m.shape_keys[(size_t)i];
    k.delta.resize(m.vert_count());
    for (size_t v = 0; v < m.positions.size(); v++) k.delta[v] = m.positions[v] - m.edit_basis[v];
    m.positions = m.edit_basis;
  }
  else if (i >= 0) {
    Log::warn("Shape '%s': the mesh's vertices changed while it was edited - the edit stays in the mesh, the key is kept as it was", name.c_str());
  }
  m.edit_basis.clear();
  m.touch();
  mark_changed("Edit Shape Key");
}

/* A light aimed at a point typed in (task 0287): what `aimlight x y z` did, beside the eyedropper. */
void Editor::draw_light_aim_point(ui::Layout &lay, GameObject &g) {
  auto &u = ui_;
  InspectorReflector br(*this, u, lay);
  br.field("Aim X", light_aim_.x, 0.05f, -1e5f, 1e5f);
  br.field("Aim Y", light_aim_.y, 0.05f, -1e5f, 1e5f);
  br.field("Aim Z", light_aim_.z, 0.05f, -1e5f, 1e5f);
  Recti row = lay.row(u.row_h() + u.px(2));
  const Recti b{row.x + u.px(4), row.y, row.w - u.px(8), row.h};
  if (u.record_buttons) u.button_rects["light:Aim"] = b;
  const Light *l = g.get<Light>();
  const bool point = l && l->type == 1;
  if (u.button(b, point ? "Reach These Numbers (sets Range)" : "Aim at These Numbers", false, ui::Icon::Light)) {
    if (length(light_aim_ - g.world_position()) < 1e-5f) toast(LogLevel::Warning, "That point is the light's own place: type another.");
    else aim_light(g, light_aim_);
  }
  u.tooltip(point ? "The light's range grows to reach the point above (world X, Y, Z)." : "The light turns to shine at the point above (world X, Y, Z).");
}

/* Guide lines by numbers (task 0287): what `guide px py pz dx dy dz` did - a point and a direction. */
void Editor::draw_guide_by_numbers(ui::Layout &lay) {
  auto &u = ui_;
  InspectorReflector br(*this, u, lay);
  br.field("Guide Through X", guide_point_.x, 0.05f, -1e5f, 1e5f);
  br.field("Guide Through Y", guide_point_.y, 0.05f, -1e5f, 1e5f);
  br.field("Guide Through Z", guide_point_.z, 0.05f, -1e5f, 1e5f);
  static const char *const kDirs[] = {"Along X", "Along Y", "Along Z"};
  br.enumeration("Guide Direction", guide_axis_, kDirs, 3);
  Recti row = lay.row(u.row_h() + u.px(2));
  const Recti b{row.x + u.px(4), row.y, row.w - u.px(8), row.h};
  if (u.record_buttons) u.button_rects["guides:Add"] = b;
  if (!u.button(b, "Add Guide Line", false)) return;
  Vec3 d;
  d[guide_axis_] = 1.0f;
  add_guide(guide_point_, d);
}

/* A construction line through p along the unit d - the console's `guide` and the panel's Add Guide Line (task 0287);
 * one already there is said, not added again. */
bool Editor::add_guide(Vec3 p, Vec3 d) {
  for (const GuideLine &gl : scene_->guides)
    if (std::fabs(dot(gl.d, d)) > 0.9999f && length(cross(p - gl.p, gl.d)) < 1e-5f * std::max(1.0f, length(p))) {
      Log::info("Guide: that one is already there");
      return false;
    }
  scene_->guides.push_back({p, d});
  show_guides_ = true;
  mark_changed("Add Guide Line");
  Log::info("Guide through (%g, %g, %g) along (%g, %g, %g) (%zu guides)", p.x, p.y, p.z, d.x, d.y, d.z, scene_->guides.size());
  return true;
}

/* Render Animation's range and frame rate (task 0288: what `renderanim first last fps` set); 0 is the sequence's or
 * the clip's own. */
void Editor::draw_render_range(ui::Layout &lay) {
  auto &u = ui_;
  InspectorReflector br(*this, u, lay);
  br.field("First Frame", ranim_first_, 0, 1000000);
  br.field("Last Frame", ranim_last_, 0, 1000000);
  br.field("Frame Rate", ranim_fps_, 1.0f, 0.0f, 240.0f);
  br.help("First, Last and Frame Rate at 0: the scene sequence's own (or the selected object's clip's).");
  static const char *const kPresets[] = {"H.264 (MP4)", "ProRes 422 (MOV)", "VRChat (MP4, 1080p)"};
  int preset = ranim_preset_;
  if (u.combo(u.id("render_preset"), lay.row(), preset, kPresets, 3)) set_render_preset(preset == 1 ? "prores" : preset == 2 ? "vrchat" : "h264");  // (round 391)
  u.tooltip("What the frames become: H.264 to share, ProRes 422 to edit further (After Effects, Premiere), or VRChat's video players' MP4.");
}

/* The Strokes section (task 0248): the tool, its kind and sizes, the normals mode. */
void Editor::draw_strokes_tools(ui::Layout &lay) {
  auto &u = ui_;
  const GameObject *sel = active_object();
  const bool mesh = sel && sel->mesh_filter() && sel->mesh_filter()->mesh;
  Recti row = lay.row(u.row_h() + u.px(2));
  if (u.button_enabled({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, strokeobj_ ? "Exit Strokes" : "Strokes", strokeobj_ || (mesh && !playing_), playing_ ? "Not while playing: stop Play first." : "Select a mesh object to paint strokes onto.", strokeobj_, ui::Icon::Vertex)) set_strokeobj(!strokeobj_);
  u.tooltip("Paint geometry: a click on a surface adds a card (a quad facing you), a drag with Ribbon a strip; one Stroke object holds them.");
  if (!strokeobj_) return;
  InspectorReflector br(*this, u, lay);
  row = lay.row(u.row_h() + u.px(2));  // (task 0286: another Stroke object, without the console)
  const Recti nb{row.x + u.px(4), row.y, row.w - u.px(8), row.h};
  if (u.record_buttons) u.button_rects["strokes:New Stroke Object"] = nb;
  if (u.button(nb, "New Stroke Object", false)) strokeobj_command({"strokeobj", "new"});
  u.tooltip("The next strokes go into a new Stroke object (a second bush, a separate tree).");
  static const char *kinds[] = {"Card", "Ribbon"};
  br.enumeration("Kind", strokeobj_kind_, kinds, 2);
  br.field("Size", strokeobj_size_, 0.01f, 0.001f, 100.0f);
  br.field("Width", strokeobj_width_, 0.005f, 0.001f, 100.0f);
  GameObject *g = strokeobj_object(false);
  Strokes *s = g ? g->get<Strokes>() : nullptr;
  if (s) {
    static const char *modes[] = {"Own", "Surface", "Canopy"};
    const int was = s->normals;
    br.enumeration("Normals", s->normals, modes, 3);
    u.tooltip("Normals: Own shades each card flat; Surface takes the surface's normal under the dab; Canopy points every card away from the centre so a bush of cards shades as one round volume.");
    if (s->normals != was) strokeobj_rebuild(*g, "Stroke Normals");
    row = lay.row(u.row_h() + u.px(2));
    if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, "Canopy Centre from Strokes", false)) strokeobj_command({"strokeobj", "canopy"});
    /* Task 0264: the canopy's shell of cards from the panel (strokeobj canopyfill). */
    br.field("Fill Radius", strokeobj_fill_radius_, 0.05f, 0.01f, 100.0f);
    br.field("Fill Count", strokeobj_fill_count_, 1, 5000);
    row = lay.row(u.row_h() + u.px(2));
    const Recti fill{row.x + u.px(4), row.y, row.w - u.px(8), row.h};
    if (u.record_buttons) u.button_rects["strokes:Fill Canopy"] = fill;
    if (u.button(fill, "Fill Canopy", false))
      strokeobj_command({"strokeobj", "canopyfill", strprintf("%g", strokeobj_fill_radius_), std::to_string(strokeobj_fill_count_)});
    u.tooltip("A shell of cards facing out round the canopy centre: a bush or a tree's crown in one click.");
    /* Task 0286: the centre by numbers too, through the console's handler (it turns Normals to Canopy). Compared with
     * the clamped value the field shows, so drawing the panel never writes one. */
    const float lim = 1e6f;
    const Vec3 shown(clampf(s->canopy.x, -lim, lim), clampf(s->canopy.y, -lim, lim), clampf(s->canopy.z, -lim, lim));
    Vec3 c = shown;
    br.field("Canopy X", c.x, 0.05f, -lim, lim);
    u.tooltip("The canopy centre in the Stroke object's own space; a change sets Normals to Canopy.");
    br.field("Canopy Y", c.y, 0.05f, -lim, lim);
    br.field("Canopy Z", c.z, 0.05f, -lim, lim);
    if (length(c - shown) > 1e-7f) strokeobj_command({"strokeobj", "canopy", strprintf("%.9g", c.x), strprintf("%.9g", c.y), strprintf("%.9g", c.z)});
  }
  /* Task 0264: the cards' alpha from the project's images (a leaf, a petal, a brush stroke). */
  image_picker_row(lay, "Alpha", "strokes:alpha", strokeobj_alpha_, [this](const std::string &p) { strokeobj_command({"strokeobj", "alpha", p.empty() ? std::string("off") : p}); });  // (task 0271: Browse... for one elsewhere)
  br.help("Alpha: an image whose transparency cuts the cards out (a leaf, a petal, a brush stroke): the project's images, or Browse... for one elsewhere.");
  /* Task 0286: grass from the panel - upright cards on the surface under the view's middle. */
  br.field("Grass Density", strokeobj_grass_density_, 1.0f, 1.0f, 2000.0f);
  br.field("Grass Height", strokeobj_grass_height_, 0.01f, 0.01f, 10.0f);
  br.field("Grass Radius", strokeobj_grass_radius_, 0.05f, 0.05f, 100.0f);
  Recti gr = lay.row(u.row_h() + u.px(2));
  const Recti gb{gr.x + u.px(4), gr.y, gr.w - u.px(8), gr.h};
  if (u.record_buttons) u.button_rects["strokes:Grass"] = gb;
  if (u.button(gb, "Grass under the View's Middle", false))
    strokeobj_command({"strokeobj", "grass", strprintf("%g", strokeobj_grass_density_), strprintf("%g", strokeobj_grass_height_), strprintf("%g", strokeobj_grass_radius_)});
  u.tooltip("Blades as upright cards over a disc of the surface under the Scene view's middle: density a square metre, height, radius.");
}

void Editor::draw_paint_tools(ui::Layout &lay) {
  auto &u = ui_;
  GameObject *g = active_object();
  const bool mesh = g && g->mesh_filter() && g->mesh_filter()->mesh;
  Recti row = lay.row(u.row_h() + u.px(2));
  if (u.button_enabled({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, paint_ ? "Exit Paint" : "Paint", paint_ || (mesh && !playing_), playing_ ? "Not while playing: stop Play first." : "Select a mesh object with a surface to paint it.", paint_, ui::Icon::Vertex)) set_paint(!paint_);
  u.tooltip(mesh || paint_ ? "Paint the selected object's surface (it needs one: the Textures window's New Surface): drag over it; the pen's eraser end erases; Esc leaves."
                           : "Select a mesh object with a surface to paint it.");
  if (!paint_) return;
  InspectorReflector br(*this, u, lay);
  br.color("Color", paint_brush_.color);
  br.field("Roughness", paint_brush_.roughness, 0.01f, 0.0f, 1.0f);
  br.field("Metallic", paint_brush_.metallic, 0.01f, 0.0f, 1.0f);
  br.field("Height", paint_brush_.height, 0.01f, 0.0f, 1.0f);
  br.color("Emission", paint_brush_.emission);
  bool wc = paint_brush_.channels & paint_channel_bit(PaintColor), wr = paint_brush_.channels & paint_channel_bit(PaintRough), wm = paint_brush_.channels & paint_channel_bit(PaintMetal),
       wh = paint_brush_.channels & paint_channel_bit(PaintHeight), we = paint_brush_.channels & paint_channel_bit(PaintEmit);
  br.field("Paints Color", wc);
  br.field("Paints Roughness", wr);
  br.field("Paints Metallic", wm);
  br.field("Paints Height", wh);
  br.field("Paints Emission", we);
  paint_brush_.channels = (wc ? paint_channel_bit(PaintColor) : 0) | (wr ? paint_channel_bit(PaintRough) : 0) | (wm ? paint_channel_bit(PaintMetal) : 0) | (wh ? paint_channel_bit(PaintHeight) : 0) |
                          (we ? paint_channel_bit(PaintEmit) : 0);
  br.help("A material brush: every channel switched on is written by one dab (Substance's material mode).");
  /* The painterly brush (task 0247). */
  static const char *tips[] = {"Round", "Flat", "Bristle"};
  br.enumeration("Tip", paint_brush_.tip, tips, 3);
  if (paint_brush_.tip == 1) br.field("Tip Ratio", paint_brush_.tip_ratio, 0.01f, 0.05f, 1.0f);
  if (paint_brush_.tip == 2) br.field("Bristles", paint_brush_.bristles, 1, 64);
  static const char *modes[] = {"Paint", "Smudge", "Blend"};
  br.enumeration("Mode", paint_brush_.mode, modes, 3);
  brush_banks_sync();  // (round 540: Size, Opacity and the colour are this mode's)
  br.field("Wet", paint_brush_.wet, 0.01f, 0.0f, 1.0f);
  br.field("Jitter Hue", paint_brush_.jitter_h, 0.01f, 0.0f, 1.0f);
  br.field("Jitter Saturation", paint_brush_.jitter_s, 0.01f, 0.0f, 1.0f);
  br.field("Jitter Value", paint_brush_.jitter_v, 0.01f, 0.0f, 1.0f);
  br.help("Flat turns with the drag (Tip Ratio its width); Bristle is a bundle of small stamps. Wet: how much of the color under\n"
          "the last dab the brush carries on (strokes blend as paint). Jitter: a random shift per dab. Smudge pulls the paint\n"
          "along the drag, Blend softens it; Grain is below.");
  /* The palette: a row of swatches (click: the brush's colour), its shades, Add from the brush's colour. */
  {
    Recti prow = lay.row(u.row_h() + u.px(4));
    const int sw = u.row_h();
    int x = prow.x + u.px(4);
    for (size_t i = 0; i < paint_palette_.size() && x + sw <= prow.right() - u.px(40); i++, x += sw + u.px(2)) {
      const Recti r{x, prow.y + u.px(2), sw, sw};
      const Vec3 &c = paint_palette_[i];
      u.canvas.fill_rect(r, Color::rgba(std::pow(std::max(0.0f, std::min(1.0f, c.x)), 1.0f / 2.2f), std::pow(std::max(0.0f, std::min(1.0f, c.y)), 1.0f / 2.2f), std::pow(std::max(0.0f, std::min(1.0f, c.z)), 1.0f / 2.2f)));
      u.canvas.rect_outline(r, (int)i == paint_palette_pick_ ? u.theme.accent : u.theme.border);
      if (u.record_buttons) u.button_rects[strprintf("paint:swatch %zu", i)] = r;
      if (u.hovered(r) && u.in.pressed[1]) {  // (task 0272: right-click removes it)
        paint_palette_.erase(paint_palette_.begin() + (std::ptrdiff_t)i);
        paint_palette_pick_ = -1;
        u.consume_click();
        break;
      }
      if (u.hovered(r) && u.in.pressed[0]) paint_brush_.color = c, paint_palette_pick_ = (int)i, u.consume_click();
    }
    const Recti add{prow.right() - u.px(36), prow.y, u.px(32), prow.h};
    if (u.button(add, "+", false)) paint_palette_.push_back(paint_brush_.color), paint_palette_pick_ = (int)paint_palette_.size() - 1;
    u.tooltip("The palette: click a swatch for its color, right-click removes it, + adds the brush's color.");
  }
  if (paint_palette_pick_ >= 0 && paint_palette_pick_ < (int)paint_palette_.size()) {
    Recti srow = lay.row(u.row_h() + u.px(4));
    const int sw = u.row_h();
    int x = srow.x + u.px(4);
    const Vec3 hsv0 = paint_rgb_to_hsv_for_ui(paint_palette_[(size_t)paint_palette_pick_]);
    for (int i = 0; i < 5; i++, x += sw + u.px(2)) {
      Vec3 hsv = hsv0;
      hsv.z = std::max(0.0f, std::min(1.0f, hsv.z * (0.5f + 0.25f * i)));
      const Vec3 c = paint_hsv_to_rgb_for_ui(hsv);
      const Recti r{x, srow.y + u.px(2), sw, sw};
      u.canvas.fill_rect(r, Color::rgba(std::pow(c.x, 1.0f / 2.2f), std::pow(c.y, 1.0f / 2.2f), std::pow(c.z, 1.0f / 2.2f)));
      u.canvas.rect_outline(r, u.theme.border);
      if (u.hovered(r) && u.in.pressed[0]) paint_brush_.color = c, u.consume_click();
    }
    u.tooltip("The picked swatch's shades, darker to lighter (paint palette shade 0-4).");
  }
  br.field("Size", paint_brush_.radius, 1.0f, 1.0f, 500.0f);
  br.field("Hardness", paint_brush_.hardness, 0.01f, 0.0f, 1.0f);
  br.field("Opacity", paint_brush_.opacity, 0.01f, 0.0f, 1.0f);
  br.field("Unified Size", paint_bank_.unified_size);
  br.field("Unified Opacity", paint_bank_.unified_strength);
  br.field("Unified Color", paint_bank_.unified_color);
  brush_banks_sync();  // (a switch just ticked takes effect in this frame)
  br.help("Size, Opacity and the color are kept for each of Paint, Smudge and Blend; Unified shares one value between them.");
  br.field("Flow", paint_brush_.flow, 0.01f, 0.0f, 1.0f);
  br.field("Spacing", paint_brush_.spacing, 0.01f, 0.05f, 2.0f);
  br.help("Dabs this many radii apart along the stroke.");
  br.field("Hardness Pressure", paint_brush_.hardness_pressure);
  if (paint_brush_.hardness_pressure) br.curve("Hardness Curve", paint_brush_.hardness_curve);
  br.field("Spacing Pressure", paint_brush_.spacing_pressure);
  if (paint_brush_.spacing_pressure) br.curve("Spacing Curve", paint_brush_.spacing_curve);
  br.help("A pen's pressure (through the Pressure Curve below) scales the hardness by Hardness Curve and the spacing by 1.5 minus Spacing Curve: "
          "a firm press packs the dabs closer.");
  br.field("Lazy Mouse", paint_brush_.lazy, 1.0f, 0.0f, 200.0f);
  static const char *kPaintPressure[] = {"Nothing", "Opacity", "Size"};
  br.enumeration("Pressure", paint_brush_.pressure, kPaintPressure, 3);
  draw_pen_curve(br);
  br.field("Erase", paint_brush_.erase);
  br.field("Mirror X", paint_brush_.sym_x);
  br.field("Mirror Y", paint_brush_.sym_y);
  br.field("Mirror Z", paint_brush_.sym_z);
  br.help("Symmetry: the dab mirrored across the object's planes, each a disc of its own on screen.");
  draw_paint_extras(lay);  // (task 0272)
}

/* Task 0272: what Paint did only by console - the bucket and the gradient, light painted in, the brush's images, the
 * Textures canvas, the layer painted, the palette's files. */
void Editor::draw_paint_extras(ui::Layout &lay) {
  auto &u = ui_;
  InspectorReflector br(*this, u, lay);
  static const char *kBuckets[] = {"Off", "Group", "Island", "Material", "Object"};
  int bucket = paint_bucket_;
  if (tool_combo_row(lay, "Bucket Fill", "paint:bucket", bucket, {kBuckets, kBuckets + 5})) paint_bucket_ = bucket;
  if (paint_bucket_ > 0) {
    br.field("Gradient", paint_bucket_gradient_);
    if (paint_bucket_gradient_) {
      br.color("From", paint_gradient_from_);
      br.color("To", paint_gradient_to_);
      static const char *kAxes[] = {"X", "Y", "Z"};
      br.enumeration("Along", paint_gradient_axis_, kAxes, 3);
    }
  }
  br.help("Bucket Fill: a click on the model fills that part - its polygroup, its island, its material or the whole object - with\n"
          "the brush's color, or a gradient along an axis (it needs the mesh maps: GameObject > Bake Mesh Maps...).");
  int hit = -1;
  if (row_buttons(lay, "paint", {"Bake Light", "Bake Gradient"}, hit)) paint_bake_light({"paint", hit == 0 ? "bakelight" : "bakegradient"}, hit == 1);
  u.tooltip("Light painted in: the scene's light (or a top-to-bottom gradient) baked into a Multiply layer you can paint over.");
  image_picker_row(lay, "Brush Alpha", "paint:alpha", paint_alpha_path_, [this](const std::string &p) { paint_command({"paint", "alpha", p.empty() ? std::string("off") : p}); });
  image_picker_row(lay, "Grain", "paint:grain", paint_grain_path_, [this](const std::string &p) { paint_command({"paint", "grain", p.empty() ? std::string("off") : p}); });
  if (!paint_grain_path_.empty()) br.field("Grain Scale", paint_brush_.grain_scale, 0.05f, 0.05f, 20.0f);
  image_picker_row(lay, "Stencil", "paint:stencil", paint_stencil_path_, [this](const std::string &p) { paint_command({"paint", "stencil", p.empty() ? std::string("off") : p}); });
  if (!paint_stencil_path_.empty()) {
    br.field("Stencil Offset X", paint_stencil_offset_.x, 1.0f, -1e5f, 1e5f);
    br.field("Stencil Offset Y", paint_stencil_offset_.y, 1.0f, -1e5f, 1e5f);
    br.field("Stencil Scale", paint_stencil_scale_, 0.05f, 0.05f, 20.0f);
  }
  br.help("Brush Alpha shapes each dab, Grain is a paper texture the paint catches on, Stencil an image laid over the view that\n"
          "masks where paint lands.");
  br.field("Paint on Textures Canvas", paint_2d_);
  br.help("On: the Textures window's picture takes the brush too (paint the texture flat).");
  std::string why;
  const ProceduralTexturePtr pt = active_object() ? surface_of(active_object(), &why) : nullptr;
  if (pt) {  // (the Paint layers only: the brush paints into nothing else)
    std::vector<std::string> layers{"Automatic"};
    std::vector<int> index{-1};
    int li = 0;
    for (size_t i = 0; i < pt->layers.size(); i++) {
      if (std::string(pt->layers[i]->type_name()) != "Paint") continue;
      if ((int)i == paint_layer_) li = (int)layers.size();
      layers.push_back(strprintf("%zu: %s", i, pt->layers[i]->name.empty() ? pt->layers[i]->type_name() : pt->layers[i]->name.c_str()));
      index.push_back((int)i);
    }
    if (tool_combo_row(lay, "Layer", "paint:layer", li, layers)) paint_layer_ = index[(size_t)li];
  }
  /* The palette's files: Assets/Palettes/<name>.pal, listed again when the project's listing is. */
  if (palettes_listed_ != project_listed_ || project_listed_ < 0) {
    palettes_listed_ = project_listed_;
    palettes_.assign(1, "Load Palette...");
    for (const auto &e : fs::list(resolve_asset_path("Assets/Palettes")))
      if (!e.is_dir && fs::extension(e.name) == ".pal") palettes_.push_back(fs::stem(e.name));
  }
  const std::vector<std::string> palettes = palettes_;
  int pal = 0;
  if (palettes.size() > 1 && tool_combo_row(lay, "Palettes", "paint:palettes", pal, palettes) && pal > 0) paint_palette_command({"paint", "palette", "load", palettes[(size_t)pal]});
  const Recti sr = lay.row(u.row_h() + u.px(2));
  std::string &name = picker_text_["paint:palette_name"];  // (empty while typed; "Palette" when saved so)
  u.text_field(u.id("paint_palette_name"), {sr.x + u.px(4), sr.y + u.px(1), sr.w - u.px(100), sr.h - u.px(2)}, name);
  const Recti save{sr.right() - u.px(90), sr.y, u.px(86), sr.h};
  if (u.record_buttons) u.button_rects["paint:Save Palette"] = save;
  if (u.button(save, "Save Palette")) {
    paint_palette_command({"paint", "palette", "save", name.empty() ? std::string("Palette") : name});
    palettes_listed_ = -1;
  }
  u.tooltip("The palette written to Assets/Palettes/<name>.pal; Palettes loads one. Right-click a swatch to remove it.");
}

/* Sculpt Mode's toggle and brush (task 0236), in the Modeling Tools window's Sculpt section. */
void Editor::draw_sculpt_tools(ui::Layout &lay) {
  auto &u = ui_;
  GameObject *g = active_object();
  const bool mesh = g && g->mesh_filter() && g->mesh_filter()->mesh;
  Recti row = lay.row(u.row_h() + u.px(2));
  if (u.button_enabled({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, sculpt_ ? "Exit Sculpt" : "Sculpt", sculpt_ || (mesh && !playing_), playing_ ? "Not while playing: stop Play first." : "Select a mesh object to sculpt it.", sculpt_, ui::Icon::Vertex)) set_sculpt(!sculpt_);
  u.tooltip(mesh || sculpt_ ? "Sculpt the selected mesh with a brush: drag over it; Shift smooths, Alt carves; Esc leaves." : "Select a mesh object to sculpt it.");
  if (!sculpt_) return;
  InspectorReflector br(*this, u, lay);
  br.enumeration("Brush", sculpt_brush_.kind, kSculptBrushes, 11);
  brush_banks_sync();  // (round 540: the Size and Strength below are this brush's)
  br.help("Draw raises along the normal (Alt carves), Smooth evens the surface, Grab pulls what is under the first dab with the drag; Clay Buildup lays flat layers, Inflate swells along each vertex's normal, "
          "Flatten and Scrape bring the area to its plane, Pinch and Crease draw it to the centre (Crease cuts in), Snake Hook pulls a strand along the drag; "
          "Mask paints a mask no brush gets through (Ctrl with any brush does the same; Ctrl+Alt takes it away).");
  br.field("Size", sculpt_brush_.radius, 1.0f, 1.0f, 500.0f);
  br.field("Strength", sculpt_brush_.strength, 0.01f, 0.0f, 1.0f);
  br.field("Unified Size", sculpt_bank_.unified_size);
  br.field("Unified Strength", sculpt_bank_.unified_strength);
  brush_banks_sync();  // (a switch just ticked takes effect in this frame)
  br.help("Size and Strength are kept for each brush; Unified shares one value between all of Sculpt's brushes.");
  br.enumeration("Falloff", sculpt_brush_.falloff, kWeightFalloffs, 6);
  br.field("Carve", sculpt_brush_.carve);
  br.field("Front Faces Only", sculpt_brush_.front_only);
  br.enumeration("Pressure", sculpt_brush_.pressure, kSculptPressure, 3);
  br.help("What a pen's pressure drives: the strength, the size, or nothing.");
  draw_pen_curve(br);
  br.field("Use Tilt", sculpt_brush_.tilt);
  br.field("Tilt Strength", sculpt_brush_.tilt_strength, 0.05f, 0.0f, 1.0f);
  br.help("Use Tilt: a pen's lean tips Clay Buildup's, Flatten's and Scrape's plane the way the pen leans (by its angle times Tilt Strength, "
          "at most 60 degrees) and turns the alpha to it. The pen's eraser end inverts Draw, Clay Buildup and Inflate, as Alt does, and "
          "takes a mask away (E switches Carve).");
  br.field("Mirror X", sculpt_brush_.sym_x);
  br.field("Mirror Y", sculpt_brush_.sym_y);
  br.field("Mirror Z", sculpt_brush_.sym_z);
  br.field("Radial", sculpt_brush_.radial, 1, 64);
  br.help("Symmetry: the dab mirrored across the object's planes and repeated around its Y axis (sculpt symmetry ...).");
  br.field("Lazy Mouse", sculpt_brush_.lazy, 1.0f, 0.0f, 300.0f);
  br.help("The brush follows the pointer on a string this long (px): a steadier line. 0 is off.");
  br.enumeration("Stroke", sculpt_brush_.stroke, kSculptStrokes, 5);
  br.help("Dots: a dab every quarter radius. Drag Dot: one dab moved with the pointer. Drag Rect: one stamp as wide as the drag, turned to it. Freehand: a dab at every move. Spray: dabs scattered in the circle.");
  image_picker_row(lay, "Alpha", "sculpt:alpha", sculpt_brush_.alpha, [this](const std::string &p) { sculpt_load_alpha(p); });  // (task 0272)
  br.field("Alpha Turns", sculpt_brush_.alpha_turn);
  br.help("Alpha: an image whose brightness shapes the dab (white moves, black doesn't); Alpha Turns turns it to the stroke.");
  /* Task 0238: the mask, the groups, hiding. */
  br.field("Show Mask", sculpt_show_mask_);
  br.field("Show Groups", sculpt_show_groups_);
  const uint64_t subdiv_obj = sculpt_ ? sculpt_obj_ : g ? g->id : 0;  // (task 0239)
  if (sculpt_subdiv_pending_obj_ != subdiv_obj) sculpt_subdiv_pending_ = -1, sculpt_subdiv_pending_obj_ = subdiv_obj;  // (a pending value is its object's)
  int subdiv = sculpt_subdiv_pending_ >= 0 ? sculpt_subdiv_pending_ : sculpt_subdiv_levels();
  const int subdiv_was = subdiv;
  br.field("Dynamic Subdivision", subdiv, 0, 3);
  if (subdiv != subdiv_was) sculpt_subdiv_pending_ = subdiv;  // (a drag passes several values: applied once, at the release)
  if (sculpt_subdiv_pending_ >= 0 && !u.in.down[0]) sculpt_set_subdiv(sculpt_subdiv_pending_), sculpt_subdiv_pending_ = -1;
  br.help("A Subdivision Surface on the sculpted object, levels 1-3 (0: none): the brush works the cage, the eye sees the surface, each dab re-evaluated locally.");
  /* Task 0242: Sculptris Pro. */
  br.field("Dyntopo", sculpt_dyntopo_);
  br.field("Dyntopo Detail", sculpt_dyntopo_detail_, 0.01f, 0.05f, 1.0f);
  br.help("Dyntopo tessellates the mesh under the brush as it moves: edges longer than Detail x the brush radius are split, shorter than two fifths of it collapsed; a Dyntopo stroke is one undo step holding the mesh.");
  /* Task 0240: DynaMesh. */
  br.field("DynaMesh Resolution", sculpt_dyna_res_, 8, 256);
  br.field("DynaMesh Smooth", sculpt_dyna_smooth_, 0, 10);
  Recti drow = lay.row(u.row_h() + u.px(2));
  if (u.button({drow.x + u.px(4), drow.y, drow.w - u.px(8), drow.h}, "DynaMesh")) sculpt_dynamesh(sculpt_dyna_res_, sculpt_dyna_smooth_);
  u.tooltip("Redistribute the polygons evenly at the resolution (cells along the longest side) and merge what overlaps - ZBrush's DynaMesh; the mask is kept, groups and UVs are not (sculpt dynamesh [resolution] [smooth]).");
  /* Task 0241: Quad Remesh. */
  br.field("Target Faces", sculpt_remesh_params_.target_faces, 10, 2000000);
  br.field("Preserve Sharp", sculpt_remesh_params_.preserve_sharp);
  br.field("Preserve Boundary", sculpt_remesh_params_.preserve_boundary);
  br.field("Adaptive Scale", sculpt_remesh_params_.adaptive_scale);
  Recti rrow = lay.row(u.row_h() + u.px(2));
  const bool remeshing = sculpt_remesh_ != nullptr;
  if (u.button({rrow.x + u.px(4), rrow.y, rrow.w - u.px(8), rrow.h}, remeshing ? "Quad Remesh: working... (click to cancel)" : meshops::quad_remesh_available() ? "Quad Remesh" : "Quad Remesh (needs Eigen in the build)")) {
    if (remeshing) sculpt_remesh_cancel();
    else sculpt_quad_remesh(sculpt_remesh_params_);
  }
  u.tooltip("Quads that follow the form at about the target count, through QuadriFlow on a worker (ZRemesher's class of result, without guides): the mask is kept, groups and UVs are not (sculpt remesh [faces] ...).");
  br.help("Ctrl paints the mask (Ctrl+Alt takes it away; off the model Ctrl+click inverts it, Ctrl+drag masks a rectangle); Ctrl+Shift+click a face to see its group alone, off the model to see all.");
  /* Task 0272: every mask, group and hide operation, not only the five the console didn't need. */
  int hit = -1;
  static const char *const kMaskCmds[] = {"clear", "fill", "invert", "blur", "sharpen", "grow", "shrink"};
  if (row_buttons(lay, "sculpt", {"Clear Mask", "Fill Mask", "Invert Mask", "Blur Mask"}, hit)) sculpt_mask_op(kMaskCmds[hit], {});
  if (row_buttons(lay, "sculpt", {"Sharpen Mask", "Grow Mask", "Shrink Mask"}, hit)) sculpt_mask_op(kMaskCmds[hit + 4], {});
  u.tooltip("The whole mask at once: cleared, filled, inverted, blurred or sharpened a step, grown or shrunk by a ring.");
  static const char *const kGroupCmds[] = {"islands", "mask", "material", "merge"};
  if (row_buttons(lay, "sculpt", {"Groups: Islands", "From Mask", "From Materials", "Merge All"}, hit)) sculpt_group_op(kGroupCmds[hit]);
  u.tooltip("Polygroups from the mesh's pieces, the mask or the materials; Merge All makes them one group.");
  static const char *const kHideCmds[] = {"masked", "unmasked", "invert", "none"};
  if (row_buttons(lay, "sculpt", {"Hide Masked", "Hide Unmasked", "Invert Hidden", "Show All"}, hit)) sculpt_hide_op(kHideCmds[hit], "");
  br.field("Group", sculpt_hide_group_, 0, 1 << 20);
  if (row_buttons(lay, "sculpt", {"Hide Group", "Hide All"}, hit)) sculpt_hide_op(hit == 0 ? "group" : "all", std::to_string(sculpt_hide_group_));
  u.tooltip("Hide the group numbered above (Ctrl+Shift+click a face shows its group alone), or every face.");
}

}  // namespace bl
