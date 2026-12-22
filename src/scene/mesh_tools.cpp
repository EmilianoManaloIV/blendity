// SPDX-License-Identifier: GPL-2.0-or-later
// Edge and face tools of Blender's Edit Mode that rebuild topology:
//   Bevel                 blender/source/blender/bmesh/tools/bmesh_bevel.cc
//   Bridge Edge Loops     blender/source/blender/bmesh/operators/bmo_bridge.cc
//   Subdivide / Dissolve  bmo_subdivide.cc, bmo_dissolve.cc
//   Connect (J)           bmo_connect.cc
// plus two of Blendity's own: Push Through (a hole along the face normal,
// imprinted on whatever face it exits through, at any angle) and contact
// fusing (an extruded face that lands on another face merges into it).
#include "mesh.h"
#include "mesh_internal.h"
#include "../core/jobs.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace bl::meshops {

/* The edge selection the editor set for this thread (nullptr: derive edges
 * from the selected vertices). */
static thread_local const std::unordered_set<uint64_t> *t_edge_selection = nullptr;

EdgeSelectionScope::EdgeSelectionScope(const std::unordered_set<uint64_t> *edges) : previous(t_edge_selection) {
  t_edge_selection = edges;
}
EdgeSelectionScope::~EdgeSelectionScope() { t_edge_selection = previous; }

bool edge_selected(uint32_t a, uint32_t b, const std::vector<uint8_t> &vert_sel) {
  if (t_edge_selection) return t_edge_selection->count(Mesh::edge_key(a, b)) > 0;
  return a < vert_sel.size() && b < vert_sel.size() && vert_sel[a] && vert_sel[b];
}

namespace {
/* The closed loops (3+ vertices) of a next-vertex map: each walked once, from its first vertex (task 0177: one walk). */
std::vector<std::vector<uint32_t>> closed_loops(const std::unordered_map<uint32_t, uint32_t> &next) {
  std::vector<std::vector<uint32_t>> loops;
  std::unordered_set<uint32_t> used;
  for (auto &[start, _] : next) {
    if (used.count(start)) continue;
    std::vector<uint32_t> loop;
    uint32_t v = start;
    for (auto it = next.find(v); !used.count(v) && it != next.end(); it = next.find(v)) {
      used.insert(v);
      loop.push_back(v);
      v = it->second;
    }
    if (v == start && loop.size() >= 3) loops.push_back(std::move(loop));
  }
  return loops;
}


/* Unnormalised Newell normal of a vertex loop (length = 2 x area). */
Vec3 loop_newell(const Mesh &m, const std::vector<uint32_t> &loop) {
  Vec3 n(0.0f);
  for (size_t i = 0; i < loop.size(); i++) {
    const Vec3 &a = m.positions[loop[i]], &b = m.positions[loop[(i + 1) % loop.size()]];
    n.x += (a.y - b.y) * (a.z + b.z);
    n.y += (a.z - b.z) * (a.x + b.x);
    n.z += (a.x - b.x) * (a.y + b.y);
  }
  return n;
}

Vec3 loop_center(const Mesh &m, const std::vector<uint32_t> &loop) {
  Vec3 c(0.0f);
  for (uint32_t v : loop) c += m.positions[v];
  return loop.empty() ? c : c / (float)loop.size();
}

std::vector<uint32_t> face_loop(const Mesh &m, size_t f) { return std::vector<uint32_t>(m.face_verts(f), m.face_verts(f) + m.face_size(f)); }

/* A connected set of selected faces and its boundary loops, each running in
 * the faces' own winding (so its Newell normal is the region's normal). */
struct Region {
  std::vector<uint32_t> faces;
  std::vector<std::vector<uint32_t>> loops;
  Vec3 normal;  // unit, area weighted
  Vec3 center;
};

/* The selected faces at each vertex (CSR, faces ascending; a face using a vertex twice is listed twice). */
struct SelectedAt {
  std::vector<uint32_t> off, faces;
};
SelectedAt selected_faces_at_vertices(const Mesh &m, const std::vector<uint8_t> &fsel) {
  SelectedAt s;
  const size_t nv = m.vert_count(), nf = std::min(m.face_count(), fsel.size());
  s.off.assign(nv + 1, 0);
  auto each_corner = [&](auto &&fn) {
    for (size_t f = 0; f < nf; f++) {
      if (!fsel[f]) continue;
      for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++)
        if (m.corner_verts[c] < nv) fn((uint32_t)f, m.corner_verts[c]);
    }
  };
  each_corner([&](uint32_t, uint32_t v) { s.off[v + 1]++; });
  for (size_t v = 0; v < nv; v++) s.off[v + 1] += s.off[v];
  s.faces.resize(s.off[nv]);
  std::vector<uint32_t> fill(s.off.begin(), s.off.end() - 1);
  each_corner([&](uint32_t f, uint32_t v) { s.faces[fill[v]++] = f; });
  return s;
}

/* Whether face g has the edge (a, b), either way round. */
bool face_has_edge(const Mesh &m, uint32_t g, uint32_t a, uint32_t b) {
  const uint32_t *v = m.face_verts(g), n = m.face_size(g);
  for (uint32_t i = 0; i < n; i++)
    if (v[i] == a && (v[(i + 1) % n] == b || v[(i + n - 1) % n] == b)) return true;
  return false;
}

std::vector<Region> face_regions(const Mesh &m, const std::vector<uint8_t> &fsel) {
  const size_t nf = m.face_count();
  std::vector<uint32_t> parent(nf);
  for (size_t i = 0; i < nf; i++) parent[i] = (uint32_t)i;
  std::function<uint32_t(uint32_t)> find = [&](uint32_t x) { return parent[x] == x ? x : parent[x] = find(parent[x]); };
  /* Selected faces sharing an edge join, in the order EdgeFaces listed them (task 0185: through the selected faces'
   * own corners, not a table of the whole mesh). The same regions, numbered the same - except that EdgeFaces looked at
   * an edge's first six faces only, so a seventh selected face on a non-manifold edge is now joined across it. */
  const SelectedAt at = selected_faces_at_vertices(m, fsel);
  auto join_across_edges = [&](uint32_t f) {
    const uint32_t *v = m.face_verts(f), n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++)
      for (uint32_t k = at.off[v[i]]; k < at.off[v[i] + 1]; k++) {
        const uint32_t g = at.faces[k];
        if (g != f && (k == at.off[v[i]] || at.faces[k - 1] != g) && face_has_edge(m, g, v[i], v[(i + 1) % n])) parent[find(f)] = find(g);
      }
  };
  for (size_t f = 0; f < nf; f++)
    if (f < fsel.size() && fsel[f]) join_across_edges((uint32_t)f);
  std::map<uint32_t, Region> by_root;
  for (size_t f = 0; f < nf; f++)
    if (f < fsel.size() && fsel[f]) by_root[find((uint32_t)f)].faces.push_back((uint32_t)f);
  std::vector<Region> out;
  for (auto &[root, r] : by_root) {
    /* Directed boundary edges: edges whose reverse isn't in the region. */
    std::unordered_set<uint64_t> directed;
    auto dkey = [](uint32_t a, uint32_t b) { return ((uint64_t)a << 32) | b; };
    for (uint32_t f : r.faces) {
      const uint32_t *v = m.face_verts(f);
      uint32_t n = m.face_size(f);
      for (uint32_t i = 0; i < n; i++) directed.insert(dkey(v[i], v[(i + 1) % n]));
    }
    std::unordered_map<uint32_t, uint32_t> next;
    bool pinched = false;
    Vec3 nsum(0.0f), csum(0.0f);
    float asum = 0;
    for (uint32_t f : r.faces) {
      const uint32_t *v = m.face_verts(f);
      uint32_t n = m.face_size(f);
      Vec3 fn = loop_newell(m, face_loop(m, f));
      nsum += fn;
      float a = length(fn);
      csum += m.face_center(f) * a;
      asum += a;
      for (uint32_t i = 0; i < n; i++) {
        uint32_t a0 = v[i], b0 = v[(i + 1) % n];
        if (directed.count(dkey(b0, a0))) continue;
        if (next.count(a0)) pinched = true;
        next[a0] = b0;
      }
    }
    r.normal = length_sq(nsum) > 1e-20f ? normalize(nsum) : Vec3(0, 1, 0);
    r.center = asum > 0 ? csum / asum : m.face_center(r.faces[0]);
    if (!pinched) {
      for (std::vector<uint32_t> &loop : closed_loops(next)) r.loops.push_back(std::move(loop));
    }
    out.push_back(std::move(r));
  }
  return out;
}

}  // namespace

/* Inserts vertices on edges, in every face that uses the edge (so neighbours
 * stay watertight). splits[edge_key] = (t from the lower vertex index, vertex). */

void apply_edge_splits(Mesh &m, EdgeSplits &splits) {
  if (splits.empty()) return;
  for (auto &[k, list] : splits) std::sort(list.begin(), list.end());
  FaceBuilder fb(m);
  std::vector<uint32_t> v;
  std::vector<Vec2> t;
  for (size_t f = 0; f < m.face_count(); f++) {
    v.clear();
    t.clear();
    const uint32_t b = m.face_offsets[f], n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++) {
      uint32_t a = m.corner_verts[b + i], c = m.corner_verts[b + (i + 1) % n];
      v.push_back(a);
      if (fb.has_uv) t.push_back(m.uvs[b + i]);
      auto it = splits.find(Mesh::edge_key(a, c));
      if (it == splits.end()) continue;
      const auto &list = it->second;
      const bool forward = a < c;
      for (size_t k = 0; k < list.size(); k++) {
        const auto &s = forward ? list[k] : list[list.size() - 1 - k];
        v.push_back(s.second);
        if (fb.has_uv) {
          float lt = forward ? s.first : 1.0f - s.first;
          t.push_back(m.uvs[b + i] + (m.uvs[b + (i + 1) % n] - m.uvs[b + i]) * lt);
        }
      }
    }
    fb.add(v.data(), v.size(), fb.has_uv ? t.data() : nullptr, m.material_of(f), m.smooth_of(f), f);
  }
  fb.commit(m);
}

namespace {

/* Adds `extra` vertices to a closed loop by splitting its longest edges, and
 * returns the loop with them in order. */
std::vector<uint32_t> densify_loop(Mesh &m, const std::vector<uint32_t> &loop, size_t extra) {
  const size_t n = loop.size();
  std::vector<float> len(n);
  for (size_t i = 0; i < n; i++) len[i] = length(m.positions[loop[(i + 1) % n]] - m.positions[loop[i]]);
  std::vector<int> cuts(n, 0);
  for (size_t e = 0; e < extra; e++) {
    size_t best = 0;
    for (size_t i = 1; i < n; i++)
      if (len[i] / (cuts[i] + 1) > len[best] / (cuts[best] + 1)) best = i;
    cuts[best]++;
  }
  EdgeSplits splits;
  std::vector<uint32_t> out;
  for (size_t i = 0; i < n; i++) {
    uint32_t a = loop[i], c = loop[(i + 1) % n];
    out.push_back(a);
    for (int k = 1; k <= cuts[i]; k++) {
      float t = k / (float)(cuts[i] + 1);
      uint32_t nv = m.add_vert(lerp(m.positions[a], m.positions[c], t));
      out.push_back(nv);
      splits[Mesh::edge_key(a, c)].push_back({a < c ? t : 1.0f - t, nv});
    }
  }
  apply_edge_splits(m, splits);
  return out;
}

/* Rotation taking unit vector a onto unit vector b. */
Mat4 rotation_between(Vec3 a, Vec3 b) {
  float c = clampf(dot(a, b), -1.0f, 1.0f);
  Vec3 axis = cross(a, b);
  if (length_sq(axis) < 1e-12f) {
    if (c > 0) return Mat4::identity();
    axis = std::fabs(a.x) < 0.9f ? cross(a, Vec3(1, 0, 0)) : cross(a, Vec3(0, 1, 0));
  }
  return Mat4::rotate(Quat::axis_angle(normalize(axis), std::acos(c)));
}

/* Faces between an outer loop and an inner loop lying inside it (a polygon
 * with a hole), on a surface with normal n. Walks both loops by angle around
 * the inner loop's centre and zips them together: quads where the two loops
 * advance in step, triangles where one has more vertices. */
namespace {
/* Area (along n) of a loop of mesh vertices; positive when it winds around n. */
float loop_area_along(const Mesh &m, const std::vector<uint32_t> &loop, Vec3 n) {
  Vec3 s(0.0f);
  for (size_t k = 0; k < loop.size(); k++) s += cross(m.positions[loop[k]], m.positions[loop[(k + 1) % loop.size()]]);
  return 0.5f * dot(s, n);
}

/* Faces fill the ring exactly: each one faces along n, none folds over another
 * (their areas add up to the ring's), and none crosses itself. */
bool ring_faces_ok(const Mesh &m, const std::vector<std::vector<uint32_t>> &faces, Vec3 n, float ring_area) {
  const Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), w = cross(n, u);
  float sum = 0.0f;
  for (const auto &f : faces) {
    if (f.size() < 3) return false;
    const float a = loop_area_along(m, f, n);
    if (a <= 0.0f) return false;
    sum += a;
    /* Simple: no two non-adjacent sides cross. */
    const size_t k = f.size();
    std::vector<Vec2> p(k);
    for (size_t i = 0; i < k; i++) p[i] = Vec2(dot(m.positions[f[i]], u), dot(m.positions[f[i]], w));
    auto cross2 = [](Vec2 a2, Vec2 b2, Vec2 c2) { return (b2.x - a2.x) * (c2.y - a2.y) - (b2.y - a2.y) * (c2.x - a2.x); };
    for (size_t i = 0; i < k; i++)
      for (size_t j = i + 2; j < k; j++) {
        if (i == 0 && j == k - 1) continue;
        const Vec2 a1 = p[i], a2 = p[(i + 1) % k], b1 = p[j], b2 = p[(j + 1) % k];
        const float d1 = cross2(a1, a2, b1), d2 = cross2(a1, a2, b2), d3 = cross2(b1, b2, a1), d4 = cross2(b1, b2, a2);
        if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) return false;
      }
  }
  return std::fabs(sum - ring_area) <= 1e-4f * std::max(1e-6f, ring_area) + 1e-9f;
}

/* The ring as two faces joined by two bridges from the outer loop to the inner
 * one (both counter-clockwise about n): works for any shape of hole, where
 * zipping by angle can fold over (an arch seen from a far corner). */
bool bridged_ring(const Mesh &m, const std::vector<uint32_t> &O, const std::vector<uint32_t> &I, Vec3 n, float ring_area,
                  std::vector<std::vector<uint32_t>> &out) {
  const Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), w = cross(n, u);
  auto P = [&](uint32_t v) { return Vec2(dot(m.positions[v], u), dot(m.positions[v], w)); };
  const size_t no = O.size(), ni = I.size();
  auto cross2 = [](Vec2 a2, Vec2 b2, Vec2 c2) { return (b2.x - a2.x) * (c2.y - a2.y) - (b2.y - a2.y) * (c2.x - a2.x); };
  auto proper = [&](Vec2 a1, Vec2 a2, Vec2 b1, Vec2 b2) {
    const float d1 = cross2(a1, a2, b1), d2 = cross2(a1, a2, b2), d3 = cross2(b1, b2, a1), d4 = cross2(b1, b2, a2);
    return ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0));
  };
  /* A bridge o-i is usable when it crosses no side of either loop. */
  auto visible = [&](size_t oi, size_t ii) {
    const Vec2 a = P(O[oi]), b = P(I[ii]);
    for (size_t k = 0; k < no; k++)
      if (proper(a, b, P(O[k]), P(O[(k + 1) % no]))) return false;
    for (size_t k = 0; k < ni; k++)
      if (proper(a, b, P(I[k]), P(I[(k + 1) % ni]))) return false;
    return true;
  };
  /* Indices 0..n-1 by key, each key worked out once - so every comparison sees the same value - a NaN key last and equal keys
   * in index order: a strict ordering whatever the positions hold. (Round 549: the lengths were worked out again at every
   * comparison, in two inlined copies the compiler may round apart, and a NaN compares false both ways; either made
   * std::sort's ordering inconsistent - undefined behaviour, which GCC 15's library turned into a read before the array.) */
  auto order_by = [](size_t n, auto key) {
    std::vector<std::pair<float, size_t>> keyed(n);
    for (size_t k = 0; k < n; k++) {
      const float v = key(k);
      keyed[k] = {std::isnan(v) ? std::numeric_limits<float>::infinity() : v, k};
    }
    std::sort(keyed.begin(), keyed.end());
    std::vector<size_t> out(n);
    for (size_t k = 0; k < n; k++) out[k] = keyed[k].second;
    return out;
  };
  /* Inner vertices in order of how far out they lie along u (both extremes first). */
  const std::vector<size_t> order = order_by(ni, [&](size_t i) { return P(I[i]).x; });
  std::vector<size_t> tries;
  for (size_t k = 0; k < ni; k++) tries.push_back(k % 2 ? order[ni - 1 - k / 2] : order[k / 2]);
  auto nearest_visible = [&](size_t ii, size_t avoid) {
    const Vec2 at = P(I[ii]);
    const std::vector<size_t> os = order_by(no, [&](size_t k) { return length(P(O[k]) - at); });
    for (size_t o : os)
      if (o != avoid && visible(o, ii)) return o;
    return SIZE_MAX;
  };
  for (size_t t1 = 0; t1 < tries.size() && t1 < 24; t1++) {
    const size_t ia = tries[t1];
    const size_t oa = nearest_visible(ia, SIZE_MAX);
    if (oa == SIZE_MAX) continue;
    for (size_t t2 = 0; t2 < tries.size() && t2 < 48; t2++) {
      const size_t ib = tries[tries.size() - 1 - t2];
      if (ib == ia) continue;
      const size_t ob = nearest_visible(ib, oa);
      if (ob == SIZE_MAX || proper(P(O[oa]), P(I[ia]), P(O[ob]), P(I[ib]))) continue;
      /* Face A: outer oa -> ob, then the inner loop backwards ib -> ia; face B the rest. */
      std::vector<uint32_t> A, B;
      for (size_t k = oa;; k = (k + 1) % no) {
        A.push_back(O[k]);
        if (k == ob) break;
      }
      for (size_t k = ib;; k = (k + ni - 1) % ni) {
        A.push_back(I[k]);
        if (k == ia) break;
      }
      for (size_t k = ob;; k = (k + 1) % no) {
        B.push_back(O[k]);
        if (k == oa) break;
      }
      for (size_t k = ia;; k = (k + ni - 1) % ni) {
        B.push_back(I[k]);
        if (k == ib) break;
      }
      std::vector<std::vector<uint32_t>> faces = {A, B};
      if (ring_faces_ok(m, faces, n, ring_area)) {
        out = std::move(faces);
        return true;
      }
    }
  }
  return false;
}
}  // namespace

/* Faces between an outer loop and an inner loop lying inside it (a polygon
 * with a hole), on a surface with normal n. Walks both loops by angle around
 * the inner loop's centre and zips them together: quads where the two loops
 * advance in step, triangles where one has more vertices. When that folds
 * over (an inner shape whose sides face away from the outer corners, like an
 * arch), the ring is made of two faces joined by bridges instead. */
void annulus(Mesh &m, std::vector<uint32_t> outer, std::vector<uint32_t> inner, Vec3 n, int mat, std::vector<uint32_t> &made, const std::vector<uint32_t> &hosts) {
  if (dot(loop_newell(m, outer), n) < 0) std::reverse(outer.begin(), outer.end());
  if (dot(loop_newell(m, inner), n) < 0) std::reverse(inner.begin(), inner.end());
  const float ring_area = loop_area_along(m, outer, normalize(n)) - loop_area_along(m, inner, normalize(n));
  const std::vector<uint32_t> O = outer, I = inner;
  const Vec3 c = loop_center(m, inner);
  Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), w = cross(n, u);
  auto ang = [&](uint32_t v) {
    Vec3 d = m.positions[v] - c;
    return std::atan2(dot(d, w), dot(d, u));
  };
  const size_t no = outer.size(), ni = inner.size();
  const float a0 = ang(outer[0]);
  size_t j0 = 0;
  float bestd = 1e9f;
  for (size_t j = 0; j < ni; j++) {
    float d = std::fabs(std::remainder(ang(inner[j]) - a0, 2.0f * kPi));
    if (d < bestd) { bestd = d; j0 = j; }
  }
  std::rotate(inner.begin(), inner.begin() + j0, inner.end());
  auto unwrap = [&](const std::vector<uint32_t> &loop, float start) {
    std::vector<float> a(loop.size() + 1);
    float prev = start + std::remainder(ang(loop[0]) - start, 2.0f * kPi);
    a[0] = prev;
    for (size_t k = 1; k < loop.size(); k++) {
      float x = ang(loop[k]);
      while (x <= prev) x += 2.0f * kPi;
      while (x > prev + 2.0f * kPi) x -= 2.0f * kPi;
      a[k] = prev = x;
    }
    a[loop.size()] = a[0] + 2.0f * kPi;
    return a;
  };
  std::vector<float> ao = unwrap(outer, a0), ai = unwrap(inner, a0);
  std::vector<std::vector<uint32_t>> faces;
  size_t i = 0, j = 0;
  bool pending = false;  // an outer-step triangle waiting to become a quad
  uint32_t pend[3] = {};
  auto emit = [&](std::initializer_list<uint32_t> f) { faces.emplace_back(f.begin(), f.end()); };
  auto flush = [&] {
    if (pending) emit({pend[0], pend[1], pend[2]});
    pending = false;
  };
  while (i < no || j < ni) {
    /* Equal angles (an inner shape lined up with the outer one) count as the outer
     * step first, so float noise can't turn a clean quad into two triangles. */
    bool step_outer = j >= ni || (i < no && ao[i + 1] <= ai[j + 1] + 1e-4f);
    uint32_t oi = outer[i % no], oi1 = outer[(i + 1) % no], ij = inner[j % ni], ij1 = inner[(j + 1) % ni];
    if (step_outer) {
      flush();
      pend[0] = oi; pend[1] = oi1; pend[2] = ij;
      pending = true;
      i++;
    }
    else {
      if (pending && pend[1] == oi && pend[2] == ij) {
        emit({pend[0], pend[1], ij1, ij});  // outer step + inner step = quad
        pending = false;
      }
      else {
        flush();
        emit({oi, ij1, ij});
      }
      j++;
    }
  }
  flush();
  if (!ring_faces_ok(m, faces, normalize(n), ring_area)) {
    std::vector<std::vector<uint32_t>> bridged;
    if (bridged_ring(m, O, I, normalize(n), ring_area, bridged)) faces = std::move(bridged);
  }
  const auto layers = valid_corner_layers(m);
  for (const auto &f : faces) {
    m.add_face(f.data(), f.size(), nullptr, mat);
    append_colors_on_surface(m, layers, hosts, f);
    made.push_back((uint32_t)m.face_count() - 1);
  }
}

/* Even point-in-polygon test in the plane with normal n. */
bool inside_loop(const Mesh &m, const std::vector<uint32_t> &loop, Vec3 p, Vec3 n, float eps) {
  Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), w = cross(n, u);
  auto to2 = [&](Vec3 q) { return Vec2(dot(q, u), dot(q, w)); };
  Vec2 pp = to2(p);
  bool in = false;
  for (size_t i = 0, k = loop.size() - 1; i < loop.size(); k = i++) {
    Vec2 a = to2(m.positions[loop[i]]), b = to2(m.positions[loop[k]]);
    /* On an edge counts as inside. */
    Vec2 e = b - a;
    float l2 = dot(e, e);
    float t = l2 > 0 ? clampf(dot(pp - a, e) / l2, 0.0f, 1.0f) : 0.0f;
    if (length(pp - (a + e * t)) <= eps) return true;
    if ((a.y > pp.y) != (b.y > pp.y) && pp.x < (b.x - a.x) * (pp.y - a.y) / (b.y - a.y) + a.x) in = !in;
  }
  return in;
}

void drop_faces(Mesh &m, const std::vector<uint8_t> &drop) {
  FaceBuilder fb(m);
  for (size_t f = 0; f < m.face_count(); f++)
    if (f >= drop.size() || !drop[f]) fb.add(m.face_verts(f), m.face_size(f), fb.has_uv ? &m.uvs[m.face_offsets[f]] : nullptr, m.material_of(f), m.smooth_of(f), f);
  fb.commit(m);
}

/* Drops faces, then marks the given faces (indices before dropping) in the result. */
std::vector<uint8_t> drop_and_select(Mesh &m, const std::vector<uint8_t> &drop, const std::vector<uint32_t> &select) {
  std::vector<uint32_t> remap(m.face_count(), UINT32_MAX);
  uint32_t k = 0;
  for (size_t f = 0; f < m.face_count(); f++)
    if (f >= drop.size() || !drop[f]) remap[f] = k++;
  drop_faces(m, drop);
  std::vector<uint8_t> sel(m.face_count(), 0);
  for (uint32_t f : select)
    if (f < remap.size() && remap[f] != UINT32_MAX) sel[remap[f]] = 1;
  return sel;
}

float mesh_scale(const Mesh &m) { return std::max(1e-3f, length(m.bounds().extent())); }

std::vector<std::pair<uint32_t, uint32_t>> selected_edges(const Mesh &m, const std::vector<uint8_t> &vsel) {
  std::vector<std::pair<uint32_t, uint32_t>> out;
  for (auto &e : m.edge_cache())
    if (edge_selected(e.first, e.second, vsel)) out.push_back(e);
  return out;
}

}  // namespace

/* ===================================================================== */
/* Rings around a moved face                                              */
/* ===================================================================== */

/* A shape drawn on a face sits in a ring of faces joining it to the face's outline. Turning
 * (or moving, or scaling) the shape drags the ring's inner corners round while the outer ones
 * stay, so the ring's faces twist over each other. Each flat ring that moved vertices fold is
 * zipped again between its two outlines (annulus: by angle, else two faces with bridges). */
size_t repair_rings(Mesh &m, const std::vector<uint8_t> &moved, std::vector<uint8_t> *dropped) {
  const size_t nf = m.face_count();
  if (dropped) dropped->assign(nf, 0);
  auto is_moved = [&](uint32_t v) { return v < moved.size() && moved[v] != 0; };
  std::vector<uint8_t> cand(nf, 0);
  bool any = false;
  for (size_t f = 0; f < nf; f++) {
    uint32_t k = 0;
    const uint32_t n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++) k += is_moved(m.face_verts(f)[i]);
    if (k > 0 && k < n) cand[f] = 1, any = true;
  }
  if (!any) return 0;
  const float eps = 1e-4f * mesh_scale(m);
  /* Only faces near the ring are looked at (this runs on every frame of a drag). */
  std::vector<uint8_t> touched(m.vert_count(), 0);
  for (size_t f = 0; f < nf; f++)
    if (cand[f])
      for (uint32_t i = 0; i < m.face_size(f); i++) touched[m.face_verts(f)[i]] = 1;
  std::vector<uint8_t> near(nf, 0);
  for (size_t f = 0; f < nf; f++)
    for (uint32_t i = 0; i < m.face_size(f) && !near[f]; i++) near[f] = touched[m.face_verts(f)[i]] != 0;
  /* The faces on edge a-b, in face order, each once per time the edge is one of its sides - near the ring only, or
   * any. From the mesh's per-vertex face lists, kept while the topology holds (task 0087: an edge -> faces map of
   * the whole mesh was built here on every frame of a drag). */
  const Mesh::VertexFaces &vf = m.vertex_faces();
  auto faces_at = [&](uint32_t a, uint32_t b, bool near_only) {
    std::vector<uint32_t> out;
    if ((size_t)a + 1 >= vf.offsets.size() || (size_t)b + 1 >= vf.offsets.size()) return out;
    const uint32_t s = vf.offsets[b + 1] - vf.offsets[b] < vf.offsets[a + 1] - vf.offsets[a] ? b : a;  // (the shorter list)
    for (uint32_t k = vf.offsets[s]; k < vf.offsets[s + 1]; k++) {
      const uint32_t f = vf.faces[k];
      if (k > vf.offsets[s] && vf.faces[k - 1] == f) continue;  // (a face with the vertex twice: looked at once)
      if (near_only && !near[f]) continue;
      const uint32_t n = m.face_size(f), *v = m.face_verts(f);
      for (uint32_t i = 0; i < n; i++)
        if (Mesh::edge_key(v[i], v[(i + 1) % n]) == Mesh::edge_key(a, b)) out.push_back(f);
    }
    return out;
  };
  auto loop_of = [&](size_t f) { return std::vector<uint32_t>(m.face_verts(f), m.face_verts(f) + m.face_size(f)); };
  std::vector<uint8_t> seen(nf, 0), drop(nf, 0);
  struct Patch {
    std::vector<uint32_t> outer, inner;
    Vec3 n;
    int mat;
    bool smooth;
    std::vector<uint32_t> faces;
  };
  std::vector<Patch> patches;
  for (size_t seed = 0; seed < nf; seed++) {
    if (!cand[seed] || seen[seed]) continue;
    const Vec3 sn = loop_newell(m, loop_of(seed));
    if (length(sn) < 1e-10f) continue;  // folded flat: another face of the ring seeds it
    const Vec3 pn = normalize(sn), p0 = loop_center(m, loop_of(seed));
    /* "In the plane": within 15% of the seed's size, since a shape drawn on a
     * curved (non-planar) quad leaves a ring that is only nearly flat. */
    float diameter = 0.0f;
    for (uint32_t i = 0; i < m.face_size(seed); i++)
      for (uint32_t j = i + 1; j < m.face_size(seed); j++)
        diameter = std::max(diameter, length(m.positions[m.face_verts(seed)[i]] - m.positions[m.face_verts(seed)[j]]));
    const float tol = std::max(eps, 0.15f * diameter);
    auto flat = [&](size_t f) {
      for (uint32_t i = 0; i < m.face_size(f); i++)
        if (std::fabs(dot(m.positions[m.face_verts(f)[i]] - p0, pn)) > tol) return false;
      return true;
    };
    /* The ring: candidate faces in the seed's plane, joined by edges. */
    std::vector<uint32_t> region = {(uint32_t)seed}, stack = {(uint32_t)seed};
    seen[seed] = 1;
    while (!stack.empty()) {
      const uint32_t f = stack.back();
      stack.pop_back();
      const uint32_t n = m.face_size(f);
      for (uint32_t i = 0; i < n; i++)
        for (uint32_t g : faces_at(m.face_verts(f)[i], m.face_verts(f)[(i + 1) % n], true))
          if (cand[g] && !seen[g] && flat(g)) {
            seen[g] = 1;
            region.push_back(g);
            stack.push_back(g);
          }
    }
    /* Its outline must be two loops, the moved shape's inside the other. When the shape was
     * turned or moved past the faces the ring is made of (a rectangle drawn across a grid's
     * cells, turned), the flat faces around it join the ring, a band at a time. */
    std::unordered_set<uint32_t> in_region(region.begin(), region.end());
    std::vector<uint32_t> outer, inner;
    Vec3 n = pn;
    bool usable = false;
    for (int grow = 0; grow <= 8 && !usable; grow++) {
      if (grow > 0) {
        std::vector<uint32_t> add;
        for (uint32_t f : region)
          for (uint32_t i = 0; i < m.face_size(f); i++)
            for (uint32_t g : faces_at(m.face_verts(f)[i], m.face_verts(f)[(i + 1) % m.face_size(f)], false)) {
              if (in_region.count(g) || !flat(g)) continue;
              bool all_moved = true;
              for (uint32_t k = 0; k < m.face_size(g); k++) all_moved = all_moved && is_moved(m.face_verts(g)[k]);
              if (all_moved) continue;  // the moved shape itself
              in_region.insert(g);
              add.push_back(g);
            }
        if (add.empty() || region.size() + add.size() > 4096) break;
        for (uint32_t g : add) {
          region.push_back(g);
          seen[g] = 1;
        }
      }
      std::unordered_map<uint64_t, int> uses;
      for (uint32_t f : region) {
        const uint32_t fn = m.face_size(f);
        for (uint32_t i = 0; i < fn; i++) uses[Mesh::edge_key(m.face_verts(f)[i], m.face_verts(f)[(i + 1) % fn])]++;
      }
      std::unordered_map<uint32_t, std::vector<uint32_t>> nb;
      for (auto &[k, c] : uses)
        if (c == 1) {
          const uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xFFFFFFFF);
          nb[a].push_back(b);
          nb[b].push_back(a);
        }
      bool simple = !nb.empty();
      for (auto &kv : nb) simple = simple && kv.second.size() == 2;
      if (!simple) {
        if (std::getenv("BL_RING_DEBUG")) std::printf("ring: %zu faces, outline not simple\n", region.size());
        continue;
      }
      std::vector<std::vector<uint32_t>> loops;
      std::unordered_set<uint32_t> walked;
      for (auto &kv : nb) {
        if (walked.count(kv.first)) continue;
        std::vector<uint32_t> loop;
        for (uint32_t prev = UINT32_MAX, cur = kv.first;;) {
          loop.push_back(cur);
          walked.insert(cur);
          const auto &ns = nb[cur];
          const uint32_t next = ns[0] != prev ? ns[0] : ns[1];
          prev = cur;
          cur = next;
          if (cur == kv.first || walked.count(cur)) break;
        }
        loops.push_back(std::move(loop));
      }
      if (loops.size() != 2 || loops[0].size() < 3 || loops[1].size() < 3) {
        if (std::getenv("BL_RING_DEBUG")) std::printf("ring: %zu faces, %zu loops\n", region.size(), loops.size());
        continue;
      }
      /* Which way it faces: a face beside it in the same plane that did not fold (the moved
       * shape itself, or the face around the ring), else the ring's own larger share. */
      float vote = 0.0f;
      bool from_neighbour = false;
      for (const auto &loop : loops)
        for (size_t i = 0; i < loop.size() && !from_neighbour; i++)
          for (uint32_t g : faces_at(loop[i], loop[(i + 1) % loop.size()], true))
            if (!cand[g] && !in_region.count(g) && flat(g)) {
              const Vec3 gn = loop_newell(m, loop_of(g));
              if (length(gn) > 1e-10f) {
                vote = dot(gn, pn);
                from_neighbour = true;
                break;
              }
            }
      if (!from_neighbour)
        for (uint32_t f : region) vote += dot(loop_newell(m, loop_of(f)), pn);
      n = vote < 0 ? -pn : pn;
      outer = loops[0];
      inner = loops[1];
      if (std::fabs(loop_area_along(m, outer, n)) < std::fabs(loop_area_along(m, inner, n))) std::swap(outer, inner);
      bool inside = true;
      for (uint32_t v : inner) inside = inside && inside_loop(m, outer, m.positions[v], n, eps);
      /* ...and nothing of the old ring may poke out past the new outline either. */
      if (!inside) {
        if (std::getenv("BL_RING_DEBUG")) std::printf("ring: %zu faces, the inner loop left the outer\n", region.size());
        continue;
      }
      usable = true;
    }
    if (!usable) continue;
    const float ring_area = std::fabs(loop_area_along(m, outer, n)) - std::fabs(loop_area_along(m, inner, n));
    std::vector<std::vector<uint32_t>> faces;
    for (uint32_t f : region) {
      std::vector<uint32_t> l = loop_of(f);
      faces.push_back(l);
    }
    if (ring_faces_ok(m, faces, n, ring_area)) {  // still fine
      if (std::getenv("BL_RING_DEBUG")) std::printf("ring: %zu faces still fine\n", region.size());
      continue;
    }
    if (std::getenv("BL_RING_DEBUG")) std::printf("ring: rebuilding %zu faces (outer %zu, inner %zu)\n", region.size(), outer.size(), inner.size());
    patches.push_back({outer, inner, n, m.material_of(region[0]), m.smooth_of(region[0]), region});
  }
  if (patches.empty()) return 0;
  /* Corner UVs carried by vertex (the ring is flat; its corners keep where they were mapped). */
  std::unordered_map<uint32_t, Vec2> uv_of;
  const bool uvs = m.has_uvs();
  size_t rebuilt = 0;
  const auto patch_layers = valid_corner_layers(m);
  for (Patch &p : patches) {
    if (uvs)
      for (uint32_t f : p.faces)
        for (uint32_t i = 0; i < m.face_size(f); i++) uv_of.emplace(m.face_verts(f)[i], m.uvs[m.face_offsets[f] + i]);
    const size_t f0 = m.face_count();
    const size_t c0 = m.corner_count();
    std::vector<uint32_t> made;
    annulus(m, p.outer, p.inner, p.n, p.mat, made, p.faces);
    const float ring_area = std::fabs(loop_area_along(m, p.outer, p.n)) - std::fabs(loop_area_along(m, p.inner, p.n));
    std::vector<std::vector<uint32_t>> nfaces;
    for (uint32_t f : made) nfaces.push_back(loop_of(f));
    if (!ring_faces_ok(m, nfaces, normalize(p.n), ring_area)) {
      /* Could not be zipped cleanly either: leave the ring as it was. */
      if (std::getenv("BL_RING_DEBUG")) std::printf("ring: outer %zu / inner %zu corners could not be zipped\n", p.outer.size(), p.inner.size());
      for (size_t i : patch_layers) {
        m.color_attributes[i].rgba.resize(c0);
        m.color_attributes[i].corners.resize(c0);
      }
      m.face_offsets.resize(f0 + 1);
      m.corner_verts.resize(c0);
      if (m.uvs.size() > c0) m.uvs.resize(c0);
      if (m.face_material.size() > f0) m.face_material.resize(f0);
      if (m.face_smooth.size() > f0) m.face_smooth.resize(f0);
      continue;
    }
    for (uint32_t f : made) {
      if (uvs && m.uvs.size() == m.corner_count())
        for (uint32_t i = 0; i < m.face_size(f); i++) {
          auto it = uv_of.find(m.face_verts(f)[i]);
          if (it != uv_of.end()) m.uvs[m.face_offsets[f] + i] = it->second;
        }
      if (!m.face_smooth.empty() || p.smooth != m.smooth) m.set_face_smooth(f, p.smooth);
    }
    for (uint32_t f : p.faces) drop[f] = 1;
    rebuilt++;
  }
  if (!rebuilt) return 0;
  if (dropped) {
    *dropped = drop;
    dropped->resize(m.face_count(), 0);
  }
  drop.resize(m.face_count(), 0);
  drop_faces(m, drop);
  m.touch();
  return rebuilt;
}

/* ===================================================================== */
/* Bevel                                                                  */
/* ===================================================================== */

bool bevel_edges(Mesh &m, std::vector<uint8_t> &vert_sel, std::vector<uint8_t> &face_sel, float width, int segments, std::string *err,
                 bool clamp_overlap, float profile) {
  segments = std::max(1, std::min(64, segments));
  const bool curved = segments > 1;
  EdgeFaces ef(m);
  std::unordered_set<uint64_t> bev;
  std::vector<uint8_t> at_vert(m.vert_count(), 0);
  for (auto &e : selected_edges(m, vert_sel)) {
    FaceList fs = ef.at(e.first, e.second);
    if (fs.size() != 2 || fs[0] == fs[1]) continue;  // only edges between two faces get a bevel face
    bev.insert(Mesh::edge_key(e.first, e.second));
    at_vert[e.first] = at_vert[e.second] = 1;
  }
  if (bev.empty()) {
    if (err) *err = "Select edges between two faces (edge mode, press 2)";
    return false;
  }
  width = std::max(width, 1e-6f);
  auto is_bev = [&](uint32_t a, uint32_t b) { return bev.count(Mesh::edge_key(a, b)) > 0; };
  /* Clamp Overlap (Blender's default): the whole bevel narrows evenly to the
   * widest it can be without two new vertices passing each other on an edge -
   * half an edge whose both ends slide, nearly all of one where only one does.
   * Off: the exact width, which can fold over on short edges. */
  if (clamp_overlap) {
    float limit = width;
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
      for (uint32_t i = 0; i < n; i++) {
        const uint32_t v = fv[i], o = fv[(i + 1) % n];
        if (!at_vert[v] && !at_vert[o]) continue;
        const float len = length(m.positions[o] - m.positions[v]);
        /* Along a beveled edge only corners where two bevels meet slide, from both ends. */
        limit = std::min(limit, len * (is_bev(v, o) || (at_vert[v] && at_vert[o]) ? 0.49f : 0.98f));
      }
    }
    width = std::max(limit, 1e-6f);
  }
  /* A new vertex `s` along edge (v, o) from v. Every face that shares that
   * edge end asks for the same one, so the result stays connected. */
  std::unordered_map<uint64_t, uint32_t> slides;
  std::unordered_map<uint32_t, uint32_t> origin;  // new vertex -> beveled vertex it came from
  auto dist_along = [&](uint32_t v, uint32_t o) {
    const float len = length(m.positions[o] - m.positions[v]);
    return clamp_overlap ? width : std::min(width, 0.999f * len);  // clamped: already within every edge
  };
  auto slide = [&](uint32_t v, uint32_t o) {
    uint64_t k = ((uint64_t)v << 32) | o;
    auto it = slides.find(k);
    if (it != slides.end()) return it->second;
    Vec3 d = m.positions[o] - m.positions[v];
    float l = length(d);
    uint32_t nv = m.add_vert(m.positions[v] + (l > 0 ? d / l : Vec3(0.0f)) * dist_along(v, o));
    origin[nv] = v;
    return slides[k] = nv;
  };
  /* near[(face, v, other)] = the face's new vertex at v next to beveled edge (v, other). */
  std::map<std::tuple<uint32_t, uint32_t, uint32_t>, uint32_t> near;
  const size_t nf0 = m.face_count();
  std::vector<std::vector<uint32_t>> new_faces(nf0);
  /* Task 0208: only the faces at a beveled vertex change; the rest are copied as they are (each of a 50k-face mesh's
   * faces was walked, expanded and rebuilt corner by corner to change a few). */
  std::vector<uint8_t> touched(nf0, 0);
  for (size_t f = 0; f < nf0; f++) {
    const uint32_t *fvp = m.face_verts(f);
    for (uint32_t i = 0; i < m.face_size(f) && !touched[f]; i++) touched[f] = at_vert[fvp[i]];
    if (!touched[f]) continue;
    std::vector<uint32_t> fv = face_loop(m, f);
    const size_t n = fv.size();
    auto &out = new_faces[f];
    for (size_t i = 0; i < n; i++) {
      uint32_t v = fv[i], P = fv[(i + n - 1) % n], N = fv[(i + 1) % n];
      if (!at_vert[v]) { out.push_back(v); continue; }
      bool bP = is_bev(P, v), bN = is_bev(v, N);
      if (!bP && !bN) {
        out.push_back(slide(v, P));
        out.push_back(slide(v, N));
      }
      else if (bN && !bP) {
        uint32_t s = slide(v, P);
        out.push_back(s);
        near[{(uint32_t)f, v, N}] = s;
      }
      else if (bP && !bN) {
        uint32_t s = slide(v, N);
        out.push_back(s);
        near[{(uint32_t)f, v, P}] = s;
      }
      else {
        /* Both edges beveled: a corner inside the face. */
        Vec3 p = m.positions[v], dp = m.positions[P] - p, dn = m.positions[N] - p;
        Vec3 q = p + normalize(dp) * dist_along(v, P) + normalize(dn) * dist_along(v, N);
        uint32_t s = m.add_vert(q);
        origin[s] = v;
        out.push_back(s);
        near[{(uint32_t)f, v, P}] = s;
        near[{(uint32_t)f, v, N}] = s;
      }
    }
  }
  /* Bevel strips: one per beveled edge, `segments` faces across, following Blender's
   * superellipse profile between the two slid points a and b: in the frame from the point
   * opposite the corner (o = a + b - corner), x^r + y^r = 1 with r from the Profile - 2 at
   * 0.5 (round), 1 at 0.25 (flat, a chamfer), toward infinity at 1 (out to the corner: convex,
   * square) and toward 0 at 0 (in to o: concave). */
  profile = std::isfinite(profile) ? clampf(profile, 0.0f, 1.0f) : 0.5f;
  const float r_exp = profile <= 0.5f ? std::max(0.02f, 4.0f * profile) : std::min(200.0f, 1.0f / std::max(1e-3f, 1.0f - profile));
  std::unordered_map<uint64_t, std::vector<uint32_t>> arcs;  // (f1 point, f2 point) -> arc
  auto arc = [&](uint32_t p1, uint32_t p2, uint32_t corner) -> const std::vector<uint32_t> & {
    uint64_t k = ((uint64_t)p1 << 32) | p2;
    auto it = arcs.find(k);
    if (it != arcs.end()) return it->second;
    std::vector<uint32_t> pts{p1};
    Vec3 a = m.positions[p1], c = m.positions[corner], b = m.positions[p2];
    const Vec3 o = a + b - c, U = a - o, V = b - o;
    for (int s = 1; s < segments; s++) {
      const float th = 0.5f * kPi * s / (float)segments;
      const float x = std::pow(std::max(0.0f, std::cos(th)), 2.0f / r_exp), y = std::pow(std::max(0.0f, std::sin(th)), 2.0f / r_exp);
      uint32_t nv = m.add_vert(o + U * x + V * y);
      origin[nv] = corner;
      pts.push_back(nv);
    }
    pts.push_back(p2);
    return arcs.emplace(k, std::move(pts)).first->second;
  };
  struct Strip {
    uint32_t a[2], b[2];
    int mat;
    uint32_t f1, f2;
    const std::vector<uint32_t> *arc_a = nullptr, *arc_b = nullptr;
  };
  std::vector<Strip> strips;
  strips.reserve(bev.size());
  for (uint64_t k : bev) {
    uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xFFFFFFFF);
    FaceList fs = ef.at(a, b);
    uint32_t f1 = fs[0], f2 = fs[1];
    /* f1 must run a -> b. */
    int ca = -1;
    for (uint32_t i = 0; i < m.face_size(f1); i++)
      if (m.face_verts(f1)[i] == a) ca = (int)i;
    if (ca < 0 || m.face_verts(f1)[(ca + 1) % m.face_size(f1)] != b) std::swap(f1, f2);
    auto get = [&](uint32_t f, uint32_t v, uint32_t o) {
      auto it = near.find({f, v, o});
      return it == near.end() ? v : it->second;
    };
    Strip st{{get(f1, a, b), get(f2, a, b)}, {get(f1, b, a), get(f2, b, a)}, m.material_of(f1), f1, f2};
    if (curved) {
      // References to the stored arcs survive rehashing.
      st.arc_a = &arc(st.a[0], st.a[1], a);
      st.arc_b = &arc(st.b[0], st.b[1], b);
    }
    strips.push_back(st);
  }
  /* A face that ends at a beveled corner (its two slide points are an arc's
   * ends) takes the arc's vertices too, as Blender does, so it stays one face. */
  auto expand = [&](const std::vector<uint32_t> &in, std::vector<std::pair<uint32_t, float>> &out) {
    out.clear();
    for (size_t i = 0; i < in.size(); i++) {
      uint32_t x = in[i], y = in[(i + 1) % in.size()];
      out.push_back({x, -1.0f});
      for (bool rev : {false, true}) {
        auto it = arcs.find(rev ? (((uint64_t)y << 32) | x) : (((uint64_t)x << 32) | y));
        if (it == arcs.end() || it->second.size() <= 2) continue;
        const auto &pts = it->second;
        for (size_t k = 1; k + 1 < pts.size(); k++)
          out.push_back({rev ? pts[pts.size() - 1 - k] : pts[k], k / (float)(pts.size() - 1)});
        break;
      }
    }
  };
  /* Rebuild the original faces with their new corners (UVs re-derived by
   * position inside the old face: the corners only slide along its edges). */
  FaceBuilder fb(m);
  std::vector<std::pair<uint32_t, float>> ex;
  std::vector<uint32_t> expanded_verts;
  for (size_t f = 0; f < nf0; f++) {
    if (!touched[f]) {  // (no corner of it moved, no arc runs along it: the face as it was)
      fb.add(m.face_verts(f), m.face_size(f), fb.has_uv ? &m.uvs[m.face_offsets[f]] : nullptr, m.material_of(f), m.smooth_of(f), f);
      continue;
    }
    if (curved) {
      expand(new_faces[f], ex);
      expanded_verts.clear();
      for (const auto &e : ex) expanded_verts.push_back(e.first);
    }
    const auto &verts = curved ? expanded_verts : new_faces[f];
    std::vector<Vec2> uv;
    if (fb.has_uv) {
      const uint32_t b = m.face_offsets[f], n = m.face_size(f);
      const uint32_t *fv = m.face_verts(f);
      for (size_t i = 0; i < verts.size(); ++i) {
        uint32_t nvx = verts[i];
        if (curved && ex[i].second >= 0) { uv.push_back(Vec2(0, 0)); continue; }  // filled in below by interpolation
        auto o = origin.find(nvx);
        uint32_t src = o == origin.end() ? nvx : o->second;
        uint32_t ci = 0;
        while (ci < n && fv[ci] != src) ci++;
        Vec2 base = ci < n ? m.uvs[b + ci] : Vec2(0, 0);
        if (o != origin.end() && ci < n) {
          /* Offset along the two face edges at this corner, in UV space. */
          uint32_t P = fv[(ci + n - 1) % n], N = fv[(ci + 1) % n];
          Vec3 d = m.positions[nvx] - m.positions[src];
          Vec3 eP = m.positions[P] - m.positions[src], eN = m.positions[N] - m.positions[src];
          /* Solve d = a eP + b eN in the face plane (least squares 2x2). */
          float pp = dot(eP, eP), pn = dot(eP, eN), nn = dot(eN, eN), dpv = dot(d, eP), dnv = dot(d, eN);
          float det = pp * nn - pn * pn;
          float a = det != 0 ? (dpv * nn - dnv * pn) / det : 0, bb = det != 0 ? (dnv * pp - dpv * pn) / det : 0;
          base = base + (m.uvs[b + (ci + n - 1) % n] - base) * a + (m.uvs[b + (ci + 1) % n] - base) * bb;
        }
        uv.push_back(base);
      }
      /* Arc vertices: along the straight line between their two ends. */
      for (size_t i = 0; i < ex.size(); i++) {
        if (ex[i].second < 0) continue;
        size_t s = i, e = i;
        while (ex[s].second >= 0) s = (s + ex.size() - 1) % ex.size();
        while (ex[e].second >= 0) e = (e + 1) % ex.size();
        uv[i] = uv[s] + (uv[e] - uv[s]) * ex[i].second;
      }
    }
    fb.add(verts.data(), verts.size(), fb.has_uv ? uv.data() : nullptr, m.material_of(f), m.smooth_of(f), f);
  }
  std::vector<uint32_t> bevel_faces;
  for (const Strip &st : strips) {
    const uint32_t *A = curved ? st.arc_a->data() : st.a;
    const uint32_t *B = curved ? st.arc_b->data() : st.b;
    // Match the values already sampled on each trimmed face at its two ends.
    CornerSample ends[2][2];
    if (!fb.layers.empty()) {
      std::vector<uint32_t> triangles;
      for (int side = 0; side < 2; ++side) {
        const uint32_t face = side ? st.f2 : st.f1;
        triangulate_face_local(m, face, triangles);
        const uint32_t vertices[] = {A[side * segments], B[side * segments]};
        for (int i = 0; i < 2; ++i) ends[side][i] = sample_face_corner(m, face, vertices[i], m.positions[vertices[i]], triangles);
      }
    }
    for (int s = 0; s < segments; s++) {
      uint32_t q[4] = {B[s], A[s], A[s + 1], B[s + 1]};
      fb.add(q, 4, nullptr, st.mat);
      for (size_t j = 0; j < fb.layers.size(); ++j) {
        const auto &layer = m.color_attributes[fb.layers[j]];
        for (int k = 0; k < 4; ++k) {
          const int end = k == 0 || k == 3;
          const int step = s + (k >= 2);
          const Vec4 a = ends[0][end].read(layer), b = ends[1][end].read(layer);
          fb.colors[j][fb.colors[j].size()-4+k] = blend_corner(a, b, step / float(segments));
        }
      }
      bevel_faces.push_back((uint32_t)(fb.offs.size() - 2));
    }
  }
  fb.commit(m);
  /* Corner patches where beveled edges meet: the holes left between new
   * vertices of one original vertex, found as open boundaries and filled. */
  {
    std::unordered_set<uint64_t> directed;
    auto dkey = [](uint32_t x, uint32_t y) { return ((uint64_t)x << 32) | y; };
    for (size_t f = 0; f < m.face_count(); f++) {
      if (f < nf0 && !touched[f]) continue;  // (task 0208: an open edge between two new vertices lies only in faces that have them)
      const uint32_t *v = m.face_verts(f);
      uint32_t n = m.face_size(f);
      for (uint32_t i = 0; i < n; i++) directed.insert(dkey(v[i], v[(i + 1) % n]));
    }
    /* Task 0208: the open edges in a fixed order, and each patch from its smallest vertex, patches in order of it - the
     * hash set's order had decided which patch came first, where it started, and which twin a fold kept. */
    std::vector<uint64_t> open;
    for (uint64_t d : directed) {
      uint32_t x = (uint32_t)(d >> 32), y = (uint32_t)(d & 0xFFFFFFFF);
      if (directed.count(dkey(y, x))) continue;
      auto ox = origin.find(x), oy = origin.find(y);
      if (ox == origin.end() || oy == origin.end() || ox->second != oy->second) continue;
      open.push_back(d);
    }
    std::sort(open.begin(), open.end());
    std::unordered_map<uint32_t, uint32_t> next;
    for (uint64_t d : open) next[(uint32_t)(d & 0xFFFFFFFF)] = (uint32_t)(d >> 32);  // the patch runs opposite to the open edge
    std::vector<std::vector<uint32_t>> patches = closed_loops(next);
    for (std::vector<uint32_t> &loop : patches) std::rotate(loop.begin(), std::min_element(loop.begin(), loop.end()), loop.end());
    std::sort(patches.begin(), patches.end());
    std::unordered_map<uint32_t, uint32_t> weld;  // twin corner -> the one kept
    std::vector<std::vector<uint32_t>> folded;
    const float sc = mesh_scale(m);
    BoundaryColors boundary(m);
    for (const std::vector<uint32_t> &loop : patches) {
      /* Folded flat: the patch runs out along one arc and back along its twin (a corner
       * where two bevels meet on a curved surface). No face; the twins become one. */
      Vec3 nw(0.0f);
      const Vec3 p0 = m.positions[loop[0]];
      for (size_t k = 0; k < loop.size(); k++) nw += cross(m.positions[loop[k]] - p0, m.positions[loop[(k + 1) % loop.size()]] - p0);
      /* mesh_scale is the half diagonal. At the full diagonal's area limit
       * only extend the fold test to arcs which actually retrace each other. */
      const float area = 0.5f * length(nw);
      bool retraced = false;
      if (loop.size() % 2 == 0 && area < 4e-9f * sc * sc) {
        const size_t n = loop.size();
        for (size_t start = 0; start < n / 2 && !retraced; start++) {
          retraced = true;
          for (size_t j = 1; j < n / 2; j++)
            if (length(m.positions[loop[(start + j) % n]] - m.positions[loop[(start + n - j) % n]]) >= 1e-6f * sc) {
              retraced = false;
              break;
            }
        }
      }
      if (area < 1e-9f * sc * sc || retraced) {
        for (size_t i = 0; i < loop.size(); i++)
          for (size_t j = i + 1; j < loop.size(); j++)
            if (loop[i] != loop[j] && !weld.count(loop[j]) && length(m.positions[loop[i]] - m.positions[loop[j]]) < 1e-6f * sc) weld[loop[j]] = loop[i];
        folded.push_back(loop);
        continue;
      }
      m.add_face(loop.data(), loop.size(), nullptr, 0);
      boundary.fill(m, loop);
      bevel_faces.push_back((uint32_t)m.face_count() - 1);
    }
    if (!weld.empty()) {
      const std::vector<uint32_t> before = m.corner_verts;
      for (uint32_t &cv : m.corner_verts)
        for (int guard = 0; guard < 8; guard++) {
          auto it = weld.find(cv);
          if (it == weld.end()) break;
          cv = it->second;
        }
      /* Only when that leaves every face whole (a sliver's twins can sit side by side in a face). */
      bool whole = true;
      for (size_t f = 0; f < m.face_count() && whole; f++)
        for (uint32_t i = 0; i < m.face_size(f) && whole; i++) whole = m.face_verts(f)[i] != m.face_verts(f)[(i + 1) % m.face_size(f)];
      if (whole) for (size_t i : boundary.layers) m.color_attributes[i].corners = m.corner_verts;
      if (!whole) {
        m.corner_verts = before;
        for (const auto &loop : folded) {
          m.add_face(loop.data(), loop.size(), nullptr, 0);
      boundary.fill(m, loop);
          bevel_faces.push_back((uint32_t)m.face_count() - 1);
        }
      }
    }
  }
  remove_loose_verts(m);
  face_sel.assign(m.face_count(), 0);
  for (uint32_t f : bevel_faces) face_sel[f] = 1;
  vert_sel.assign(m.vert_count(), 0);
  for (size_t f = 0; f < m.face_count(); f++)
    if (face_sel[f])
      for (uint32_t i = 0; i < m.face_size(f); i++) vert_sel[m.face_verts(f)[i]] = 1;
  m.touch();
  return true;
}

/* ===================================================================== */
/* Bridge, contact fusing and push-through                               */
/* ===================================================================== */

namespace {

/* Builds the tube between loops A and B, both given in "region winding" (the
 * direction of the faces they bound or replace). Handles different vertex
 * counts (the shorter loop gets vertices on its longest edges), any relative
 * orientation (B is rotated onto A's plane before matching vertices), and
 * curved paths through `segments` rings on a Hermite curve. */
void build_tube(Mesh &m, std::vector<uint32_t> A, std::vector<uint32_t> B, int segments, int twist, float smooth, int path, int mat,
                const std::vector<uint8_t> *source_faces, std::vector<uint32_t> &made) {
  if (A.size() < B.size()) A = densify_loop(m, A, B.size() - A.size());
  else if (B.size() < A.size()) B = densify_loop(m, B, A.size() - B.size());
  const size_t n = A.size();
  const Vec3 nA = normalize(loop_newell(m, A)), nB = normalize(loop_newell(m, B));
  const Vec3 cA = loop_center(m, A), cB = loop_center(m, B);
  std::reverse(B.begin(), B.end());
  /* Match vertices: rotate B's (reversed) plane onto A's, scale both to unit
   * size, then pick the cyclic offset with the smallest squared distance. */
  Mat4 R = rotation_between(-nB, nA);
  auto rms = [&](const std::vector<uint32_t> &L, Vec3 c) {
    float s = 0;
    for (uint32_t v : L) s += length_sq(m.positions[v] - c);
    return std::sqrt(std::max(s / L.size(), 1e-20f));
  };
  float sA = rms(A, cA), sB = rms(B, cB);
  size_t best = 0;
  float bestc = 1e30f;
  for (size_t k = 0; k < n; k++) {
    float cost = 0;
    for (size_t i = 0; i < n; i++)
      cost += length_sq((m.positions[A[i]] - cA) / sA - R.dir(m.positions[B[(i + k) % n]] - cB) / sB);
    if (cost < bestc) { bestc = cost; best = k; }
  }
  best = (size_t)(((int64_t)best + twist) % (int64_t)n + n) % n;
  std::rotate(B.begin(), B.begin() + best, B.end());
  /* Rings. Inside (a tunnel): leave A against its normal and come out of B
   * along its normal. Outside (a handle): leave A along its normal and come
   * back into B against its normal. Auto takes the tunnel only for roughly
   * opposite faces with each behind the other (front and back of a box). */
  segments = std::max(1, segments);
  Vec3 d = cB - cA;
  float k = smooth;  // tangent length per unit of each vertex pair's distance
  bool inside = path == 2 || (path == 0 && dot(nA, nB) < -0.5f && dot(d, nA) < 0 && dot(d, nB) > 0);
  Vec3 t0 = inside ? -nA : nA, t1 = inside ? nB : -nB;
  /* The more the path has to turn away from the straight line, the longer
   * the tangents, so the curve clears the surface it leaves (a 90 degree
   * handle needs about 3x the distance; a straight tunnel 1x). */
  if (length_sq(d) > 1e-12f) k *= 1.0f + 1.2f * (1.0f - dot(t0, normalize(d)));
  std::vector<std::vector<uint32_t>> rings{A};
  for (int s = 1; s < segments; s++) {
    float t = s / (float)segments, t2 = t * t, t3 = t2 * t;
    float h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t, h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
    std::vector<uint32_t> ring(n);
    for (size_t i = 0; i < n; i++) {
      float L = length(m.positions[B[i]] - m.positions[A[i]]) * k;  // wider arcs on the outside of the bend
      ring[i] = m.add_vert(m.positions[A[i]] * h00 + t0 * (L * h10) + m.positions[B[i]] * h01 + t1 * (L * h11));
    }
    rings.push_back(ring);
  }
  rings.push_back(B);
  BoundaryColors boundary(m, source_faces);
  for (int s = 0; s < segments; s++)
    for (size_t i = 0; i < n; i++) {
      uint32_t q[4] = {rings[s][i], rings[s][(i + 1) % n], rings[s + 1][(i + 1) % n], rings[s + 1][i]};
      m.add_face(q, 4, nullptr, mat);
      if (!boundary.layers.empty()) {
        const size_t j = (i+1)%n;
        const uint32_t lo[]{boundary.corner(A[i],A[j]),boundary.corner(A[j],A[i])};
        const uint32_t hi[]{boundary.corner(B[i],B[j]),boundary.corner(B[j],B[i])};
        for (size_t index : boundary.layers) {
          auto &layer = m.color_attributes[index];
          for (int k = 0; k < 4; ++k) {
            const int end = k == 1 || k == 2;
            Vec4 a = lo[end] == UINT32_MAX ? Vec4(1,1,1,1) : layer.rgba[lo[end]];
            Vec4 b = hi[end] == UINT32_MAX ? Vec4(1,1,1,1) : layer.rgba[hi[end]];
            const int step = s + (k >= 2);
            layer.rgba.push_back(blend_corner(a, b, step / float(segments)));
            layer.corners.push_back(q[k]);
          }
        }
      }
      made.push_back((uint32_t)m.face_count() - 1);
    }
}

/* UVs for faces cut out of other faces (task 0436). The table maps a vertex to its UV: the corners of the host faces
 * keep theirs, and each point in `inner` (new, lying on one of the hosts) is read off the host it lies in. */
static std::unordered_map<uint32_t, Vec2> ring_uv_table(const Mesh &m, const std::vector<uint32_t> &hosts, const std::vector<uint32_t> &inner) {
  std::unordered_map<uint32_t, Vec2> uv_of;
  if (!m.has_uvs() || hosts.empty()) return uv_of;
  for (uint32_t h : hosts)
    for (uint32_t k = 0; k < m.face_size(h); k++) uv_of.emplace(m.face_verts(h)[k], m.uvs[m.face_offsets[h] + k]);
  const float eps = 1e-3f * mesh_scale(m);
  for (uint32_t v : inner) {
    if (uv_of.count(v)) continue;
    const Vec3 p = m.positions[v];
    uint32_t host = hosts[0];
    for (uint32_t h : hosts)
      if (point_in_face(m, h, p, eps)) {
        host = h;
        break;
      }
    uv_of[v] = face_uv_at(m, host, p);
  }
  return uv_of;
}

/* The corner UVs of the faces from `first` on, read off a vertex -> UV table (a vertex that isn't in it keeps what it
 * has). */
static void set_uvs_from_vertices(Mesh &m, size_t first, const std::unordered_map<uint32_t, Vec2> &uv_of) {
  if (!m.has_uvs()) return;
  for (size_t f = first; f < m.face_count(); f++)
    for (uint32_t k = 0; k < m.face_size(f); k++) {
      const auto it = uv_of.find(m.face_verts(f)[k]);
      if (it != uv_of.end()) m.uvs[m.face_offsets[f] + k] = it->second;
    }
}

/* The region face on edge a-b (UINT32_MAX when none). */
static uint32_t region_face_on(const EdgeFaces &ef, const std::vector<uint8_t> &in_region, uint32_t a, uint32_t b) {
  for (uint32_t g : ef.at(a, b))
    if (g < in_region.size() && in_region[g]) return g;
  return UINT32_MAX;
}

// The same selected face supplies the UV and colour endpoints, even when it borders another painted face.
static std::pair<uint32_t, uint32_t> wall_corners(const Mesh &m, uint32_t face, uint32_t a, uint32_t b) {
  uint32_t ca = UINT32_MAX, cb = UINT32_MAX;
  if (face != UINT32_MAX)
    for (uint32_t k = m.face_offsets[face]; k < m.face_offsets[face + 1]; ++k) {
      if (m.corner_verts[k] == a) ca = k;
      if (m.corner_verts[k] == b) cb = k;
    }
  return {ca, cb};
}

static void append_wall_colors(Mesh &m, const std::vector<size_t> &layers, uint32_t face, uint32_t a, uint32_t b) {
  if (layers.empty()) return;
  const auto [ca, cb] = wall_corners(m, face, a, b);
  const uint32_t corners[] = {ca, cb, cb, ca};
  append_corner_copies(m, layers, corners, 4);
}

/* A wall's four corner UVs (a, b, b', a'): the region face's UVs along the edge a-b, and across it the travel of each
 * corner along the normal (signed) at the face's texel density - the strip extrude_faces writes for its side walls.
 * near_* is where the strip starts (a tube's later segments), far_* where it ends. The strip runs to the side of the
 * edge that leaves the face's UV area, found from the sign of that area (so concave faces are right too); it is mirrored
 * like Extrude's, which is a follow-up for both. Zero density (a face with no UVs of its own) gives a flat strip,
 * never NaN. */
static void wall_uvs(const Mesh &m, size_t region_face, uint32_t a, uint32_t b, float near_a, float near_b, float far_a, float far_b, Vec2 out[4]) {
  const uint32_t n = m.face_size(region_face), base = m.face_offsets[region_face];
  int ia = -1, ib = -1;
  double area = 0;
  for (uint32_t k = 0; k < n; k++) {
    const uint32_t v = m.face_verts(region_face)[k];
    const Vec2 t0 = m.uvs[base + k], t1 = m.uvs[base + (k + 1) % n];
    area += (double)t0.x * t1.y - (double)t0.y * t1.x;
    if (v == a) ia = (int)k;
    if (v == b) ib = (int)k;
  }
  const Vec2 ta = ia >= 0 ? m.uvs[base + (uint32_t)ia] : Vec2(0.0f, 0.0f), tb = ib >= 0 ? m.uvs[base + (uint32_t)ib] : Vec2(0.0f, 0.0f);
  const Vec2 d = tb - ta;
  const float l = length(d), len3 = length(m.positions[b] - m.positions[a]);
  Vec2 across(0.0f, 0.0f);
  if (ia >= 0 && ib >= 0 && l > 1e-8f && len3 > 1e-12f && std::fabs(area) > 0.0) {
    /* With the face's winding and a positive UV area the interior is left of the edge; the edge a-b runs against the
     * winding when b doesn't follow a. */
    const bool with_winding = (uint32_t)ib == ((uint32_t)ia + 1) % n;
    const bool interior_left = with_winding == (area > 0);
    const Vec2 left = Vec2(-d.y, d.x) / l;
    across = (interior_left ? left * -1.0f : left) * (l / len3);
  }
  out[0] = ta + across * near_a;
  out[1] = tb + across * near_b;
  out[2] = tb + across * far_b;
  out[3] = ta + across * far_a;
}

/* If region R (one boundary loop) lies on another face T of the mesh, facing
 * it, merge them: the prism the extrusion made becomes part of the solid. */
bool try_fuse(Mesh &m, const std::vector<uint32_t> &region_faces, const std::vector<uint32_t> &loop, Vec3 nR,
              const std::vector<uint8_t> &excluded, std::vector<uint8_t> &drop, std::vector<uint32_t> &made) {
  const float eps = 1e-4f * mesh_scale(m);
  /* The faces facing the region on its plane, found on every thread (task 0185); then looked at in order as before.
   * Only the faces the pass started with: an earlier region's fuse appends faces past `excluded` and `drop`. */
  const size_t nf = std::min({m.face_count(), excluded.size(), drop.size()});
  std::vector<uint8_t> facing(nf, 0);
  JobSystem::global().parallel_for((int64_t)nf, 4096, [&](int64_t a, int64_t b) {
    for (int64_t t = a; t < b; t++) {
      if (excluded[(size_t)t]) continue;
      const Vec3 nT = m.face_normal((size_t)t);
      if (dot(nT, nR) > -0.98f) continue;
      const Vec3 pT = m.positions[m.face_verts((size_t)t)[0]];
      bool coplanar = true;
      for (uint32_t v : loop) coplanar = coplanar && std::fabs(dot(m.positions[v] - pT, nT)) <= eps * 10;
      facing[(size_t)t] = coplanar;
    }
  });
  for (size_t t = 0; t < nf; t++) {
    if (!facing[t] || drop[t]) continue;
    Vec3 nT = m.face_normal(t);
    std::vector<uint32_t> tl = face_loop(m, t);
    bool l_in_t = true, t_in_l = true;
    for (uint32_t v : loop) l_in_t = l_in_t && inside_loop(m, tl, m.positions[v], nT, eps * 10);
    for (uint32_t v : tl) t_in_l = t_in_l && inside_loop(m, loop, m.positions[v], nT, eps * 10);
    if (!l_in_t && !t_in_l) continue;
    for (uint32_t f : region_faces) drop[f] = 1;
    drop[t] = 1;
    if (l_in_t && t_in_l) {
      /* Same outline: weld the loop onto the face's vertices. */
      std::vector<uint32_t> target(m.vert_count());
      for (size_t i = 0; i < target.size(); i++) target[i] = (uint32_t)i;
      for (uint32_t v : loop) {
        uint32_t bestv = v;
        float bd = 1e30f;
        for (uint32_t w : tl) {
          float d = length_sq(m.positions[w] - m.positions[v]);
          if (d < bd) { bd = d; bestv = w; }
        }
        target[v] = bestv;
      }
      for (size_t i : valid_corner_layers(m))
        for (uint32_t &v : m.color_attributes[i].corners) v = target[v];
      for (uint32_t &v : m.corner_verts) v = target[v];
    }
    else {
      /* The ring is cut from T (a hole where the prism lands) or from the region (the cap shrinks to a ring around T):
       * its corners keep their UVs, the other loop's points are read off the face they lie on. */
      const size_t first = m.face_count();
      const std::unordered_map<uint32_t, Vec2> uv_of =
          l_in_t ? ring_uv_table(m, {(uint32_t)t}, loop) : ring_uv_table(m, region_faces, tl);
      if (l_in_t) annulus(m, tl, loop, nT, m.material_of(t), made, {(uint32_t)t});
      else annulus(m, loop, tl, nR, m.material_of(region_faces[0]), made, region_faces);
      set_uvs_from_vertices(m, first, uv_of);
    }
    return true;
  }
  return false;
}

}  // namespace

bool fuse_contacts(Mesh &m, std::vector<uint8_t> &face_sel) {
  face_sel.resize(m.face_count(), 0);
  std::vector<Region> regions = face_regions(m, face_sel);
  std::vector<uint8_t> drop(m.face_count(), 0);
  std::vector<uint32_t> made;
  bool any = false;
  for (const Region &r : regions)
    if (r.loops.size() == 1) any |= try_fuse(m, r.faces, r.loops[0], r.normal, face_sel, drop, made);
  if (!any) return false;
  face_sel = drop_and_select(m, drop, {});
  cleanup_faces(m);
  remove_loose_verts(m);
  face_sel.assign(m.face_count(), 0);
  m.touch();
  return true;
}

bool bridge(Mesh &m, std::vector<uint8_t> &vert_sel, std::vector<uint8_t> &face_sel, int segments, int twist, float smooth, int path,
            std::string *err) {
  face_sel.resize(m.face_count(), 0);
  vert_sel.resize(m.vert_count(), 0);
  std::vector<uint8_t> drop(m.face_count(), 0);
  std::vector<std::vector<uint32_t>> loops;
  std::vector<Region> regions = face_regions(m, face_sel);
  int mat = 0;
  if (!regions.empty()) {
    if (regions.size() != 2 || regions[0].loops.size() != 1 || regions[1].loops.size() != 1) {
      if (err) *err = "Bridge needs two separate selected face regions, each with one outline";
      return false;
    }
    /* Two regions touching face to face: fuse instead of building a zero-length tube. */
    float gap = std::fabs(dot(regions[1].center - regions[0].center, regions[0].normal));
    if (gap < 1e-4f * mesh_scale(m) && dot(regions[0].normal, regions[1].normal) < -0.98f) {
      std::vector<uint8_t> sel0(m.face_count(), 0);
      for (uint32_t f : regions[0].faces) sel0[f] = 1;
      if (fuse_contacts(m, sel0)) {
        face_sel.assign(m.face_count(), 0);
        vert_sel.assign(m.vert_count(), 0);
        return true;
      }
    }
    for (const Region &r : regions) {
      loops.push_back(r.loops[0]);
      for (uint32_t f : r.faces) drop[f] = 1;
    }
    mat = m.material_of(regions[0].faces[0]);
  }
  else {
    /* Edge loops: open boundaries among the selected vertices. Each runs
     * opposite to the face it borders (the way a face filling it would). */
    EdgeFaces ef(m);
    std::unordered_map<uint32_t, uint32_t> next;
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t *v = m.face_verts(f);
      uint32_t n = m.face_size(f);
      for (uint32_t i = 0; i < n; i++) {
        uint32_t a = v[i], b = v[(i + 1) % n];
        if (edge_selected(a, b, vert_sel) && ef.at(a, b).size() == 1) next[b] = a;
      }
    }
    loops = closed_loops(next);
    if (loops.size() != 2) {
      if (err) *err = "Bridge needs two selected faces, or two open edge loops (holes)";
      return false;
    }
  }
  std::vector<uint32_t> made;
  build_tube(m, loops[0], loops[1], segments, twist, smooth, path, mat, regions.empty() ? nullptr : &drop, made);
  drop.resize(m.face_count(), 0);
  face_sel = drop_and_select(m, drop, made);
  remove_loose_verts(m);
  vert_sel.assign(m.vert_count(), 0);
  for (size_t f = 0; f < m.face_count(); f++)
    if (face_sel[f])
      for (uint32_t i = 0; i < m.face_size(f); i++) vert_sel[m.face_verts(f)[i]] = 1;
  m.touch();
  return true;
}
/* How many Push Throughs went through push_through_flat_exit (a test reads it to know which path ran). */
static size_t g_flat_exit_count = 0;
size_t push_through_flat_exit_count() { return g_flat_exit_count; }

/* Push Through whose rays leave through several faces lying in one plane. hits: where each
 * outline corner's ray leaves (on the surface). False, with m untouched, when the
 * exit faces aren't coplanar or the cut doesn't come out as one clean outline. */
static bool push_through_flat_exit(Mesh &m, std::vector<uint8_t> &face_sel, const Region &r, const std::vector<Vec3> &hits,
                                   const std::set<uint32_t> &exit_faces) {
  const std::vector<uint32_t> &L = r.loops[0];
  const size_t n = L.size();
  const float eps = relative_eps(m);
  const Vec3 nb = normalize(m.face_normal(*exit_faces.begin()));
  for (uint32_t f : exit_faces)
    if (dot(normalize(m.face_normal(f)), nb) < 0.9999f) return false;
  const std::vector<Vec3> &back = hits;
  for (size_t i = 0; i < n; i++)
    if (std::fabs(dot(back[i] - back[0], nb)) > eps) return false;
  /* The region's faces, by their corners: the cut renumbers faces. */
  std::set<std::vector<uint32_t>> region_corners;
  for (uint32_t f : r.faces) {
    std::vector<uint32_t> c(m.face_verts(f), m.face_verts(f) + m.face_size(f));
    std::sort(c.begin(), c.end());
    region_corners.insert(c);
  }
  const int mat = m.material_of(r.faces[0]);
  Mesh before = m;
  auto give_up = [&]() {
    m = std::move(before);
    return false;
  };
  std::vector<size_t> inner;
  if (imprint_loop_across(m, back, nb, &inner) < 0 || inner.empty()) return give_up();
  /* The opening's outline on the back: edges used by one inner face only. Each of its corners
   * sits on a side of the projected outline, at (side, position along it). */
  std::unordered_map<uint64_t, int> uses;
  for (size_t f : inner)
    for (uint32_t k = 0; k < m.face_size(f); k++) uses[Mesh::edge_key(m.face_verts(f)[k], m.face_verts(f)[(k + 1) % m.face_size(f)])]++;
  std::map<std::pair<size_t, float>, uint32_t> along;
  std::unordered_set<uint32_t> outline_verts;
  for (auto &[key, count] : uses)
    if (count == 1) {
      outline_verts.insert((uint32_t)(key >> 32));
      outline_verts.insert((uint32_t)(key & 0xffffffffu));
    }
  for (uint32_t v : outline_verts) {
    const Vec3 p = m.positions[v];
    bool placed = false;
    for (size_t i = 0; i < n && !placed; i++) {
      const Vec3 a = back[i], e = back[(i + 1) % n] - a;
      const float l2 = dot(e, e);
      if (l2 < 1e-12f) continue;
      const float s = clampf(dot(p - a, e) / l2, 0.0f, 1.0f);
      if (length(a + e * s - p) > eps) continue;
      if (s > 1.0f - 1e-4f) continue;  // the next side's start
      along[{i, s < 1e-4f ? 0.0f : s}] = v;
      placed = true;
    }
    if (!placed) return give_up();  // a corner off the outline: the cut went somewhere else
  }
  if (along.size() != outline_verts.size()) return give_up();
  for (size_t i = 0; i < n; i++)
    if (!along.count({i, 0.0f})) return give_up();
  /* What goes: the region and the back faces inside the outline (split_edge below keeps
   * face numbers). */
  std::vector<uint8_t> drop(m.face_count(), 0);
  for (size_t f = 0; f < m.face_count(); f++) {
    std::vector<uint32_t> c(m.face_verts(f), m.face_verts(f) + m.face_size(f));
    std::sort(c.begin(), c.end());
    if (region_corners.count(c)) drop[f] = 1;
  }
  const std::vector<uint8_t> in_region = drop;  // the region's faces (split_edge below keeps the numbers)
  for (size_t f : inner) drop[f] = 1;
  /* The front outline gets a corner opposite each new back one (the sides map linearly). */
  std::vector<uint32_t> front, rear;
  for (auto &[at, v] : along) {
    const size_t i = at.first;
    uint32_t fv = L[i];
    if (at.second > 0.0f) {
      /* After earlier splits on this side, the front corner before this one is front.back(). */
      const Vec3 want = lerp(m.positions[L[i]], m.positions[L[(i + 1) % n]], at.second);
      const Vec3 a = m.positions[front.back()], b = m.positions[L[(i + 1) % n]];
      fv = split_edge(m, front.back(), L[(i + 1) % n], length(want - a) / std::max(length(b - a), 1e-12f));
    }
    front.push_back(fv);
    rear.push_back(v);
  }
  /* The back corners in order must be the opening's own outline, edge for edge: a face left
   * inside it (missed by the enclosure test) would leave edges with three faces. */
  const size_t k = front.size();
  size_t outline_edges = 0;
  for (auto &[key, count] : uses) outline_edges += count == 1;
  if (outline_edges != k) return give_up();
  for (size_t i = 0; i < k; i++) {
    auto it = uses.find(Mesh::edge_key(rear[i], rear[(i + 1) % k]));
    if (it == uses.end() || it->second != 1) return give_up();
  }
  /* The tube, wound like push_through_raw's. */
  std::vector<uint32_t> made;
  const bool has_uv = m.has_uvs();
  const EdgeFaces ef(m);  // after the splits: the region's faces carry the new front corners
  const auto layers = valid_corner_layers(m);
  for (size_t i = 0; i < k; i++) {
    const size_t j = (i + 1) % k;
    uint32_t q[4] = {front[i], front[j], rear[j], rear[i]};
    /* The walls continue the region face's edge UVs, as the single-exit tube's do. */
    Vec2 t[4];
    const uint32_t g = (has_uv || !layers.empty()) ? region_face_on(ef, in_region, front[i], front[j]) : UINT32_MAX;
    if (has_uv && g != UINT32_MAX) {
      const float ti = dot(m.positions[rear[i]] - m.positions[front[i]], r.normal), tj = dot(m.positions[rear[j]] - m.positions[front[j]], r.normal);
      wall_uvs(m, g, front[i], front[j], 0.0f, 0.0f, ti, tj, t);
    }
    m.add_face(q, 4, has_uv && g != UINT32_MAX ? t : nullptr, mat);
    append_wall_colors(m, layers, g, front[i], front[j]);
    made.push_back((uint32_t)m.face_count() - 1);
  }
  g_flat_exit_count++;
  drop.resize(m.face_count(), 0);
  face_sel = drop_and_select(m, drop, made);
  remove_loose_verts(m);
  m.touch();
  return true;
}

static bool push_through_raw(Mesh &m, std::vector<uint8_t> &face_sel, int segments, std::string *err) {
  face_sel.resize(m.face_count(), 0);
  std::vector<Region> regions = face_regions(m, face_sel);
  if (regions.size() != 1 || regions[0].loops.size() != 1) {
    if (err) *err = "Push Through needs one selected face region (press 3, select faces)";
    return false;
  }
  const Region &r = regions[0];
  const std::vector<uint32_t> &L = r.loops[0];
  const Vec3 d = -r.normal;
  const float scale = mesh_scale(m);
  /* Triangles of every other face, for ray casts. */
  struct Tri { Vec3 a, b, c; uint32_t face; };
  std::vector<Tri> tris;
  std::vector<uint32_t> local;
  std::vector<uint8_t> in_region(m.face_count(), 0);
  for (uint32_t f : r.faces) in_region[f] = 1;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (in_region[f]) continue;
    triangulate_face_local(m, f, local);
    const uint32_t *v = m.face_verts(f);
    for (size_t i = 0; i + 2 < local.size(); i += 3)
      tris.push_back({m.positions[v[local[i]]], m.positions[v[local[i + 1]]], m.positions[v[local[i + 2]]], (uint32_t)f});
  }
  auto cast = [&](Vec3 o, float &t_out, uint32_t &f_out) {
    Ray ray{o + d * (1e-4f * scale), d};
    t_out = 1e30f;
    f_out = UINT32_MAX;
    for (const Tri &t : tris) {
      float h = ray_triangle(ray, t.a, t.b, t.c);
      if (h <= 0) h = ray_triangle(ray, t.a, t.c, t.b);  // either winding
      if (h > 0 && h < t_out) { t_out = h; f_out = t.face; }
    }
    return f_out != UINT32_MAX;
  };
  std::vector<Vec3> hits(L.size());
  std::set<uint32_t> exit_faces;
  for (size_t i = 0; i < L.size(); i++) {
    float t;
    uint32_t f;
    if (!cast(m.positions[L[i]], t, f)) {
      if (err) *err = "Push Through: nothing behind the selection to come out of (is the mesh closed?)";
      return false;
    }
    if (dot(m.face_normal(f), d) <= 0) {
      if (err) *err = "Push Through: another surface is in the way before the far side";
      return false;
    }
    hits[i] = m.positions[L[i]] + d * (t + 1e-4f * scale);
    exit_faces.insert(f);
  }
  if (exit_faces.size() == 1) {
    /* One exit face, at any angle: project the outline onto it along the
     * normal, cut that shape out of it, and join both openings with a tube. */
    const uint32_t T = *exit_faces.begin();
    std::vector<uint32_t> L2(L.size());
    for (size_t i = 0; i < L.size(); i++) L2[i] = m.add_vert(hits[i]);
    std::vector<uint32_t> made;
    const int mat = m.material_of(r.faces[0]);
    segments = std::max(1, segments);
    std::vector<std::vector<uint32_t>> rings{L};
    for (int s = 1; s < segments; s++) {
      std::vector<uint32_t> ring(L.size());
      for (size_t i = 0; i < L.size(); i++) ring[i] = m.add_vert(lerp(m.positions[L[i]], hits[i], s / (float)segments));
      rings.push_back(ring);
    }
    rings.push_back(L2);
    const size_t n = L.size();
    const auto layers = valid_corner_layers(m);
    /* UVs: the tube's walls continue the region face's edge UVs, the ring on T follows T's own mapping. */
    const bool has_uv = m.has_uvs();
    std::vector<uint32_t> side_face(n, UINT32_MAX);
    if (has_uv || !layers.empty()) {
      const EdgeFaces ef(m);
      for (size_t i = 0; i < n; i++) side_face[i] = region_face_on(ef, in_region, L[i], L[(i + 1) % n]);
    }
    auto travel = [&](int s, size_t i) { return dot(m.positions[rings[(size_t)s][i]] - m.positions[L[i]], r.normal); };
    for (int s = 0; s < segments; s++)
      for (size_t i = 0; i < n; i++) {
        const size_t j = (i + 1) % n;
        uint32_t q[4] = {rings[s][i], rings[s][j], rings[s + 1][j], rings[s + 1][i]};
        Vec2 t[4];
        if (has_uv && side_face[i] != UINT32_MAX) wall_uvs(m, side_face[i], L[i], L[j], travel(s, i), travel(s, j), travel(s + 1, i), travel(s + 1, j), t);
        m.add_face(q, 4, has_uv && side_face[i] != UINT32_MAX ? t : nullptr, mat);
        append_wall_colors(m, layers, side_face[i], L[i], L[j]);
        made.push_back((uint32_t)m.face_count() - 1);
      }
    const std::vector<uint32_t> T_loop = face_loop(m, T);
    const std::unordered_map<uint32_t, Vec2> uv_of = ring_uv_table(m, {T}, L2);
    const size_t ring_first = m.face_count();
    annulus(m, T_loop, L2, m.face_normal(T), m.material_of(T), made, {T});
    set_uvs_from_vertices(m, ring_first, uv_of);
    std::vector<uint8_t> drop(m.face_count(), 0);
    for (uint32_t f : r.faces) drop[f] = 1;
    drop[T] = 1;
    face_sel = drop_and_select(m, drop, made);
    remove_loose_verts(m);
    m.touch();
    return true;
  }
  /* Several exit faces in one plane (the back already carries an earlier drawing): cut the
   * outline across them, give the front outline a corner wherever the back one gained one,
   * and join the two with a tube. No Boolean needed, so builds without Manifold make it too. */
  if (push_through_flat_exit(m, face_sel, r, hits, exit_faces)) return true;
  /* Otherwise subtract a prism instead. */
  if (!boolean_available()) {
    if (err) *err = "Push Through: the hole exits through several faces it can't cut cleanly on its own; that needs the Boolean solver (Manifold, part of Blender's libraries)";
    return false;
  }
  Mesh prism;
  const float far_d = scale * 4.0f;
  const float near_d = 1e-3f * scale;
  for (uint32_t v : L) prism.add_vert(m.positions[v] - d * near_d);
  for (uint32_t v : L) prism.add_vert(m.positions[v] + d * far_d);
  const uint32_t n = (uint32_t)L.size();
  std::vector<uint32_t> cap(n), back(n);
  for (uint32_t i = 0; i < n; i++) { cap[i] = i; back[i] = 2 * n - 1 - i; }
  /* The walls the cut leaves carry the UVs the prism's walls have: the region face's own along each edge, continued across
   * it at its texel density (as the tube of the other paths), so the boolean hands them on (round 462; the cap and the
   * back are cut away whole). A mesh without UVs gives the prism none. */
  const bool has_uv = m.has_uvs();
  const std::vector<Vec2> zero_uv(n, Vec2(0.0f, 0.0f));
  prism.add_face(cap.data(), n, has_uv ? zero_uv.data() : nullptr);
  prism.add_face(back.data(), n, has_uv ? zero_uv.data() : nullptr);
  const auto layers = valid_corner_layers(m);
  for (size_t index : layers)
    prism.color_attributes.push_back(prism.make_color(m.color_attributes[index].name, ColorAttribute::Domain::Corner, {1,1,1,1}));
  const EdgeFaces side_faces(m);
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t j = (i + 1) % n, quad[4] = {j, i, n + i, n + j};
    const uint32_t side = (has_uv || !layers.empty()) ? region_face_on(side_faces, in_region, L[i], L[j]) : UINT32_MAX;
    Vec2 w[4] = {Vec2(0.0f, 0.0f), Vec2(0.0f, 0.0f), Vec2(0.0f, 0.0f), Vec2(0.0f, 0.0f)};
    if (has_uv && side != UINT32_MAX) wall_uvs(m, side, L[i], L[j], near_d, near_d, -far_d, -far_d, w);
    const Vec2 t[4] = {w[1], w[0], w[3], w[2]};  // the quad runs j, i, i', j'
    prism.add_face(quad, 4, has_uv ? t : nullptr);
    if (!layers.empty()) {
      const auto [ca, cb] = wall_corners(m, side, L[i], L[j]);
      const uint32_t corners[] = {cb, ca, ca, cb};
      for (size_t l = 0; l < layers.size(); ++l) {
        auto &dst = prism.color_attributes[l];
        for (size_t k = 0; k < 4; ++k) {
          dst.corners.push_back(quad[k]);
          dst.rgba.push_back(corners[k] == UINT32_MAX ? Vec4(1,1,1,1) : m.color_attributes[layers[l]].rgba[corners[k]]);
        }
      }
    }
  }
  std::string berr;
  if (!boolean_op(m, prism, Mat4::identity(), BooleanOp::Difference, &berr)) {
    if (err) *err = "Push Through (Boolean): " + berr;
    return false;
  }
  face_sel.assign(m.face_count(), 0);
  m.touch();
  return true;
}

/* ===================================================================== */
/* Push / Pull (SketchUp)                                                 */
/* ===================================================================== */

namespace {

/* Rays from every vertex of a face region along its normal (pull) or
 * against it (push), against all other faces. */
struct RegionRays {
  std::vector<uint32_t> verts;  // region vertices (outline first)
  std::vector<float> t;          // hit distance per vertex (-1 = none)
  std::vector<uint32_t> face;    // hit face per vertex
  std::vector<uint8_t> facing;   // the hit face faces back toward the region (an entry face for pulls, exit for pushes)
};

RegionRays cast_region(const Mesh &m, const Region &r, Vec3 dir, bool want_exit) {
  RegionRays out;
  std::vector<uint8_t> in_region(m.face_count(), 0), seen(m.vert_count(), 0);
  for (uint32_t f : r.faces) in_region[f] = 1;
  for (uint32_t v : r.loops[0]) if (!seen[v]) { seen[v] = 1; out.verts.push_back(v); }
  for (uint32_t f : r.faces)
    for (uint32_t i = 0; i < m.face_size(f); i++)
      if (!seen[m.face_verts(f)[i]]) { seen[m.face_verts(f)[i]] = 1; out.verts.push_back(m.face_verts(f)[i]); }
  struct Tri { Vec3 a, b, c; uint32_t face; };
  std::vector<Tri> tris;
  std::vector<uint32_t> local;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (in_region[f]) continue;
    triangulate_face_local(m, f, local);
    const uint32_t *v = m.face_verts(f);
    for (size_t i = 0; i + 2 < local.size(); i += 3)
      tris.push_back({m.positions[v[local[i]]], m.positions[v[local[i + 1]]], m.positions[v[local[i + 2]]], (uint32_t)f});
  }
  const float scale = mesh_scale(m);
  for (uint32_t v : out.verts) {
    /* Start a hair inside the region (rays from a corner run along edges)
     * and off the surface. */
    Vec3 o = m.positions[v] + (r.center - m.positions[v]) * 1e-3f + dir * (1e-4f * scale);
    Ray ray{o, dir};
    float best = 1e30f;
    uint32_t bf = UINT32_MAX;
    for (const Tri &tr : tris) {
      float h = ray_triangle(ray, tr.a, tr.b, tr.c);
      if (h > 0 && h < best) { best = h; bf = tr.face; }
    }
    out.t.push_back(bf == UINT32_MAX ? -1.0f : best + 1e-4f * scale);
    out.face.push_back(bf);
    bool fac = bf != UINT32_MAX && (want_exit ? dot(m.face_normal(bf), dir) > 0 : dot(m.face_normal(bf), dir) < 0);
    out.facing.push_back(fac);
  }
  return out;
}

/* How far the region can travel along dir before it meets other geometry:
 * the nearest point of any other face's edges inside the prism the outline
 * sweeps (vertices inside it, and edges crossing its sides). Rays from the
 * corners alone miss obstacles in the middle (a tunnel under a face).
 * Returns -1 when nothing is in the way. */
float sweep_limit(const Mesh &m, const Region &r, Vec3 dir, float tol) {
  const std::vector<uint32_t> &L = r.loops[0];
  if (L.size() < 3) return -1.0f;
  /* A basis across dir: the outline is tested in that plane. */
  const Vec3 u = normalize(cross(dir, std::fabs(dir.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0))), w = cross(dir, u);
  const Vec3 o = m.positions[L[0]];
  std::vector<Vec2> poly;
  poly.reserve(L.size());
  Vec2 lo{1e30f, 1e30f}, hi{-1e30f, -1e30f};
  for (uint32_t v : L) {
    Vec3 d = m.positions[v] - o;
    Vec2 p{dot(d, u), dot(d, w)};
    poly.push_back(p);
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
  }
  /* The region's own plane height along dir: obstacles must be beyond it. */
  float h0 = -1e30f;
  for (uint32_t v : L) h0 = std::max(h0, dot(m.positions[v] - o, dir));
  auto seg_dist = [](Vec2 p, Vec2 a, Vec2 b) {
    Vec2 ab = b - a, ap = p - a;
    float t = std::max(0.0f, std::min(1.0f, (ap.x * ab.x + ap.y * ab.y) / std::max(1e-30f, ab.x * ab.x + ab.y * ab.y)));
    Vec2 c{a.x + ab.x * t - p.x, a.y + ab.y * t - p.y};
    return std::sqrt(c.x * c.x + c.y * c.y);
  };
  auto on_outline = [&](Vec2 p) {
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
      if (seg_dist(p, poly[i], poly[j]) <= tol) return true;
    return false;
  };
  auto strictly_inside = [&](Vec2 p) {
    if (p.x < lo.x - tol || p.y < lo.y - tol || p.x > hi.x + tol || p.y > hi.y + tol) return false;
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
      const Vec2 a = poly[i], b = poly[j];
      if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) in = !in;
    }
    return in;
  };
  /* A point is in the way when it is inside the swept outline. One on the
   * outline only counts if its edge heads inward: a neighbouring wall the
   * outline slides along (its edges lie on the outline or lead away from it)
   * is not an obstacle - stopping there left a hair-thin wall behind. */
  auto in_way = [&](Vec2 p, Vec2 other) {
    if (!on_outline(p)) return strictly_inside(p);
    const Vec2 d = other - p;
    const float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 1e-20f) return false;
    const float step = std::min(len * 0.5f, std::max(4.0f * tol, len * 1e-3f));
    const Vec2 q{p.x + d.x / len * step, p.y + d.y / len * step};
    return !on_outline(q) && strictly_inside(q);
  };
  std::vector<uint8_t> in_region(m.face_count(), 0);
  for (uint32_t f : r.faces) in_region[f] = 1;
  float best = -1.0f;
  auto take = [&](float h) {
    h -= h0;
    if (h > tol && (best < 0 || h < best)) best = h;
  };
  std::unordered_set<uint64_t> done;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (in_region[f]) continue;
    const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
    for (uint32_t i = 0; i < n; i++) {
      const uint32_t a = fv[i], b = fv[(i + 1) % n];
      const Vec3 da = m.positions[a] - o, db = m.positions[b] - o;
      const Vec2 pa{dot(da, u), dot(da, w)}, pb{dot(db, u), dot(db, w)};
      if (std::max(pa.x, pb.x) < lo.x - tol || std::min(pa.x, pb.x) > hi.x + tol || std::max(pa.y, pb.y) < lo.y - tol ||
          std::min(pa.y, pb.y) > hi.y + tol) {
        // With NaN endpoints min/max may reject only one orientation of the edge.
        if (nan_bits(pa.x) || nan_bits(pa.y) || nan_bits(pb.x) || nan_bits(pb.y)) done.insert(Mesh::edge_key(a, b));
        continue;
      }
      if (!done.insert(Mesh::edge_key(a, b)).second) continue;
      const float ha = dot(da, dir), hb = dot(db, dir);
      if (in_way(pa, pb)) take(ha);
      if (in_way(pb, pa)) take(hb);
      /* Crossings with the outline's sides. */
      for (size_t k = 0, j = poly.size() - 1; k < poly.size(); j = k++) {
        const Vec2 c = poly[j], d = poly[k];
        const Vec2 e = pb - pa, g = d - c;
        const float den = e.x * g.y - e.y * g.x;
        if (std::fabs(den) < 1e-20f) continue;
        const float s = ((c.x - pa.x) * g.y - (c.y - pa.y) * g.x) / den, t = ((c.x - pa.x) * e.y - (c.y - pa.y) * e.x) / den;
        if (s > 0.0f && s < 1.0f && t >= 0.0f && t <= 1.0f) take(ha + (hb - ha) * s);
      }
    }
  }
  return best;
}


/* Faces with (next to) no area: what a clean result must not add. */
static size_t sliver_faces(const Mesh &m, float scale) {
  size_t n = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    const Vec3 o = m.positions[v[0]];
    Vec3 an(0.0f);
    for (uint32_t i = 0; i < m.face_size(f); i++) an += cross(m.positions[v[i]] - o, m.positions[v[(i + 1) % m.face_size(f)]] - o);
    if (length(an) * 0.5f < 1e-8f * scale * scale) n++;
  }
  return n;
}

/* Every edge used by exactly two faces, in opposite directions. */
static bool closed_manifold(const Mesh &m) {
  std::unordered_map<uint64_t, int> dir;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    const uint32_t n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++) {
      uint32_t a = v[i], b = v[(i + 1) % n];
      dir[Mesh::edge_key(a, b)] += a < b ? 1 : 16;
    }
  }
  for (auto &[k, c] : dir)
    if (c != 17) return false;
  return true;
}

}  // namespace

/* Tidies what an operator just built. A cut or a moved face can land exactly
 * on an existing corner or face; then the new geometry
 *  - welds any new vertex onto a vertex within eps (old ones preferred),
 *  - drops corners that repeat and faces left with fewer than 3,
 *  - removes pairs of faces on the same corners facing opposite ways (a new
 *    wall lying on an existing face: the two cancel, as solids do).
 * Vertices whose positions were in `old` are never welded to each other, so
 * deliberately unwelded geometry elsewhere is left alone. Returns the face
 * remap (old face -> new face, UINT32_MAX = removed). */
std::vector<uint32_t> tidy_new_geometry(Mesh &m, const std::vector<Vec3> &old, float eps) {
  struct Key {
    uint32_t x, y, z;
    bool operator==(const Key &o) const { return x == o.x && y == o.y && z == o.z; }
  };
  struct KeyHash {
    size_t operator()(const Key &k) const { return ((size_t)k.x * 73856093u) ^ ((size_t)k.y * 19349663u) ^ ((size_t)k.z * 83492791u); }
  };
  auto key = [](Vec3 p) {
    Key k;
    std::memcpy(&k.x, &p.x, 4);
    std::memcpy(&k.y, &p.y, 4);
    std::memcpy(&k.z, &p.z, 4);
    return k;
  };
  /* New vertices: at a position nothing had before, or more of them at one
   * than before (a cut landing exactly on an existing corner). */
  std::unordered_map<Key, int, KeyHash> had;
  had.reserve(old.size());
  for (Vec3 p : old) had[key(p)]++;
  const uint32_t nv = (uint32_t)m.vert_count();
  std::vector<uint8_t> is_new(nv, 0);
  bool any_new = false;
  for (uint32_t v = 0; v < nv; v++) {
    auto it = had.find(key(m.positions[v]));
    if (it != had.end() && it->second > 0) it->second--;
    else {
      is_new[v] = 1;
      any_new = true;
    }
  }
  std::vector<uint32_t> identity(m.face_count());
  for (size_t f = 0; f < identity.size(); f++) identity[f] = (uint32_t)f;
  if (!any_new || !(eps > 0)) return identity;
  /* Weld: a grid of eps-sized cells; each new vertex looks at its 27 neighbours. */
  std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
  auto cell = [&](Vec3 p, int dx, int dy, int dz) {
    int64_t x = (int64_t)std::floor(p.x / eps) + dx, y = (int64_t)std::floor(p.y / eps) + dy, z = (int64_t)std::floor(p.z / eps) + dz;
    return ((uint64_t)(x & 0x1FFFFF) << 42) | ((uint64_t)(y & 0x1FFFFF) << 21) | (uint64_t)(z & 0x1FFFFF);
  };
  for (uint32_t v = 0; v < nv; v++) grid[cell(m.positions[v], 0, 0, 0)].push_back(v);
  std::vector<uint32_t> to(nv);
  for (uint32_t v = 0; v < nv; v++) to[v] = v;
  bool welded = false;
  for (uint32_t v = 0; v < nv; v++) {
    if (!is_new[v]) continue;
    uint32_t best = v;
    for (int dx = -1; dx <= 1; dx++)
      for (int dy = -1; dy <= 1; dy++)
        for (int dz = -1; dz <= 1; dz++) {
          auto it = grid.find(cell(m.positions[v], dx, dy, dz));
          if (it == grid.end()) continue;
          for (uint32_t u : it->second) {
            if (u == v || length(m.positions[u] - m.positions[v]) > eps) continue;
            /* Prefer an old vertex, then the lowest index (new ones settle in order). */
            bool better = best == v || (!is_new[u] && is_new[best]) || (is_new[u] == is_new[best] && u < best);
            if (better && (!is_new[u] || u < v)) best = u;
          }
        }
    if (best != v) {
      to[v] = to[best];
      welded = true;
    }
  }
  /* Rebuild the faces through the weld, dropping repeats and collapsed faces. */
  std::vector<std::vector<uint32_t>> loops(m.face_count());
  std::vector<std::vector<Vec2>> luvs(m.face_count());
  const bool has_uv = m.has_uvs();
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t b0 = m.face_offsets[f];
    for (uint32_t i = 0; i < m.face_size(f); i++) {
      uint32_t v = to[m.face_verts(f)[i]];
      if (!loops[f].empty() && loops[f].back() == v) continue;
      loops[f].push_back(v);
      if (has_uv) luvs[f].push_back(m.uvs[b0 + i]);
    }
    while (loops[f].size() > 1 && loops[f].front() == loops[f].back()) {
      loops[f].pop_back();
      if (has_uv) luvs[f].pop_back();
    }
    /* Out and straight back (a b a): a spike with no area, left where a stretched
     * face's moved side landed on its own far side. Both corners go. */
    for (bool again = true; again && loops[f].size() >= 3;) {
      again = false;
      auto &lp = loops[f];
      const size_t n = lp.size();
      for (size_t i = 0; i < n; i++) {
        const size_t prev = (i + n - 1) % n, next = (i + 1) % n;
        if (lp[prev] != lp[next]) continue;
        /* Remove the tip and one copy of the corner it returns to. */
        size_t first = std::min(i, next), second = std::max(i, next);
        lp.erase(lp.begin() + (long)second);
        lp.erase(lp.begin() + (long)first);
        if (has_uv) {
          luvs[f].erase(luvs[f].begin() + (long)second);
          luvs[f].erase(luvs[f].begin() + (long)first);
        }
        again = true;
        break;
      }
    }
  }
  /* Opposite twins: the same corners, reversed. */
  std::map<std::vector<uint32_t>, std::vector<uint32_t>> by_set;
  for (size_t f = 0; f < loops.size(); f++) {
    if (loops[f].size() < 3) continue;
    std::vector<uint32_t> s = loops[f];
    std::sort(s.begin(), s.end());
    by_set[s].push_back((uint32_t)f);
  }
  std::vector<uint8_t> drop(loops.size(), 0);
  for (auto &[s, faces] : by_set) {
    if (faces.size() < 2) continue;
    for (size_t i = 0; i < faces.size(); i++)
      for (size_t j = i + 1; j < faces.size(); j++) {
        uint32_t a = faces[i], b = faces[j];
        if (drop[a] || drop[b] || loops[a].size() != loops[b].size()) continue;
        /* Reversed cyclic order: b read backwards is a rotation of a. */
        const auto &la = loops[a], &lb = loops[b];
        const size_t n = la.size();
        size_t start = std::find(lb.begin(), lb.end(), la[0]) - lb.begin();
        bool reversed = start < n;
        for (size_t k = 0; reversed && k < n; k++) reversed = la[k] == lb[(start + n - k) % n];
        if (reversed) drop[a] = drop[b] = 1;
      }
  }
  bool changed = welded;
  for (size_t f = 0; f < loops.size(); f++) changed = changed || drop[f] || loops[f].size() != m.face_size(f);
  if (!changed) return identity;
  FaceBuilder fb(m);
  std::vector<uint32_t> remap(m.face_count(), UINT32_MAX);
  for (size_t f = 0; f < loops.size(); f++) {
    if (drop[f] || loops[f].size() < 3) continue;
    remap[f] = (uint32_t)(fb.offs.size() - 1);
    fb.add(loops[f].data(), loops[f].size(), fb.has_uv ? luvs[f].data() : nullptr, m.material_of(f), m.smooth_of(f), f);
  }
  fb.commit(m);
  remove_loose_verts(m);
  return remap;
}

void remap_selection(std::vector<uint8_t> &sel, const std::vector<uint32_t> &remap, size_t faces) {
  std::vector<uint8_t> out(faces, 0);
  for (size_t f = 0; f < sel.size() && f < remap.size(); f++)
    if (sel[f] && remap[f] != UINT32_MAX && remap[f] < faces) out[remap[f]] = 1;
  sel = std::move(out);
}

/* Blender's Dissolve Degenerate for faces flattened onto a line (a side a push
 * or pull has reduced to no width): the face goes and its corners are threaded
 * into the face across its longest edge, so every edge keeps two faces and no
 * zero-area face is left to flicker or turn inside out. Returns faces removed. */
size_t dissolve_line_faces(Mesh &m, std::vector<uint8_t> &face_sel, float eps, const std::vector<Vec3> &old) {
  /* Only faces this operation changed (a corner moved or new), never the selection
   * itself: slivers that were there before are the user's to keep. */
  auto changed = [&](uint32_t v) { return v >= old.size() || length(m.positions[v] - old[v]) > eps * 1e-3f; };
  size_t removed = 0;
  for (int round = 0; round < 64; round++) {
    size_t victim = SIZE_MAX;
    uint32_t ea = 0, eb = 0;
    for (size_t f = 0; f < m.face_count() && victim == SIZE_MAX; f++) {
      const uint32_t n = m.face_size(f), *v = m.face_verts(f);
      if (n < 3 || (f < face_sel.size() && face_sel[f])) continue;
      bool any = false;
      for (uint32_t i = 0; i < n; i++) any = any || changed(v[i]);
      if (!any) continue;
      /* The longest edge, and every corner within eps of its line. */
      float best = -1;
      uint32_t bi = 0;
      for (uint32_t i = 0; i < n; i++) {
        const float l = length(m.positions[v[(i + 1) % n]] - m.positions[v[i]]);
        if (l > best) best = l, bi = i;
      }
      if (best < eps) continue;
      const Vec3 a = m.positions[v[bi]], d = (m.positions[v[(bi + 1) % n]] - a) / best;
      bool line = true;
      for (uint32_t i = 0; i < n && line; i++) {
        const Vec3 q = m.positions[v[i]] - a;
        line = length(q - d * dot(q, d)) < eps;
      }
      if (!line) continue;
      victim = f;
      ea = v[bi];
      eb = v[(bi + 1) % n];
    }
    if (victim == SIZE_MAX) break;
    /* The face across the long edge (it runs eb -> ea there). */
    size_t across = SIZE_MAX;
    uint32_t at = 0;
    for (size_t g = 0; g < m.face_count() && across == SIZE_MAX; g++) {
      if (g == victim) continue;
      const uint32_t n = m.face_size(g), *v = m.face_verts(g);
      for (uint32_t i = 0; i < n; i++)
        if (v[i] == eb && v[(i + 1) % n] == ea) {
          across = g;
          at = i;
          break;
        }
    }
    /* The rest of the flattened face, from eb round to ea. */
    const uint32_t vn = m.face_size(victim), *vv = m.face_verts(victim);
    uint32_t start = 0;
    for (uint32_t i = 0; i < vn; i++)
      if (vv[i] == eb) start = i;
    std::vector<uint32_t> path;
    for (uint32_t k = 1; k + 1 < vn; k++) path.push_back(vv[(start + k) % vn]);
    /* They join the face across the edge, so their UVs are read off it (they lie on its outline). */
    std::vector<Vec2> path_uv;
    if (m.has_uvs() && across != SIZE_MAX)
      for (uint32_t p : path) path_uv.push_back(face_uv_at(m, across, m.positions[p]));
    FaceBuilder fb(m);
    std::vector<uint8_t> sel;
    for (size_t g = 0; g < m.face_count(); g++) {
      if (g == victim) continue;
      const uint32_t n = m.face_size(g), *v = m.face_verts(g), b0 = m.face_offsets[g];
      std::vector<uint32_t> loop;
      std::vector<Vec2> uv;
      for (uint32_t i = 0; i < n; i++) {
        loop.push_back(v[i]);
        if (fb.has_uv) uv.push_back(m.uvs[b0 + i]);
        if (g == across && i == at)
          for (size_t k = 0; k < path.size(); k++) {
            loop.push_back(path[k]);
            if (fb.has_uv) uv.push_back(path_uv[k]);
          }
      }
      fb.add(loop.data(), loop.size(), fb.has_uv ? uv.data() : nullptr, m.material_of(g), m.smooth_of(g), g);
      sel.push_back(g < face_sel.size() ? face_sel[g] : 0);
    }
    fb.commit(m);
    face_sel = std::move(sel);
    removed++;
  }
  if (removed) m.touch();
  return removed;
}

/* Push Through, then a weld: new corners landing on old ones merge and the spikes
 * that leaves go (a cut reaching the face's own edge left a fold there). Faces
 * flattened onto a line are not dissolved here: on curved exits that made more
 * overlaps than it removed. */
bool push_through(Mesh &m, std::vector<uint8_t> &face_sel, int segments, std::string *err) {
  const std::vector<Vec3> old = m.positions;
  if (!push_through_raw(m, face_sel, segments, err)) return false;
  const float weld = 5e-4f * mesh_scale(m);
  remap_selection(face_sel, tidy_new_geometry(m, old, weld), m.face_count());
  m.touch();
  return true;
}


PushPullLimits push_pull_limits(const Mesh &m, const std::vector<uint8_t> &face_sel) {
  PushPullLimits lim;
  std::vector<Region> regions = face_regions(m, face_sel);
  if (regions.size() != 1 || regions[0].loops.size() != 1) return lim;
  const Region &r = regions[0];
  /* The nearest surface behind and in front of the region: Push/Pull stops
   * there rather than passing through the mesh (which would turn it inside
   * out or make it intersect itself). */
  RegionRays down = cast_region(m, r, -r.normal, true);
  RegionRays up = cast_region(m, r, r.normal, false);
  /* Hits right at the start are the region's own neighbours (a corner on the
   * face next to it), not something in the way. */
  const float near = 1e-3f * mesh_scale(m);
  for (float t : down.t)
    if (t > near && (lim.behind < 0 || t < lim.behind)) lim.behind = t;
  for (float t : up.t)
    if (t > near && (lim.ahead < 0 || t < lim.ahead)) lim.ahead = t;
  {
    const float tol = 1e-4f * mesh_scale(m);
    const float sb = sweep_limit(m, r, -r.normal, tol), sa = sweep_limit(m, r, r.normal, tol);
    lim.behind_sweep = sb;
    if (sb > 0 && (lim.behind < 0 || sb < lim.behind)) lim.behind = sb;
    if (sa > 0 && (lim.ahead < 0 || sa < lim.ahead)) lim.ahead = sa;
  }
  /* A face whose every side continues into a coplanar wall (the whole top of a
   * box) just moves; holes and joins are for faces inside a larger surface. */
  EdgeFaces ef(m);
  bool inside_surface = false;
  const std::vector<uint32_t> &L = r.loops[0];
  std::vector<uint8_t> in_region(m.face_count(), 0);
  for (uint32_t f : r.faces) in_region[f] = 1;
  for (size_t i = 0; i < L.size(); i++)
    for (uint32_t g : ef.at(L[i], L[(i + 1) % L.size()]))
      if (!in_region[g] && std::fabs(dot(m.face_normal(g), r.normal)) > 0.01f) inside_surface = true;
  if (!inside_surface) return lim;
  /* Push: the far side, where every ray leaves the object. */
  bool ok = !down.verts.empty();
  float tmin = 1e30f;
  for (size_t i = 0; i < down.verts.size(); i++) {
    ok = ok && down.t[i] > near && down.facing[i];
    tmin = std::min(tmin, down.t[i]);
  }
  if (ok) lim.through = tmin;
  /* Pull: a face of the mesh in front, facing back (all rays on one face). */
  ok = !up.verts.empty();
  tmin = 1e30f;
  for (size_t i = 0; i < up.verts.size(); i++) {
    ok = ok && up.t[i] > near && up.facing[i] && up.face[i] == up.face[0];
    tmin = std::min(tmin, up.t[i]);
  }
  if (ok) {
    lim.contact = tmin;
    lim.contact_face = up.face[0];
  }
  return lim;
}

/* Texture upkeep for Push/Pull (task 0436). A neighbour whose corners slide with the region is stretched or shrunk,
 * so its moved corners take their UVs from the neighbour's own mapping (the affine map fitted to its corners before
 * the move): the texel density stays and the texture doesn't smear. Fits come first, the move, then the update. */
struct NeighbourFit {
  uint32_t face;
  UvAffine fit;
};

static std::vector<NeighbourFit> neighbour_fits(const Mesh &m, const std::vector<uint8_t> &in_region, const std::unordered_set<uint32_t> &moving) {
  std::vector<NeighbourFit> out;
  if (!m.has_uvs()) return out;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (in_region[f]) continue;
    bool touched = false;
    for (uint32_t k = 0; k < m.face_size(f) && !touched; k++) touched = moving.count(m.face_verts(f)[k]) > 0;
    if (!touched) continue;
    const UvAffine fit = face_uv_affine(m, f);
    if (fit.ok) out.push_back({(uint32_t)f, fit});
  }
  return out;
}

static void restretch_uvs(Mesh &m, const std::vector<NeighbourFit> &fits, const std::unordered_set<uint32_t> &moving) {
  for (const NeighbourFit &nf : fits)
    for (uint32_t k = 0; k < m.face_size(nf.face); k++) {
      const uint32_t v = m.face_verts(nf.face)[k];
      if (moving.count(v)) m.uvs[m.face_offsets[nf.face] + k] = nf.fit.at(m.positions[v]);
    }
}

/* The strip of a pulled side wall (a, b, b', a'), UVs from the region face it leaves. */
static void side_wall_uvs(const Mesh &m, const EdgeFaces &ef, const std::vector<uint8_t> &in_region, Vec3 normal, uint32_t a, uint32_t b, uint32_t a2,
                          uint32_t b2, Vec2 out[4]) {
  const uint32_t g = region_face_on(ef, in_region, a, b);
  if (g == UINT32_MAX) return;
  const float travel_a = dot(m.positions[a2] - m.positions[a], normal), travel_b = dot(m.positions[b2] - m.positions[b], normal);
  wall_uvs(m, g, a, b, 0.0f, 0.0f, travel_a, travel_b, out);
}

/* UVs for the two corners a stretched neighbour gains: its mapping carries on across the strip the region left. The
 * fit is taken once a face (fit / have_fit), from its corners as they were; a degenerate one is read off the face. */
static void extended_corner_uvs(const Mesh &m, size_t f, UvAffine &fit, bool &have_fit, uint32_t v1, uint32_t v2, std::vector<Vec2> &uv) {
  if (!have_fit) fit = face_uv_affine(m, f), have_fit = true;
  for (uint32_t w : {v1, v2}) uv.push_back(fit.ok ? fit.at(m.positions[w]) : face_uv_at(m, f, m.positions[w]));
}

static bool push_pull_impl(Mesh &m, std::vector<uint8_t> &face_sel, float distance, bool merge_coplanar, PushPullResult *result, std::string *err,
                           int depth = 0) {
  if (result) *result = PushPullResult::Moved;
  face_sel.resize(m.face_count(), 0);
  std::vector<Region> regions = face_regions(m, face_sel);
  if (regions.size() != 1 || regions[0].loops.size() != 1) {
    if (err) *err = "Push/Pull works on one face (or one connected group of faces)";
    return false;
  }
  if (!std::isfinite(distance)) {
    if (err) *err = "Push/Pull: the distance must be a finite number";
    return false;
  }
  if (std::fabs(distance) < 1e-7f) return true;
  const Region r = regions[0];
  const float scale = mesh_scale(m);
  /* Far from the origin a float can't tell nearby positions apart (2 cm steps
   * at 200 km): tolerances grow with that, and a move smaller than a few
   * steps can't be represented, so it does nothing. */
  float extent = 0.0f;
  for (Vec3 p : m.positions) extent = std::max({extent, std::fabs(p.x), std::fabs(p.y), std::fabs(p.z)});
  const float ulp = extent * 1.2e-7f;
  if (std::fabs(distance) < 8.0f * ulp) return true;
  PushPullLimits lim = push_pull_limits(m, face_sel);
  const float snap = std::max(1e-3f * scale, 8.0f * ulp);
  /* What the result is checked against: new geometry is welded to what was
   * there, and a closed solid must stay closed. */
  const std::vector<Vec3> old_positions = m.positions;
  const bool was_closed = closed_manifold(m);
  const size_t slivers_before = sliver_faces(m, scale);
  const float weld = std::max(5e-4f * scale, 4.0f * ulp);  // cuts on curved faces land a hair off existing corners
  /* Pushed to (or past) the far side: a hole, cut into the exit face at its
   * own angle (SketchUp makes a hole when the push meets the back face). */
  if (distance < 0 && lim.through > 0 && -distance >= lim.through - snap) {
    Mesh before = m;
    std::vector<uint8_t> sel_before = face_sel;
    const size_t overlaps_before = m.face_count() < 20000 ? overlapping_faces(m) : 0;
    if (push_through(m, face_sel, 1, err)) {
      remap_selection(face_sel, tidy_new_geometry(m, old_positions, weld), m.face_count());
      /* A curved exit the cut could not open cleanly leaves faces lying on the opening. */
      const bool doubled = before.face_count() < 20000 && overlapping_faces(m) > overlaps_before;
      if ((!was_closed || closed_manifold(m)) && sliver_faces(m, scale) <= slivers_before && !doubled) {
        if (result) *result = PushPullResult::Hole;
        m.touch();
        return true;
      }
    }
    m = std::move(before);  // no clean hole there: stop at the far side instead
    face_sel = std::move(sel_before);
    if (err) err->clear();
  }
  /* New positions: along the normal, or, when pulled onto a face in front,
   * each vertex lands on that face where its ray meets it (any angle). */
  std::unordered_map<uint32_t, Vec3> target;
  bool joining = distance > 0 && lim.contact > 0 && distance >= lim.contact - snap && (lim.ahead < 0 || lim.ahead >= lim.contact - snap);
  EdgeFaces ef(m);
  std::vector<uint8_t> in_region(m.face_count(), 0);
  for (uint32_t f : r.faces) in_region[f] = 1;
  /* Neighbours that lean over the region (a wedge's slanted face, a sheared
   * box): a wall pushed in along the normal would come out through them and
   * turn the solid inside out, so the corners slide instead (below). */
  bool exits = false;
  if (distance < 0 && !joining) {
    /* On a non-manifold edge (a fin on it, a second solid sharing it) only the faces that
     * carry the surface on across it count - they run the edge the other way to the region's
     * face - and it leans only when all of those do. */
    auto dir_in = [&](uint32_t f, uint32_t a, uint32_t b) {
      const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
      for (uint32_t k = 0; k < n; k++) {
        if (fv[k] == a && fv[(k + 1) % n] == b) return 1;
        if (fv[k] == b && fv[(k + 1) % n] == a) return -1;
      }
      return 0;
    };
    const std::vector<uint32_t> &L = r.loops[0];
    for (size_t i = 0; i < L.size() && !exits; i++) {
      const uint32_t a = L[i], b = L[(i + 1) % L.size()];
      const auto fs = ef.at(a, b);
      int region_dir = 0;
      for (uint32_t g : fs)
        if (in_region[g]) region_dir = dir_in(g, a, b);
      std::vector<uint32_t> across;
      for (uint32_t g : fs)
        if (!in_region[g] && region_dir != 0 && dir_in(g, a, b) == -region_dir) across.push_back(g);
      if (across.empty())
        for (uint32_t g : fs)
          if (!in_region[g]) across.push_back(g);
      bool all_lean = !across.empty();
      for (uint32_t g : across) all_lean = all_lean && dot(-r.normal, m.face_normal(g)) > 0.02f;
      if (all_lean) exits = true;
    }
  }
  /* Flush: walls beside the region that run the way it moves (a pulled block
   * pushed back down, a pocket pulled back up, the next block's side) end
   * at some distance. There the region is level with the surface they lead
   * to, and those walls have no height left: it goes exactly there, the
   * walls vanish and the faces merge back (SketchUp). Asked for more, it
   * carries on from there as a second step, so no wall is ever turned
   * inside out and no hair-thin wall or doubled face is left behind. */
  bool to_flush = false;
  bool flat_region = true;  // flush steps only for a flat selection (a curved one has no single plane to be level with)
  for (uint32_t f : r.faces) flat_region = flat_region && dot(normalize(m.face_normal(f)), r.normal) > 0.9999f;
  if (!exits && !joining && depth < 8 && flat_region) {
    const Vec3 dir = r.normal * (distance > 0 ? 1.0f : -1.0f);
    float flush = -1.0f;
    const std::vector<uint32_t> &L = r.loops[0];
    const std::unordered_set<uint32_t> outline_set(L.begin(), L.end());
    /* Side walls: faces at the outline (along a side or at a corner) that contain the direction. */
    for (size_t g = 0; g < m.face_count(); g++) {
      if (in_region[g] || std::fabs(dot(normalize(m.face_normal(g)), r.normal)) > 0.01f) continue;
      uint32_t at = UINT32_MAX;
      for (uint32_t k = 0; k < m.face_size(g) && at == UINT32_MAX; k++)
        if (outline_set.count(m.face_verts(g)[k])) at = m.face_verts(g)[k];
      if (at == UINT32_MAX) continue;
      float ext = 0.0f;
      for (uint32_t k = 0; k < m.face_size(g); k++) ext = std::max(ext, dot(m.positions[m.face_verts(g)[k]] - m.positions[at], dir));
      if (ext > 2.0f * snap && (flush < 0 || ext < flush)) flush = ext;
    }
    const float other = distance < 0 ? lim.behind : lim.ahead;  // the surface beyond: the usual stop
    if (flush > 0 && (other < 0 || flush < other - 2.0f * snap)) {
      if (std::fabs(distance) > flush + snap) {
        const float first = distance > 0 ? flush : -flush;
        if (!push_pull_impl(m, face_sel, first, merge_coplanar, result, err, depth + 1)) return false;
        PushPullResult rest = PushPullResult::Moved;
        std::string e2;
        std::vector<uint8_t> keep = face_sel;
        const size_t nsel = std::count(face_sel.begin(), face_sel.end(), 1);
        if (nsel && push_pull_impl(m, face_sel, distance - first, merge_coplanar, &rest, &e2, depth + 1)) {
          if (result && rest != PushPullResult::Moved) *result = rest;
        }
        else face_sel = keep;  // nothing more to do from there (merged away, or blocked)
        m.touch();
        return true;
      }
      if (std::fabs(distance) >= flush - snap) {
        distance = distance > 0 ? flush : -flush;
        to_flush = true;
      }
    }
  }
  /* Otherwise never through the mesh: a push stops just short of the surface
   * behind (the far side), a pull just short of one in front - passing them
   * would turn the solid inside out or make it cut through itself. */
  if (!to_flush) {
    if (distance < 0 && !exits && lim.behind > 0) distance = std::max(distance, -std::max(0.0f, lim.behind - 2.0f * snap));
    if (distance > 0 && !joining && lim.ahead > 0) distance = std::min(distance, std::max(0.0f, lim.ahead - 2.0f * snap));
  }
  if (std::fabs(distance) < 1e-7f) return true;
  if (joining) {
    RegionRays up = cast_region(m, r, r.normal, false);
    const Vec3 nT = m.face_normal(lim.contact_face), pT = m.positions[m.face_verts(lim.contact_face)[0]];
    for (uint32_t v : up.verts) {
      /* Exact intersection with the target plane (the ray cast started off the vertex). */
      float denom = dot(r.normal, nT);
      float tt = std::fabs(denom) > 1e-8f ? dot(pT - m.positions[v], nT) / denom : 0.0f;
      target[v] = m.positions[v] + r.normal * tt;
    }
  }
  const Vec3 dvec = r.normal * distance;
  auto moved = [&](uint32_t v) {
    auto it = target.find(v);
    return it != target.end() ? it->second : m.positions[v] + dvec;
  };
  /* Leaning neighbours: the region moves the way Blender's face move does -
   * inner corners along the normal, each outline corner sliding within the
   * planes of the faces around it, so every neighbour keeps its plane. */
  if (exits) {
    const std::vector<uint32_t> &L = r.loops[0];
    {
      std::unordered_set<uint64_t> region_edges;
      std::unordered_set<uint32_t> region_verts;
      for (uint32_t f : r.faces)
        for (uint32_t i = 0; i < m.face_size(f); i++) {
          region_edges.insert(Mesh::edge_key(m.face_verts(f)[i], m.face_verts(f)[(i + 1) % m.face_size(f)]));
          region_verts.insert(m.face_verts(f)[i]);
        }
      std::unordered_set<uint32_t> outline(L.begin(), L.end());
      /* Each outline corner keeps to the planes of the unselected faces
       * around it: along the one plane, or the line where two meet (the edge
       * between them). `step` is its move per unit of push along the normal. */
      std::unordered_map<uint32_t, std::vector<Vec3>> planes;
      for (size_t f = 0; f < m.face_count(); f++) {
        if (in_region[f]) continue;
        for (uint32_t i = 0; i < m.face_size(f); i++) {
          const uint32_t v = m.face_verts(f)[i];
          if (!outline.count(v)) continue;
          const Vec3 nf = m.face_normal(f);
          auto &ps = planes[v];
          bool dup = false;
          for (Vec3 q : ps) dup = dup || std::fabs(dot(q, nf)) > 0.9999f;
          if (!dup) ps.push_back(nf);
        }
      }
      bool ok = true;
      std::unordered_map<uint32_t, Vec3> step;
      for (uint32_t v : L) {
        const auto &ps = planes[v];
        Vec3 t;
        if (ps.size() == 1) t = r.normal - ps[0] * dot(r.normal, ps[0]);
        else if (ps.size() >= 2) t = cross(ps[0], ps[1]);
        else { ok = false; break; }
        const float tn = dot(t, r.normal);
        if (std::fabs(tn) < 1e-3f * length(t) || length(t) < 1e-6f) { ok = false; break; }
        t = t / tn;  // one unit along the normal
        if (length(t) > 20.0f) { ok = false; break; }  // a plane almost along the normal: corners would fly sideways
        for (size_t k = 2; k < ps.size() && ok; k++) ok = std::fabs(dot(t, ps[k])) < 1e-3f * length(t);
        step[v] = t;
      }
      /* How far before a corner would slide past the end of an edge leaving it. */
      float reach = 1e30f;
      if (ok)
        for (const auto &e : m.edge_cache()) {
          if (region_edges.count(Mesh::edge_key(e.first, e.second))) continue;
          for (int k = 0; k < 2; k++) {
            const uint32_t v = k ? e.second : e.first, w = k ? e.first : e.second;
            if (!outline.count(v)) continue;
            const float along = dot(m.positions[w] - m.positions[v], r.normal);
            if (along < 0.0f) reach = std::min(reach, -along);
          }
        }
      if (!ok) {
        if (err) *err = "Push/Pull: the faces around the selection lean over it, so pushing it in would turn the solid inside out";
        return false;
      }
      /* Only what lies inside the swept outline stops it: the corner rays hit
       * the leaning neighbours at once, but those slide along. */
      const float d = std::max(distance, -std::max(0.0f, std::min(reach, lim.behind_sweep > 0 ? lim.behind_sweep : 1e30f) - 2.0f * snap));
      if (std::fabs(d) < 1e-7f) return true;
      std::vector<Vec3> to;
      std::vector<uint32_t> which;
      for (uint32_t v : region_verts) {
        Vec3 p = m.positions[v];
        p = outline.count(v) ? p + step[v] * d : p + r.normal * d;
        which.push_back(v);
        to.push_back(p);
      }
      const std::vector<NeighbourFit> fits = neighbour_fits(m, in_region, region_verts);
      for (size_t i = 0; i < which.size(); i++) m.positions[which[i]] = to[i];
      restretch_uvs(m, fits, region_verts);
      if (result) *result = PushPullResult::Moved;
      m.touch();
      return true;
    }
  }
  /* Every face around the outline (along its sides and at its corners) contains
   * the direction, and every side has one: no wall is needed anywhere, so the
   * region's corners simply slide and those faces stretch or shrink with them
   * (Blender's move along the normal). Inserting moved copies instead left the
   * old corners in faces that touch the outline only at a corner - a fold that
   * lay outside the solid, on top of other faces. */
  if (!joining) {
    const std::vector<uint32_t> &L = r.loops[0];
    const std::unordered_set<uint32_t> outline_set(L.begin(), L.end());
    bool slide = true;
    for (size_t i = 0; i < L.size() && slide; i++) {
      bool has = false;
      for (uint32_t g : ef.at(L[i], L[(i + 1) % L.size()])) has = has || !in_region[g];
      slide = has;
    }
    for (size_t g = 0; g < m.face_count() && slide; g++) {
      if (in_region[g]) continue;
      bool touches = false;
      for (uint32_t k = 0; k < m.face_size(g) && !touches; k++) touches = outline_set.count(m.face_verts(g)[k]) > 0;
      if (touches && std::fabs(dot(normalize(m.face_normal(g)), r.normal)) > 1e-3f) slide = false;
    }
    if (slide && (merge_coplanar || dot(dvec, r.normal) < 0.0f)) {
      std::unordered_set<uint32_t> rv;
      for (uint32_t f : r.faces)
        for (uint32_t i = 0; i < m.face_size(f); i++) rv.insert(m.face_verts(f)[i]);
      const std::vector<NeighbourFit> fits = neighbour_fits(m, in_region, rv);
      for (uint32_t v : rv) m.positions[v] += dvec;
      restretch_uvs(m, fits, rv);
      m.touch();
      const size_t keep_faces = m.face_count();
      remap_selection(face_sel, tidy_new_geometry(m, old_positions, weld), m.face_count());
      dissolve_line_faces(m, face_sel, weld, old_positions);
      if (result) *result = m.face_count() < keep_faces && std::count(face_sel.begin(), face_sel.end(), 1) == 0 ? PushPullResult::Hole : PushPullResult::Moved;
      m.touch();
      return true;
    }
  }
  std::unordered_map<uint32_t, uint32_t> newv;
  for (uint32_t f : r.faces)
    for (uint32_t i = 0; i < m.face_size(f); i++) {
      uint32_t v = m.face_verts(f)[i];
      if (!newv.count(v)) newv[v] = UINT32_MAX;
    }
  for (auto &[v, nv] : newv) nv = m.add_vert(moved(v));
  /* Each side of the outline: a new wall, or - when the face beyond that side
   * lies in the wall's plane - the side's moved copy is inserted into that
   * face, which stretches or shrinks (SketchUp merges coplanar faces). */
  const std::vector<uint32_t> &L = r.loops[0];
  std::unordered_map<uint64_t, std::pair<uint32_t, uint32_t>> insert;  // directed edge in the neighbour -> (b', a')
  struct Wall { uint32_t v[4]; int mat; Vec2 t[4]; uint32_t source; };
  std::vector<Wall> walls;
  std::unordered_set<uint32_t> touched;
  struct Side {
    uint32_t a, b, N;
    bool in_plane, coplanar, skip;
  };
  std::vector<Side> sides;
  for (size_t i = 0; i < L.size(); i++) {
    uint32_t a = L[i], b = L[(i + 1) % L.size()];
    uint32_t N = UINT32_MAX;
    for (uint32_t g : ef.at(a, b))
      if (!in_region[g]) N = g;
    /* A side along the push direction would get a wall with no area: the side
     * just slides along itself, so its neighbour stretches even with Ctrl. */
    const Vec3 pa = m.positions[a], pb = m.positions[b], qa = m.positions[newv[a]], qb = m.positions[newv[b]];
    const float side = length(pb - pa), travel = std::max(length(qa - pa), length(qb - pb));
    const bool flat_wall = length(cross(qa - pb, qb - pa)) * 0.5f < 1e-4f * side * travel;
    Side sd{a, b, N, false, false, flat_wall && N == UINT32_MAX};  // an open edge sliding along itself: no wall needed
    if (!sd.skip && N != UINT32_MAX) {
      Vec3 nN = m.face_normal(N), pN = m.positions[a];
      sd.in_plane = std::fabs(dot(m.positions[newv[a]] - pN, nN)) < snap && std::fabs(dot(m.positions[newv[b]] - pN, nN)) < snap;
      /* Moving into the neighbour's own area (a push along a coplanar side): a new
       * wall would lie on top of it - two faces in one place. The neighbour shrinks
       * instead, even with Merge Coplanar off. */
      const Vec3 into = m.face_center(N) - (pa + pb) * 0.5f;
      const bool onto_neighbour = sd.in_plane && dot(dvec, into) > 0.0f;
      sd.coplanar = sd.in_plane && (merge_coplanar || flat_wall || onto_neighbour);
    }
    sides.push_back(sd);
  }
  /* A neighbour that stretches along one side stretches along all of its sides that
   * stay in its plane: a separate wall there would cover the strip it grows into. */
  {
    std::unordered_set<uint32_t> stretched;
    for (const Side &sd : sides)
      if (sd.coplanar) stretched.insert(sd.N);
    for (Side &sd : sides)
      if (sd.in_plane && !sd.coplanar && stretched.count(sd.N)) sd.coplanar = true;
  }
  for (const Side &sd : sides) {
    if (sd.skip) continue;
    const uint32_t a = sd.a, b = sd.b, N = sd.N;
    if (sd.coplanar) {
      insert[((uint64_t)b << 32) | a] = {newv[b], newv[a]};
      touched.insert(a);
      touched.insert(b);
      touched.insert(newv[a]);
      touched.insert(newv[b]);
    }
    else {
      int mat = m.material_of(N != UINT32_MAX ? N : r.faces[0]);
      Wall w{{a, b, newv[b], newv[a]}, mat, {}, region_face_on(ef, in_region, a, b)};
      if (m.has_uvs()) side_wall_uvs(m, ef, in_region, r.normal, a, b, newv[a], newv[b], w.t);
      walls.push_back(w);
    }
  }
  FaceBuilder fb(m);
  std::vector<uint32_t> verts;
  std::vector<Vec2> uv;
  std::vector<uint8_t> was_touched;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    const uint32_t n = m.face_size(f), b0 = m.face_offsets[f];
    verts.clear();
    uv.clear();
    bool t = false;
    UvAffine fit;
    bool have_fit = false;
    for (uint32_t i = 0; i < n; i++) {
      uint32_t a = v[i], c = v[(i + 1) % n];
      verts.push_back(in_region[f] ? newv[a] : a);
      if (fb.has_uv) uv.push_back(m.uvs[b0 + i]);
      if (in_region[f]) continue;
      auto it = insert.find(((uint64_t)a << 32) | c);
      if (it == insert.end()) continue;
      verts.push_back(it->second.first);
      verts.push_back(it->second.second);
      if (fb.has_uv) extended_corner_uvs(m, f, fit, have_fit, it->second.first, it->second.second, uv);
      t = true;
    }
    std::vector<uint32_t> cap_corners;
    if (in_region[f] && !fb.layers.empty())
      for (uint32_t i = 0; i < n; ++i) cap_corners.push_back(b0+i);
    fb.add(verts.data(), verts.size(), fb.has_uv ? uv.data() : nullptr, m.material_of(f), m.smooth_of(f), f,
           cap_corners.empty() ? nullptr : cap_corners.data());
    was_touched.push_back(t);
  }
  for (const Wall &w : walls) {
    uint32_t corners[]{UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
    if (!fb.layers.empty() && w.source < m.face_count()) {
      for (uint32_t k = m.face_offsets[w.source]; k < m.face_offsets[w.source+1]; ++k) {
        if (m.corner_verts[k] == w.v[0]) corners[0] = corners[3] = k;
        if (m.corner_verts[k] == w.v[1]) corners[1] = corners[2] = k;
      }
    }
    fb.add(w.v, 4, fb.has_uv ? w.t : nullptr, w.mat, -1, w.source, corners);
    was_touched.push_back(0);
  }
  fb.commit(m);
  std::vector<uint32_t> remap;
  /* Stretched faces: drop corners that now sit on a straight line or fold
   * back on themselves (a box top pushed down leaves both kinds). A corner
   * that some other face still uses stays, or the two would no longer share
   * an edge (a T-junction opens the mesh). */
  {
    std::vector<std::vector<uint32_t>> loops(m.face_count());
    std::vector<std::vector<Vec2>> luvs(m.face_count());
    const bool has_uv = m.has_uvs();
    std::unordered_set<uint32_t> pinned;
    for (int round = 0; round < 8; round++) {
      for (size_t f = 0; f < m.face_count(); f++) {
        const uint32_t b0 = m.face_offsets[f];
        std::vector<uint32_t> &loop = loops[f];
        loop.assign(m.face_verts(f), m.face_verts(f) + m.face_size(f));
        if (has_uv) luvs[f].assign(m.uvs.begin() + b0, m.uvs.begin() + b0 + loop.size());
        if (f >= was_touched.size() || !was_touched[f]) continue;
        for (bool changed = true; changed && loop.size() > 2;) {
          changed = false;
          for (size_t i = 0; i < loop.size() && loop.size() > 2; i++) {
            uint32_t p = loop[(i + loop.size() - 1) % loop.size()], v = loop[i], q = loop[(i + 1) % loop.size()];
            if (!touched.count(v) || pinned.count(v)) continue;
            Vec3 e1 = m.positions[v] - m.positions[p], e2 = m.positions[q] - m.positions[v];
            float l1 = length(e1), l2 = length(e2);
            bool degenerate = l1 < snap || l2 < snap || length(cross(e1, e2)) < 1e-4f * l1 * l2;
            if (!degenerate) continue;
            loop.erase(loop.begin() + i);
            if (has_uv) luvs[f].erase(luvs[f].begin() + i);
            changed = true;
            break;
          }
        }
      }
      /* A corner dropped from one face but kept by another must stay everywhere. */
      std::unordered_set<uint32_t> used;
      for (const auto &loop : loops)
        if (loop.size() >= 3) used.insert(loop.begin(), loop.end());
      size_t before = pinned.size();
      for (size_t f = 0; f < m.face_count(); f++) {
        if (loops[f].size() == m.face_size(f)) continue;
        for (uint32_t i = 0; i < m.face_size(f); i++) {
          uint32_t v = m.face_verts(f)[i];
          if (used.count(v) && std::find(loops[f].begin(), loops[f].end(), v) == loops[f].end()) pinned.insert(v);
        }
      }
      if (pinned.size() == before) break;
    }
    FaceBuilder clean(m);
    remap.assign(m.face_count(), UINT32_MAX);
    for (size_t f = 0; f < m.face_count(); f++) {
      if (loops[f].size() < 3) continue;  // squashed flat
      remap[f] = (uint32_t)(clean.offs.size() - 1);
      clean.add(loops[f].data(), loops[f].size(), clean.has_uv ? luvs[f].data() : nullptr, m.material_of(f), m.smooth_of(f), f);
    }
    clean.commit(m);
  }
  remove_loose_verts(m);
  face_sel.assign(m.face_count(), 0);
  for (uint32_t f : r.faces)
    if (f < remap.size() && remap[f] != UINT32_MAX) face_sel[remap[f]] = 1;
  remap_selection(face_sel, tidy_new_geometry(m, old_positions, weld), m.face_count());
  dissolve_line_faces(m, face_sel, weld, old_positions);
  if (result) *result = walls.empty() ? PushPullResult::Moved : PushPullResult::Extruded;
  if (joining) {
    /* The cap now lies on the face in front: join them (an opening there). */
    if (fuse_contacts(m, face_sel) && result) *result = PushPullResult::Joined;
  }
  m.touch();
  return true;
}

/* SketchUp's rule for a free-standing face (nothing attached along its
 * outline, like a rectangle drawn on the ground): Push/Pull makes a closed
 * solid, keeping the original face as its floor (or lid, when pushed). */
bool push_pull(Mesh &m, std::vector<uint8_t> &face_sel, float distance, bool merge_coplanar, PushPullResult *result, std::string *err) {
  face_sel.resize(m.face_count(), 0);
  std::unordered_map<uint64_t, int> uses, sel_uses;
  for (size_t f = 0; f < m.face_count(); f++)
    for (uint32_t k = 0; k < m.face_size(f); k++) {
      const uint64_t e = Mesh::edge_key(m.face_verts(f)[k], m.face_verts(f)[(k + 1) % m.face_size(f)]);
      uses[e]++;
      if (face_sel[f]) sel_uses[e]++;
    }
  /* Free-standing: every edge of the selection's outline belongs to no other face. */
  bool free_standing = !sel_uses.empty() && std::isfinite(distance) && std::fabs(distance) > 0;
  for (auto &kv : sel_uses)
    if (kv.second == 1 && uses[kv.first] != 1) free_standing = false;
  struct Poly {
    std::vector<Vec3> p;
    std::vector<Vec2> t;
    std::vector<std::pair<std::string,std::vector<Vec4>>> colors;
    int mat;
    bool smooth;
  };
  std::vector<Poly> base;
  if (free_standing) {
    const auto layers = valid_corner_layers(m);
    for (size_t f = 0; f < m.face_count(); f++)
      if (face_sel[f]) {
        Poly q;
        for (uint32_t k = 0; k < m.face_size(f); k++) {
          q.p.push_back(m.positions[m.face_verts(f)[k]]);
          if (m.has_uvs()) q.t.push_back(m.uvs[m.face_offsets[f] + k]);
        }
        for (size_t i : layers) {
          const auto &layer = m.color_attributes[i];
          q.colors.push_back({layer.name, {layer.rgba.begin()+m.face_offsets[f],layer.rgba.begin()+m.face_offsets[f+1]}});
        }
        q.mat = m.material_of(f);
        q.smooth = m.smooth_of(f);
        base.push_back(std::move(q));
      }
  }
  PushPullResult res = PushPullResult::Moved;
  if (!push_pull_impl(m, face_sel, distance, merge_coplanar, &res, err)) return false;
  if (result) *result = res;
  if (!free_standing || res != PushPullResult::Extruded) return true;
  /* Close the solid: the original faces come back at their old place, facing
   * away from the solid; pushed (negative), the moved faces were the solid's
   * bottom and turn to face down. */
  const float eps = 1e-5f * std::max(1.0f, mesh_scale(m));
  auto find_or_add = [&](Vec3 p) {
    for (uint32_t v = 0; v < m.vert_count(); v++)
      if (length_sq(m.positions[v] - p) < eps * eps) return v;
    return m.add_vert(p);
  };
  if (distance < 0) {
    std::vector<uint8_t> moved = face_sel;
    moved.resize(m.face_count(), 0);
    flip_faces(m, moved);
  }
  for (Poly &q : base) {
    /* A face with no area (a sliver) gets no copy: it would only add another sliver. */
    Vec3 nw(0.0f);
    for (size_t k = 0; k < q.p.size(); k++) nw += cross(q.p[k] - q.p[0], q.p[(k + 1) % q.p.size()] - q.p[0]);
    if (length(nw) * 0.5f < 1e-9f * mesh_scale(m) * mesh_scale(m)) continue;
    std::vector<uint32_t> fv;
    for (const Vec3 &p : q.p) fv.push_back(find_or_add(p));
    std::vector<Vec2> ft = q.t;
    if (distance > 0) {
      std::reverse(fv.begin(), fv.end());
      std::reverse(ft.begin(), ft.end());
    }
    m.add_face(fv.data(), fv.size(), ft.size() == fv.size() ? ft.data() : nullptr, q.mat);
    for (auto &[name,rgba] : q.colors) {
      const int i = m.find_color(name);
      if (i < 0) continue;
      auto &layer = m.color_attributes[(size_t)i];
      if (distance > 0) std::reverse(rgba.begin(),rgba.end());
      layer.rgba.insert(layer.rgba.end(),rgba.begin(),rgba.end());
      layer.corners.insert(layer.corners.end(),fv.begin(),fv.end());
    }
    if (!m.face_smooth.empty()) m.face_smooth.back() = q.smooth ? 1 : 0;
  }
  face_sel.resize(m.face_count(), 0);
  m.touch();
  return true;
}

bool push_pull_multi(Mesh &m, std::vector<uint8_t> &face_sel, float distance, bool merge_coplanar, bool individual,
                     PushPullResult *result, std::string *error) {
  face_sel.resize(m.face_count(), 0);
  /* The groups: connected through shared edges (or each face alone). */
  std::vector<std::vector<uint32_t>> groups;
  {
    std::unordered_map<uint64_t, std::vector<uint32_t>> by_edge;
    for (size_t f = 0; f < m.face_count(); f++)
      if (face_sel[f])
        for (uint32_t k = 0; k < m.face_size(f); k++) by_edge[Mesh::edge_key(m.face_verts(f)[k], m.face_verts(f)[(k + 1) % m.face_size(f)])].push_back((uint32_t)f);
    std::vector<uint8_t> seen(m.face_count(), 0);
    for (size_t f = 0; f < m.face_count(); f++) {
      if (!face_sel[f] || seen[f]) continue;
      std::vector<uint32_t> g = {(uint32_t)f}, stack = {(uint32_t)f};
      seen[f] = 1;
      while (!individual && !stack.empty()) {
        const uint32_t a = stack.back();
        stack.pop_back();
        for (uint32_t k = 0; k < m.face_size(a); k++)
          for (uint32_t b : by_edge[Mesh::edge_key(m.face_verts(a)[k], m.face_verts(a)[(k + 1) % m.face_size(a)])])
            if (!seen[b]) {
              seen[b] = 1;
              g.push_back(b);
              stack.push_back(b);
            }
      }
      groups.push_back(std::move(g));
    }
  }
  if (groups.size() <= 1) return push_pull(m, face_sel, distance, merge_coplanar, result, error);
  /* Faces are renumbered by each step, so groups are found again by where their faces are. */
  struct Sig {
    Vec3 c, n;
  };
  auto sig = [&](size_t f) { return Sig{m.face_center(f), normalize(m.face_normal(f))}; };
  const float eps = relative_eps(m);
  auto find = [&](const Sig &s) -> size_t {
    for (size_t f = 0; f < m.face_count(); f++)
      if (length(m.face_center(f) - s.c) < eps && dot(normalize(m.face_normal(f)), s.n) > 0.999f) return f;
    return SIZE_MAX;
  };
  std::vector<std::vector<Sig>> gsig;
  for (auto &g : groups) {
    gsig.emplace_back();
    for (uint32_t f : g) gsig.back().push_back(sig(f));
  }
  std::vector<Sig> moved;
  size_t done = 0;
  std::string first_err;
  for (size_t gi = 0; gi < gsig.size(); gi++) {
    std::vector<uint8_t> sel(m.face_count(), 0);
    bool all = true;
    for (const Sig &s : gsig[gi]) {
      const size_t f = find(s);
      if (f == SIZE_MAX) all = false;
      else sel[f] = 1;
    }
    if (!all) continue;  // an earlier step changed this group's faces
    Mesh before = m;
    PushPullResult res = PushPullResult::Moved;
    std::string err;
    if (!push_pull(m, sel, distance, merge_coplanar, &res, &err)) {
      m = std::move(before);
      if (first_err.empty()) first_err = err;
      continue;
    }
    if (!done && result) *result = res;
    done++;
    for (size_t f = 0; f < sel.size() && f < m.face_count(); f++)
      if (sel[f]) moved.push_back(sig(f));
  }
  if (!done) {
    if (error) *error = first_err.empty() ? "none of the selected faces could move" : first_err;
    return false;
  }
  face_sel.assign(m.face_count(), 0);
  for (const Sig &s : moved)
    if (const size_t f = find(s); f != SIZE_MAX) face_sel[f] = 1;
  m.touch();
  return true;
}

/* ===================================================================== */
/* Subdivide, dissolve, connect, collapse                                 */
/* ===================================================================== */

size_t subdivide_edges(Mesh &m, std::vector<uint8_t> &vert_sel, int cuts) {
  cuts = std::max(1, std::min(100, cuts));
  EdgeSplits splits;
  size_t n = 0;
  for (auto &e : selected_edges(m, vert_sel)) {
    for (int k = 1; k <= cuts; k++) {
      float t = k / (float)(cuts + 1);
      uint32_t nv = m.add_vert(lerp(m.positions[e.first], m.positions[e.second], t));
      splits[Mesh::edge_key(e.first, e.second)].push_back({e.first < e.second ? t : 1.0f - t, nv});
    }
    n++;
  }
  apply_edge_splits(m, splits);
  vert_sel.resize(m.vert_count(), 1);  // new vertices join the selection
  m.touch();
  return n;
}

size_t dissolve_edges(Mesh &m, std::vector<uint8_t> &vert_sel) {
  EdgeFaces ef(m);
  const size_t nf = m.face_count();
  std::vector<uint32_t> parent(nf);
  for (size_t i = 0; i < nf; i++) parent[i] = (uint32_t)i;
  std::function<uint32_t(uint32_t)> find = [&](uint32_t x) { return parent[x] == x ? x : parent[x] = find(parent[x]); };
  std::unordered_set<uint32_t> touched;
  size_t dissolved = 0;
  for (auto &e : selected_edges(m, vert_sel)) {
    FaceList fs = ef.at(e.first, e.second);
    if (fs.size() != 2 || fs[0] == fs[1]) continue;
    parent[find(fs[0])] = find(fs[1]);
    touched.insert(e.first);
    touched.insert(e.second);
    dissolved++;
  }
  if (!dissolved) return 0;
  std::map<uint32_t, std::vector<uint32_t>> groups;
  for (size_t f = 0; f < nf; f++) groups[find((uint32_t)f)].push_back((uint32_t)f);
  /* Which groups use each vertex: a corner another group still uses is never dropped (that face
   * would keep it and the two would no longer share their edge). */
  std::unordered_map<uint32_t, uint32_t> owner;  // vertex -> its one group, or UINT32_MAX for several
  for (size_t f = 0; f < nf; f++) {
    const uint32_t r = find((uint32_t)f);
    for (uint32_t i = 0; i < m.face_size(f); i++) {
      auto it = owner.emplace(m.face_verts(f)[i], r).first;
      if (it->second != r) it->second = UINT32_MAX;
    }
  }
  FaceBuilder fb(m);
  for (auto &[root, faces] : groups) {
    if (faces.size() == 1) {
      uint32_t f = faces[0];
      fb.add(m.face_verts(f), m.face_size(f), fb.has_uv ? &m.uvs[m.face_offsets[f]] : nullptr, m.material_of(f), m.smooth_of(f), f);
      continue;
    }
    /* Outline of the merged faces: directed edges whose reverse is not in the group. */
    std::unordered_set<uint64_t> directed;
    auto dkey = [](uint32_t a, uint32_t b) { return ((uint64_t)a << 32) | b; };
    for (uint32_t f : faces)
      for (uint32_t i = 0; i < m.face_size(f); i++) directed.insert(dkey(m.face_verts(f)[i], m.face_verts(f)[(i + 1) % m.face_size(f)]));
    std::unordered_map<uint32_t, uint32_t> next;
    std::unordered_map<uint32_t, Vec2> uv_at;
    std::unordered_map<uint32_t, uint32_t> corner_at;
    bool ok = true;
    for (uint32_t f : faces)
      for (uint32_t i = 0; i < m.face_size(f); i++) {
        uint32_t a = m.face_verts(f)[i], b = m.face_verts(f)[(i + 1) % m.face_size(f)];
        if (fb.has_uv) uv_at[a] = m.uvs[m.face_offsets[f] + i];
        if (directed.count(dkey(b, a))) continue;
        if (next.count(a)) ok = false;
        next[a] = b;
        if (!fb.layers.empty()) corner_at[a] = m.face_offsets[f] + i;
      }
    std::vector<uint32_t> loop;
    if (ok && !next.empty()) {
      uint32_t start = next.begin()->first, v = start;
      do {
        loop.push_back(v);
        v = next[v];
      } while (v != start && loop.size() <= next.size());
      ok = v == start && loop.size() == next.size();
    }
    if (!ok || loop.size() < 3) {  // the faces enclose a hole: keep them
      for (uint32_t f : faces) fb.add(m.face_verts(f), m.face_size(f), fb.has_uv ? &m.uvs[m.face_offsets[f]] : nullptr, m.material_of(f), m.smooth_of(f), f);
      continue;
    }
    /* Blender's "Dissolve Vertices": drop corners left between two edges on a line. */
    std::vector<uint32_t> kept;
    for (size_t i = 0; i < loop.size(); i++) {
      uint32_t p = loop[(i + loop.size() - 1) % loop.size()], v = loop[i], q = loop[(i + 1) % loop.size()];
      if (touched.count(v) && owner[v] == root && loop.size() - (i - kept.size()) > 3) {
        Vec3 a = normalize(m.positions[v] - m.positions[p]), b = normalize(m.positions[q] - m.positions[v]);
        if (dot(a, b) > 0.9999f) continue;
      }
      kept.push_back(v);
    }
    std::vector<Vec2> uv;
    for (uint32_t v : kept) uv.push_back(uv_at[v]);
    std::vector<uint32_t> corners;
    if (!fb.layers.empty()) for (uint32_t v : kept) corners.push_back(corner_at.at(v));
    fb.add(kept.data(), kept.size(), fb.has_uv ? uv.data() : nullptr, m.material_of(faces[0]), m.smooth_of(faces[0]), faces[0], corners.empty() ? nullptr : corners.data());
  }
  fb.commit(m);
  remove_loose_verts(m);
  vert_sel.assign(m.vert_count(), 0);
  m.touch();
  return dissolved;
}

size_t connect_vertices(Mesh &m, std::vector<uint8_t> &vert_sel) {
  FaceBuilder fb(m);
  size_t made = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    const uint32_t n = m.face_size(f), b = m.face_offsets[f];
    int s0 = -1, s1 = -1, count = 0;
    for (uint32_t i = 0; i < n; i++)
      if (v[i] < vert_sel.size() && vert_sel[v[i]]) {
        count++;
        if (s0 < 0) s0 = (int)i; else s1 = (int)i;
      }
    bool adjacent = count == 2 && ((s1 - s0) == 1 || (s0 == 0 && s1 == (int)n - 1));
    if (count != 2 || adjacent) {
      fb.add(v, n, fb.has_uv ? &m.uvs[b] : nullptr, m.material_of(f), m.smooth_of(f), f);
      continue;
    }
    /* Split along s0 - s1 (Blender: J, Connect Vertex Path). */
    for (int part = 0; part < 2; part++) {
      std::vector<uint32_t> pv;
      std::vector<Vec2> pt;
      int from = part == 0 ? s0 : s1, to = part == 0 ? s1 : s0;
      for (int i = from;; i = (i + 1) % (int)n) {
        pv.push_back(v[i]);
        if (fb.has_uv) pt.push_back(m.uvs[b + i]);
        if (i == to) break;
      }
      fb.add(pv.data(), pv.size(), fb.has_uv ? pt.data() : nullptr, m.material_of(f), m.smooth_of(f), f);
    }
    made++;
  }
  fb.commit(m);
  m.touch();
  return made;
}

size_t collapse_edges(Mesh &m, std::vector<uint8_t> &vert_sel) {
  std::vector<uint32_t> parent(m.vert_count());
  for (size_t i = 0; i < parent.size(); i++) parent[i] = (uint32_t)i;
  std::function<uint32_t(uint32_t)> find = [&](uint32_t x) { return parent[x] == x ? x : parent[x] = find(parent[x]); };
  size_t n = 0;
  for (auto &e : selected_edges(m, vert_sel)) {
    parent[find(e.first)] = find(e.second);
    n++;
  }
  if (!n) return 0;
  std::unordered_map<uint32_t, std::pair<Vec3, int>> sum;
  for (uint32_t v = 0; v < m.vert_count(); v++) {
    if (find(v) == v && !(v < vert_sel.size() && vert_sel[v])) continue;
    auto &s = sum[find(v)];
    s.first += m.positions[v];
    s.second++;
  }
  std::vector<uint32_t> target(m.vert_count());
  for (uint32_t v = 0; v < m.vert_count(); v++) target[v] = find(v);
  for (auto &[root, s] : sum) m.positions[root] = s.first / (float)s.second;
  for (size_t i : valid_corner_layers(m))
    for (uint32_t &v : m.color_attributes[i].corners) v = target[v];
  for (uint32_t &v : m.corner_verts) v = target[v];
  cleanup_faces(m);
  remove_loose_verts(m);
  vert_sel.assign(m.vert_count(), 0);
  m.touch();
  return n;
}


/* ===================================================================== */
/* Set Origin (Blender: object/object_transform.cc, ED_object_origin_set)  */
/* ===================================================================== */

Vec3 origin_point(const Mesh &m, OriginPoint mode) {
  if (m.positions.empty()) return Vec3(0.0f);
  if (mode == OriginPoint::BoundsCenter || mode == OriginPoint::BoundsBottom) {
    AABB b;
    for (Vec3 p : m.positions) b.add(p);
    Vec3 c = b.center();
    if (mode == OriginPoint::BoundsBottom) c.y = b.min.y;  // Unity's "pivot at the base"
    return c;
  }
  /* Accumulated in double: large meshes far from the origin lose float precision. */
  double cx = 0, cy = 0, cz = 0, wsum = 0;
  /* Tetrahedra apex and centroids relative to the first vertex: far from the
   * origin the products would cancel. */
  const Vec3 o = m.positions[0];
  if (mode == OriginPoint::VolumeCenter) {
    /* Each triangle with the origin forms a tetrahedron; the signed volumes
     * weight the tetrahedra's centroids (Blender: BKE_mesh_center_of_volume). */
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t *v = m.face_verts(f);
      const Vec3 a = m.positions[v[0]] - o;
      for (uint32_t i = 1; i + 1 < m.face_size(f); i++) {
        const Vec3 b = m.positions[v[i]] - o, c = m.positions[v[i + 1]] - o;
        double vol = (double)dot(a, cross(b, c)) / 6.0;
        Vec3 g = (a + b + c) * 0.25f;
        cx += g.x * vol;
        cy += g.y * vol;
        cz += g.z * vol;
        wsum += vol;
      }
    }
    AABB b;
    for (Vec3 p : m.positions) b.add(p);
    Vec3 e = b.max - b.min;
    double box = (double)std::max(e.x, 1e-6f) * std::max(e.y, 1e-6f) * std::max(e.z, 1e-6f);
    if (std::fabs(wsum) > 1e-6 * box) return o + Vec3((float)(cx / wsum), (float)(cy / wsum), (float)(cz / wsum));
    mode = OriginPoint::SurfaceCenter;  // open or flat: no volume to speak of
    cx = cy = cz = wsum = 0;
  }
  if (mode == OriginPoint::SurfaceCenter) {
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t *v = m.face_verts(f);
      const Vec3 a = m.positions[v[0]];
      for (uint32_t i = 1; i + 1 < m.face_size(f); i++) {
        const Vec3 b = m.positions[v[i]], c = m.positions[v[i + 1]];
        double area = 0.5 * (double)length(cross(b - a, c - a));
        Vec3 g = (a + b + c) * (1.0f / 3.0f);
        cx += g.x * area;
        cy += g.y * area;
        cz += g.z * area;
        wsum += area;
      }
    }
    if (wsum > 0) return Vec3((float)(cx / wsum), (float)(cy / wsum), (float)(cz / wsum));
    cx = cy = cz = 0;
  }
  for (Vec3 p : m.positions) {
    cx += p.x;
    cy += p.y;
    cz += p.z;
  }
  const double n = (double)m.positions.size();
  return Vec3((float)(cx / n), (float)(cy / n), (float)(cz / n));
}

void translate(Mesh &m, Vec3 offset) {
  for (Vec3 &p : m.positions) p += offset;
  m.touch();
}

/* Drawing a closed shape onto a face (SketchUp's Rectangle / Circle on a face,
 * UModeler's drawing tools): the face gets a ring of faces around a new inner
 * face, which can then be pushed or pulled. Points are in mesh space. */
long imprint_loop(Mesh &m, size_t face, const std::vector<Vec3> &pts_in, std::string *error) {
  auto fail = [&](const char *e) {
    if (error) *error = e;
    return -1L;
  };
  if (face >= m.face_count() || pts_in.size() < 3) return fail("a closed shape needs 3 or more points on a face");
  /* A NaN or infinite point passes the inside test (every comparison with it is false) and would poison the faces: refuse. */
  for (const Vec3 &p : pts_in)
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return fail("a point of the shape isn't a number");
  const Vec3 n = normalize(m.face_normal(face));
  const Vec3 p0 = m.positions[m.face_verts(face)[0]];
  const std::vector<uint32_t> outer = face_loop(m, face);
  const float eps = relative_eps(m);
  std::vector<Vec3> pts;
  for (Vec3 p : pts_in) {
    p -= n * dot(p - p0, n);  // onto the face's plane
    if (!inside_loop(m, outer, p, n, eps)) return fail("the shape must lie inside the face it is drawn on");
    pts.push_back(p);
  }
  const int mat = m.material_of(face);
  const bool smooth = m.smooth_of(face);
  /* The ring and the inner face are cut from this face: its corners keep their UVs and the new points take theirs
   * from where they lie in it, so the texture stays put. */
  std::vector<uint32_t> inner;
  for (const Vec3 &p : pts) inner.push_back(m.add_vert(p));
  const std::unordered_map<uint32_t, Vec2> uv_of = ring_uv_table(m, {(uint32_t)face}, inner);
  const size_t first_new = m.face_count();
  std::vector<uint32_t> made;
  const auto layers = valid_corner_layers(m);
  annulus(m, outer, inner, n, mat, made, {(uint32_t)face});
  if (dot(loop_newell(m, inner), n) < 0) std::reverse(inner.begin(), inner.end());
  m.add_face(inner.data(), inner.size(), nullptr, mat);
  append_colors_on_surface(m, layers, {(uint32_t)face}, inner);
  set_uvs_from_vertices(m, first_new, uv_of);
  if (!m.face_smooth.empty())
    for (size_t f = m.face_count() - made.size() - 1; f < m.face_count(); f++) m.face_smooth[f] = smooth ? 1 : 0;
  /* The old face goes; everything after it moves down one. */
  std::vector<uint8_t> drop(m.face_count(), 0);
  drop[face] = 1;
  delete_faces(m, drop);
  m.touch();
  return (long)m.face_count() - 1;  // the new inner face
}

bool point_in_face(const Mesh &m, size_t f, Vec3 p, float eps) {
  if (f >= m.face_count()) return false;
  const Vec3 n = normalize(m.face_normal(f));
  if (std::fabs(dot(p - m.positions[m.face_verts(f)[0]], n)) > eps) return false;
  return inside_loop(m, face_loop(m, f), p, n, eps);
}

/* A path from corner va to corner vb of face f that runs OUTSIDE it, in its
 * plane (an arc drawn onto a rectangle's side): a new face closed by f's own
 * outline between the two corners, sharing those edges with f the other way
 * round. Only where those edges are open (no face on their other side). */
long attach_face(Mesh &m, size_t f, uint32_t va, uint32_t vb, const std::vector<Vec3> &interior) {
  if (f >= m.face_count() || va == vb || interior.empty()) return -1;
  const std::vector<uint32_t> loop = face_loop(m, f);
  const int n = (int)loop.size();
  int ia = -1, ib = -1;
  for (int k = 0; k < n; k++) {
    if (loop[(size_t)k] == va) ia = k;
    if (loop[(size_t)k] == vb) ib = k;
  }
  if (ia < 0 || ib < 0) return -1;
  /* Walk f's outline backwards from vb to va, or from va to vb: whichever is shorter.
   * The new face then runs along those edges the opposite way to f. */
  const int back_b = (ib - ia + n) % n, back_a = (ia - ib + n) % n;
  std::vector<uint32_t> fv;
  std::vector<Vec3> mid = interior;
  uint32_t from = va, to = vb;
  int start = ib, steps = back_b;
  if (back_a < back_b) {
    from = vb, to = va;
    std::reverse(mid.begin(), mid.end());
    start = ia, steps = back_a;
  }
  /* The shared edges must be open, or the result would not be a surface. */
  std::unordered_map<uint64_t, int> uses;
  for (size_t g = 0; g < m.face_count(); g++)
    for (uint32_t k = 0; k < m.face_size(g); k++) uses[Mesh::edge_key(m.face_verts(g)[k], m.face_verts(g)[(k + 1) % m.face_size(g)])]++;
  for (int s = 0; s < steps; s++) {
    const uint32_t a = loop[(size_t)((start - s + n) % n)], b = loop[(size_t)((start - s - 1 + 2 * n) % n)];
    if (uses[Mesh::edge_key(a, b)] != 1) return -1;
  }
  /* The corners shared with f keep their UVs there; the arc lies outside f, so its points continue f's mapping
   * (the affine map fitted to f's corners) instead of being clamped to f's outline. */
  const bool has_uv = m.has_uvs();
  const uint32_t base = m.face_offsets[f];
  auto corner_uv = [&](int k) { return m.uvs[base + (uint32_t)((k % n + n) % n)]; };
  std::vector<Vec2> ft;
  UvAffine fit;
  if (has_uv) fit = face_uv_affine(m, f);
  fv.push_back(from);
  if (has_uv) ft.push_back(corner_uv(from == va ? ia : ib));
  for (const Vec3 &p : mid) {
    fv.push_back(m.add_vert(p));
    if (has_uv) ft.push_back(fit.ok ? fit.at(p) : face_uv_at(m, f, p));
  }
  for (int s = 0; s < steps; s++) {  // to, then back along f
    fv.push_back(loop[(size_t)((start - s + n) % n)]);
    if (has_uv) ft.push_back(corner_uv(start - s));
  }
  (void)to;
  const auto layers = valid_corner_layers(m);
  m.add_face(fv.data(), fv.size(), has_uv ? ft.data() : nullptr, m.material_of(f));
  append_colors_on_surface(m, layers, {(uint32_t)f}, fv);
  if (!m.face_smooth.empty()) m.face_smooth.back() = m.smooth_of(f) ? 1 : 0;
  m.touch();
  return (long)m.face_count() - 1;
}

}  // namespace bl::meshops
