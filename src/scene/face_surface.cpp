// SPDX-License-Identifier: GPL-2.0-or-later
#include "face_surface.h"

#include <algorithm>
#include <cmath>

namespace bl::meshops {
/* Unlike Select Coplanar, stay on this connected component. Unlike the
 * N-gon display cache, allow a surface to span authored material slots. */
bool select_surface(const Mesh &m, std::vector<uint8_t> &selection, std::string *error) {
  auto fail = [&](const char *message) {
    if (error) *error = message;
    return false;
  };
  if (selection.size() != m.face_count() ||
      std::none_of(selection.begin(), selection.end(), [](uint8_t s) { return s != 0; }))
    return fail("Select Surface needs a face selection");

  struct Pair {
    uint32_t first = 0, second = 0, count = 0;
    uint32_t start = 0;
  };
  std::unordered_map<uint64_t, Pair> edges;
  for (uint32_t f = 0; f < m.face_count(); ++f) {
    const uint32_t n = m.face_size(f);
    const auto *v = m.face_verts(f);
    for (uint32_t i = 0; i < n; ++i) {
      auto &pair = edges[Mesh::edge_key(v[i], v[(i + 1) % n])];
      if (++pair.count == 1) {
        pair.first = f;
        pair.start = v[i];
      } else if (pair.count == 2) {
        if (pair.start == v[i] || pair.first == f) ++pair.count;  // inconsistent winding
        pair.second = f;
      }
    }
  }

  std::vector<uint8_t> out(m.face_count());
  // Different seeds may cover overlapping parts of a shallow bend. Track
  // traversal independently, reusing a flood only for the same plane.
  std::vector<uint32_t> visited(m.face_count(), UINT32_MAX);
  std::vector<float> extents(m.face_count());
  std::vector<uint32_t> stack;
  constexpr float min_dot = 0.9999985f;  // about 0.1 degree
  for (uint32_t seed = 0; seed < m.face_count(); ++seed) {
    if (!selection[seed]) continue;
    if (m.face_size(seed) < 3) return fail("Select Surface needs a planar face");
    const Vec3 normal = m.face_normal(seed);
    const Vec3 origin = m.positions[m.face_verts(seed)[0]];
    float extent = 0;
    for (uint32_t i = 1; i < m.face_size(seed); ++i)
      extent = std::max(extent, length(m.positions[m.face_verts(seed)[i]] - origin));
    // Keep the original plane through the entire flood, even on a finely tessellated bend.
    auto on_plane = [&](uint32_t f) {
      if (m.face_size(f) < 3 || !(dot(normal, m.face_normal(f)) >= min_dot)) return false;
      for (uint32_t i = 0; i < m.face_size(f); ++i) {
        const float d = dot(normal, m.positions[m.face_verts(f)[i]] - origin);
        if (!finite_bits(d) || std::fabs(d) > extent * 1e-6f) return false;
      }
      return true;
    };
    if (!(extent > 0) || !finite_bits(extent) || !on_plane(seed))
      return fail("Select Surface needs a nondegenerate planar face");
    const uint32_t prior = visited[seed];
    if (prior != UINT32_MAX && extents[prior] >= extent) {
      const Vec3 pn = m.face_normal(prior);
      if (pn.x == normal.x && pn.y == normal.y && pn.z == normal.z &&
          dot(normal, origin - m.positions[m.face_verts(prior)[0]]) == 0.0f) continue;
    }
    extents[seed] = extent;
    visited[seed] = seed;
    stack.push_back(seed);
    out[seed] = 1;
    while (!stack.empty()) {
      const uint32_t f = stack.back();
      stack.pop_back();
      const auto *v = m.face_verts(f);
      const uint32_t n = m.face_size(f);
      for (uint32_t i = 0; i < n; ++i) {
        const Pair &pair = edges.at(Mesh::edge_key(v[i], v[(i + 1) % n]));
        if (pair.count != 2) continue;
        const uint32_t g = pair.first == f ? pair.second : pair.first;
        if (visited[g] != seed && on_plane(g)) {
          visited[g] = seed;
          out[g] = 1;
          stack.push_back(g);
        }
      }
    }
  }
  selection.swap(out);
  return true;
}
}  // namespace bl::meshops
