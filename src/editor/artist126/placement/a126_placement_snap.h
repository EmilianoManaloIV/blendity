// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../../core/math.h"
#include "a126_placement_mode.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace bl::artist126::placement {

inline constexpr float architectural_grid = 0.25f;

inline bool finite_point(Vec3 p) { return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z); }

// All distances are world metres. Prefer a corner within reach over its adjoining edges.
struct Targets {
  Vec3 raw, normal;
  static constexpr float reach = 0.08f;
  Vec3 best{};
  float distance2 = reach * reach;
  bool corner = false, found = false;

  void consider(Vec3 q, bool vertex) {
    if (corner && !vertex) return;
    const Vec3 delta = q - raw;
    const float d2 = length_sq(delta);
    if (!finite_bits(d2) || d2 > reach * reach || std::fabs(dot(delta, normal)) > 1e-4f) return;
    if (found && vertex == corner && d2 >= distance2) return;
    best = q - normal * dot(delta, normal);
    distance2 = d2;
    corner = vertex;
    found = true;
  }

  void edge(Vec3 a, Vec3 b) {
    const Vec3 d = b - a;
    const float l2 = length_sq(d);
    if (!(l2 > 1e-12f) || !finite_bits(l2)) return;
    const float dn = dot(d, normal);
    float t = dot(raw - a, d) / l2;
    if (std::fabs(dn) > 1e-4f) t = dot(raw - a, normal) / dn;
    consider(a + d * std::clamp(t, 0.0f, 1.0f), false);
  }

  // Cut each side of the box by the drawing plane. A door cutter can extend well
  // past both wall surfaces, so its actual jambs need not contain any box corner.
  void box(const Vec3 *v) {
    AABB bounds;
    float h[8];
    for (int i = 0; i < 8; ++i) {
      if (!finite_point(v[i])) return;
      bounds.add(v[i]);
      h[i] = dot(v[i] - raw, normal);
    }
    if (length_sq(vmax(bounds.min, vmin(bounds.max, raw)) - raw) > reach * reach) return;
    constexpr int sides[][4] = {{0,1,3,2}, {4,5,7,6}, {0,1,5,4}, {2,3,7,6}, {0,2,6,4}, {1,3,7,5}};
    constexpr float eps = 1e-4f;
    for (const auto &side : sides) {
      Vec3 cut[4];
      int count = 0;
      for (int j = 0; j < 4; ++j) {
        const int a = side[j], b = side[(j + 1) % 4];
        if (std::fabs(h[a]) <= eps) cut[count++] = v[a];
        else if ((h[a] < -eps && h[b] > eps) || (h[a] > eps && h[b] < -eps))
          cut[count++] = lerp(v[a], v[b], h[a] / (h[a] - h[b]));
      }
      for (int i = 0; i < count; ++i) consider(cut[i], true);
      if (count == 2) edge(cut[0], cut[1]);
      // Coplanar sides have their perimeter supplied by the adjacent sides.
    }
  }

  Vec3 result(float grid, Vec3 u) const {
    if (found) return best;
    if (!(grid > 0.0f) || !finite_bits(grid)) return raw;
    const Vec3 v = cross(normal, u);
    const float a = dot(raw, u), b = dot(raw, v);
    const Vec3 q = raw + u * (std::round(a / grid) * grid - a) + v * (std::round(b / grid) * grid - b);
    return finite_point(q) ? q : raw;
  }
};

inline float snap_height(float h, Vec3 centre, Vec3 axis, const std::vector<Vec3> &points) {
  float best = std::round(h / architectural_grid) * architectural_grid, distance = Targets::reach;
  for (Vec3 p : points) {
    const float t = dot(p - centre, axis);
    if (finite_bits(t) && std::fabs(t - h) < distance && std::fabs(t) > 1e-4f)
      best = t, distance = std::fabs(t - h);
  }
  return finite_bits(best) ? best : h;
}

}  // namespace bl::artist126::placement
