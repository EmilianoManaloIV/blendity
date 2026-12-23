// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

// Keep the native 1018 exposed-face calculation available in standalone Unreal projects.
namespace blendity_volume {
using Vec3 = std::array<double, 3>;
struct BlendBox { Vec3 min, max; };
inline bool valid_box(const BlendBox &box) {
  for (int i = 0; i < 3; ++i)
    if (!std::isfinite(box.min[i]) || !std::isfinite(box.max[i]) || box.min[i] >= box.max[i])
      return false;
  return true;
}

struct Rect {
  double left, right, bottom, top;
};

inline Rect project_box(const BlendBox &b, int u, int v) {
  return {b.min[u], b.max[u], b.min[v], b.max[v]};
}

// Split around the covered rectangle, retaining the closure of each exposed strip.
inline void subtract_rect(Rect r, Rect cover, std::vector<Rect> &out) {
  double l = std::max(r.left, cover.left), h = std::min(r.right, cover.right);
  double b = std::max(r.bottom, cover.bottom), t = std::min(r.top, cover.top);
  if (l >= h || b >= t) {
    out.push_back(r);
    return;
  }
  if (r.left < l) out.push_back({r.left, l, r.bottom, r.top});
  if (h < r.right) out.push_back({h, r.right, r.bottom, r.top});
  if (r.bottom < b) out.push_back({l, h, r.bottom, b});
  if (t < r.top) out.push_back({l, h, t, r.top});
}

inline double square(double x) { return x * x; }

inline double distance_squared(Rect r, double x, double y, double normal) {
  return square(normal) + square(x - std::clamp(x, r.left, r.right)) +
         square(y - std::clamp(y, r.bottom, r.top));
}

inline void check_face(Vec3 p, const BlendBox &box, int axis, bool upper,
                const std::vector<BlendBox> &boxes, double &best) {
  const int u = (axis + 1) % 3, v = (axis + 2) % 3;
  const double plane = upper ? box.max[axis] : box.min[axis];
  const double normal = plane - p[axis];
  Rect face = project_box(box, u, v);
  if (distance_squared(face, p[u], p[v], normal) >= best) return;

  std::vector<Rect> pieces{face}, next;
  for (const auto &other : boxes) {
    // The neighbour must occupy the outward side, even for exactly touching boxes.
    if (upper ? !(other.min[axis] <= plane && plane < other.max[axis])
              : !(other.min[axis] < plane && plane <= other.max[axis]))
      continue;
    if (!valid_box(other)) continue;
    next.clear();
    for (Rect piece : pieces)
      subtract_rect(piece, project_box(other, u, v), next);
    pieces.swap(next);
    if (pieces.empty()) return;
  }
  for (Rect piece : pieces)
    best = std::min(best, distance_squared(piece, p[u], p[v], normal));
}

inline double union_depth(Vec3 point, const std::vector<BlendBox> &boxes) {
  for (int i = 0; i < 3; ++i)
    if (!std::isfinite(point[i])) return -1;
  bool inside = false;
  for (const auto &box : boxes) {
    if (!valid_box(box)) continue;
    bool contains = true;
    for (int i = 0; i < 3; ++i)
      contains &= point[i] >= box.min[i] && point[i] <= box.max[i];
    if (contains) {
      inside = true;
      break;
    }
  }
  if (!inside) return -1;

  double best = std::numeric_limits<double>::infinity();
  for (const auto &box : boxes) {
    if (!valid_box(box)) continue;
    for (int axis = 0; axis < 3; ++axis) {
      check_face(point, box, axis, false, boxes, best);
      check_face(point, box, axis, true, boxes, best);
    }
  }
  return std::sqrt(best);
}

} // namespace blendity_volume
