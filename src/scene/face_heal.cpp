// SPDX-License-Identifier: GPL-2.0-or-later
#include "face_heal.h"
#include "mesh_internal.h"

#include <cmath>

namespace bl::meshops {
namespace {

struct Corner {
  uint32_t face, next, twin = UINT32_MAX;
};

// Pair opposite directions exactly once, then walk a single fan per vertex.
// Edge counts alone would admit two shells pinched together at a corner.
bool closed(const Mesh &m, std::vector<Corner> &corners) {
  if (m.face_offsets.empty() || m.face_offsets.front() || m.face_offsets.back() != m.corner_count() ||
      !m.loose_edges.empty() || m.corner_count() >= UINT32_MAX) return false;
  std::unordered_map<uint64_t, uint32_t> edges;
  std::vector<uint32_t> seen(m.vert_count(), UINT32_MAX);
  corners.resize(m.corner_count());
  for (uint32_t f = 0; f < m.face_count(); ++f) {
    uint32_t first = m.face_offsets[f], end = m.face_offsets[f+1];
    if (end > m.corner_count() || end <= first || end-first < 3) return false;
    for (uint32_t c = first; c < end; ++c) {
      uint32_t next = c+1 == end ? first : c+1;
      uint32_t a = m.corner_verts[c], b = m.corner_verts[next];
      if (a >= seen.size() || (seen[a] != UINT32_MAX && corners[seen[a]].face == f)) return false;
      seen[a] = c;  // Fan traversal starts from an incident corner, not a face index.
      corners[c] = {f, next};
      auto entry = edges.emplace(Mesh::edge_key(a, b), c);
      if (entry.second) continue;
      uint32_t other = entry.first->second;
      if (corners[other].twin != UINT32_MAX || m.corner_verts[other] != b) return false;
      corners[c].twin = other;
      corners[other].twin = c;
    }
  }
  for (const Corner &c : corners) if (c.twin == UINT32_MAX) return false;
  if (std::find(seen.begin(), seen.end(), UINT32_MAX) != seen.end()) return false;
  size_t visited = 0;
  for (uint32_t start : seen) {
    uint32_t k = start;
    do {
      ++visited;
      k = corners[corners[k].twin].next;
    } while (k != start);
  }
  return visited == corners.size();
}

constexpr float eps = 2e-6f;
struct Plane {
  Vec3 origin, inward;
  float distance(Vec3 p) const { return dot(p-origin, inward); }
};

struct Detail {
  std::vector<uint32_t> rim, sources;
  std::vector<uint8_t> remove, support, on_rim;
  std::vector<Plane> sides;
  Vec3 normal;
  float depth = 0;

  bool trace(const Mesh &m, size_t cap, const std::vector<Corner> &corners) {
    remove.resize(m.face_count());
    support.resize(m.face_count());
    on_rim.resize(m.vert_count());
    remove[cap] = 1;
    std::vector<uint32_t> ends;
    for (uint32_t c = m.face_offsets[cap]; c < m.face_offsets[cap+1]; ++c) {
      uint32_t wall = corners[c].twin, f = corners[wall].face;
      if (remove[f] || m.face_size(f) != 4) return false;
      remove[f] = 1;
      uint32_t base = corners[corners[wall].next].next;
      uint32_t v = m.corner_verts[base], other = corners[base].twin;
      if (on_rim[v]) return false;
      on_rim[v] = 1;
      rim.push_back(v);
      ends.push_back(m.corner_verts[corners[base].next]);
      sources.push_back(corners[other].next);
      support[corners[other].face] = 1;
    }
    for (size_t i = 0; i < rim.size(); ++i) {
      if (ends[i] != rim[(i+1)%rim.size()]) return false;
    }
    for (size_t f = 0; f < m.face_count(); ++f)
      if (support[f] && remove[f]) return false;
    return true;
  }

  bool prism(const uint32_t *top, const std::vector<Vec3> &p) {
    const size_t n = rim.size();
    normal = normalize(cross(p[top[1]], p[top[2]]));
    depth = dot(normal, p[rim[0]]);
    if (std::abs(depth) <= eps) return false;
    for (size_t i = 0; i < n; ++i) {
      Vec3 a = p[top[i]], b = p[top[(i+1)%n]];
      if (std::abs(dot(normal, a)) > eps || length(p[rim[i]]-a-normal*depth) > eps) return false;
      Plane side{a, normalize(cross(normal, b-a))};
      for (size_t j = 0; j < n; ++j)
        if (j != i && j != (i+1)%n && side.distance(p[top[j]]) <= eps) return false;
      sides.push_back(side);
    }
    return true;
  }

  // Require a separating plane for each surviving triangle. Only actual
  // shared rim vertices may touch a wall. Uncertain near misses refuse.
  bool clear(const uint32_t tri[3], const std::vector<Vec3> &p) const {
    float low = std::min(0.f, depth)-3*eps, high = std::max(0.f, depth)+3*eps;
    float a = dot(normal, p[tri[0]]), b = dot(normal, p[tri[1]]), c = dot(normal, p[tri[2]]);
    if (std::max({a,b,c}) < low || std::min({a,b,c}) > high) return true;
    for (size_t i = 0; i < rim.size(); ++i) {
      bool outside = true;
      for (int j = 0; j < 3; ++j) {
        uint32_t v = tri[j];
        if (v != rim[i] && v != rim[(i+1)%rim.size()] && sides[i].distance(p[v]) >= -3*eps)
          outside = false;
      }
      if (outside) return true;
    }
    return false;
  }

  bool safe(const Mesh &m, const std::vector<Vec3> &p) const {
    std::vector<uint32_t> local;
    for (size_t f = 0; f < m.face_count(); ++f) {
      const uint32_t *v = m.face_verts(f);
      if (support[f]) {
        for (uint32_t j = 0; j < m.face_size(f); ++j)
          if (std::abs(dot(normal, p[v[j]])-depth) > 3*eps) return false;
      }
      triangulate_face_local(m, f, local);
      if (local.size() != 3ull*(m.face_size(f)-2)) return false;
      for (size_t j = 0; j < local.size(); j += 3) {
        uint32_t tri[]{v[local[j]], v[local[j+1]], v[local[j+2]]};
        Vec3 area = cross(p[tri[1]]-p[tri[0]], p[tri[2]]-p[tri[0]]);
        if (!(length_sq(area) > 0) || (support[f] && dot(normal, area) <= 0)) return false;
        if (!remove[f] && !clear(tri, p)) return false;
      }
    }
    return true;
  }
};

}  // namespace

bool delete_heal(Mesh &m, std::vector<uint8_t> &selection, std::string *error) {
  auto fail = [&](const char *why) {
    if (error) *error = why;
    return false;
  };
  if (m.face_offsets.empty() || selection.size() != m.face_count() ||
      std::count_if(selection.begin(), selection.end(), [](uint8_t s) { return s != 0; }) != 1)
    return fail("Select one planar boss or pocket cap.");
  size_t cap = std::find_if(selection.begin(), selection.end(), [](uint8_t s) { return s != 0; }) - selection.begin();
  std::vector<Corner> corners;
  if (!closed(m, corners)) return fail("Delete and Heal needs a closed, consistently wound manifold.");
  if (m.face_size(cap) > 256) return fail("Select a cap with at most 256 corners.");
  for (const auto *keys : {&m.seams, &m.sharp_edges})
    for (uint64_t k : *keys)
      if ((k >> 32) >= m.vert_count() || uint32_t(k) >= m.vert_count()) return fail("Invalid edge marks.");
  for (const auto &layer : m.color_attributes)
    if (!m.color_fits(layer)) return fail("Repair mismatched color attributes before healing.");
  if ((!m.uvs.empty() && !m.has_uvs()) || (!m.face_group.empty() && m.face_group.size() != m.face_count()))
    return fail("Repair mismatched mesh attributes before healing.");

  Detail detail;
  if (!detail.trace(m, cap, corners)) return fail("The cap needs one continuous ring of quad walls.");
  const uint32_t *top = m.face_verts(cap);
  float extent = 0;
  for (uint32_t i = 1; i < m.face_size(cap); ++i)
    extent = std::max(extent, length(m.positions[top[i]]-m.positions[top[0]]));
  if (!(extent > 0) || !std::isfinite(extent)) return fail("The cap has no usable extent.");
  std::vector<Vec3> p;
  p.reserve(m.vert_count());
  for (Vec3 point : m.positions) {
    Vec3 q = (point-m.positions[top[0]]) / extent;
    if (!(length_sq(q) < 1e16f)) return fail("Invalid coordinates or excessive scale difference.");
    p.push_back(q);
  }
  if (!detail.prism(top, p)) return fail("Choose a convex planar cap with straight perpendicular walls.");
  if (!detail.safe(m, p)) return fail("The support is uneven, degenerate or obstructed.");

  Mesh result = m;
  FaceBuilder faces(m);
  std::vector<int32_t> groups;
  for (size_t f = 0; f < m.face_count(); ++f) {
    if (detail.remove[f]) continue;
    faces.add(m.face_verts(f), m.face_size(f), faces.has_uv ? &m.uvs[m.face_offsets[f]] : nullptr,
              m.material_of(f), m.smooth_of(f), f);
    if (!m.face_group.empty()) groups.push_back(m.face_group[f]);
  }
  // Sample the outgoing edge's support corner even at UV and paint seams.
  uint32_t host = corners[detail.sources.front()].face;
  std::vector<Vec2> uv;
  if (faces.has_uv) for (uint32_t c : detail.sources) uv.push_back(m.uvs[c]);
  faces.add(detail.rim.data(), detail.rim.size(), uv.data(), m.material_of(host), m.smooth_of(host),
            host, detail.sources.data());
  if (!m.face_group.empty()) groups.push_back(m.group_of(host));  // new selected patch stays visible
  faces.commit(result);
  result.face_group = std::move(groups);
  std::vector<uint32_t> triangles;
  triangulate_face_local(result, result.face_count()-1, triangles);
  if (triangles.size() != 3*(detail.rim.size()-2)) return fail("The patch could not be triangulated.");
  for (size_t i = 0; i < triangles.size(); i += 3) {
    Vec3 a = p[detail.rim[triangles[i]]], b = p[detail.rim[triangles[i+1]]], c = p[detail.rim[triangles[i+2]]];
    if (!(dot(detail.normal, cross(b-a, c-a)) > 0)) return fail("The patch would fold over.");
  }
  auto remap = remove_loose_verts(result);
  auto compact = [&](auto &values) {
    if (values.size() != remap.size()) return;
    for (size_t i = 0; i < remap.size(); ++i)
      if (remap[i] != UINT32_MAX) values[remap[i]] = values[i];
    values.resize(result.vert_count());
  };
  compact(result.sculpt_mask);
  compact(result.custom_normals);
  compact(result.edit_basis);
  if (!closed(result, corners)) return fail("The patch would break the closed surface.");
  selection.assign(result.face_count(), 0);
  selection.back() = 1;
  m = std::move(result);
  if (error) error->clear();
  return true;
}

}  // namespace bl::meshops
