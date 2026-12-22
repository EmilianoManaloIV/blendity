// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_transitions.h"
#include "blockout_object.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace bl {
namespace {
struct Side {
  uint32_t face, a, b;
};

// Unfold the neighbour around the common edge. Its UV at each endpoint is exact.
// Use its furthest corner to measure the across-edge scale, including rotation.
bool chart(const Mesh &m, const Side &from, const Side &to, const std::vector<Vec3> &normals, MaterialContact &edge) {
  edge.slot = (uint32_t)m.face_material[to.face];
  edge.origin = m.positions[m.corner_verts[from.a]];
  Vec3 delta = m.positions[m.corner_verts[from.b]] - edge.origin;
  edge.extent = length(delta);
  if (!(edge.extent > 1e-7f)) return false;
  edge.along = delta / edge.extent;
  edge.across = normalize(cross(edge.along, normals[from.face]));
  const Vec3 into = normalize(cross(edge.along, normals[to.face]));
  edge.uv = m.uvs[to.b];
  edge.du = (m.uvs[to.a] - edge.uv) / edge.extent;
  float best = 1e-7f;
  bool ok = false;
  for (uint32_t c = m.face_offsets[to.face]; c < m.face_offsets[to.face + 1]; ++c) {
    Vec3 v = m.positions[m.corner_verts[c]] - edge.origin;
    float d = dot(v, into);
    if (std::fabs(d) <= best) continue;
    edge.dv = (m.uvs[c] - edge.uv - edge.du * dot(v, edge.along)) / d;
    best = std::fabs(d);
    ok = true;
  }
  return ok;
}
}  // namespace

void blockout_transitions(Mesh &m, const blockout::Faces &faces, const BlockoutSurface &surface) {
  m.contacts.reset();
  const size_t n = m.face_count();
  if (n < 2 || faces.piece.size() != n || faces.side.size() != n || m.face_material.size() != n || !m.has_uvs()) return;
  bool enabled = false;
  for (const auto &p : surface.pieces) {
    if (p.material_blend > 0) enabled = true;
    for (const auto &f : p.face_surfaces) if (f.blend > 0) enabled = true;
  }
  if (!enabled || std::all_of(m.face_material.begin(), m.face_material.end(), [&](int s) { return s == m.face_material[0]; })) return;

  std::unordered_map<uint64_t, const BlockoutSurface::Piece *> pieces;
  for (const auto &p : surface.pieces) pieces.emplace(p.id, &p);
  std::vector<float> widths(n, 0);
  std::vector<Vec3> normals(n);
  std::vector<std::vector<uint32_t>> adjacent(n);
  std::unordered_map<uint64_t, Side> open;
  std::vector<std::pair<Side, Side>> seams;
  for (uint32_t f = 0; f < n; ++f) {
    const auto found = pieces.find(faces.piece[f]);
    if (found == pieces.end()) continue;
    const auto &p = *found->second;
    float w = p.material_blend;
    auto at = std::lower_bound(p.face_surfaces.begin(), p.face_surfaces.end(), faces.side[f],
                               [](const BlockoutFaceSurface &s, uint32_t side) { return s.side < side; });
    if (at != p.face_surfaces.end() && at->side == faces.side[f] && at->blend >= 0)
      w = at->blend == 0 ? -1.0f : at->blend;  // explicit Sharp defeats a neighbouring feather
    if (!finite_bits(w) || w < 0) continue;
    widths[f] = std::min(w, 100.0f);
    normals[f] = m.face_normal(f);
    for (uint32_t c = m.face_offsets[f], end = m.face_offsets[f + 1]; c < end; ++c) {
      Side s{f, c, c + 1 == end ? m.face_offsets[f] : c + 1};
      auto pair = open.emplace(Mesh::edge_key(m.corner_verts[s.a], m.corner_verts[s.b]), s);
      if (pair.second) continue;
      Side t = pair.first->second;
      open.erase(pair.first);
      if (m.corner_verts[s.a] != m.corner_verts[t.b] || t.face == f) continue;
      if (m.face_material[f] != m.face_material[t.face]) {
        if (widths[f] > 0 || widths[t.face] > 0) seams.emplace_back(s, t);
      } else if (dot(normals[f], normals[t.face]) > 0.9999f) {
        adjacent[f].push_back(t.face);
        adjacent[t.face].push_back(f);
      }
    }
  }
  if (seams.empty()) return;

  auto table = std::make_shared<MaterialContacts>();
  table->by_face.resize(n);
  std::vector<uint32_t> queue, visited(n, 0);
  for (const auto &pair : seams) {
    MaterialContact a, b;
    if (!chart(m, pair.first, pair.second, normals, a) || !chart(m, pair.second, pair.first, normals, b)) continue;
    a.width = b.width = std::max(widths[pair.first.face], widths[pair.second.face]);
    // Continue across a coplanar wall split into multiple polygons (e.g. around a door).
    // Limit propagation on crowded surfaces, but never drop a face's own edges.
    for (int side = 0; side < 2; ++side) {
      const auto &edge = side ? b : a;
      const uint32_t id = (uint32_t)table->edges.size();
      table->edges.push_back(edge);
      queue.assign(1, side ? pair.second.face : pair.first.face);
      visited[queue.front()] = id + 1;
      for (size_t i = 0; i < queue.size(); ++i) {
        auto &indices = table->by_face[queue[i]];
        if (i && indices.size() >= 64) continue;
        indices.push_back(id);
        for (auto next : adjacent[queue[i]]) {
          if (visited[next] == id + 1) continue;
          visited[next] = id + 1;
          float lo = edge.extent + edge.width, hi = -edge.width, across = edge.width;
          for (uint32_t c = m.face_offsets[next]; c < m.face_offsets[next + 1]; ++c) {
            Vec3 v = m.positions[m.corner_verts[c]] - edge.origin;
            float x = dot(v, edge.along);
            lo = std::min(lo, x);
            hi = std::max(hi, x);
            across = std::min(across, -dot(v, edge.across));
          }
          if (lo < edge.extent + edge.width && hi > -edge.width && across < edge.width) queue.push_back(next);
        }
      }
    }
  }
  if (!table->edges.empty()) m.contacts = std::move(table);
}
}  // namespace bl
