// SPDX-License-Identifier: GPL-2.0-or-later
#include "face_offset.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace bl::meshops {
namespace {

/* Work about a cap vertex in units of the patch extent. */
constexpr float eps = 2e-6f;

bool finite_point(Vec3 p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

struct Side {
  uint32_t a, b;
  size_t face;
  bool paired = false;
};

Vec3 plane_normal(const Mesh &m, size_t f, const std::vector<Vec3> &p) {
  const auto *v = m.face_verts(f);
  Vec3 sum;
  for (uint32_t i = 2; i < m.face_size(f); ++i)
    sum += cross(p[v[i - 1]] - p[v[0]], p[v[i]] - p[v[0]]);
  return length(sum) > eps * eps ? normalize(sum) : Vec3{};
}

/* A common separating axis at both ends also separates the linearly
 * interpolated segments throughout. Fail conservatively if none is found. */
bool separate(const Side &s, const Side &t, Vec3 n,
              const std::vector<Vec3> &p, const std::vector<Vec3> &q) {
  const Vec3 u = normalize(p[s.b] - p[s.a]), v = normalize(p[t.b] - p[t.a]);
  for (Vec3 axis : {u, v, cross(n, u), cross(n, v)}) {
    auto gap = [&](const std::vector<Vec3> &x) {
      const float b = dot(axis, x[s.b] - x[s.a]);
      const float c = dot(axis, x[t.a] - x[s.a]), d = dot(axis, x[t.b] - x[s.a]);
      if (std::min(c, d) > std::max(0.f, b) + eps) return 1;
      if (std::max(c, d) < std::min(0.f, b) - eps) return -1;
      return 0;
    };
    if (gap(p) * gap(q) > 0) return true;
  }
  return false;
}

/* Signed corner area is quadratic in the move fraction. Test the minimum,
 * including any turn through zero before the final position. */
bool keeps_turn(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 n) {
  const float start = dot(n, cross(a, b)), end = dot(n, cross(c, d));
  const float k = dot(n, cross(c - a, d - b));
  const float slope = end - start - k;
  const float tol = eps * std::max(length(a), length(b));
  if (std::abs(start) <= tol)
    return dot(a, b) > 0 && dot(c, d) > 0 && std::abs(end) <= tol && std::abs(k) <= tol;
  if (start < 0) n = -n;
  const float t = k == 0 ? 0 : std::clamp(-slope / (2 * k), 0.f, 1.f);
  return dot(n, cross(c, d)) > tol && dot(n, cross(lerp(a, c, t), lerp(b, d, t))) > tol;
}

bool safe_polygon(const Mesh &m, size_t f, Vec3 n, const std::vector<Vec3> &p,
                  const std::vector<Vec3> &q, bool wall) {
  const auto *v = m.face_verts(f);
  const uint32_t count = m.face_size(f);
  for (uint32_t i = 0; i < count; ++i) {
    const auto a = v[i], b = v[(i + 1) % count], c = v[(i + 2) % count];
    const Vec3 edge = p[b] - p[a], moved = q[b] - q[a];
    if (length(edge) <= eps || dot(normalize(edge), moved) <= eps ||
        !keeps_turn(edge, p[c] - p[b], moved, q[c] - q[b], n)) return false;
    if (!wall) continue;
    for (uint32_t j = 0; j < count; ++j) {
      if (dot(cross(n, normalize(edge)), p[v[j]] - p[a]) < -eps ||
          dot(cross(n, normalize(moved)), q[v[j]] - q[a]) < -eps) return false;
    }
  }
  return true;
}

struct Span {
  Vec3 axis;
  float low, high;
};

Span project(Vec3 axis, const std::vector<Vec3> &points) {
  Span span{axis, dot(axis, points.front()), dot(axis, points.front())};
  for (Vec3 point : points) {
    const float x = dot(axis, point);
    span.low = std::min(span.low, x);
    span.high = std::max(span.high, x);
  }
  return span;
}

bool outside(const Span &span, const Mesh &m, size_t f, const std::vector<Vec3> &p) {
  bool below = true, above = true;
  for (uint32_t i = 0; i < m.face_size(f); ++i) {
    const float x = dot(span.axis, p[m.face_verts(f)[i]]);
    below &= x < span.low - eps;
    above &= x > span.high + eps;
    if (!below && !above) return false;
  }
  return true;
}

}  // namespace

bool offset_face(Mesh &m, const std::vector<uint8_t> &selection, float distance, std::string *error) {
  if (error) error->clear();
  auto refuse = [&](const char *why) {
    if (error) *error = std::string("Offset Face: ") + why;
    return false;
  };
  if (!std::isfinite(distance) || distance == 0) return refuse("enter a finite nonzero distance");
  if (m.face_offsets.empty() || m.face_offsets.front() || m.face_offsets.back() != m.corner_count() ||
      selection.size() != m.face_count()) return refuse("invalid mesh or face selection");
  if (!m.loose_edges.empty()) return refuse("separate loose edges first");

  std::vector<uint8_t> moving(m.vert_count());
  std::vector<size_t> seen(m.vert_count(), m.face_count()), faces;
  std::vector<uint32_t> vertices;
  std::unordered_map<uint64_t, Side> edges;
  std::vector<std::vector<size_t>> adjacent(m.face_count());
  for (size_t f = 0; f < m.face_count(); ++f) {
    if (m.face_offsets[f + 1] > m.corner_count() || m.face_offsets[f + 1] < m.face_offsets[f] ||
        m.face_size(f) < 3 || selection[f] > 1) return refuse("invalid face or selection");
    const auto *v = m.face_verts(f);
    if (selection[f]) faces.push_back(f);
    for (uint32_t i = 0; i < m.face_size(f); ++i) {
      const auto a = v[i], b = v[(i + 1) % m.face_size(f)];
      if (a >= m.vert_count() || seen[a] == f) return refuse("invalid or repeated corner");
      seen[a] = f;
      if (!selection[f]) continue;
      if (!moving[a]) vertices.push_back(a);
      moving[a] = 1;
      auto entry = edges.emplace(Mesh::edge_key(a, b), Side{a, b, f});
      if (entry.second) continue;
      Side &s = entry.first->second;
      if (s.paired || s.a != b) return refuse("selected faces must share consistently wound edges");
      s.paired = true;
      adjacent[f].push_back(s.face);
      adjacent[s.face].push_back(f);
    }
  }
  if (faces.empty()) return refuse("select a planar face or flat patch");
  std::vector<size_t> connected{faces.front()};
  auto visited = selection;
  visited[faces.front()] = 0;
  for (size_t i = 0; i < connected.size(); ++i)
    for (size_t f : adjacent[connected[i]])
      if (visited[f]) {
        visited[f] = 0;
        connected.push_back(f);
      }
  if (connected.size() != faces.size()) return refuse("select one edge-connected patch");
  if (edges.size() > 4096) return refuse("select a smaller patch for crossing checks");

  const Vec3 origin = m.positions[vertices.front()];
  float scale = 0;
  for (auto a : vertices) {
    const Vec3 d = m.positions[a] - origin;
    scale = std::max({scale, std::abs(d.x), std::abs(d.y), std::abs(d.z)});
  }
  if (!(scale > 0) || !std::isfinite(scale)) return refuse("degenerate patch");
  const float step = distance / scale;
  if (!(std::abs(step) > eps && std::abs(step) < 1e5f))
    return refuse("degenerate patch or distance outside usable precision");
  std::vector<Vec3> p;
  p.reserve(m.vert_count());
  for (Vec3 point : m.positions) {
    const Vec3 d = (point - origin) / scale;
    if (!finite_point(d) || length(d) > 1e7f) return refuse("invalid coordinates or excessive scale range");
    p.push_back(d);
  }
  const Vec3 normal = plane_normal(m, faces.front(), p);
  for (size_t f : faces)
    if (dot(normal, plane_normal(m, f, p)) < 0.99999f) return refuse("select consistently oriented flat faces");
  for (auto a : vertices)
    if (std::abs(dot(normal, p[a])) > eps) return refuse("selection is not planar");

  std::vector<Vec3> wall(m.face_count());
  std::vector<std::vector<size_t>> around(m.vert_count());
  std::vector<uint32_t> rail(m.vert_count(), UINT32_MAX);
  std::vector<uint8_t> boundary(m.vert_count());
  size_t outline = 0, walls = 0;
  for (const auto &entry : edges) {
    const Side &s = entry.second;
    if (s.paired) continue;
    if (boundary[s.a]++) return refuse("pinched outline");
    ++outline;
  }
  if (!outline) return refuse("selection needs a boundary");
  for (size_t f = 0; f < m.face_count(); ++f) {
    if (selection[f]) continue;
    const auto *v = m.face_verts(f);
    const auto count = m.face_size(f);
    uint32_t hits = 0, at = count;
    for (uint32_t i = 0; i < count; ++i) {
      if (!moving[v[i]]) continue;
      ++hits;
      if (moving[v[(i + 1) % count]]) at = i;
    }
    if (!hits) continue;
    if (hits != 2 || at == count || count > 1024)
      return refuse("each wall must meet exactly one cap edge");
    const auto a = v[at], b = v[(at + 1) % count];
    auto edge = edges.find(Mesh::edge_key(a, b));
    if (edge == edges.end() || edge->second.paired || edge->second.a != b)
      return refuse("inconsistent or non-manifold wall");
    edge->second.paired = true;
    ++walls;
    const auto left = v[at ? at - 1 : count - 1], right = v[(at + 2) % count];
    if ((rail[a] != UINT32_MAX && rail[a] != left) || (rail[b] != UINT32_MAX && rail[b] != right))
      return refuse("walls must share the edge leaving each cap corner");
    rail[a] = left;
    rail[b] = right;
    around[a].push_back(f);
    around[b].push_back(f);
    wall[f] = plane_normal(m, f, p);
    if (length(wall[f]) < 0.99f) return refuse("degenerate wall");
    const float sign = dot(normal, p[left] - p[a]) > 0 ? 1.f : -1.f;
    for (uint32_t i = 0; i < count; ++i) {
      if (std::abs(dot(wall[f], p[v[i]] - p[a])) > eps) return refuse("a wall is not planar");
      if (!moving[v[i]] && sign * dot(normal, p[v[i]] - p[a]) <= std::max(0.f, sign * step) + eps)
        return refuse("offset would pass the end of a wall");
    }
  }
  if (walls && walls != outline) return refuse("select a free patch or a cap surrounded by walls");

  auto q = p;
  std::vector<Vec3> result, sweep;
  for (auto a : vertices) {
    Vec3 direction = normal;
    if (walls && boundary[a]) {
      if (around[a].size() != 2) return refuse("incomplete wall junction");
      direction = cross(wall[around[a][0]], wall[around[a][1]]);
      const float along = dot(direction, normal);
      if (length(direction) < 1e-5f || std::abs(along) < 0.05f * length(direction))
        return refuse("wall planes do not give a stable corner");
      direction = direction / along;
    }
    const Vec3 delta = direction * step;
    const Vec3 point = m.positions[a] + delta * scale;
    q[a] = (point - origin) / scale;
    if (!finite_point(point) || !finite_point(q[a]) || point == m.positions[a] ||
        length((q[a] - p[a]) - delta) > eps || std::abs(dot(normal, q[a]) - step) > 2 * eps)
      return refuse("offset loses precision at this location");
    for (size_t f : around[a])
      if (std::abs(dot(wall[f], q[a] - p[a])) > eps) return refuse("cannot preserve a wall plane");
    result.push_back(point);
    sweep.push_back(p[a]);
    sweep.push_back(q[a]);
  }

  for (size_t f : faces)
    if (!safe_polygon(m, f, normal, p, q, false)) return refuse("a selected face would collapse or fold");
  for (auto i = edges.begin(); i != edges.end(); ++i) {
    const auto &s = i->second;
    auto j = i;
    while (++j != edges.end()) {
      const auto &t = j->second;
      if (s.a == t.a || s.a == t.b || s.b == t.a || s.b == t.b) continue;
      if (!separate(s, t, normal, p, q)) return refuse("patch edges may cross during the offset");
    }
  }

  /* The swept cap includes the strips added to (or removed from) the walls.
   * Check stationary faces against its convex hull, including intermediate
   * contact that an endpoint-only test would miss. */
  std::vector<Span> bounds;
  for (Vec3 axis : {normal, Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}})
    bounds.push_back(project(axis, sweep));
  for (size_t f = 0; f < m.face_count(); ++f) {
    if (wall[f] == Vec3{}) continue;
    if (!safe_polygon(m, f, wall[f], p, q, true)) return refuse("a wall is concave or would collapse or fold");
    bounds.push_back(project(wall[f], sweep));
  }
  for (size_t f = 0; f < m.face_count(); ++f) {
    if (selection[f] || wall[f] != Vec3{}) continue;
    if (std::any_of(bounds.begin(), bounds.end(), [&](const Span &s) { return outside(s, m, f, p); })) continue;
    if (!outside(project(plane_normal(m, f, p), sweep), m, f, p))
      return refuse("another face may touch or cross the moving patch");
  }
  for (size_t i = 0; i < vertices.size(); ++i) m.positions[vertices[i]] = result[i];
  m.touch();
  return true;
}

}  // namespace bl::meshops
