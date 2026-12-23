// SPDX-License-Identifier: GPL-2.0-or-later
#include "overlay.h"
#include "browser.h"

#include "../../render/raster.h"
#include "../../scene/ac123/save.h"
#include "../../scene/scene.h"
#include "../../scene/vg124/query.h"
#include <unordered_map>

namespace bl::vg124 {
namespace {
using Region = std::vector<Vec3>;
using Polygon = std::vector<Vec2>;

Region corners(Vec3 h) {
  Region points;
  for (int i = 0; i < 8; ++i)
    points.push_back({i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z});
  return points;
}

Region trigger_points(const ac123::Part &part) {
  using S = ac123::Shape;
  if (part.shape == S::Box) return corners(part.size * 0.5f);
  if (part.shape == S::Hull) return part.hull.vertices;
  Region points;
  const float stem = part.shape == S::Capsule ? std::max(0.f, part.height * .5f - part.radius) : 0;
  for (int j = -4; j <= 4; ++j) {
    const float latitude = j * kPi / 8;
    const float r = part.radius * std::cos(latitude);
    for (int i = 0; i < 16; ++i) {
      const float angle = i * kPi / 8;
      points.push_back({r * std::cos(angle), part.radius * std::sin(latitude) + (j < 0 ? -stem : stem),
                        r * std::sin(angle)});
      if (!j && stem) points.push_back({r * std::cos(angle), -stem, r * std::sin(angle)});
    }
  }
  return points;
}

// Installed compound validation checks the source mesh. Do it once per owner per draw.
using Compounds = std::unordered_map<OwnerId, ac123::Compound>;

bool collect(const Scene &scene, const Member &member, Compounds &cache, std::vector<Region> &regions) {
  const auto *owner = scene.find(member.owner);
  if (!owner) return false;
  if (!owner->active_in_hierarchy()) return true;
  const Mat4 world = owner->world_matrix();
  if (member.shape == Shape::Box || member.shape == Shape::Convex) {
    if (member.shape == Shape::Convex && !SpatialIndex{}.upsert(member, world)) return false;
    Region points = member.shape == Shape::Box ? corners(member.half_extents) : member.vertices;
    const Mat4 transform = world * member.local;
    const auto x = transform.column(0), y = transform.column(1), z = transform.column(2);
    if (std::abs(dot(x, cross(y, z))) <= 1e-12 * length(x) * length(y) * length(z)) return false;
    for (auto &p : points) p = transform.point(p);
    regions.push_back(std::move(points));
    return true;
  }
  auto entry = cache.try_emplace(member.owner);
  auto &set = entry.first->second;
  if (entry.second && !ac123::installed_compound(*owner, set)) return false;
  if (member.source_revision && member.source_revision != set.source) return false;
  const size_t before = regions.size();
  for (const auto &part : set.parts) {
    if (!part.trigger || (member.shape == Shape::TriggerPart && member.part != part.id)) continue;
    Region points = trigger_points(part);
    for (auto &p : points) p = world.point(part.center + part.rotation.rotate(p));
    regions.push_back(std::move(points));
  }
  return regions.size() != before;
}

// The silhouette of a convex solid in front of the eye is the hull of its projected vertices.
Polygon silhouette(Polygon points) {
  std::sort(points.begin(), points.end(), [](Vec2 a, Vec2 b) {
    return a.x == b.x ? a.y < b.y : a.x < b.x;
  });
  Polygon hull;
  for (int side = 0; side < 2; ++side) {
    const size_t start = hull.size();
    for (Vec2 p : points) {
      while (hull.size() >= start + 2) {
        Vec2 a = hull.back() - hull[hull.size() - 2], b = p - hull.back();
        if (a.x * b.y > a.y * b.x) break;
        hull.pop_back();
      }
      hull.push_back(p);
    }
    hull.pop_back();
    std::reverse(points.begin(), points.end());
  }
  return hull;
}

Polygon project_region(const Region &region, Recti view, const Mat4 &vp, bool filter,
                       float floor_y, OverlayResult &result, float &scale) {
  if (region.size() < 4) {
    result.invalid = true;
    return {};
  }
  float low = region.front().y, high = low;
  for (auto p : region) {
    low = std::min(low, p.y);
    high = std::max(high, p.y);
  }
  if (filter && (floor_y < low || floor_y > high)) return {};
  Polygon points;
  bool clipped = false;
  float w = 0;
  for (auto p : region) {
    Vec4 c = vp * Vec4(p, 1);
    if (!finite_bits(c.x) || !finite_bits(c.y) || !finite_bits(c.z) || !finite_bits(c.w)) {
      result.invalid = true;
      return {};
    }
    if (c.w <= 1e-6f || c.z < 0 || c.z > c.w) continue;
    w += c.w;
    float x = c.x / c.w, y = c.y / c.w;
    if (std::abs(x) > 1 || std::abs(y) > 1) clipped = true;
    points.push_back({view.x + (.5f + .5f * std::clamp(x, -100.f, 100.f)) * view.w,
                      view.y + (.5f - .5f * std::clamp(y, -100.f, 100.f)) * view.h});
  }
  if (points.empty()) return {};
  if (points.size() != region.size()) {
    result.clipped = true;
    return {};  // A hull of only the surviving corners would imply a false boundary.
  }
  for (int axis = 0; axis < 2; ++axis) {
    const float a = float(axis ? view.y : view.x), b = float(axis ? view.bottom() : view.right());
    if (std::all_of(points.begin(), points.end(), [&](Vec2 p) { return (axis ? p.y : p.x) < a; }) ||
        std::all_of(points.begin(), points.end(), [&](Vec2 p) { return (axis ? p.y : p.x) > b; })) return {};
  }
  result.clipped |= clipped;
  if (!scale) {
    scale = .5f * view.h * length(Vec3{vp.m[1], vp.m[5], vp.m[9]}) * float(points.size()) / w;
    if (!finite_bits(scale)) scale = 0;
  }
  return silhouette(std::move(points));
}

// Scan convert each convex member into the same mask. Keep one empty pixel around the union.
void stamp(const Polygon &polygon, Recti box, std::vector<unsigned char> &mask, int stride) {
  float top = polygon.front().y, bottom = top;
  for (Vec2 p : polygon) {
    top = std::min(top, p.y);
    bottom = std::max(bottom, p.y);
  }
  const int end = std::min(box.h, int(std::ceil(bottom)) - box.y);
  for (int y = std::max(0, int(std::floor(top)) - box.y); y < end; ++y) {
    const float row = box.y + y + .5f;
    float left = float(box.w), right = 0;
    Vec2 a = polygon.back();
    for (Vec2 b : polygon) {
      if ((a.y > row) != (b.y > row)) {
        float x = a.x - box.x + (b.x - a.x) * ((row - a.y) / (b.y - a.y));
        left = std::min(left, x);
        right = std::max(right, x);
      }
      a = b;
    }
    if (left >= right) continue;
    auto first = mask.begin() + size_t(y + 1) * stride + 1;
    std::fill(first + std::max(0, int(std::ceil(left - .5f))),
              first + std::min(box.w, int(std::ceil(right - .5f))), 255);
  }
}

void shade(Canvas &canvas, Recti box, const Group &group, float scale, const std::vector<Polygon> &polygons) {
  const int stride = box.w + 2;
  std::vector<unsigned char> mask(size_t(stride) * (box.h + 2));
  for (const auto &polygon : polygons) stamp(polygon, box, mask, stride);
  // Two Manhattan distance sweeps keep the falloff cue off internal seams.
  for (int y = 1; y <= box.h; ++y) {
    auto *row = mask.data() + size_t(y) * stride;
    for (int x = 1; x <= box.w; ++x)
      row[x] = (unsigned char)std::min<int>(row[x], 1 + std::min(row[x - 1], row[x - stride]));
  }
  const uint32_t color = Color::from(group.color.xyz());
  const int band = group.blend_distance > 0 ? int(std::clamp(group.blend_distance * scale, 3.f, 254.f)) : 0;
  for (int y = box.h; y > 0; --y) {
    auto *row = mask.data() + size_t(y) * stride;
    for (int x = box.w; x > 0; --x) {
      if (!row[x]) continue;
      int d = row[x] = (unsigned char)std::min<int>(row[x], 1 + std::min(row[x + 1], row[x + stride]));
      int px = box.x + x - 1, py = box.y + y - 1;
      int stripe = (px + (group.id & 1 ? py : -py)) & 15;
      uint32_t ink = Color::with_alpha(color, (d <= band ? .38f : .13f) * group.color.w);
      if (stripe == 0) ink = Color::hex(0xffffff, 130);
      if (stripe == 1) ink = Color::hex(0x101018, 150);
      if (d <= 2) ink = d == 1 ? Color::hex(0x101018) : color;
      canvas.blend_px(px, py, ink);
    }
  }
  for (const auto &polygon : polygons) {
    Vec2 a = polygon.back();
    for (Vec2 b : polygon) {
      canvas.line(a.x, a.y, b.x, b.y, Color::hex(0xffffff, 145));
      a = b;
    }
  }
}
}  // namespace

OverlayResult paint_regions(Canvas &canvas, Recti view, const Mat4 &vp, const Group &group,
                            const std::vector<Region> &regions, bool floor_filter, float floor_y) {
  OverlayResult result;
  if (!group.enabled || view.empty()) return result;
  const Vec4 c = group.color;
  if (!finite_bits(c.x) || !finite_bits(c.y) || !finite_bits(c.z) || !finite_bits(c.w) ||
      !finite_bits(group.blend_distance) || (floor_filter && !finite_bits(floor_y))) {
    result.invalid = true;
    return result;
  }
  std::vector<Polygon> polygons;
  int l = view.right(), r = view.x, t = view.bottom(), b = view.y;
  float scale = 0;
  for (const auto &region : regions) {
    auto polygon = project_region(region, view, vp, floor_filter, floor_y, result, scale);
    if (polygon.size() < 3) continue;
    for (auto p : polygon) {
      l = std::min(l, int(std::floor(p.x)));
      r = std::max(r, int(std::ceil(p.x)));
      t = std::min(t, int(std::floor(p.y)));
      b = std::max(b, int(std::ceil(p.y)));
    }
    polygons.push_back(std::move(polygon));
  }
  if (polygons.empty()) return result;
  result.bounds = Recti(l, t, r - l, b - t).intersect(view).intersect(canvas.clip());
  if (!result.bounds.empty()) {
    canvas.push_clip(view);
    shade(canvas, result.bounds, group, scale, polygons);
    canvas.pop_clip();
  }
  return result;
}

void draw_overlay(Canvas &canvas, Font &font, Recti view, const Renderer3D &renderer,
                  const Scene &scene, bool floor_filter, float floor_y, const BrowserState *browser) {
  const auto &model = scene.volume_groups;
  if (view.empty() || model.groups.empty()) return;
  canvas.push_clip(view);
  const int height = font.line_height() + 6;
  struct Badge {
    Recti bounds;
    std::string text;
    uint32_t color;
  };
  std::vector<Badge> pending;
  std::vector<Recti> labels;
  auto badge = [&](int x, int y, const std::string &text, uint32_t color) {
    const int width = std::min(view.w, font.text_width(text) + 14);
    Recti r(std::clamp(x, view.x, view.right() - width), std::max(view.y, y), width, height);
    for (int i = 0; i <= view.h / height; ++i) {
      if (r.bottom() > view.bottom()) r.y = view.y;
      if (std::none_of(labels.begin(), labels.end(), [&](Recti other) { return !other.intersect(r).empty(); })) {
        labels.push_back(r);
        canvas.fill_rect(r, Color::hex(0x121520, 235));
        canvas.fill_rect(r.cut_left(4), color);
        canvas.text_ellipsis(font, r.x + 8, r.y + 3, std::max(0, width - 10), text, Color::hex(0xffffff));
        return;
      }
      r.y += height;
    }
  };
  Compounds compounds;
  std::unordered_map<MemberId, const Member *> members;
  for (const auto &m : model.members) members.emplace(m.id, &m);
  if (!valid_model(model)) {
    badge(view.x, view.y, "Invalid volume data", Color::hex(0xffbf50));
    canvas.pop_clip();
    return;
  }
  for (const auto &group : model.groups) {
    if (!group.enabled || (browser && !browser->visible(group.id))) continue;
    bool missing = false;
    std::vector<Region> regions;
    for (auto id : group.members) {
      auto it = members.find(id);
      if (it == members.end()) missing = true;
      else if (it->second->enabled && !collect(scene, *it->second, compounds, regions)) missing = true;
    }
    const auto result = paint_regions(canvas, view, renderer.view_proj(), group, regions, floor_filter, floor_y);
    const bool warning = missing || result.invalid || result.clipped;
    if (result.bounds.empty() && !warning) continue;
    std::string label = "#" + std::to_string(group.id) + " " + group.label;
    if (missing || result.invalid) label = "Unavailable | " + label;
    if (result.clipped) label = "Clipped | " + label;
    pending.push_back({result.bounds, label, warning ? Color::hex(0xffbf50) : Color::from(group.color.xyz())});
  }
  for (const auto &item : pending) badge(item.bounds.x, item.bounds.y, item.text, item.color);
  canvas.pop_clip();
}
}  // namespace bl::vg124
