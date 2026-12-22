// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../src/scene/mesh.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bkstress {

/* A face's plane from its corners, in doubles: the unit normal, how wide the face is (twice its area over its longest
 * edge) and how far its corners are off the plane. */
struct FacePlane {
  double n[3] = {0, 0, 0}, width = 0.0, off = 0.0;
};

inline FacePlane face_plane(const bl::Mesh &m, uint32_t f) {
  FacePlane out;
  const uint32_t *v = m.face_verts(f);
  const uint32_t k = m.face_size(f);
  const bl::Vec3 o = m.positions[v[0]];
  double twice[3] = {0, 0, 0}, longest = 0.0;
  for (uint32_t i = 0; i < k; i++) {
    const bl::Vec3 p = m.positions[v[i]], q = m.positions[v[(i + 1) % k]];
    const double a[3] = {(double)p.x - o.x, (double)p.y - o.y, (double)p.z - o.z}, b[3] = {(double)q.x - o.x, (double)q.y - o.y, (double)q.z - o.z};
    twice[0] += a[1] * b[2] - a[2] * b[1], twice[1] += a[2] * b[0] - a[0] * b[2], twice[2] += a[0] * b[1] - a[1] * b[0];
    longest = std::max(longest, std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2])));
  }
  const double len = std::sqrt(twice[0] * twice[0] + twice[1] * twice[1] + twice[2] * twice[2]);
  if (!(len > 0.0) || !(longest > 0.0)) return out;
  for (int c = 0; c < 3; c++) out.n[c] = twice[c] / len;
  out.width = len / longest;
  for (uint32_t i = 0; i < k; i++) {
    const bl::Vec3 p = m.positions[v[i]];
    out.off = std::max(out.off, std::fabs(((double)p.x - o.x) * out.n[0] + ((double)p.y - o.y) * out.n[1] + ((double)p.z - o.z) * out.n[2]));
  }
  return out;
}

struct StairGap {
  double forward = 0, reverse = 0;
  bool separated = false;
};

// All triangles made from a face lie inside the projection interval of its vertices.
// Measure both faces, including a possibly warped reference face, on each outward axis.
inline StairGap stair_gap(const bl::Mesh &m, uint32_t a, uint32_t b) {
  if (a >= m.face_count() || b >= m.face_count() || m.face_size(a) < 3 || m.face_size(b) < 3) return {};
  const FacePlane pa = face_plane(m, a), pb = face_plane(m, b);
  double alignment = 0;
  for (int k = 0; k < 3; ++k) alignment += pa.n[k] * pb.n[k];
  if (!(alignment < 0)) return {};
  double span = 0;
  auto gap = [&](uint32_t from, uint32_t to, const FacePlane &axis) {
    const bl::Vec3 origin = m.positions[m.face_verts(from)[0]];
    double high = 0, low = std::numeric_limits<double>::infinity();
    for (uint32_t f : {from, to}) {
      for (uint32_t i = 0; i < m.face_size(f); ++i) {
        const bl::Vec3 p = m.positions[m.face_verts(f)[i]];
        double d = 0;
        for (int k = 0; k < 3; ++k) {
          const double delta = (double)p[k] - origin[k];
          span = std::max(span, std::fabs(delta));
          d += delta * axis.n[k];
        }
        if (!std::isfinite(d)) return 0.0;
        if (f == from) high = std::max(high, d);
        else low = std::min(low, d);
      }
    }
    return low - high;
  };
  const double forward = gap(a, b, pa), reverse = gap(b, a, pb);
  // Keep roundoff-sized gaps inconclusive. The overlap judge has its own unchanged tolerance.
  const double noise = 32 * std::numeric_limits<double>::epsilon() * span;
  return {forward, reverse, forward > noise && reverse > noise};
}

}  // namespace bkstress
