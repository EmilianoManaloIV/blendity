// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_preview_view.h"
#include "blockout_pick.h"
#include "ui.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_set>

namespace bl {
namespace {
enum Layer { ContextWire, ResultWire, HighlightWire };
struct Segment {
  Vec3 a, b;
  Layer layer;
};

// Limit work per frame, including scenes with a very large group or imported mesh.
constexpr size_t max_objects = 256, max_edges = 6000;
struct Drawing {
  std::vector<Segment> lines;
  bool sampled = false, has_pivot = false;
  Vec3 pivot{};
  std::unordered_set<uint64_t> seen;
  std::vector<GameObject *> context;

  static bool usable(Vec3 p) {
    return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z) &&
           std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) < 1e29f;
  }

  void line(Vec3 a, Vec3 b, Layer layer) {
    if (lines.size() >= max_edges) { sampled = true; return; }
    if (usable(a) && usable(b)) lines.push_back({a, b, layer});
  }

  // Read boundary edges directly. A fan across a concave face could fill a real opening.
  void mesh(const Mesh &m, const Mat4 &world, Layer layer, size_t budget) {
    const size_t corners = m.corner_verts.size();
    if (!corners || m.face_offsets.size() < 2) return;
    const size_t step = 1 + (corners - 1) / budget;
    if (step > 1) sampled = true;
    size_t end = 0, first = 0;
    for (size_t i = 0; i < corners; i += step) {
      if (i >= end) {
        auto next = std::upper_bound(m.face_offsets.begin(), m.face_offsets.end(), i);
        if (next == m.face_offsets.end() || next == m.face_offsets.begin()) break;
        end = *next;
        first = *(next - 1);
      }
      const auto a = m.corner_verts[i], b = m.corner_verts[i + 1 < end && i + 1 < corners ? i + 1 : first];
      if (a >= m.positions.size() || b >= m.positions.size()) continue;
      line(world.point(m.positions[a]), world.point(m.positions[b]), layer);
    }
  }

  void object(GameObject &g, Layer layer, size_t budget) {
    const auto world = g.world_matrix();
    const auto *mf = g.mesh_filter();
    if (mf && mf->mesh) mesh(*mf->mesh, world, layer, budget);
    if (layer == ContextWire) return;
    auto *piece = g.get<BlockoutPiece>();
    if (piece) {
      if (piece->shape == 7 && !piece->opening && !piece->is_preset()) {
        auto *ref = g.scene->find_by_name(piece->mesh_object);
        auto *filter = ref ? ref->mesh_filter() : nullptr;
        if (filter && filter->mesh) mesh(*filter->mesh, world, layer, budget);
      } else {
        blockout_piece_wire(*piece, world, false, [&](Vec3 a, Vec3 b) { line(a, b, layer); });
      }
    }
    // A linked cutter's source piece can be inactive. Its owner still shows the wall.
    GameObject *source = piece ? &g : (g.blockout_peer ? g.scene->find(g.blockout_peer) : nullptr);
    if (source && (source->get<BlockoutPiece>() || (source->blockout_peer && source->components.empty())))
      if (auto *host = blockout_of_piece(*source)) context.push_back(host);
  }

  void collect(Scene &scene, const std::vector<uint64_t> &focus, uint64_t highlight) {
    std::vector<GameObject *> pending;
    if (auto *g = scene.find(highlight)) pending.push_back(g);
    for (auto id : focus) {
      if (pending.size() == max_objects) { sampled = true; break; }
      if (auto *g = scene.find(id)) pending.push_back(g);
    }
    for (size_t i = 0; i < pending.size(); ++i) {
      auto *g = pending[i];
      if (!seen.insert(g->id).second) continue;
      const bool marked = g->id == highlight;
      if (!marked && !g->active_in_hierarchy()) continue;
      // Stop at the built surface. Including every child wire would hide the actual result.
      auto *mf = g->mesh_filter();
      if (g->get<BlockoutPiece>() || (mf && mf->mesh && !mf->mesh->corner_verts.empty())) continue;
      for (auto *child : g->children) {
        if (pending.size() == max_objects) { sampled = true; break; }
        pending.push_back(child);
      }
    }
    seen.clear();
    const size_t budget = max_edges / (pending.size() + 1);
    for (auto *g : pending) {
      if (!seen.insert(g->id).second) continue;
      if (g->id != highlight && !g->active_in_hierarchy()) continue;
      bool marked = false;
      if (highlight) {
        for (auto *p = g; p; p = p->parent)
          if (p->id == highlight) { marked = true; break; }
      }
      object(*g, marked ? HighlightWire : ResultWire, budget);
    }
    for (auto *g : context)
      if (seen.insert(g->id).second && g->active_in_hierarchy())
        object(*g, ContextWire, std::max<size_t>(1, budget / context.size()));
  }
};

Vec3 project(Vec3 p, bool plan) {
  if (plan) return {p.x, -p.z, p.y};
  return {0.8f * p.x - 0.6f * p.z, -0.866f * p.y - 0.3f * p.x - 0.4f * p.z,
          0.5f * p.y - 0.52f * p.x - 0.693f * p.z};
}

void draw_view(ui::Context &u, Recti box, const Drawing &drawing, bool plan) {
  if (box.empty()) return;
  AABB bounds;
  for (const auto &s : drawing.lines) {
    bounds.add(project(s.a, plan));
    bounds.add(project(s.b, plan));
  }
  const auto center = bounds.center(), half = bounds.extent();
  const float fit = 0.47f * std::min(box.w / std::max(half.x, 1e-9f), box.h / std::max(half.y, 1e-9f));
  const float cx = box.x + 0.5f * box.w, cy = box.y + 0.5f * box.h;
  u.canvas.push_clip(box);
  for (Layer layer : {ContextWire, ResultWire, HighlightWire}) {
    const auto color = layer == ContextWire ? 0x92a0b3 : layer == HighlightWire ? 0xffc35c : 0x64d6ef;
    for (const auto &s : drawing.lines) {
      if (s.layer != layer) continue;
      const Vec3 a = project(s.a, plan) - center, b = project(s.b, plan) - center;
      const float depth = std::clamp((a.z + b.z) * 0.5f / std::max(half.z, 1e-9f), -1.0f, 1.0f);
      const int alpha = layer == HighlightWire ? 255 : int((layer == ResultWire ? 150 : 95) + depth * 50);
      u.canvas.line(cx + a.x * fit, cy + a.y * fit, cx + b.x * fit, cy + b.y * fit,
                    Color::hex(color, std::clamp(alpha, 32, 255)), layer == HighlightWire ? 2.0f : 1.0f);
    }
  }
  if (drawing.has_pivot) {
    const Vec3 pt = project(drawing.pivot, plan) - center;
    const float x = cx + pt.x * fit, y = cy + pt.y * fit, radius = float(u.px(6));
    const auto gold = Color::hex(0xffc35c);
    u.canvas.line(x - radius, y, x + radius, y, gold, 2.f);
    u.canvas.line(x, y - radius, x, y + radius, gold, 2.f);
  }
  u.canvas.pop_clip();
}
}  // namespace

void draw_blockout_preview_view(ui::Context &u, Recti rect, Scene &scene,
                                const std::vector<uint64_t> &focus, uint64_t highlight, uint64_t pivot) {
  if (rect.intersect(u.canvas.clip()).empty()) return;
  Drawing drawing;
  drawing.collect(scene, focus, highlight);
  if (auto *g = scene.find(pivot)) {
    drawing.pivot = g->world_position();
    drawing.has_pivot = Drawing::usable(drawing.pivot);
  }
  u.canvas.push_clip(rect);
  u.canvas.fill_rect(rect, Color::hex(0x18212c));
  const auto *marked = scene.find(highlight);
  const int pad = u.px(5), header = u.row_h();
  const std::string label = marked ? "Highlight  " + marked->name :
                            drawing.lines.empty() ? "No visible geometry" :
                            drawing.sampled ? "Preview   (sampled)" : "Preview";
  const int available = rect.w - 2 * pad;
  const bool inset = !drawing.lines.empty() && available >= u.px(310);
  const int label_width = available - (inset ? available / 3 + pad : 0);
  u.label({rect.x + pad, rect.y, label_width, header}, label, Color::hex(marked ? 0xffc35c : 0x64d6ef));
  if (!drawing.lines.empty()) {
    Recti view{rect.x + pad, rect.y + header, rect.w - 2 * pad, rect.h - header - pad};
    if (inset) {
      const int width = view.w / 3;
      view.w -= width + pad;
      const int x = view.right() + pad;
      u.canvas.vline(view.right(), rect.y + pad, rect.bottom() - pad, Color::hex(0x35475d));
      u.label({x, rect.y, width, header}, "Top", Color::hex(0xb4c8de));
      draw_view(u, {x, view.y, width, view.h}, drawing, true);
    }
    draw_view(u, view, drawing, false);
  }
  u.canvas.pop_clip();
}
void draw_blockout_preview_view(ui::Context &u, Recti rect, Scene &scene,
                                const std::vector<uint64_t> &focus, uint64_t highlight) {
  draw_blockout_preview_view(u, rect, scene, focus, highlight, 0);
}
}  // namespace bl
