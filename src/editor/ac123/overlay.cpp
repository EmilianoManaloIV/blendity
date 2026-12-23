// SPDX-License-Identifier: GPL-2.0-or-later
#include "overlay.h"
#include "../../render/canvas.h"
#include "../../render/raster.h"

#include <algorithm>
#include <cmath>

namespace bl::ac123 {


void OverlayData::refresh(const FitResult &result) {
  samples.clear();
  coverage.clear();
  excess.clear();
  cost.clear();
  owner = source = 0;
  if (result.status != Status::Ready || !valid_compound(result.compound)) return;
  owner = result.compound.owner;
  source = result.compound.source;
  if (result.cost) cost = std::to_string(result.cost) + " simulation units";
  // Open sheets can have default zero fields without a solid measurement.
  if (result.observation != Observation::Unknown || result.missed > 0 || result.excess > 0) {
    if (finite_bits(result.missed) && result.missed >= 0 && result.missed <= 1)
      coverage = std::to_string(result.missed * 100) + "% missed";
    if (finite_bits(result.excess) && result.excess >= 0)
      excess = std::to_string(result.excess) + " m^3 excess";
  }
}
const char *overlay_name(OverlayMode mode) {
  switch (mode) {
    case OverlayMode::Collision: return "Collision only";
    case OverlayMode::XRay: return "X-ray";
    case OverlayMode::Coverage: return "Coverage";
    case OverlayMode::Excess: return "Excess";
    case OverlayMode::Overlap: return "Overlap";
    case OverlayMode::Cost: return "Cost";
    case OverlayMode::Clearance: return "Clearance";
    default: return "Off";
  }
}

OverlayLabel overlay_label(Observation state) {
  switch (state) {
    case Observation::Pass: return {"+", "Pass", Color::hex(0x62DAFF)};
    case Observation::Caution: return {"!", "Caution", Color::hex(0xFFE065)};
    case Observation::Blocked: return {"X", "Blocked", Color::hex(0xFF927A)};
    default: return {"?", "Unknown", Color::hex(0xEEEEEE)};
  }
}

namespace {
bool finite_clip(Vec4 v) {
  return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z) && finite_bits(v.w);
}

// Clip before perspective division, including edges crossing the eye plane.
bool clip_edge(Vec4 &a, Vec4 &b) {
  if (!finite_clip(a) || !finite_clip(b)) return false;
  auto cut = [&](float u, float v) {
    if (u < 0 && v < 0) return false;
    if (u < 0) a = lerp(a, b, u / (u - v));
    else if (v < 0) b = lerp(a, b, u / (u - v));
    return true;
  };
  return cut(a.z, b.z) && cut(a.w - a.z, b.w - b.z) &&
         cut(a.w + a.x, b.w + b.x) && cut(a.w - a.x, b.w - b.x) &&
         cut(a.w + a.y, b.w + b.y) && cut(a.w - a.y, b.w - b.y) &&
         a.w > 1e-6f && b.w > 1e-6f && finite_clip(a) && finite_clip(b);
}

Vec2 screen(Vec4 p, const Recti &r) {
  return {r.x + (0.5f + 0.5f * (p.x / p.w)) * r.w, r.y + (0.5f - 0.5f * (p.y / p.w)) * r.h};
}

template<class Edge> void wire(const Part &p, Edge edge) {
  if (p.shape == Shape::Box) {
    auto corner = [&](int i) {
      return Vec3(i & 1 ? p.size.x : -p.size.x, i & 2 ? p.size.y : -p.size.y,
                  i & 4 ? p.size.z : -p.size.z) * 0.5f;
    };
    for (int i = 0; i < 8; ++i)
      for (int bit : {1, 2, 4})
        if (!(i & bit)) edge(corner(i), corner(i | bit));
    return;
  }
  if (p.shape == Shape::Hull) {
    for (auto t : p.hull.triangles)
      for (int i = 0; i < 3; ++i) edge(p.hull.vertices[t[i]], p.hull.vertices[t[(i + 1) % 3]]);
    return;
  }
  float h = p.shape == Shape::Capsule ? p.height * 0.5f - p.radius : 0;
  auto arc = [&](int i) {
    float a = i * (3.14159265f / 16);
    return Vec2(p.radius * std::cos(a), p.radius * std::sin(a));
  };
  for (int i = 0; i < 32; ++i) {
    Vec2 a = arc(i), b = arc(i + 1);
    edge({a.x, h, a.y}, {b.x, h, b.y});
    if (h > 0) edge({a.x, -h, a.y}, {b.x, -h, b.y});
    float offset = i < 16 ? h : -h;
    edge({a.x, offset + a.y, 0}, {b.x, offset + b.y, 0});
    edge({0, offset + a.y, a.x}, {0, offset + b.y, b.x});
    if (h > 0 && i % 8 == 0) edge({a.x, h, a.y}, {a.x, -h, a.y});
  }
}

// The controller supplies an already validated preview. Check drawing bounds here
// without repeating convexity and connectivity proofs on each camera movement.
bool drawable(const Compound &set) {
  if (!set.owner || !set.source || set.parts.empty() || set.parts.size() > kMaxParts) return false;
  for (const auto &p : set.parts) {
    if (p.shape != Shape::Hull) {
      if (!valid_part(p)) return false;
      continue;
    }
    if (p.hull.vertices.size() < 4 || p.hull.vertices.size() > kMaxHullVertices ||
        p.hull.triangles.empty() || p.hull.triangles.size() > kMaxHullTriangles) return false;
    for (auto t : p.hull.triangles)
      for (auto index : t) if (index >= p.hull.vertices.size()) return false;
  }
  return true;
}

// NDC depth is affine along the clipped screen edge. Draw whole exposed runs so one
// edge can change brightness as it crosses a wall, without writing the Scene buffers.
void exposed(Canvas &canvas, const Recti &view, const RenderTarget &rt, Vec2 a, Vec2 b,
             float za, float zb, uint32_t color) {
  if (rt.width <= 0 || rt.height <= 0 || rt.depth.size() < size_t(rt.width) * rt.height) return;
  const int steps = std::max(1, int(std::ceil(std::max(std::fabs(b.x - a.x), std::fabs(b.y - a.y)))));
  int start = -1;
  for (int i = 0; i <= steps; ++i) {
    bool visible = false;
    if (i < steps) {
      const float t = (i + 0.5f) / steps;
      const Vec2 p = a + (b - a) * t;
      const int x = std::clamp(int((p.x - view.x) * rt.width / view.w), 0, rt.width - 1);
      const int y = std::clamp(int((p.y - view.y) * rt.height / view.h), 0, rt.height - 1);
      visible = za + (zb - za) * t <= rt.depth[size_t(y) * rt.width + x] + 3e-4f;
    }
    if (visible && start < 0) start = i;
    if (!visible && start >= 0) {
      const Vec2 s = a + (b - a) * (float(start) / steps), e = a + (b - a) * (float(i) / steps);
      canvas.line(s.x, s.y, e.x, e.y, color, 1.5f);
      start = -1;
    }
  }
}

void collision(Canvas &canvas, const Recti &view, const Mat4 &vp, const Compound &set, const RenderTarget *depth) {
  if (!depth) canvas.fill_rect(view, Color::hex(0x141923));
  // Complete the dim pass before the bright pass so hidden edges cannot obscure visible ones.
  for (int pass = depth ? 0 : 1; pass < 2; ++pass) for (const Part &p : set.parts) {
    const auto color = pass ? preview_wire_color(p.trigger) : Color::hex(p.trigger ? 0x26894A : 0x9C3030, 170);
    auto point = [&](Vec3 v) { return vp * Vec4(p.center + p.rotation.rotate(v), 1); };
    wire(p, [&](Vec3 u, Vec3 v) {
      Vec4 a = point(u), b = point(v);
      if (!clip_edge(a, b)) return;
      Vec2 s = screen(a, view), t = screen(b, view);
      if (pass && depth) exposed(canvas, view, *depth, s, t, a.z / a.w, b.z / b.w, color);
      else canvas.line(s.x, s.y, t.x, t.y, color, 1.5f);
    });
  }
}

void badge(Canvas &canvas, Font &font, int x, int y, const std::string &text, uint32_t ink) {
  canvas.fill_rect({x, y, font.text_width(text) + 8, font.line_height() + 2}, Color::hex(0x141923));
  canvas.text(font, x + 4, y + 1, text, ink);
}

void sample(Canvas &canvas, Font *font, const Recti &view, const RenderTarget &rt, Vec4 p,
            Observation state, OverlayCounts &counts) {
  if (!finite_clip(p)) state = Observation::Unknown;
  else if (p.w > 1e-6f && p.z >= 0 && p.z <= p.w &&
      std::abs(p.x) <= p.w && std::abs(p.y) <= p.w) {
    Vec2 s = screen(p, view);
    int x = int(s.x), y = int(s.y);
    if (view.contains(x, y) && rt.width == view.w && rt.height == view.h) {
      size_t i = size_t(y - view.y) * view.w + (x - view.x);
      if (i < rt.depth.size() && p.z / p.w <= rt.depth[i] + 1e-6f) {
        ++counts.visible;
        auto label = overlay_label(state);
        if (font) badge(canvas, *font, x - 4 - font->text_width(label.symbol) / 2,
                        y - font->line_height() / 2, label.symbol, label.color);
        else canvas.fill_rect({x, y, 1, 1}, label.color);
      }
    }
  }
  switch (state) {
    case Observation::Pass: ++counts.pass; break;
    case Observation::Caution: ++counts.caution; break;
    case Observation::Blocked: ++counts.blocked; break;
    default: ++counts.unknown;
  }
}
}  // namespace

void draw_saved_wires(Renderer3D &renderer, const Mat4 &world, const Compound &set) {
  if (!drawable(set)) return;
  for (bool depth : {false, true}) for (const Part &p : set.parts) {
    const auto color = Color::hex(0x7CFC6C, depth ? 230 : 65);
    auto point = [&](Vec3 v) { return world.point(p.center + p.rotation.rotate(v)); };
    wire(p, [&](Vec3 a, Vec3 b) { renderer.line(point(a), point(b), color, depth, depth ? 3e-4f : 0.f); });
  }
}

OverlayCounts draw_overlay(Canvas &canvas, Font *font, const Recti &view, const RenderTarget &rt,
                           const Mat4 &vp, const Compound &set, const OverlayData &data) {
  OverlayCounts counts;
  if (!data.visible || data.mode == OverlayMode::Off || view.w <= 0 || view.h <= 0) return counts;
  canvas.push_clip(view);
  const bool xray = data.mode == OverlayMode::XRay;
  const bool wires = data.mode == OverlayMode::Collision || xray;
  const bool valid = drawable(set);
  if (wires && valid) collision(canvas, view, vp, set, xray ? &rt : nullptr);
  else if (!wires && valid && data.owner == set.owner && data.source == set.source) {
    for (const auto &s : data.samples) {
      if (s.mode != data.mode) continue;
      if (s.part && std::none_of(set.parts.begin(), set.parts.end(),
                                [&](const Part &p) { return p.id == s.part; })) {
        ++counts.unknown;
        continue;
      }
      sample(canvas, font, view, rt, vp * Vec4(s.local, 1), s.state, counts);
    }
  }
  if ((!wires || !valid) && !(counts.pass || counts.caution || counts.blocked || counts.unknown))
    ++counts.unknown;
  if (font) {
    int y = view.y + view.h - font->line_height() - 8;
    auto row = [&](const std::string &text, uint32_t ink) {
      badge(canvas, *font, view.x + 6, y, text, ink);
      y -= font->line_height() + 2;
    };
    auto legend = [&](Observation state, int n) {
      auto l = overlay_label(state);
      if (n) row(std::string(l.symbol) + " " + l.name + " " + std::to_string(n), l.color);
    };
    legend(Observation::Pass, counts.pass);
    legend(Observation::Caution, counts.caution);
    legend(Observation::Unknown, counts.unknown);
    legend(Observation::Blocked, counts.blocked);
    if (wires && valid) {
      const auto triggers = std::count_if(set.parts.begin(), set.parts.end(), [](const Part &p) { return p.trigger; });
      const auto solids = set.parts.size() - triggers;
      if (triggers) row("Trigger volumes " + std::to_string(triggers), preview_wire_color(true));
      if (solids) row("Solids " + std::to_string(solids), preview_wire_color(false));
    }
    if (valid && data.owner == set.owner && data.source == set.source) {
      if (data.mode == OverlayMode::Coverage && !data.coverage.empty()) row(data.coverage, Color::hex(0xFFFFFF));
      if (data.mode == OverlayMode::Excess && !data.excess.empty()) row(data.excess, Color::hex(0xFFFFFF));
      if (data.mode == OverlayMode::Cost && !data.cost.empty()) row(data.cost, Color::hex(0xFFFFFF));
    }
    std::string title = overlay_name(data.mode);
    if (valid) title += " | " + std::to_string(set.parts.size()) + " parts";
    row(title, Color::hex(0xFFFFFF));
  }
  canvas.pop_clip();
  return counts;
}
}  // namespace bl::ac123
