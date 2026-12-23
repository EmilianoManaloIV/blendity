// SPDX-License-Identifier: GPL-2.0-or-later
#include "mesh.h"
#include "mesh_internal.h"
#include "skin_render.h"

#include "../core/core.h"
#include "../core/jobs.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <functional>
#include <numeric>
#include <unordered_map>
#include <unordered_set>

#include "../../extern/mikktspace_shim.hh"

namespace bl {

/* ===================================================================== */
/* Mesh basics                                                            */
/* ===================================================================== */

void Mesh::clear() {
  positions.clear();
  face_offsets.assign(1, 0);
  corner_verts.clear();
  uvs.clear();
  face_material.clear();
  seams.clear();
  face_smooth.clear();
  sharp_edges.clear();
  loose_edges.clear();
  sculpt_mask.clear();  // (task 0238)
  face_group.clear();
  color_attributes.clear();  // (task 0525)
  dropped_colors.clear();
  active_color = render_color = -1;
  touch();
}

void Mesh::add_loose_edge(uint32_t a, uint32_t b) {
  if (a == b) return;
  const uint64_t k = edge_key(a, b);
  auto it = std::lower_bound(loose_edges.begin(), loose_edges.end(), k);
  if (it == loose_edges.end() || *it != k) loose_edges.insert(it, k);
}

void Mesh::prune_loose_edges() {
  if (loose_edges.empty()) return;
  std::unordered_set<uint64_t> face_edges;
  for (size_t f = 0; f < face_count(); f++) {
    const uint32_t *v = face_verts(f);
    const uint32_t n = face_size(f);
    for (uint32_t i = 0; i < n; i++) face_edges.insert(edge_key(v[i], v[(i + 1) % n]));
  }
  const uint32_t nv = (uint32_t)positions.size();
  loose_edges.erase(std::remove_if(loose_edges.begin(), loose_edges.end(),
                                   [&](uint64_t k) { return face_edges.count(k) || (k >> 32) >= nv || (k & 0xFFFFFFFF) >= nv; }),
                    loose_edges.end());
}

void Mesh::add_face(std::initializer_list<uint32_t> verts) { add_face(verts.begin(), verts.size()); }

void Mesh::add_face(const uint32_t *verts, size_t n, const Vec2 *uv, int mat) {
  bool had_uvs = has_uvs() || (corner_verts.empty() && uv);
  corner_verts.insert(corner_verts.end(), verts, verts + n);
  face_offsets.push_back((uint32_t)corner_verts.size());
  if (had_uvs || uv) {
    uvs.resize(corner_verts.size() - n);
    for (size_t i = 0; i < n; i++) uvs.push_back(uv ? uv[i] : Vec2());
  }
  if (mat > 0 || !face_material.empty()) {
    face_material.resize(face_count() - 1, 0);
    face_material.push_back(std::max(0, mat));
  }
  if (!face_smooth.empty()) {
    face_smooth.resize(face_count() - 1, smooth ? 1 : 0);
    face_smooth.push_back(smooth ? 1 : 0);
  }
}

void Mesh::sync_attributes() {
  if (!loose_edges.empty()) {
    const uint64_t nv = positions.size();
    loose_edges.erase(std::remove_if(loose_edges.begin(), loose_edges.end(), [&](uint64_t k) { return (k >> 32) >= nv || (k & 0xFFFFFFFF) >= nv; }),
                      loose_edges.end());
  }
  if (!uvs.empty()) uvs.resize(corner_verts.size());
  if (!face_material.empty()) face_material.resize(face_count(), 0);
  if (!face_smooth.empty()) face_smooth.resize(face_count(), smooth ? 1 : 0);
  /* Task 0238: the groups and the mask are per face and per vertex by index; a topology change that left them the
   * wrong size has renumbered what they belong to, so they go rather than land on the wrong faces or vertices. */
  if (face_group.size() != face_count()) face_group.clear();
  if (sculpt_mask.size() != positions.size()) sculpt_mask.clear();
  /* ADR 0152: a Corner colour layer of the wrong size goes, by the same rule. A Point layer stays for now: the editor's
   * and the modifier stack's carry by position mend it after the operator, as they do the vertex groups. */
  prune_colors(false);
}

/* ---- colour attributes (ADR 0152, task 0525) ---- */

void Mesh::remap_color_vertices(const std::vector<uint32_t> &remap, size_t new_count) {
  for (ColorAttribute &c : color_attributes) {
    if (c.domain == ColorAttribute::Domain::Corner) {  // the corner list it matched before matches the remapped one
      if (c.corners.size() != corner_verts.size()) continue;
      for (uint32_t &v : c.corners) v = v < remap.size() ? remap[v] : UINT32_MAX;
      continue;
    }
    if (c.rgba.size() != remap.size()) {
      /* A layer an operator left the wrong size before this renumbering: its values no longer belong to any numbering.
       * Emptied, so it can't fit the new count by chance (and land on the wrong vertices); the editor's carry by
       * position restores it from the mesh before (review of round 545). */
      if (!c.rgba.empty()) c.rgba.clear();
      continue;
    }
    std::vector<Vec4> d(new_count, Vec4(1, 1, 1, 1));
    for (size_t i = 0; i < remap.size(); i++)
      if (remap[i] != UINT32_MAX && remap[i] < new_count) d[remap[i]] = c.rgba[i];
    c.rgba = std::move(d);
  }
}

ColorAttribute Mesh::make_color(const std::string &name, ColorAttribute::Domain domain, Vec4 fill) const {
  ColorAttribute c;
  c.name = name;
  c.domain = domain;
  const bool point = domain == ColorAttribute::Domain::Point;
  c.rgba.assign(point ? vert_count() : corner_count(), fill);
  if (!point) c.corners = corner_verts;
  return c;
}

int Mesh::find_color(const std::string &name) const {
  for (size_t i = 0; i < color_attributes.size(); i++)
    if (color_attributes[i].name == name) return (int)i;
  return -1;
}

const ColorAttribute *Mesh::render_colors() const {
  if (render_color < 0 || render_color >= (int)color_attributes.size()) return nullptr;
  const ColorAttribute &c = color_attributes[(size_t)render_color];
  return color_fits(c) ? &c : nullptr;
}

bool render_vertex_colors_into(const Mesh &m, const RenderMesh &rm, std::vector<Vec4> &out) {
  out.clear();
  const ColorAttribute *c = m.render_colors();
  if (!c) return false;
  const bool corner = c->domain == ColorAttribute::Domain::Corner;
  const size_t nv = rm.positions.size();
  out.assign(nv, Vec4(0, 0, 0, 0));
  std::vector<float> n(nv, 0.0f);
  /* Each triangle corner names its render vertex and its mesh corner: the colour goes where the render vertex is, each
   * mesh corner once (a quad's corner sits in one or two of its triangles: counted per triangle, a seam's mean would
   * lean with the triangulation). */
  std::vector<uint8_t> seen(m.corner_verts.size(), 0);
  for (size_t k = 0; k < rm.indices.size() && k < rm.tri_corner.size(); k++) {
    const uint32_t v = rm.indices[k], cn = rm.tri_corner[k];
    if (v >= nv || cn >= m.corner_verts.size() || seen[cn]) continue;
    seen[cn] = 1;
    const size_t e = corner ? cn : m.corner_verts[cn];
    if (e >= c->rgba.size()) continue;
    Vec4 col = c->rgba[e];
    if (!finite_bits(col.x) || !finite_bits(col.y) || !finite_bits(col.z) || !finite_bits(col.w)) col = Vec4(1, 1, 1, 1);
    out[v] = out[v] + col;
    n[v] += 1.0f;
  }
  for (size_t v = 0; v < nv; v++) out[v] = n[v] > 0.0f ? out[v] * (1.0f / n[v]) : Vec4(1, 1, 1, 1);
  return true;
}

const std::vector<Vec4> *Mesh::render_vertex_colors(const RenderMesh &rm) const {
  const uint64_t build = rm.build_serial ? rm.build_serial : rm.serial;
  ColourCache &cc = colour_cache_[&rm == &cache_[1] ? 1 : 0];  // (the variant's own slot)
  if (cc.build == build && build != 0 && cc.version == version && cc.layer == render_color && cc.rgba.size() == rm.positions.size())
    return cc.rgba.empty() ? nullptr : &cc.rgba;
  if (!render_vertex_colors_into(*this, rm, cc.rgba)) std::vector<Vec4>().swap(cc.rgba);
  cc.build = build, cc.version = version, cc.layer = render_color;
  return cc.rgba.empty() ? nullptr : &cc.rgba;
}

/* A layer that no longer fits has had its elements renumbered by an operator that didn't carry it: it goes whole
 * rather than colour the wrong vertices or corners. The active and render choices follow the layers that stay. */
void Mesh::prune_colors(bool points_too) {
  if (color_attributes.empty()) {
    active_color = render_color = -1;
    return;
  }
  std::vector<int> remap(color_attributes.size(), -1);
  std::vector<ColorAttribute> kept;
  for (size_t i = 0; i < color_attributes.size(); i++) {
    const bool point = color_attributes[i].domain == ColorAttribute::Domain::Point;
    if (!color_fits(color_attributes[i]) && (points_too || !point)) {
      dropped_colors.push_back("'" + color_attributes[i].name + (point ? "' (per vertex)" : "' (per corner)"));
      continue;
    }
    remap[i] = (int)kept.size();
    kept.push_back(std::move(color_attributes[i]));
  }
  auto follow = [&](int i) { return i >= 0 && i < (int)remap.size() ? remap[(size_t)i] : -1; };
  const int a = follow(active_color), r = follow(render_color);
  color_attributes = std::move(kept);
  /* A choice whose layer went falls back to the first left; "none" (-1) stays none - a render layer chosen away isn't
   * chosen back by a tidy-up (the review of round 545's tests: an export then wrote colours the user had turned off). */
  const int fallback = color_attributes.empty() ? -1 : 0;
  active_color = a >= 0 ? a : active_color < 0 ? -1 : fallback;
  render_color = r >= 0 ? r : render_color < 0 ? -1 : fallback;
}

int Mesh::find_group(const std::string &group) const {
  for (size_t i = 0; i < vertex_groups.size(); i++)
    if (vertex_groups[i].name == group) return (int)i;
  return -1;
}

bool Mesh::groups_fit() const {
  for (const VertexGroup &g : vertex_groups)
    if (g.weights.size() != positions.size()) return false;
  return true;
}
bool Mesh::keys_fit() const {
  for (const ShapeKey &k : shape_keys)
    if (k.delta.size() != vert_count()) return false;
  return true;
}


void Mesh::copy_vertex_weights(uint32_t from) {
  for (VertexGroup &g : vertex_groups) g.weights.push_back(from < g.weights.size() ? g.weights[from] : 0.0f);
  /* Point colours ride along (ADR 0152): the new vertex takes its source's colour. A layer already the wrong size is
   * left for prune_colors to drop. */
  for (ColorAttribute &c : color_attributes)
    if (c.domain == ColorAttribute::Domain::Point && c.rgba.size() + 1 == positions.size())
      c.rgba.push_back(from < c.rgba.size() ? c.rgba[from] : Vec4(1, 1, 1, 1));
}

int Mesh::material_count() const {
  int m = 0;
  for (int32_t i : face_material) m = std::max(m, i);
  return m + 1;
}

bool Mesh::is_seam(uint32_t a, uint32_t b) const { return std::binary_search(seams.begin(), seams.end(), edge_key(a, b)); }

void Mesh::set_seam(uint32_t a, uint32_t b, bool on) {
  uint64_t k = edge_key(a, b);
  auto it = std::lower_bound(seams.begin(), seams.end(), k);
  bool has = it != seams.end() && *it == k;
  if (on && !has) seams.insert(it, k);
  if (!on && has) seams.erase(it);
}

bool Mesh::is_sharp(uint32_t a, uint32_t b) const { return std::binary_search(sharp_edges.begin(), sharp_edges.end(), edge_key(a, b)); }

void Mesh::set_sharp(uint32_t a, uint32_t b, bool on) {
  uint64_t k = edge_key(a, b);
  auto it = std::lower_bound(sharp_edges.begin(), sharp_edges.end(), k);
  bool has = it != sharp_edges.end() && *it == k;
  if (on && !has) sharp_edges.insert(it, k);
  if (!on && has) sharp_edges.erase(it);
}

bool Mesh::any_smooth() const {
  if (face_smooth.empty()) return smooth;
  for (uint8_t s : face_smooth)
    if (s) return true;
  return false;
}

/* Task 0238: any face hidden (a negative group). */
bool Mesh::any_hidden() const {
  for (int32_t g : face_group)
    if (g < 0) return true;
  return false;
}

/* A face hidden or shown, its group kept (the array is made when the first face hides). */
void Mesh::set_face_hidden(size_t f, bool hidden) {
  if (f >= face_count()) return;
  if (face_group.size() != face_count()) face_group.resize(face_count(), 0);
  const int g = std::max(0, std::min(kMaxGroup, group_of(f)));
  face_group[f] = hidden ? -(g + 1) : g;
}

void Mesh::set_face_smooth(size_t f, bool on) {
  if (face_smooth.size() != face_count()) face_smooth.assign(face_count(), smooth ? 1 : 0);
  if (f < face_smooth.size()) face_smooth[f] = on ? 1 : 0;
}

/* Reverses a face's winding together with its corner attributes. */
static void reverse_face(Mesh &m, size_t f) {
  std::reverse(m.corner_verts.begin() + m.face_offsets[f], m.corner_verts.begin() + m.face_offsets[f + 1]);
  m.reverse_corner_layers(f);
}

void Mesh::reverse_corner_layers(size_t f) {
  if (f + 1 >= face_offsets.size()) return;
  const uint32_t a = face_offsets[f], b = face_offsets[f + 1];
  if (has_uvs()) std::reverse(uvs.begin() + a, uvs.begin() + b);
  for (ColorAttribute &c : color_attributes) {  // (ADR 0152: Corner colours turn with their corners)
    if (c.domain != ColorAttribute::Domain::Corner || c.rgba.size() != corner_verts.size() || c.corners.size() != corner_verts.size()) continue;
    std::reverse(c.rgba.begin() + a, c.rgba.begin() + b);
    std::reverse(c.corners.begin() + a, c.corners.begin() + b);
  }
}

Vec3 Mesh::face_normal(size_t f) const {
  const uint32_t *v = face_verts(f);
  uint32_t n = face_size(f);
  Vec3 nrm(0.0f);
  /* Relative to the first corner: the same result, but a face far from the
   * origin keeps its precision (the sums below would cancel otherwise). */
  const Vec3 o = n ? positions[v[0]] : Vec3(0.0f);
  for (uint32_t i = 0; i < n; i++) {
    Vec3 a = positions[v[i]] - o, b = positions[v[(i + 1) % n]] - o;
    /* Newell's method; for a triangle equals cross(b - a, c - a). */
    nrm.x += (a.y - b.y) * (a.z + b.z);
    nrm.y += (a.z - b.z) * (a.x + b.x);
    nrm.z += (a.x - b.x) * (a.y + b.y);
  }
  return normalize(nrm);
}

Vec3 Mesh::face_center(size_t f) const {
  const uint32_t *v = face_verts(f);
  uint32_t n = face_size(f);
  Vec3 c(0.0f);
  for (uint32_t i = 0; i < n; i++) c += positions[v[i]];
  return n ? c / (float)n : c;
}

AABB Mesh::bounds() const {
  AABB b;
  for (const Vec3 &p : positions) b.add(p);
  return b;
}

/* The same box, a chunk of vertices on each thread (round 508: a sculpt dab at 500k faces spent 5 ms here on one). The
 * min and max of a set don't depend on the order, so the box is the same bits. */
AABB Mesh::positions_bounds() const {
  const size_t n = positions.size(), chunk = 32768, chunks = (n + chunk - 1) / chunk;
  if (chunks <= 1) return bounds();
  std::vector<AABB> part(chunks);
  JobSystem::global().parallel_for((int64_t)chunks, 1, [&](int64_t a, int64_t b) {
    for (int64_t k = a; k < b; k++)
      for (size_t i = (size_t)k * chunk; i < std::min(n, ((size_t)k + 1) * chunk); i++) part[(size_t)k].add(positions[i]);
  });
  AABB all;
  for (const AABB &p : part) all.add(p);
  return all;
}

void Mesh::note_moved(const std::vector<uint32_t> &ids) {
  MovedLog &log = moved_log_;
  if (!log.entries.empty() && log.entries.back().to == deform_version) {  // (said twice of one bump: both count)
    log.entries.back().ids.insert(log.entries.back().ids.end(), ids.begin(), ids.end());
    log.ids += ids.size();
    return;
  }
  if (!log.entries.empty() && log.entries.back().to + 1 != deform_version) log.entries.clear(), log.ids = 0;  // (a bump nobody noted in between: the chain starts here)
  log.entries.push_back({deform_version, ids});
  log.ids += ids.size();
  /* Bounded: a render cache a few frames behind is served, one further behind scans (the oldest notes go first). */
  while (log.entries.size() > 1 && (log.entries.size() > 32 || log.ids > positions.size() * 2 + 1024)) {
    log.ids -= log.entries.front().ids.size();
    log.entries.erase(log.entries.begin());
  }
}

bool Mesh::noted_moved(int ci, std::vector<uint32_t> &verts) const {
  const MovedLog &log = moved_log_;
  /* A `version` bump since the cache (touch(): an edit nobody noted) breaks the chain whatever the notes say. */
  if (log.entries.empty() || log.entries.back().to != deform_version || cache_deform_[ci] >= deform_version || cache_version_[ci] != version) return false;
  const uint64_t first = cache_deform_[ci] + 1;
  if (log.entries.front().to > first) return false;  // (the notes begin after the cache's last: some bump is unnoted)
  verts.clear();
  for (size_t e = (size_t)(first - log.entries.front().to); e < log.entries.size(); e++) verts.insert(verts.end(), log.entries[e].ids.begin(), log.entries[e].ids.end());
  std::sort(verts.begin(), verts.end());
  verts.erase(std::unique(verts.begin(), verts.end()), verts.end());
  return true;
}

void Mesh::edges(std::vector<std::pair<uint32_t, uint32_t>> &out) const {
  /* Linear-time edge table: bucket every corner edge by its lower vertex
   * (counting sort / CSR), then de-duplicate each tiny bucket in place.
   * The stress test measured this ~3-6x faster than a global sort or a hash
   * map (see docs/PERFORMANCE.md, "Topology: building the edge table"). */
  out.clear();
  const size_t nv = positions.size();
  std::vector<uint32_t> offs(nv + 1, 0);
  const size_t nf = face_count();
  for (size_t f = 0; f < nf; f++) {
    const uint32_t *v = face_verts(f);
    uint32_t n = face_size(f);
    for (uint32_t i = 0; i < n; i++) offs[std::min(v[i], v[(i + 1) % n]) + 1]++;
  }
  for (size_t i = 0; i < nv; i++) offs[i + 1] += offs[i];
  std::vector<uint32_t> hi(offs[nv]);
  std::vector<uint32_t> fill(offs.begin(), offs.end() - 1);
  for (size_t f = 0; f < nf; f++) {
    const uint32_t *v = face_verts(f);
    uint32_t n = face_size(f);
    for (uint32_t i = 0; i < n; i++) {
      uint32_t a = v[i], b = v[(i + 1) % n];
      if (a > b) std::swap(a, b);
      hi[fill[a]++] = b;
    }
  }
  out.reserve(offs[nv] / 2 + 8);
  for (uint32_t a = 0; a < (uint32_t)nv; a++) {
    uint32_t *b = hi.data() + offs[a], *e = hi.data() + offs[a + 1];
    /* Buckets hold ~valence entries: insertion sort beats std::sort here. */
    for (uint32_t *p = b + 1; p < e; p++)
      for (uint32_t *q = p; q > b && q[-1] > q[0]; q--) std::swap(q[-1], q[0]);
    for (uint32_t *p = b; p < e; p++)
      if (p == b || p[-1] != p[0]) out.emplace_back(a, *p);
  }
  /* Wire edges that no face has (Blender: loose edges). */
  if (!loose_edges.empty()) {
    std::unordered_set<uint64_t> have;
    for (auto &e : out) have.insert(edge_key(e.first, e.second));
    for (uint64_t k : loose_edges) {
      const uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xFFFFFFFF);
      if (a < nv && b < nv && !have.count(k)) out.emplace_back(a, b);
    }
  }
}

namespace {
/* MeshCounts' tallies (atomic: render meshes are also built on worker threads), microseconds for the times. */
enum MeshStat { kStatCopy, kStatFull, kStatInPlace, kStatTangents, kStatEdges, kStatSkinned, kStatCount };  // (round 518: kStatSkinned, render meshes posed by skin_render_vertices)
std::atomic<uint64_t> g_stat_count[kStatCount], g_stat_us[kStatCount];
std::atomic<uint64_t> g_partial_normals{0};
std::atomic<uint64_t> g_in_place_normals_us{0}, g_in_place_tangents_us{0};  // (round 468: parts of kStatInPlace's time)
std::atomic<uint64_t> g_in_place_refused{0}, g_in_place_split{0};            // (round 468: moves refused; round 470: corners split in place)
std::atomic<uint64_t> g_settled{0};
std::atomic<uint64_t> g_normal_faces{0};
std::atomic<uint64_t> g_in_place_scan_us{0}, g_in_place_retri_us{0}, g_in_place_bounds_us{0};  // (round 508: parts of kStatInPlace's time)
std::atomic<float> g_partial_share{0.25f};  // (corner_normals_moved: the share of faces moved up to which it runs)
std::atomic<bool> g_whole_tangents{false};  // tests (round 470): the quick tangents always for the whole mesh, to compare against
std::atomic<bool> g_serial_build{false};  // tests: the build before task 0109 (one thread, a map of corners), to compare against
struct StatTimer {
  MeshStat stat;
  ScopedTimer t;
  bool count = true;  // (false: the time is spent, but the thing wasn't done - a refused in-place move)
  ~StatTimer() {
    if (count) g_stat_count[stat].fetch_add(1, std::memory_order_relaxed);
    g_stat_us[stat].fetch_add((uint64_t)(t.ms() * 1000.0), std::memory_order_relaxed);
  }
};
}  // namespace

MeshCounts mesh_counts() {
  MeshCounts c;
  uint64_t *n[kStatCount] = {&c.copies, &c.full_builds, &c.in_place, &c.tangent_builds, &c.edge_builds, &c.skinned};
  double *ms[kStatCount] = {&c.ms_copies, &c.ms_full_builds, &c.ms_in_place, &c.ms_tangents, &c.ms_edges, &c.ms_skinned};
  for (int i = 0; i < kStatCount; i++) {
    *n[i] = g_stat_count[i].load(std::memory_order_relaxed);
    *ms[i] = g_stat_us[i].load(std::memory_order_relaxed) / 1000.0;
  }
  c.partial_normals = g_partial_normals.load(std::memory_order_relaxed);
  c.ms_in_place_normals = g_in_place_normals_us.load(std::memory_order_relaxed) / 1000.0;
  c.ms_in_place_tangents = g_in_place_tangents_us.load(std::memory_order_relaxed) / 1000.0;
  c.normal_faces = g_normal_faces.load(std::memory_order_relaxed);
  c.ms_in_place_scan = g_in_place_scan_us.load(std::memory_order_relaxed) / 1000.0;
  c.ms_in_place_retri = g_in_place_retri_us.load(std::memory_order_relaxed) / 1000.0;
  c.ms_in_place_bounds = g_in_place_bounds_us.load(std::memory_order_relaxed) / 1000.0;
  c.in_place_refused = g_in_place_refused.load(std::memory_order_relaxed);
  c.in_place_split = g_in_place_split.load(std::memory_order_relaxed);
  c.settled = g_settled.load(std::memory_order_relaxed);
  return c;
}

MeshCounts MeshCounts::operator-(const MeshCounts &o) const {
  MeshCounts d;
  d.copies = copies - o.copies, d.full_builds = full_builds - o.full_builds, d.in_place = in_place - o.in_place;
  d.tangent_builds = tangent_builds - o.tangent_builds, d.edge_builds = edge_builds - o.edge_builds;
  d.partial_normals = partial_normals - o.partial_normals;
  d.ms_copies = ms_copies - o.ms_copies, d.ms_full_builds = ms_full_builds - o.ms_full_builds;
  d.ms_in_place = ms_in_place - o.ms_in_place, d.ms_tangents = ms_tangents - o.ms_tangents, d.ms_edges = ms_edges - o.ms_edges;
  d.ms_in_place_normals = ms_in_place_normals - o.ms_in_place_normals, d.ms_in_place_tangents = ms_in_place_tangents - o.ms_in_place_tangents;
  d.normal_faces = normal_faces - o.normal_faces;
  d.ms_in_place_scan = ms_in_place_scan - o.ms_in_place_scan, d.ms_in_place_retri = ms_in_place_retri - o.ms_in_place_retri;
  d.ms_in_place_bounds = ms_in_place_bounds - o.ms_in_place_bounds;
  d.in_place_refused = in_place_refused - o.in_place_refused, d.in_place_split = in_place_split - o.in_place_split;
  d.settled = settled - o.settled;
  d.skinned = skinned - o.skinned, d.ms_skinned = ms_skinned - o.ms_skinned;
  return d;
}

const std::vector<std::pair<uint32_t, uint32_t>> &Mesh::edge_cache() const {
  if (edges_version_ == version) return edges_;
  const uint64_t topo = topology_serial();
  if (edges_version_ == 0 || edges_topo_ != topo) {  // (moved vertices keep their edges: ADR 0034)
    StatTimer st{kStatEdges, {}};
    edges_by_corners(edges_);
    edges_topo_ = topo;
  }
  edges_version_ = version;
  return edges_;
}

template <class T>
static bool same_bytes(const std::vector<T> &a, const std::vector<T> &b) {
  return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

uint64_t Mesh::Uid::next() noexcept {
  static std::atomic<uint64_t> n{1};
  return n.fetch_add(1, std::memory_order_relaxed);
}

/* This mesh's shape now (its id, version and deform version mixed): what both its render caches share. */
static uint64_t shape_key(uint64_t uid, uint64_t version, uint64_t deform) {
  uint64_t k = kFnvBasis;
  for (uint64_t v : {uid, version, deform}) k = (k ^ v) * kFnvPrime, k ^= k >> 31;
  return k ? k : 1;
}

uint64_t Mesh::topology_serial() const {
  if (topo_serial_ && topo_version_ == version) return topo_serial_;
  topo_version_ = version;
  const Topology &t = topo_;
  const bool same = topo_serial_ && t.verts == positions.size() && same_bytes(t.face_offsets, face_offsets) &&
                    same_bytes(t.corner_verts, corner_verts) && same_bytes(t.uvs, uvs) && same_bytes(t.face_material, face_material) &&
                    same_bytes(t.face_smooth, face_smooth) && same_bytes(t.face_group, face_group) && same_bytes(t.seams, seams) &&
                    same_bytes(t.sharp_edges, sharp_edges) &&
                    same_bytes(t.loose_edges, loose_edges) && t.smooth == smooth && t.seams_sharp == seams_sharp &&
                    std::memcmp(&t.smooth_angle, &smooth_angle, sizeof(float)) == 0;
  if (same) return topo_serial_;
  topo_ = Topology{positions.size(), face_offsets, corner_verts, uvs, face_material, face_smooth, face_group, seams, sharp_edges, loose_edges,
                   smooth, seams_sharp, smooth_angle};
  /* From one counter for every mesh: a copy keeps its source's serial, but two copies that change apart never meet
   * on one (the overlap check's answers are keyed on it, task 0108). */
  static std::atomic<uint64_t> serials{1};
  return topo_serial_ = serials.fetch_add(1, std::memory_order_relaxed);
}

void Mesh::forget_caches() const {
  cache_version_[0] = cache_version_[1] = 0;
  cache_approx_[0] = cache_approx_[1] = false;
  cache_split_[0] = cache_split_[1] = false;
  cache_skinned_[0] = cache_skinned_[1] = false;
  edges_version_ = 0;
  sides_topo_ = tri_topo_ = vf_topo_ = share_.cv_topo = 0;
  share_.tess_version = 0;
}

void meshops::build_vertex_faces(const Mesh &m, Mesh::VertexFaces &out) {
  const size_t nv = m.vert_count();
  out.offsets.assign(nv + 1, 0);
  for (uint32_t v : m.corner_verts)
    if (v < nv) out.offsets[v + 1]++;
  for (size_t v = 0; v < nv; v++) out.offsets[v + 1] += out.offsets[v];
  out.faces.assign(out.offsets[nv], 0);
  std::vector<uint32_t> fill(out.offsets.begin(), out.offsets.end() - 1);
  for (size_t f = 0; f < m.face_count(); f++)
    for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++)
      if (m.corner_verts[c] < nv) out.faces[fill[m.corner_verts[c]]++] = (uint32_t)f;
}

const Mesh::VertexFaces &Mesh::vertex_faces() const {
  const uint64_t topo = topology_serial();
  if (vf_topo_ == topo) return vf_;
  meshops::build_vertex_faces(*this, vf_);
  vf_topo_ = topo;
  return vf_;
}

bool Mesh::needs_settle() const {
  if (tangents_approximate() || cache_split_[0] || cache_split_[1]) return true;
  if (!skin_pose || !skin_pose->rest) return false;
  bool needs = false;
  JobSystem::global().isolate([&] {
    std::lock_guard<std::mutex> lock(*skin_pose->rest_lock);
    needs = skin_pose->rest->needs_settle();
  });
  return needs;
}

bool Mesh::settle() const {
  /* Round 518 (review): a skin's rest mesh that followed a shape key in place has quick tangents and split corners of
   * its own; settled here, and the posed caches made from it again on the next read. */
  bool rest_settled = false;
  if (skin_pose && skin_pose->rest)
    JobSystem::global().isolate([&] {
      std::lock_guard<std::mutex> lock(*skin_pose->rest_lock);
      rest_settled = skin_pose->rest->settle();
    });
  if (rest_settled)
    for (int ci = 0; ci < 2; ci++)
      if (cache_skinned_[ci]) cache_version_[ci] = 0;
  const bool own = tangents_approximate() || cache_split_[0] || cache_split_[1];
  if (!own) {
    if (rest_settled) looks++, edit_epoch::bump();
    return rest_settled;
  }
  for (int ci = 0; ci < 2; ci++) {
    if (!cache_approx_[ci] && !cache_split_[ci]) continue;
    cache_version_[ci] = 0;  // (the next read builds it: vertices shared anew, tangents with MikkTSpace)
    cache_approx_[ci] = cache_split_[ci] = false;
  }
  g_settled.fetch_add(1, std::memory_order_relaxed);
  looks++;
  edit_epoch::bump();  // (ADR 0115)
  return true;
}

size_t Mesh::edge_count() const {
  std::vector<std::pair<uint32_t, uint32_t>> e;
  edges(e);
  return e.size();
}

size_t Mesh::memory_bytes() const {
  size_t b = positions.capacity() * sizeof(Vec3) + face_offsets.capacity() * 4 + corner_verts.capacity() * 4 + edit_basis.capacity() * sizeof(Vec3);
  b += uvs.capacity() * sizeof(Vec2) + face_material.capacity() * 4 + seams.capacity() * 8 + sculpt_mask.capacity() * 4 + face_group.capacity() * 4;
  for (const ColorAttribute &c : color_attributes) b += c.rgba.capacity() * sizeof(Vec4) + c.corners.capacity() * 4;  // (task 0525)
  for (const RenderMesh &c : cache_)
    b += c.positions.capacity() * sizeof(Vec3) * 2 + c.uvs.capacity() * sizeof(Vec2) + c.tangents.capacity() * sizeof(Vec4) +
         c.indices.capacity() * 4 + c.tri_face.capacity() * 6 + c.tri_corner.capacity() * 4;
  /* What the caches keep beside them: the topology they follow (ADR 0034), the smoothing sides, edges, corner maps. */
  b += topo_.face_offsets.capacity() * 4 + topo_.corner_verts.capacity() * 4 + topo_.uvs.capacity() * sizeof(Vec2) +
       topo_.face_material.capacity() * 4 + topo_.face_smooth.capacity() + (topo_.seams.capacity() + topo_.sharp_edges.capacity() +
       topo_.loose_edges.capacity()) * 8;
  b += sides_.capacity() * sizeof(EdgeSides) + edges_.capacity() * 8 + tri_start_.capacity() * 4;
  for (const auto &crv : corner_rv_) b += crv.capacity() * 4;
  for (const auto &rv : skin_rv_) b += rv.capacity() * 4;  // (round 518; the pose's rest mesh is shared by the frames' copies and not counted here)
  b += (vside_off_.capacity() + vside_.capacity()) * 4 + nstate_[0].bytes() + nstate_[1].bytes();  // (task 0099)
  b += share_.bytes();  // (task 0185)
  return b + sizeof(Mesh);
}

MeshPtr mesh_copy(const Mesh &m) {
  StatTimer st{kStatCopy, {}};
  return std::make_shared<Mesh>(m);
}

MeshPtr mesh_copy_bare(const Mesh &m) {
  StatTimer st{kStatCopy, {}};
  MeshCopyBare bare;
  return std::make_shared<Mesh>(m);
}

bool Mesh::adopt_caches(const Mesh &before) {
  const bool same = positions.size() == before.positions.size() && same_bytes(face_offsets, before.face_offsets) &&
                    same_bytes(corner_verts, before.corner_verts) && same_bytes(uvs, before.uvs) &&
                    same_bytes(face_material, before.face_material) && same_bytes(face_smooth, before.face_smooth) &&
                    same_bytes(seams, before.seams) && same_bytes(sharp_edges, before.sharp_edges) &&
                    same_bytes(loose_edges, before.loose_edges) && smooth == before.smooth && std::memcmp(&smooth_angle, &before.smooth_angle, sizeof(float)) == 0 &&
                    seams_sharp == before.seams_sharp;
  if (!same) return false;
  static_cast<MeshCacheFields &>(*this) = static_cast<const MeshCacheFields &>(before);
  return true;
}

MeshPtr &mesh_make_mutable(MeshPtr &m) {
  if (m && m.use_count() > 1) {
    StatTimer st{kStatCopy, {}};
    m = std::make_shared<Mesh>(*m);
    m->touch();
  }
  return m;
}

/* Ear clipping on the face's dominant plane; emits corner-local indices. */
static void triangulate_face(const Mesh &m, size_t f, std::vector<uint32_t> &out_local) {
  uint32_t n = m.face_size(f);
  out_local.clear();
  if (n < 3) return;
  if (n == 3) { out_local = {0, 1, 2}; return; }
  const uint32_t *v = m.face_verts(f);
  if (n == 4) {
    /* Split quads along the shorter diagonal (what Blender's "beauty" mode prefers). */
    float d02 = length_sq(m.positions[v[0]] - m.positions[v[2]]);
    float d13 = length_sq(m.positions[v[1]] - m.positions[v[3]]);
    /* ...unless the quad is concave (a dart) and that diagonal runs outside it: then one of its
     * two triangles faces backwards, so the other diagonal (the one inside) is used. */
    const Vec3 nrm = m.face_normal(f);
    auto facing = [&](uint32_t a, uint32_t b, uint32_t c) {
      return dot(cross(m.positions[v[b]] - m.positions[v[a]], m.positions[v[c]] - m.positions[v[a]]), nrm) > 0.0f;
    };
    const bool ok02 = facing(0, 1, 2) && facing(0, 2, 3), ok13 = facing(0, 1, 3) && facing(1, 2, 3);
    const bool use02 = ok02 != ok13 ? ok02 : d02 <= d13;
    if (use02) out_local = {0, 1, 2, 0, 2, 3};
    else out_local = {0, 1, 3, 1, 2, 3};
    return;
  }
  Vec3 nrm = m.face_normal(f);
  int ax = 0;
  if (std::fabs(nrm.y) > std::fabs(nrm[ax])) ax = 1;
  if (std::fabs(nrm.z) > std::fabs(nrm[ax])) ax = 2;
  int u = (ax + 1) % 3, w = (ax + 2) % 3;
  std::vector<Vec2> p(n);
  for (uint32_t i = 0; i < n; i++) p[i] = {m.positions[v[i]][u], m.positions[v[i]][w]};
  float area = 0;
  for (uint32_t i = 0; i < n; i++) area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
  float orient = area >= 0 ? 1.0f : -1.0f;
  std::vector<uint32_t> idx(n);
  for (uint32_t i = 0; i < n; i++) idx[i] = i;
  auto cross2 = [](Vec2 a, Vec2 b, Vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
  int guard = 0;
  while (idx.size() > 3 && guard++ < (int)(n * n)) {
    bool clipped = false;
    for (size_t i = 0; i < idx.size(); i++) {
      uint32_t ia = idx[(i + idx.size() - 1) % idx.size()], ib = idx[i], ic = idx[(i + 1) % idx.size()];
      if (cross2(p[ia], p[ib], p[ic]) * orient <= 0) continue;  // reflex
      bool inside = false;
      for (uint32_t k : idx) {
        if (k == ia || k == ib || k == ic) continue;
        float c0 = cross2(p[ia], p[ib], p[k]) * orient, c1 = cross2(p[ib], p[ic], p[k]) * orient,
              c2 = cross2(p[ic], p[ia], p[k]) * orient;
        if (c0 >= 0 && c1 >= 0 && c2 >= 0) { inside = true; break; }
      }
      if (inside) continue;
      out_local.insert(out_local.end(), {ia, ib, ic});
      idx.erase(idx.begin() + i);
      clipped = true;
      break;
    }
    if (!clipped) break;
  }
  for (size_t i = 1; i + 1 < idx.size(); i++) out_local.insert(out_local.end(), {idx[0], idx[i], idx[i + 1]});
}

static uint64_t next_render_serial() {
  static std::atomic<uint64_t> next_serial{1};
  return next_serial.fetch_add(1, std::memory_order_relaxed);
}

/* The manifold edges' two sides and whether the edge is hard whatever its angle, once per topology (task 0086:
 * an Edit Mode drag asks for corner normals every frame). Open and non-manifold edges are left out: always hard. */
void Mesh::build_edge_sides() const {
  const uint64_t topo = topology_serial();
  if (sides_topo_ == topo) return;
  struct Side { uint32_t face, ca, cb; };  // the face and its corners at the edge's two ends
  std::unordered_map<uint64_t, std::vector<Side>> by_edge;
  by_edge.reserve(corner_verts.size());
  for (size_t f = 0; f < face_count(); f++) {
    const uint32_t b0 = face_offsets[f], n = face_size(f);
    for (uint32_t i = 0; i < n; i++)
      by_edge[edge_key(corner_verts[b0 + i], corner_verts[b0 + (i + 1) % n])].push_back({(uint32_t)f, b0 + i, b0 + (i + 1) % n});
  }
  sides_.clear();
  for (auto &[k, sides] : by_edge) {
    if (sides.size() != 2) continue;
    const Side &s = sides[0], &t = sides[1];
    const uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xFFFFFFFFu);
    const bool hard = !smooth_of(s.face) || !smooth_of(t.face) || is_sharp(a, b) || (seams_sharp && is_seam(a, b));
    sides_.push_back({s.face, s.ca, s.cb, t.face, t.ca, t.cb, hard});
  }
  sides_topo_ = topo;
}

Vec3 Mesh::face_weighted(size_t f) const {
  const uint32_t *v = face_verts(f);
  const uint32_t n = face_size(f);
  Vec3 w(0.0f);
  for (uint32_t i = 0; i < n; i++) {
    Vec3 p = positions[v[i]], q = positions[v[(i + 1) % n]];
    w.x += (p.y - q.y) * (p.z + q.z);
    w.y += (p.z - q.z) * (p.x + q.x);
    w.z += (p.x - q.x) * (p.y + q.y);
  }
  return w;
}

/* Every corner normal - the full build's and the in-place pass's - is normalized here, out of line: under /fp:fast without
 * whole-program optimization MSVC inlined normalize differently into the two and they disagreed in the last bit (the
 * Edit Mode drag test, in a BLENDITY_NO_LTCG build). One copy of the instructions gives one answer. */
#if defined(_MSC_VER)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
static Vec3 corner_normalize(Vec3 s) { return normalize(s); }

/* Which of sides_ touch each vertex, once per topology: a vertex's smooth fans only join across those. */
void Mesh::build_vertex_sides() const {
  build_edge_sides();
  const uint64_t topo = topology_serial();
  if (vside_topo_ == topo) return;
  const size_t nv = positions.size();
  vside_off_.assign(nv + 1, 0);
  auto ends = [&](const EdgeSides &e, uint32_t &a, uint32_t &b) {
    a = corner_verts[e.sca];
    b = corner_verts[e.scb];
  };
  for (const EdgeSides &e : sides_) {
    uint32_t a, b;
    ends(e, a, b);
    if (a < nv) vside_off_[a + 1]++;
    if (b < nv && b != a) vside_off_[b + 1]++;
  }
  for (size_t v = 0; v < nv; v++) vside_off_[v + 1] += vside_off_[v];
  vside_.assign(vside_off_[nv], 0);
  std::vector<uint32_t> fill(vside_off_.begin(), vside_off_.end() - 1);
  for (size_t i = 0; i < sides_.size(); i++) {
    uint32_t a, b;
    ends(sides_[i], a, b);
    if (a < nv) vside_[fill[a]++] = (uint32_t)i;
    if (b < nv && b != a) vside_[fill[b]++] = (uint32_t)i;
  }
  vside_topo_ = topo;
}

void Mesh::corner_normals(bool flat, std::vector<Vec3> &cnormal, NormalState *keep) const {
  const size_t nf = face_count();
  /* Each face's own work in parallel (task 0090: a 50k-face mesh follows a drag every frame); what adds faces up
   * stays in face order, so the normals are the same to the bit. */
  auto each_face = [&](auto &&fn) {
    JobSystem::global().parallel_for((int64_t)nf, 2048, [&](int64_t a, int64_t b) {
      for (int64_t f = a; f < b; f++) fn((size_t)f);
    });
  };
  if (flat && !keep && !custom_normals_fit()) {
    // A full flat build can write straight to the corners when no caller needs the face normals retained.
    cnormal.assign(corner_verts.size(), Vec3(0.0f));
    each_face([&](size_t f) {
      const Vec3 n = face_normal(f);
      for (uint32_t c = face_offsets[f]; c < face_offsets[f + 1]; c++) cnormal[c] = n;
    });
    return;
  }

  std::vector<Vec3> fnormal(nf);
  each_face([&](size_t f) { fnormal[f] = face_normal(f); });

  /* Custom normals (task 0149): the vertex's own at every corner, whatever the smoothing (a zero or NaN one: the
   * face's). */
  if (custom_normals_fit()) {
    cnormal.resize(corner_verts.size());
    each_face([&](size_t f) {
      for (uint32_t c = face_offsets[f]; c < face_offsets[f + 1]; c++) {
        const Vec3 n = custom_normals[corner_verts[c]];
        const float len = length(n);
        cnormal[c] = finite_bits(len) && len > 1e-12f ? n / len : fnormal[f];
      }
    });
    return;
  }

  /* Per-corner normal: flat = face normal; smooth = area-weighted average of
   * the faces around the vertex, restricted to faces within smooth_angle
   * (Blender's "Smooth by Angle" / Unity's import smoothing angle). */
  cnormal.assign(corner_verts.size(), Vec3(0.0f));
  if (flat) {
    each_face([&](size_t f) {
      for (uint32_t c = face_offsets[f]; c < face_offsets[f + 1]; c++) cnormal[c] = fnormal[f];
    });
  }
  else {
    std::vector<Vec3> fweighted(nf);
    each_face([&](size_t f) { fweighted[f] = face_weighted(f); });
    if (keep) keep->fweighted = fweighted;
    const bool per_face = !face_smooth.empty() || !sharp_edges.empty() || (seams_sharp && !seams.empty());
    if (per_face) {
      /* Smooth fans, as Blender builds them: around each vertex, the corners of
       * two faces join when the edge between them is smooth - both faces
       * shaded smooth, the edge not marked sharp (or a seam, if seams are
       * sharp) and the angle within smooth_angle. Each fan averages its faces. */
      std::vector<uint32_t> parent(corner_verts.size());
      for (size_t c = 0; c < parent.size(); c++) parent[c] = (uint32_t)c;
      auto root = [&](uint32_t c) {
        while (parent[c] != c) c = parent[c] = parent[parent[c]];
        return c;
      };
      auto join = [&](uint32_t c1, uint32_t c2) { parent[root(c1)] = root(c2); };
      build_edge_sides();
      const float cos_limit = smooth_angle >= 179.9f ? -2.0f : std::cos(smooth_angle * kDeg2Rad);
      for (const EdgeSides &e : sides_) {
        if (e.hard || dot(fnormal[e.sf], fnormal[e.tf]) < cos_limit) continue;
        /* Join the corners that sit on the same vertex. */
        if (corner_verts[e.sca] == corner_verts[e.tca]) {
          join(e.sca, e.tca);
          join(e.scb, e.tcb);
        }
        else {
          join(e.sca, e.tcb);
          join(e.scb, e.tca);
        }
      }
      std::vector<Vec3> sum(corner_verts.size(), Vec3(0.0f));
      for (size_t f = 0; f < nf; f++)
        for (uint32_t c = face_offsets[f]; c < face_offsets[f + 1]; c++) sum[root(c)] += fweighted[f];
      for (size_t f = 0; f < nf; f++)
        for (uint32_t c = face_offsets[f]; c < face_offsets[f + 1]; c++)
          cnormal[c] = smooth_of(f) ? corner_normalize(sum[root(c)]) : fnormal[f];
    }
    else if (smooth_angle >= 179.9f) {
      /* Each vertex adds its corners' faces in corner order - the face loop's order, so the same sum to the bit - on
       * every thread (task 0185: one pass over every corner was the build's longest serial part). */
      corners_by_vertex();
      const std::vector<uint32_t> &corner_face = share_.cv_face;
      const size_t nv = positions.size();
      std::vector<Vec3> vn(nv);
      JobSystem &js = JobSystem::global();
      js.parallel_for((int64_t)nv, 2048, [&](int64_t a, int64_t b) {
        for (int64_t v = a; v < b; v++) {
          Vec3 n(0.0f);
          for (uint32_t k = share_.cv_off[(size_t)v]; k < share_.cv_off[(size_t)v + 1]; k++) n += fweighted[corner_face[share_.cv_by[k]]];
          vn[(size_t)v] = corner_normalize(n);
        }
      });
      js.parallel_for((int64_t)corner_verts.size(), 16384, [&](int64_t a, int64_t b) {
        for (int64_t c = a; c < b; c++) cnormal[(size_t)c] = vn[corner_verts[(size_t)c]];
      });
    }
    else {
      /* Each corner adds the faces around its vertex within the angle of its own face: the vertex's faces from the
       * table kept per topology (ascending, a face once for each of its corners there - the order this pass always
       * summed in), and the faces side by side (round 470: this pass ran on one thread and built the table on every
       * call - a posed avatar's meshes are smooth by angle, and a chest turn moves most of their faces). */
      const VertexFaces &vf = vertex_faces();
      const float cos_limit = std::cos(smooth_angle * kDeg2Rad);
      each_face([&](size_t f) {
        for (uint32_t c = face_offsets[f]; c < face_offsets[f + 1]; c++) {
          const uint32_t v = corner_verts[c];
          Vec3 sum(0.0f);
          for (uint32_t k = vf.offsets[v]; k < vf.offsets[v + 1]; k++)
            if (dot(fnormal[vf.faces[k]], fnormal[f]) >= cos_limit) sum += fweighted[vf.faces[k]];
          cnormal[c] = corner_normalize(sum);
        }
      });
    }
  }
  if (!keep) return;
  keep->topo = topology_serial();
  keep->flat = flat;
  keep->fnormal = std::move(fnormal);
  if (flat) keep->fweighted.clear();
  if (&keep->cnormal != &cnormal) keep->cnormal = cnormal;
  keep->valid = true;
}

/* The corners at vertex v, in corner_normals' order (faces ascending, then their corners): each with its face. A face
 * listed twice at v (v twice in it) is visited once. */
static void corners_at(const Mesh &m, const Mesh::VertexFaces &vf, uint32_t v, std::vector<std::pair<uint32_t, uint32_t>> &out) {
  out.clear();
  for (uint32_t k = vf.offsets[v]; k < vf.offsets[v + 1]; k++) {
    const uint32_t f = vf.faces[k];
    if (k > vf.offsets[v] && vf.faces[k - 1] == f) continue;
    for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++)
      if (m.corner_verts[c] == v) out.push_back({c, f});
  }
}

/* Smooth fans at one vertex (corner_normals' sharp-edge path): its corners join across the smooth sides that touch it,
 * and each fan adds its faces' weighted normals in corner order. */
void Mesh::smooth_fans_at(NormalState &st, uint32_t v, const CornerFaces &at, float cos_limit, std::vector<uint32_t> &parent,
                          std::vector<Vec3> &sum) const {
  const size_t n = at.size();
  parent.resize(n);
  for (size_t i = 0; i < n; i++) parent[i] = (uint32_t)i;
  auto local = [&](uint32_t c) {  // (`at` is in corner order: a vertex with thousands of faces stays cheap)
    const auto it = std::lower_bound(at.begin(), at.end(), c, [](const std::pair<uint32_t, uint32_t> &p, uint32_t x) { return p.first < x; });
    return it != at.end() && it->first == c ? (int)(it - at.begin()) : -1;
  };
  auto root = [&](uint32_t i) {
    while (parent[i] != i) i = parent[i] = parent[parent[i]];
    return i;
  };
  auto join = [&](uint32_t x, uint32_t y) {  // (a pair not at v belongs to the side's other end)
    const int a = local(x), b = local(y);
    if (a >= 0 && b >= 0) parent[root((uint32_t)a)] = root((uint32_t)b);
  };
  for (uint32_t k = vside_off_[v]; k < vside_off_[v + 1]; k++) {
    const EdgeSides &e = sides_[vside_[k]];
    if (e.hard || dot(st.fnormal[e.sf], st.fnormal[e.tf]) < cos_limit) continue;
    /* The full pass's two pairs (both sit on v when the edge's ends are one vertex). */
    if (corner_verts[e.sca] == corner_verts[e.tca]) {
      join(e.sca, e.tca);
      join(e.scb, e.tcb);
    }
    else {
      join(e.sca, e.tcb);
      join(e.scb, e.tca);
    }
  }
  sum.assign(n, Vec3(0.0f));
  for (size_t i = 0; i < n; i++) sum[root((uint32_t)i)] += st.fweighted[at[i].second];
  for (size_t i = 0; i < n; i++) {
    const uint32_t c = at[i].first, f = at[i].second;
    st.cnormal[c] = smooth_of(f) ? corner_normalize(sum[root((uint32_t)i)]) : st.fnormal[f];
  }
}

/* One smooth normal for the vertex (no sharp edges, no angle limit). */
void Mesh::smooth_vertex_at(NormalState &st, const CornerFaces &at) const {
  Vec3 sum(0.0f);
  for (const auto &cf : at) sum += st.fweighted[cf.second];
  const Vec3 n = corner_normalize(sum);
  for (const auto &cf : at) st.cnormal[cf.first] = n;
}

/* Smooth by angle: each corner adds the faces around its vertex within the angle of its own face. */
void Mesh::smooth_by_angle_at(NormalState &st, const VertexFaces &vf, uint32_t v, const CornerFaces &at) const {
  const float cos_limit = std::cos(smooth_angle * kDeg2Rad);
  for (const auto &cf : at) {
    Vec3 sum(0.0f);
    for (uint32_t k = vf.offsets[v]; k < vf.offsets[v + 1]; k++)
      if (dot(st.fnormal[vf.faces[k]], st.fnormal[cf.second]) >= cos_limit) sum += st.fweighted[vf.faces[k]];
    st.cnormal[cf.first] = corner_normalize(sum);
  }
}

bool Mesh::corner_normals_moved(NormalState &st, bool flat, const std::vector<uint32_t> &faces, std::vector<uint32_t> &verts) const {
  const size_t nf = face_count();
  if (!st.fits(topology_serial(), flat, nf, corner_verts.size())) return false;
  if ((double)faces.size() > (double)g_partial_share.load(std::memory_order_relaxed) * (double)nf) return false;  // (a large share moved: the whole pass)
  for (uint32_t f : faces) {
    st.fnormal[f] = face_normal(f);
    if (!flat) st.fweighted[f] = face_weighted(f);
  }
  /* The vertices of the moved faces: every corner whose normal or position can change sits on one of them. */
  std::vector<uint8_t> mark(positions.size(), 0);
  verts.clear();
  for (uint32_t f : faces)
    for (uint32_t c = face_offsets[f]; c < face_offsets[f + 1]; c++) {
      const uint32_t v = corner_verts[c];
      if (v >= mark.size() || mark[v]) continue;
      mark[v] = 1;
      verts.push_back(v);
    }
  if (flat) {
    for (uint32_t f : faces)
      for (uint32_t c = face_offsets[f]; c < face_offsets[f + 1]; c++) st.cnormal[c] = st.fnormal[f];
    return true;
  }
  const VertexFaces &vf = vertex_faces();
  const bool per_face = !face_smooth.empty() || !sharp_edges.empty() || (seams_sharp && !seams.empty());
  if (per_face) build_vertex_sides();
  const float cos_fan = smooth_angle >= 179.9f ? -2.0f : std::cos(smooth_angle * kDeg2Rad);
  JobSystem::global().parallel_for((int64_t)verts.size(), 256, [&](int64_t a, int64_t b) {
    std::vector<std::pair<uint32_t, uint32_t>> at;
    std::vector<uint32_t> parent;
    std::vector<Vec3> sum;
    for (int64_t i = a; i < b; i++) {
      const uint32_t v = verts[(size_t)i];
      corners_at(*this, vf, v, at);
      if (per_face) smooth_fans_at(st, v, at, cos_fan, parent, sum);
      else if (smooth_angle >= 179.9f) smooth_vertex_at(st, at);
      else smooth_by_angle_at(st, vf, v, at);
    }
  });
  return true;
}

/* The quick tangents (round 34's, ADR 0034): the UV gradients of the deformed triangles (Lengyel's method), averaged
 * per render vertex and made orthogonal to the new normal - they depend on the shape alone, not on the drag that led
 * there. MikkTSpace (a full build, a settle) is the same idea with more care at splits, so they differ slightly.
 * One triangle's share: weighted by its UV area (no division), so a sliver of an n-gon's triangulation adds almost
 * nothing instead of a huge, badly rounded gradient. False when it has no UV area (or NaN). */
static bool tangent_share(const RenderMesh &rm, size_t t, Vec3 &s, Vec3 &b) {
  const uint32_t i0 = rm.indices[t], i1 = rm.indices[t + 1], i2 = rm.indices[t + 2];
  const Vec3 e1 = rm.positions[i1] - rm.positions[i0], e2 = rm.positions[i2] - rm.positions[i0];
  const float du1 = rm.uvs[i1].x - rm.uvs[i0].x, dv1 = rm.uvs[i1].y - rm.uvs[i0].y;
  const float du2 = rm.uvs[i2].x - rm.uvs[i0].x, dv2 = rm.uvs[i2].y - rm.uvs[i0].y;
  const float den = du1 * dv2 - du2 * dv1;
  if (!(std::fabs(den) > 0.0f)) return false;
  const float r = den < 0.0f ? -1.0f : 1.0f;
  s = (e1 * dv2 - e2 * dv1) * r, b = (e2 * du1 - e1 * du2) * r;
  return true;
}

/* A render vertex's tangent from its triangles' summed shares and its normal. */
static Vec4 tangent_from(const Vec3 &n, const Vec3 &sdir, const Vec3 &tdir) {
  Vec3 t = sdir - n * dot(n, sdir);
  if (!(length_sq(t) > 1e-20f)) {  // no UV gradient here: any direction across the normal
    const Vec3 a = std::fabs(n.x) < 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
    t = a - n * dot(n, a);
  }
  t = normalize(t);
  if (!(length_sq(t) > 0.5f)) t = Vec3(1, 0, 0);  // a NaN normal: as the build's default
  return Vec4(t, dot(cross(n, t), tdir) < 0.0f ? -1.0f : 1.0f);
}

void Mesh::quick_tangents_at(int ci, const std::vector<uint32_t> &verts, std::vector<uint32_t> &changed) const {
  RenderMesh &rm = cache_[ci];
  const std::vector<uint32_t> &crv = corner_rv_[ci];
  const VertexFaces &vf = vertex_faces();
  /* A vertex's render vertices are its own alone, so the vertices are worked out side by side; what changed is
   * gathered per chunk and joined in order. */
  const size_t chunk = 512, chunks = (verts.size() + chunk - 1) / chunk;
  std::vector<std::vector<uint32_t>> found(chunks);
  JobSystem::global().parallel_for((int64_t)chunks, 1, [&](int64_t k0, int64_t k1) {
    CornerFaces at;
    std::vector<uint32_t> rvs;
    std::vector<Vec3> sdir, tdir;
    for (int64_t k = k0; k < k1; k++)
      for (size_t i = (size_t)k * chunk; i < std::min(verts.size(), ((size_t)k + 1) * chunk); i++) {
        const uint32_t v = verts[i];
        corners_at(*this, vf, v, at);
        rvs.clear();
        for (const auto &cf : at)
          if (std::find(rvs.begin(), rvs.end(), crv[cf.first]) == rvs.end()) rvs.push_back(crv[cf.first]);
        sdir.assign(rvs.size(), Vec3(0.0f)), tdir.assign(rvs.size(), Vec3(0.0f));
        /* The faces around v ascending, their triangles in order: for each render vertex the whole pass's order. */
        for (uint32_t q = vf.offsets[v]; q < vf.offsets[v + 1]; q++) {
          const uint32_t f = vf.faces[q];
          if ((q > vf.offsets[v] && vf.faces[q - 1] == f) || f + 1 >= tri_start_.size()) continue;
          for (size_t t = (size_t)tri_start_[f] * 3; t + 2 < (size_t)tri_start_[f + 1] * 3 && t + 2 < rm.indices.size(); t += 3) {
            Vec3 s, b;
            if (!tangent_share(rm, t, s, b)) continue;
            for (size_t j = t; j < t + 3; j++) {
              if (corner_verts[rm.tri_corner[j]] != v) continue;
              const size_t r = (size_t)(std::find(rvs.begin(), rvs.end(), rm.indices[j]) - rvs.begin());
              if (r < rvs.size()) sdir[r] += s, tdir[r] += b;
            }
          }
        }
        for (size_t r = 0; r < rvs.size(); r++) {
          const uint32_t rv = rvs[r];
          if (rv >= rm.tangents.size()) continue;
          const Vec4 t = tangent_from(rm.normals[rv], sdir[r], tdir[r]);
          if (std::memcmp(&rm.tangents[rv], &t, sizeof(Vec4)) == 0) continue;
          rm.tangents[rv] = t;
          found[(size_t)k].push_back(rv);
        }
      }
  });
  for (const std::vector<uint32_t> &f : found) changed.insert(changed.end(), f.begin(), f.end());
}

/* The positions moved and nothing else (a deform, ADR 0022, or an Edit Mode drag, ADR 0034): the topology and the
 * UVs are the build's. Positions and normals are written per render vertex; a corner whose normal is no longer its
 * render vertex's (the full build would split it) gets a render vertex of its own (round 470). Quads and n-gons are
 * triangulated again from the new positions, into the same slots (a face always makes n - 2 triangles), so the
 * triangles are a rebuild's. */
bool Mesh::update_in_place(int ci, bool flat) const {
  StatTimer st{kStatInPlace, {}, false};  // (counted once it worked; a refused one's time is still spent)
  /* Round 468: a refusal counted (the caller builds the render mesh whole then - on a posed avatar, every frame). */
  auto refused = [] {
    g_in_place_refused.fetch_add(1, std::memory_order_relaxed);
    return false;
  };
  RenderMesh &rm = cache_[ci];
  const std::vector<uint32_t> &crv = corner_rv_[ci];
  if (crv.size() != corner_verts.size() || rm.normals.size() != rm.positions.size()) return refused();
  /* Which faces moved, before anything is written: only they are split into triangles again (task 0090). */
  std::vector<uint32_t> faces;
  ScopedTimer scan_timer;
  BoundsGrowth grown;
  moved_faces(ci, faces, &grown);
  g_in_place_scan_us.fetch_add((uint64_t)(scan_timer.ms() * 1000.0), std::memory_order_relaxed);
  /* Task 0099: only the normals around the moved faces, from what this cache's last in-place pass kept (the same to
   * the bit), and only their corners written. The first frame after a build or a copy works out the whole mesh. */
  NormalState &ns = nstate_[ci];
  std::vector<uint32_t> verts, changed;
  /* Custom normals (task 0149) aren't summed from the faces: every corner takes its vertex's own again (cheap). */
  ScopedTimer normals_timer;  // (round 468: the normals and their corners, apart in MeshCounts)
  const bool partial = !custom_normals_fit() && corner_normals_moved(ns, flat, faces, verts);
  if (!partial) corner_normals(flat, ns.cnormal, &ns);
  g_normal_faces.fetch_add(partial ? faces.size() : face_count(), std::memory_order_relaxed);
  std::vector<uint32_t> split;  // (corners whose normal left their render vertex's: each got one of its own)
  const bool written = partial ? write_corners_at(ci, ns.cnormal, verts, changed, split) : write_corners(ci, ns.cnormal, changed, split);
  g_in_place_normals_us.fetch_add((uint64_t)(normals_timer.ms() * 1000.0), std::memory_order_relaxed);
  if (!written) return refused();
  ScopedTimer retri_timer;
  if (!retriangulate(rm, crv, &faces)) return refused();
  g_in_place_retri_us.fetch_add((uint64_t)(retri_timer.ms() * 1000.0), std::memory_order_relaxed);
  split_slots(ci, split);
  g_in_place_split.fetch_add(split.size(), std::memory_order_relaxed);
  bool tangents_rewritten = false;
  if (cache_tangents_[ci] && rm.tangents.size() == rm.positions.size() && rm.uvs.size() == rm.positions.size()) {
    ScopedTimer tangents_timer;
    /* Round 470: around the moved faces only, once this cache's tangents are the quick ones everywhere (the first
     * in-place frame after a build turns MikkTSpace's into them, whole) and no vertex was appended this frame (its
     * neighbours on the old vertex are rewritten by the whole pass). */
    if (partial && cache_approx_[ci] && split.empty() && !g_whole_tangents.load(std::memory_order_relaxed)) quick_tangents_at(ci, verts, changed);
    else {
      tangents_rewritten = true;
      const size_t nv = rm.positions.size();
      std::vector<Vec3> sdir(nv, Vec3(0.0f)), tdir(nv, Vec3(0.0f));
      for (size_t t = 0; t + 2 < rm.indices.size(); t += 3) {
        Vec3 s, b;
        if (!tangent_share(rm, t, s, b)) continue;
        for (size_t j = t; j < t + 3; j++) sdir[rm.indices[j]] += s, tdir[rm.indices[j]] += b;
      }
      for (size_t i = 0; i < nv; i++) rm.tangents[i] = tangent_from(rm.normals[i], sdir[i], tdir[i]);
    }
    cache_approx_[ci] = true;
    g_in_place_tangents_us.fetch_add((uint64_t)(tangents_timer.ms() * 1000.0), std::memory_order_relaxed);
  }
  ScopedTimer bounds_timer;
  if (grown.exact) rm.bounds.add(grown.box);  // (no vertex stood on the old box's sides: the same box as a scan finds)
  else rm.bounds = positions_bounds();
  g_in_place_bounds_us.fetch_add((uint64_t)(bounds_timer.ms() * 1000.0), std::memory_order_relaxed);
  record_moved(rm, changed, faces);
  if (tangents_rewritten) rm.moved_from = 0;  // (every tangent written again: copies take it whole)
  rm.serial = next_render_serial();  // what was drawn from it changed: every cache keyed on it re-renders
  /* Round 470: vertices were appended - another split pattern (what is kept per render vertex of a build is void), and
   * the card and every copy take the mesh whole, once. */
  if (!split.empty()) rm.moved_from = 0, rm.build_serial = rm.serial, cache_split_[ci] = true;
  if (partial) g_partial_normals.fetch_add(1, std::memory_order_relaxed);
  st.count = true;
  return true;
}

/* One test per vertex, against the render vertex of its first corner (every render vertex of a vertex carries its
 * position), and the faces from the moved vertices' own: no pass over every corner and face. */
void Mesh::moved_faces(int ci, std::vector<uint32_t> &faces, BoundsGrowth *grown) const {
  if (grown) *grown = BoundsGrowth();
  const RenderMesh &rm = cache_[ci];
  const std::vector<uint32_t> &crv = corner_rv_[ci];
  std::vector<uint32_t> &first = nstate_[ci].vfirst;
  if (first.size() != positions.size()) {
    first.assign(positions.size(), UINT32_MAX);
    for (size_t c = corner_verts.size(); c-- > 0;)
      if (corner_verts[c] < first.size()) first[corner_verts[c]] = crv[c];
  }
  const VertexFaces &vf = vertex_faces();
  /* Round 508: told which vertices moved (a sculpt dab), only those are compared and the faces are gathered from them -
   * nothing here grows with the mesh. */
  std::vector<uint32_t> noted;
  if (noted_moved(ci, noted)) {
    faces.clear();
    /* The box follows too: it is the old box grown by the new positions as long as no moved vertex stood on the old
     * box's sides (then another vertex still stands there, unmoved) and every new position is a number; else the caller
     * takes the whole scan (`grown->exact` false). */
    bool exact = grown && rm.bounds.valid();
    for (uint32_t v : noted) {
      if (v >= positions.size()) continue;
      const uint32_t rv = first[v];
      if (rv >= rm.positions.size()) {  // (a vertex no face uses: no render vertex to compare with; the box is scanned)
        exact = false;
        continue;
      }
      if (std::memcmp(&rm.positions[rv], &positions[v], sizeof(Vec3)) == 0) continue;
      faces.insert(faces.end(), vf.faces.begin() + vf.offsets[v], vf.faces.begin() + vf.offsets[v + 1]);
      if (!exact) continue;
      const Vec3 &was = rm.positions[rv], &now = positions[v];
      for (int a = 0; a < 3; a++) exact = exact && std::isfinite(now[a]) && was[a] != rm.bounds.min[a] && was[a] != rm.bounds.max[a];
      grown->box.add(now);
    }
    if (grown) grown->exact = exact;
    std::sort(faces.begin(), faces.end());
    faces.erase(std::unique(faces.begin(), faces.end()), faces.end());
    return;
  }
  std::vector<uint8_t> mark(face_count(), 0);
  size_t marked = 0;
  for (size_t v = 0; v < positions.size(); v++) {
    const uint32_t rv = first[v];
    if (rv >= rm.positions.size() || std::memcmp(&rm.positions[rv], &positions[v], sizeof(Vec3)) == 0) continue;
    for (uint32_t k = vf.offsets[v]; k < vf.offsets[v + 1]; k++) {
      marked += !mark[vf.faces[k]];
      mark[vf.faces[k]] = 1;
    }
  }
  faces.clear();
  faces.reserve(marked);
  for (size_t f = 0; f < mark.size() && faces.size() < marked; f++)
    if (mark[f]) faces.push_back((uint32_t)f);
}

/* One corner into its render vertex: the first of its corners writes (noting whether that changed it), the others
 * must agree, compared as the build's key compares. */
static bool put_corner(RenderMesh &rm, uint32_t rv, const Vec3 &p, const Vec3 &n, bool first, std::vector<uint32_t> &changed) {
  if (!first) return rm.normals[rv].x == n.x && rm.normals[rv].y == n.y && rm.normals[rv].z == n.z;
  if (std::memcmp(&rm.positions[rv], &p, sizeof(Vec3)) != 0 || std::memcmp(&rm.normals[rv], &n, sizeof(Vec3)) != 0) changed.push_back(rv);
  rm.positions[rv] = p;
  rm.normals[rv] = n;
  return true;
}

/* Round 470 (ADR 0124, decision 5): corner c leaves the render vertex it shared - its normal is no longer the others' -
 * for one of its own: appended with the corner's position and normal and the old vertex's UV and tangent (the UV was
 * the same by the build's rule; the tangent is written again by whoever writes tangents). Nothing is ever joined
 * again in place, so a mesh holds at most one render vertex a corner; a settle or a build shares them anew. The first
 * corner of a vertex (the one moved_faces compares positions through) is the first writer of its render vertex and
 * never the one that leaves. */
static void split_corner(RenderMesh &rm, std::vector<uint32_t> &crv, uint32_t c, const Vec3 &p, const Vec3 &n, std::vector<uint32_t> &changed,
                         std::vector<uint32_t> &split) {
  const uint32_t from = crv[c], rv = (uint32_t)rm.positions.size();
  rm.positions.push_back(p);
  rm.normals.push_back(n);
  if (!rm.uvs.empty()) rm.uvs.push_back(rm.uvs[from]);
  if (!rm.tangents.empty()) rm.tangents.push_back(rm.tangents[from]);
  crv[c] = rv;
  changed.push_back(rv);
  split.push_back(c);
}

bool Mesh::write_corners(int ci, const std::vector<Vec3> &cnormal, std::vector<uint32_t> &changed, std::vector<uint32_t> &split) const {
  RenderMesh &rm = cache_[ci];
  std::vector<uint32_t> &crv = corner_rv_[ci];
  const size_t before = rm.positions.size();  // (the vertices appended here have one corner each: never seen twice)
  std::vector<uint8_t> seen(before, 0);
  for (size_t c = 0; c < corner_verts.size(); c++) {
    const uint32_t rv = crv[c], v = corner_verts[c];
    if (rv >= before || v >= positions.size()) return false;
    if (!put_corner(rm, rv, positions[v], cnormal[c], !seen[rv], changed)) split_corner(rm, crv, (uint32_t)c, positions[v], cnormal[c], changed, split);
    seen[rv] = 1;
  }
  return true;
}

/* The index slots of the corners that got a render vertex of their own: each sits in its face's triangles (a
 * triangle's three slots; a quad's or an n-gon's, which retriangulate writes from the corners' render vertices only
 * when the face moved - a corner's normal can change with a neighbour's move alone). */
void Mesh::split_slots(int ci, const std::vector<uint32_t> &split) const {
  if (split.empty()) return;
  RenderMesh &rm = cache_[ci];
  const std::vector<uint32_t> &crv = corner_rv_[ci];
  for (uint32_t c : split) {
    const size_t f = (size_t)(std::upper_bound(face_offsets.begin(), face_offsets.end(), c) - face_offsets.begin()) - 1;
    if (f + 1 >= tri_start_.size()) continue;
    for (size_t s = (size_t)tri_start_[f] * 3; s < (size_t)tri_start_[f + 1] * 3 && s < rm.indices.size(); s++)
      if (rm.tri_corner[s] == c) rm.indices[s] = crv[c];
  }
}

/* Only the corners at `verts`: a render vertex's corners all sit on its one vertex, and corners_at lists them in
 * corner order, so the same corner writes as in write_corners. */
bool Mesh::write_corners_at(int ci, const std::vector<Vec3> &cnormal, const std::vector<uint32_t> &verts, std::vector<uint32_t> &changed,
                            std::vector<uint32_t> &split) const {
  RenderMesh &rm = cache_[ci];
  std::vector<uint32_t> &crv = corner_rv_[ci];
  const VertexFaces &vf = vertex_faces();
  CornerFaces at;
  std::vector<uint32_t> written;  // (the render vertices at this vertex already written: a handful)
  for (uint32_t v : verts) {
    corners_at(*this, vf, v, at);
    written.clear();
    for (const auto &cf : at) {
      const uint32_t rv = crv[cf.first];
      if (rv >= rm.positions.size()) return false;
      const bool first = std::find(written.begin(), written.end(), rv) == written.end();
      if (!put_corner(rm, rv, positions[v], cnormal[cf.first], first, changed)) {
        split_corner(rm, crv, cf.first, positions[v], cnormal[cf.first], changed, split);
        continue;
      }
      if (first) written.push_back(rv);
    }
  }
  return true;
}

/* Sorted indices as (first, count) runs, runs closer than `gap` joined (one copy beats many tiny ones). */
static void index_ranges(const std::vector<uint32_t> &sorted, uint32_t gap, std::vector<std::pair<uint32_t, uint32_t>> &out) {
  out.clear();
  for (uint32_t i : sorted) {
    if (!out.empty() && i <= out.back().first + out.back().second + gap) out.back().second = std::max(out.back().second, i + 1 - out.back().first);
    else out.push_back({i, 1});
  }
}

/* What this in-place move changed, for copies kept elsewhere (task 0099): the render vertices whose position or normal
 * changed, and the triangles of the faces split again (as retriangulate picks them). */
void Mesh::record_moved(RenderMesh &rm, std::vector<uint32_t> &changed, const std::vector<uint32_t> &faces) const {
  rm.moved_from = rm.serial;
  std::sort(changed.begin(), changed.end());
  index_ranges(changed, 64, rm.moved_vertices);
  std::vector<uint32_t> tris;
  for (uint32_t f : faces)
    if (face_size(f) > 3 && f + 1 < tri_start_.size())
      for (uint32_t t = tri_start_[f]; t < tri_start_[f + 1]; t++) tris.push_back(t);
  std::vector<std::pair<uint32_t, uint32_t>> runs;
  index_ranges(tris, 64, runs);
  rm.moved_indices.clear();
  for (const auto &r : runs) rm.moved_indices.push_back({r.first * 3, r.second * 3});
}

/* Quads and n-gons triangulated from the current positions, written over the build's triangles in place: face f's
 * triangles start where the faces before it end (n - 2 each, as the build emits them). False if the slots don't add
 * up (a render mesh from another topology). */
bool Mesh::retriangulate(RenderMesh &rm, const std::vector<uint32_t> &crv, const std::vector<uint32_t> *moved) const {
  const size_t nf = face_count();
  const uint64_t topo = topology_serial();
  if (tri_topo_ != topo) {  // (once per topology, not every frame of a drag or a deform)
    tri_start_.assign(nf + 1, 0);
    tri_big_ = false;
    for (size_t f = 0; f < nf; f++) {
      const uint32_t n = face_size(f);
      tri_start_[f + 1] = tri_start_[f] + (n >= 3 && !face_hidden(f) ? n - 2 : 0);  // (a hidden face has none: task 0238)
      tri_big_ = tri_big_ || n > 3;
    }
    tri_topo_ = topo;
  }
  const std::vector<uint32_t> &start = tri_start_;
  if ((size_t)start[nf] * 3 != rm.indices.size() || rm.tri_corner.size() != rm.indices.size()) return false;
  if (!tri_big_) return true;
  /* (A face that didn't move keeps its triangles: only its own corners decide them.) */
  auto one = [&](size_t f, std::vector<uint32_t> &local) {
    if (f >= nf || face_size(f) <= 3 || face_hidden(f)) return;
    triangulate_face(*this, f, local);
    const uint32_t base = face_offsets[f];
    const size_t t0 = (size_t)start[f] * 3;
    for (size_t i = 0; i < local.size(); i++) {
      rm.indices[t0 + i] = crv[base + local[i]];
      rm.tri_corner[t0 + i] = base + local[i];
    }
  };
  const int64_t count = moved ? (int64_t)moved->size() : (int64_t)nf;
  JobSystem::global().parallel_for(count, 1024, [&](int64_t a, int64_t b) {
    std::vector<uint32_t> local;
    for (int64_t i = a; i < b; i++) one(moved ? (size_t)(*moved)[(size_t)i] : (size_t)i, local);
  });
  return true;
}

bool Mesh::render_cache_warm(bool force_flat) const {
  const bool has_smooth = any_smooth();
  const int ci = force_flat && has_smooth ? 1 : 0;
  if (cache_skinned_[ci])  // (round 518: a posed cache is warm only while its pose holds - else render_mesh builds whole)
    return skin_pose && skin_pose->for_version == version && skin_pose->for_deform == deform_version && cache_version_[ci] == version &&
           cache_deform_[ci] == deform_version;
  return cache_version_[ci] == version && cache_deform_[ci] == deform_version;
}

const RenderMesh &Mesh::render_mesh(bool force_flat) const {
  const bool has_smooth = any_smooth();
  bool flat = force_flat || !has_smooth;
  const int ci = force_flat && has_smooth ? 1 : 0;
  if (skin_pose)
    if (const RenderMesh *posed = skinned_render_mesh(ci, force_flat, false)) return *posed;
  if (cache_version_[ci] == version && cache_deform_[ci] == deform_version && !cache_skinned_[ci]) return cache_[ci];
  cache_[ci].contacts = deform_version ? nullptr : contacts;
  /* Only the positions changed since the build (a deform, an Edit Mode drag): follow them in place (ADR 0034). */
  const uint64_t topo = topology_serial();
  if (cache_version_[ci] != 0 && cache_topo_[ci] == topo && cache_flat_[ci] == flat && update_in_place(ci, flat)) {
    cache_version_[ci] = version;
    cache_deform_[ci] = deform_version;
    cache_[ci].shape = shape_key(uid.v, version, deform_version);
    return cache_[ci];
  }
  StatTimer st{kStatFull, {}};
  RenderMesh &rm = cache_[ci];
  rm.positions.clear();
  rm.normals.clear();
  rm.uvs.clear();
  rm.tangents.clear();
  rm.indices.clear();
  rm.tri_face.clear();
  rm.tri_material.clear();
  rm.tri_corner.clear();
  const bool uv = has_uvs();
  std::vector<Vec3> cnormal;
  corner_normals(flat, cnormal);
  nstate_[ci].reset();  // (kept from the first in-place frame on: a mesh never dragged doesn't hold it)
  rm.moved_from = 0;    // (a build: copies elsewhere take it whole)
  rm.moved_vertices.clear();
  rm.moved_indices.clear();

  if (!g_serial_build.load(std::memory_order_relaxed)) build_render_vertices(rm, cnormal, uv, corner_rv_[ci]);
  else render_vertices_serial(rm, cnormal, uv, corner_rv_[ci]);
  rm.bounds = bounds();
  rm.serial = rm.build_serial = next_render_serial();
  rm.shape = shape_key(uid.v, version, deform_version);
  cache_version_[ci] = version;
  cache_deform_[ci] = deform_version;
  cache_tangents_[ci] = false;
  cache_approx_[ci] = false;
  cache_split_[ci] = false;
  cache_skinned_[ci] = false;
  cache_topo_[ci] = topo;
  cache_flat_[ci] = flat;
  return rm;
}

/* Round 518 (ADR 0146): the rest's render mesh, posed. Its triangles, UVs and corners are the rest's (copied when the
 * rest was built again, or moved in place and split again); its positions, normals and tangents are the kernel's, from
 * the rest's - so a pose never rebuilds a render mesh, works out normals again or redoes MikkTSpace, and the card's
 * skin pass (round 519) gives the same vertices. */
bool Mesh::skin_pose_holds() const {
  if (!skin_pose) return false;
  const SkinPose &sp = *skin_pose;
  if (!sp.rest || !sp.rest_lock || !sp.binding || sp.for_version != version || sp.for_deform != deform_version) return false;
  const Mesh &rest = *sp.rest;
  return rest.positions.size() == positions.size() && rest.corner_verts.size() == corner_verts.size() &&
         rest.face_offsets.size() == face_offsets.size() && sp.binding->n.size() == positions.size() && rest.any_smooth() == any_smooth();
}

const RenderMesh *Mesh::skinned_render_mesh(int ci, bool force_flat, bool tangents) const {
  if (!skin_pose_holds()) return nullptr;
  const SkinPose &sp = *skin_pose;
  const Mesh &rest = *sp.rest;
  RenderMesh &rm = cache_[ci];
  if (cache_skinned_[ci] && cache_version_[ci] == version && cache_deform_[ci] == deform_version && (!tangents || cache_tangents_[ci])) return &rm;
  StatTimer st{kStatSkinned, {}};
  /* The rest is shared by every copy of this mesh at this pose (a snapshot, a render job's): its caches are filled and
   * read under its own lock, isolated (SkinPose::rest_lock). */
  JobSystem::global().isolate([&] {
  std::lock_guard<std::mutex> lock(*sp.rest_lock);
  const RenderMesh &r = tangents ? rest.render_mesh_tangents(force_flat) : rest.render_mesh(force_flat);
  const bool same_build = cache_skinned_[ci] && skin_build_[ci] == r.build_serial && rm.positions.size() == r.positions.size() &&
                          rm.indices.size() == r.indices.size();
  if (!same_build) {  // (a new rest build: the triangles and the table again; copies elsewhere take it whole)
    rm.uvs = r.uvs, rm.indices = r.indices, rm.tri_face = r.tri_face, rm.tri_material = r.tri_material, rm.tri_corner = r.tri_corner;
    skin_render_vertex_table(rest, r, skin_rv_[ci]);
    rm.moved_from = 0;
    rm.moved_vertices.clear(), rm.moved_indices.clear();
    rm.build_serial = next_render_serial();
  }
  else {  // (the same triangles: copies elsewhere take the vertices, and the indices when the rest split a face again)
    rm.moved_from = rm.serial;
    rm.moved_vertices.assign(1, {0u, (uint32_t)rm.positions.size()});
    rm.moved_indices.clear();
    if (skin_rest_[ci] != r.serial && rm.indices != r.indices) {
      rm.indices = r.indices, rm.tri_corner = r.tri_corner;
      rm.moved_indices.assign(1, {0u, (uint32_t)rm.indices.size()});
    }
  }
  rm.bounds = skin_render_vertices(sp, r, skin_rv_[ci], rm);
  rm.serial = next_render_serial();
  rm.shape = shape_key(uid.v, version, deform_version);
  nstate_[ci].reset();
  cache_version_[ci] = version;
  cache_deform_[ci] = deform_version;
  cache_tangents_[ci] = r.tangents.size() == r.positions.size();
  cache_approx_[ci] = false;
  cache_split_[ci] = false;
  cache_skinned_[ci] = true;
  cache_topo_[ci] = 0;  // (never followed in place: its corners are the rest's)
  cache_flat_[ci] = rest.any_smooth() ? force_flat : true;
  skin_build_[ci] = r.build_serial;
  skin_rest_[ci] = r.serial;
  });
  return &rm;
}

/* The build before task 0109, on one thread: kept for the tests that compare the threaded one with it. */
void Mesh::render_vertices_serial(RenderMesh &rm, const std::vector<Vec3> &cnormal, bool uv, std::vector<uint32_t> &corner_rv) const {
  const size_t nf = face_count();
  /* Emit render vertices, sharing corners with identical vertex + normal + uv
   * (the same splitting a game engine does at hard edges and UV seams). */
  struct Key {
    uint32_t v;
    float nx, ny, nz, u, w;
    /* The same bits and no NaN (the threaded build's rule; == let /fp:fast and the hash's buckets decide NaN, -0 / +0). */
    bool operator==(const Key &o) const {
      if (v != o.v || std::memcmp(&nx, &o.nx, 5 * sizeof(float)) != 0) return false;
      return !nan_bits(nx) && !nan_bits(ny) && !nan_bits(nz) && !nan_bits(u) && !nan_bits(w);
    }
  };
  struct KeyHash {
    size_t operator()(const Key &k) const {
      uint32_t b[6];
      std::memcpy(b + 1, &k.nx, 4); std::memcpy(b + 2, &k.ny, 4); std::memcpy(b + 3, &k.nz, 4);
      std::memcpy(b + 4, &k.u, 4); std::memcpy(b + 5, &k.w, 4);
      b[0] = k.v;
      uint64_t h = kFnvBasis;
      for (uint32_t x : b) { h ^= x; h *= kFnvPrime; }
      return (size_t)h;
    }
  };
  std::unordered_map<Key, uint32_t, KeyHash> lookup;
  lookup.reserve(corner_verts.size());
  corner_rv.assign(corner_verts.size(), 0);
  for (size_t c = 0; c < corner_verts.size(); c++) {
    Vec2 t = uv ? uvs[c] : Vec2();
    Key k{corner_verts[c], cnormal[c].x, cnormal[c].y, cnormal[c].z, t.x, t.y};
    auto it = lookup.find(k);
    if (it == lookup.end()) {
      it = lookup.emplace(k, (uint32_t)rm.positions.size()).first;
      rm.positions.push_back(positions[corner_verts[c]]);
      rm.normals.push_back(cnormal[c]);
      if (uv) rm.uvs.push_back(t);
    }
    corner_rv[c] = it->second;
  }
  std::vector<uint32_t> local;
  rm.indices.reserve(corner_verts.size() * 2);
  for (size_t f = 0; f < nf; f++) {
    if (face_hidden(f)) continue;  // (task 0238)
    uint32_t base = face_offsets[f];
    triangulate_face(*this, f, local);
    uint16_t mat = (uint16_t)std::max(0, std::min(65535, material_of(f)));
    for (size_t i = 0; i < local.size(); i += 3) {
      rm.indices.insert(rm.indices.end(), {corner_rv[base + local[i]], corner_rv[base + local[i + 1]], corner_rv[base + local[i + 2]]});
      rm.tri_face.push_back((uint32_t)f);
      rm.tri_material.push_back(mat);
      rm.tri_corner.insert(rm.tri_corner.end(), {base + local[i], base + local[i + 1], base + local[i + 2]});
    }
  }
}

/* The corners' sharing rule, both builds': two corners at one vertex share a render vertex when their normals (and
 * UVs) are the same bits and none is NaN (task 0109: the serial build's == once let /fp:fast or a hash bucket decide
 * NaN and -0 / +0). */
namespace {
struct CornerAttrs {
  const std::vector<Vec3> &normal;
  const std::vector<Vec2> *uv;  // null: the mesh has none
  bool nan(uint32_t c) const {
    const Vec3 &n = normal[c];
    if (nan_bits(n.x) || nan_bits(n.y) || nan_bits(n.z)) return true;
    return uv && (nan_bits((*uv)[c].x) || nan_bits((*uv)[c].y));
  }
  /* <0, 0, >0 by the bits: equal bits sort together. */
  int order(uint32_t a, uint32_t b) const {
    const int n = std::memcmp(&normal[a], &normal[b], sizeof(Vec3));
    if (n != 0 || !uv) return n;
    return std::memcmp(&(*uv)[a], &(*uv)[b], sizeof(Vec2));
  }
  bool shares(uint32_t a, uint32_t b) const { return order(a, b) == 0 && !nan(a); }
};

/* One vertex's corners (`at`, in corner order): each takes the first earlier one it shares with, or itself. A few are
 * compared pairwise; many (a pole, a fan's centre, the flat cache's one normal a face) are sorted by their bits, the
 * first of each run the earliest (a stable sort). */
void share_corners(const uint32_t *at, size_t k, const CornerAttrs &ca, std::vector<uint32_t> &rep, std::vector<uint32_t> &sorted) {
  if (k <= 32) {
    for (size_t i = 0; i < k; i++) {
      rep[at[i]] = at[i];
      for (size_t j = 0; j < i; j++) {
        if (rep[at[j]] != at[j] || !ca.shares(at[j], at[i])) continue;
        rep[at[i]] = at[j];
        break;
      }
    }
    return;
  }
  sorted.assign(at, at + k);
  std::stable_sort(sorted.begin(), sorted.end(), [&](uint32_t a, uint32_t b) { return ca.order(a, b) < 0; });
  uint32_t first = 0;
  for (size_t i = 0; i < k; i++) {
    const uint32_t c = sorted[i];
    if (i == 0 || ca.order(sorted[i - 1], c) != 0) first = c;
    rep[c] = ca.nan(c) ? c : first;  // (a run is all NaN or none: the same bits)
  }
}

/* Each corner's representative: the first corner at its vertex it shares a render vertex with (itself if none). */
/* `off` / `by`: the corners at each vertex, in corner order (Mesh::corners_by_vertex). */
std::vector<uint32_t> share_render_vertices(const Mesh &m, const CornerAttrs &ca, const std::vector<uint32_t> &off, const std::vector<uint32_t> &by) {
  const size_t nc = m.corner_verts.size(), nv = m.positions.size();
  std::vector<uint32_t> rep(nc);
  JobSystem::global().parallel_for((int64_t)nv, 2048, [&](int64_t a, int64_t b) {
    std::vector<uint32_t> sorted;
    for (int64_t v = a; v < b; v++) share_corners(by.data() + off[(size_t)v], off[(size_t)v + 1] - off[(size_t)v], ca, rep, sorted);
  });
  return rep;
}

/* Render vertices numbered by a prefix sum over the corners that start one (in corner order, as the serial walk). */
void number_render_vertices(const Mesh &m, RenderMesh &rm, const std::vector<uint32_t> &rep, const std::vector<Vec3> &cnormal, bool uv,
                            std::vector<uint32_t> &corner_rv) {
  JobSystem &js = JobSystem::global();
  const size_t nc = m.corner_verts.size(), chunk = 8192, chunks = (nc + chunk - 1) / chunk;
  auto chunk_end = [&](size_t k) { return std::min(nc, (k + 1) * chunk); };
  std::vector<uint32_t> base(chunks + 1, 0);
  js.parallel_for((int64_t)chunks, 1, [&](int64_t a, int64_t b) {
    for (int64_t k = a; k < b; k++) {
      uint32_t n = 0;
      for (size_t c = (size_t)k * chunk; c < chunk_end((size_t)k); c++) n += rep[c] == c;
      base[(size_t)k + 1] = n;
    }
  });
  for (size_t k = 0; k < chunks; k++) base[k + 1] += base[k];
  const uint32_t nrv = base[chunks];
  rm.positions.resize(nrv);
  rm.normals.resize(nrv);
  if (uv) rm.uvs.resize(nrv);
  corner_rv.assign(nc, 0);
  js.parallel_for((int64_t)chunks, 1, [&](int64_t a, int64_t b) {
    for (int64_t k = a; k < b; k++) {
      uint32_t at = base[(size_t)k];
      for (size_t c = (size_t)k * chunk; c < chunk_end((size_t)k); c++) {
        if (rep[c] != c) continue;
        corner_rv[c] = at;
        rm.positions[at] = m.positions[m.corner_verts[c]];
        rm.normals[at] = cnormal[c];
        if (uv) rm.uvs[at] = m.uvs[c];
        at++;
      }
    }
  });
  /* The others take their representative's (written by the loop before). */
  js.parallel_for((int64_t)nc, 16384, [&](int64_t a, int64_t b) {
    for (int64_t c = a; c < b; c++)
      if (rep[(size_t)c] != (uint32_t)c) corner_rv[(size_t)c] = corner_rv[rep[(size_t)c]];
  });
}

/* The triangles (Mesh::tessellation: three corners and the face each, in face order) on this build's render vertices. */
void build_render_triangles(const Mesh &m, RenderMesh &rm, const std::vector<uint32_t> &corner_rv, const std::vector<uint32_t> &tess) {
  const size_t nt = tess.size() / 4;
  rm.indices.resize(nt * 3);
  rm.tri_corner.resize(nt * 3);
  rm.tri_face.resize(nt);
  rm.tri_material.resize(nt);
  JobSystem::global().parallel_for((int64_t)nt, 8192, [&](int64_t a, int64_t b) {
    uint32_t face = UINT32_MAX;
    uint16_t mat = 0;
    for (int64_t t = a; t < b; t++) {
      const uint32_t *q = &tess[(size_t)t * 4];
      for (size_t j = 0; j < 3; j++) {
        rm.tri_corner[(size_t)t * 3 + j] = q[j];
        rm.indices[(size_t)t * 3 + j] = corner_rv[q[j]];
      }
      if (q[3] != face) face = q[3], mat = (uint16_t)std::max(0, std::min(65535, m.material_of(face)));  // (once a face)
      rm.tri_face[(size_t)t] = face;
      rm.tri_material[(size_t)t] = mat;
    }
  });
}
}  // namespace

/* Triangles per range of faces (three corners and the face each), then joined in face order; kept for this version
 * (task 0185: both render caches' builds read them). */
const std::vector<uint32_t> &Mesh::tessellation() const {
  if (share_.tess_version != 0 && share_.tess_version == version && share_.tess_deform == deform_version) return share_.tess;
  const Mesh &m = *this;
  JobSystem &js = JobSystem::global();
  const size_t nf = m.face_count(), fchunk = 2048, fchunks = (nf + fchunk - 1) / fchunk;
  std::vector<std::vector<uint32_t>> tris(fchunks);
  js.parallel_for((int64_t)fchunks, 1, [&](int64_t a, int64_t b) {
    std::vector<uint32_t> local;
    for (int64_t k = a; k < b; k++) {
      const size_t f0 = (size_t)k * fchunk, f1 = std::min(nf, f0 + fchunk);
      std::vector<uint32_t> &out = tris[(size_t)k];
      out.reserve(4 * (m.face_offsets[f1] - m.face_offsets[f0]));  // (a face of n corners: n - 2 triangles)
      for (size_t f = f0; f < f1; f++) {
        if (m.face_hidden(f)) continue;  // (task 0238: no triangles)
        triangulate_face(m, f, local);
        const uint32_t fb = m.face_offsets[f];
        for (size_t i = 0; i + 2 < local.size(); i += 3) out.insert(out.end(), {fb + local[i], fb + local[i + 1], fb + local[i + 2], (uint32_t)f});
      }
    }
  });
  std::vector<size_t> tbase(fchunks + 1, 0);
  for (size_t k = 0; k < fchunks; k++) tbase[k + 1] = tbase[k] + tris[k].size();
  share_.tess.resize(tbase[fchunks]);
  js.parallel_for((int64_t)fchunks, 1, [&](int64_t a, int64_t b) {
    for (int64_t k = a; k < b; k++) std::copy(tris[(size_t)k].begin(), tris[(size_t)k].end(), share_.tess.begin() + (std::ptrdiff_t)tbase[(size_t)k]);
  });
  share_.tess_version = version;
  share_.tess_deform = deform_version;
  return share_.tess;
}

/* The corners at each vertex, in corner order within each (a counting sort), kept per topology (task 0185). */
void Mesh::corners_by_vertex() const {
  const uint64_t topo = topology_serial();
  if (share_.cv_topo == topo) return;
  /* The faces' corners only (a corner past the last face, or at no vertex, belongs to no list: the loops this serves
   * walk faces), in corner order within each vertex (a counting sort). */
  const size_t nv = positions.size(), nc = std::min<size_t>(corner_verts.size(), face_offsets.empty() ? 0 : face_offsets.back());
  std::vector<uint32_t> &off = share_.cv_off, &by = share_.cv_by, &face = share_.cv_face;
  off.assign(nv + 1, 0);
  for (size_t c = 0; c < nc; c++)
    if (corner_verts[c] < nv) off[corner_verts[c] + 1]++;
  for (size_t v = 0; v < nv; v++) off[v + 1] += off[v];
  by.resize(off[nv]);
  std::vector<uint32_t> fill(off.begin(), off.end() - 1);
  for (size_t c = 0; c < nc; c++)
    if (corner_verts[c] < nv) by[fill[corner_verts[c]]++] = (uint32_t)c;
  face.resize(nc);
  JobSystem::global().parallel_for((int64_t)face_count(), 4096, [&](int64_t a, int64_t b) {
    for (int64_t f = a; f < b; f++)
      for (uint32_t k = face_offsets[(size_t)f]; k < face_offsets[(size_t)f + 1] && k < nc; k++) face[k] = (uint32_t)f;
  });
  share_.cv_topo = topo;
}

/* edges()'s table from the corners at each vertex (task 0185): vertex a's edges are its corners' neighbours from a up
 * (an edge belongs to its lower vertex; a face repeating a vertex gives (a, a), as edges() does), sorted and without
 * repeats, each vertex on any thread, joined in vertex order. Then the loose edges, as edges() adds them. */
void Mesh::edges_by_corners(std::vector<std::pair<uint32_t, uint32_t>> &out) const {
  corners_by_vertex();
  const size_t nv = positions.size(), chunk = 2048, nch = (nv + chunk - 1) / chunk;
  auto neighbours = [&](uint32_t a, std::vector<uint32_t> &hi) {
    hi.clear();
    for (uint32_t k = share_.cv_off[a]; k < share_.cv_off[a + 1]; k++) {
      const uint32_t c = share_.cv_by[k], f = share_.cv_face[c], s = face_offsets[f], n = face_offsets[f + 1] - s, i = c - s;
      for (uint32_t w : {corner_verts[s + (i + 1) % n], corner_verts[s + (i + n - 1) % n]})
        if (w >= a) hi.push_back(w);
    }
    for (size_t p = 1; p < hi.size(); p++)  // (~valence entries: insertion sort)
      for (size_t q = p; q > 0 && hi[q - 1] > hi[q]; q--) std::swap(hi[q - 1], hi[q]);
    hi.erase(std::unique(hi.begin(), hi.end()), hi.end());
  };
  std::vector<size_t> at(nch + 1, 0);
  JobSystem &js = JobSystem::global();
  js.parallel_for((int64_t)nch, 1, [&](int64_t c0, int64_t c1) {
    std::vector<uint32_t> hi;
    for (int64_t c = c0; c < c1; c++) {
      size_t n = 0;
      for (size_t a = (size_t)c * chunk; a < std::min(nv, (size_t)(c + 1) * chunk); a++) {
        neighbours((uint32_t)a, hi);
        n += hi.size();
      }
      at[(size_t)c + 1] = n;
    }
  });
  for (size_t c = 0; c < nch; c++) at[c + 1] += at[c];
  out.resize(at[nch]);
  js.parallel_for((int64_t)nch, 1, [&](int64_t c0, int64_t c1) {
    std::vector<uint32_t> hi;
    for (int64_t c = c0; c < c1; c++) {
      size_t k = at[(size_t)c];
      for (size_t a = (size_t)c * chunk; a < std::min(nv, (size_t)(c + 1) * chunk); a++) {
        neighbours((uint32_t)a, hi);
        for (uint32_t b : hi) out[k++] = {(uint32_t)a, b};
      }
    }
  });
  if (loose_edges.empty()) return;
  std::unordered_set<uint64_t> have;
  for (auto &e : out) have.insert(edge_key(e.first, e.second));
  for (uint64_t k : loose_edges) {
    const uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xFFFFFFFF);
    if (a < nv && b < nv && !have.count(k)) out.emplace_back(a, b);
  }
}

/* Task 0109: a full build's render vertices and triangles on every thread, the same to the bit as the serial build
 * (Blender threads its tessellation and its draw extraction the same way).
 * - Corners sharing a vertex are compared with each other only (grouped by vertex): each takes its first earlier corner
 *   there with the same normal and UV.
 * - Render vertices are numbered in the order of their first corners, as the serial walk numbered them: a prefix sum.
 * - Faces are triangulated in ranges and joined in face order. */
void Mesh::build_render_vertices(RenderMesh &rm, const std::vector<Vec3> &cnormal, bool uv, std::vector<uint32_t> &corner_rv) const {
  const size_t nv = positions.size();
  /* A corner past the vertices would be written out of range below: such a mesh draws nothing (it is invalid
   * everywhere; the serial build read past its vertices). */
  for (uint32_t v : corner_verts) {
    if (v < nv) continue;
    corner_rv.assign(corner_verts.size(), 0);
    return;
  }
  const CornerAttrs ca{cnormal, uv ? &uvs : nullptr};
  corners_by_vertex();
  const std::vector<uint32_t> rep = share_render_vertices(*this, ca, share_.cv_off, share_.cv_by);
  number_render_vertices(*this, rm, rep, cnormal, uv, corner_rv);
  build_render_triangles(*this, rm, corner_rv, tessellation());
}

void mesh_serial_build_for_test(bool on) { g_serial_build.store(on, std::memory_order_relaxed); }
void mesh_whole_tangents_for_test(bool on) { g_whole_tangents.store(on, std::memory_order_relaxed); }
float mesh_partial_share(float share) { return g_partial_share.exchange(share, std::memory_order_relaxed); }

namespace {
/* Adapter for Blender's MikkTSpace implementation over a triangulated RenderMesh. */
struct MikkAdapter {
  RenderMesh &rm;
  std::vector<Vec4> corner_tangent;
  bool has_uv() const { return !rm.uvs.empty(); }
  int GetNumFaces() { return (int)rm.tri_count(); }
  int GetNumVerticesOfFace(int) { return 3; }
  mikk::float3 GetPosition(int f, int v) {
    const Vec3 &p = rm.positions[rm.indices[f * 3 + v]];
    return mikk::float3(p.x, p.y, p.z);
  }
  mikk::float3 GetNormal(int f, int v) {
    const Vec3 &n = rm.normals[rm.indices[f * 3 + v]];
    return mikk::float3(n.x, n.y, n.z);
  }
  mikk::float3 GetTexCoord(int f, int v) {
    const Vec2 &t = rm.uvs[rm.indices[f * 3 + v]];
    return mikk::float3(t.x, t.y, 1.0f);
  }
  void SetTangentSpace(int f, int v, mikk::float3 t, bool orient) {
    corner_tangent[(size_t)f * 3 + v] = Vec4(t.x, t.y, t.z, orient ? 1.0f : -1.0f);
  }
};
}  // namespace

const RenderMesh &Mesh::render_mesh_tangents(bool force_flat) const {
  if (skin_pose)
    if (const RenderMesh *posed = skinned_render_mesh(force_flat && any_smooth() ? 1 : 0, force_flat, true)) return *posed;
  const RenderMesh &rm0 = render_mesh(force_flat);
  const int ci = force_flat && any_smooth() ? 1 : 0;
  if (cache_tangents_[ci]) return rm0;
  StatTimer st{kStatTangents, {}};
  RenderMesh &rm = cache_[ci];
  rm.tangents.assign(rm.positions.size(), Vec4(1, 0, 0, 1));
  if (!rm.uvs.empty() && rm.tri_count()) {
    MikkAdapter ad{rm, std::vector<Vec4>(rm.indices.size())};
    mikk::Mikktspace<MikkAdapter> mikk(ad);
    mikk.genTangSpace();
    /* Render vertices are already split by normal and UV, so corners that
     * share a vertex also share their MikkTSpace tangent; average for safety. */
    std::vector<Vec4> acc(rm.positions.size(), Vec4(0, 0, 0, 0));
    for (size_t c = 0; c < rm.indices.size(); c++) {
      Vec4 t = ad.corner_tangent[c];
      Vec4 &a = acc[rm.indices[c]];
      a = a + Vec4(t.x, t.y, t.z, 0.0f);
      a.w += t.w;
    }
    for (size_t i = 0; i < acc.size(); i++) {
      Vec3 t = normalize(acc[i].xyz());
      if (length_sq(t) > 0) rm.tangents[i] = Vec4(t, acc[i].w < 0 ? -1.0f : 1.0f);
    }
  }
  cache_tangents_[ci] = true;
  cache_approx_[ci] = false;  // (cache_split_ stays: MikkTSpace ran on the vertices as they are split now)
  return rm;
}

/* ===================================================================== */
/* Primitives                                                             */
/* ===================================================================== */

namespace primitives {

enum class UvKind { CubeCross, PlaneXZ, PlaneXY, Sphere, Cylinder, Torus };

/* Assigns the default UV map of a primitive, like Blender's "Generate UVs"
 * option on Add Mesh operators. Spherical/cylindrical maps fix the wrap seam
 * per face so no face stretches across the whole texture. */
static void assign_uvs(Mesh &m, UvKind kind, float size = 1.0f, float height = 1.0f) {
  m.uvs.assign(m.corner_count(), Vec2());
  auto unwrap = [](std::vector<float> &u) {
    float lo = *std::min_element(u.begin(), u.end()), hi = *std::max_element(u.begin(), u.end());
    if (hi - lo > 0.5f)
      for (float &x : u)
        if (x < 0.5f) x += 1.0f;
  };
  for (size_t f = 0; f < m.face_count(); f++) {
    uint32_t b = m.face_offsets[f], n = m.face_size(f);
    Vec3 fn = m.face_normal(f);
    std::vector<float> us(n);
    std::vector<Vec3> ps(n);
    for (uint32_t i = 0; i < n; i++) ps[i] = m.positions[m.corner_verts[b + i]];
    switch (kind) {
      case UvKind::CubeCross: {
        /* Unfolded cross: [ -X ][ +Z ][ +X ][ -Z ] middle row, +Y above, -Y below. */
        int ax = std::fabs(fn.x) > std::fabs(fn.y) ? (std::fabs(fn.x) > std::fabs(fn.z) ? 0 : 2) : (std::fabs(fn.y) > std::fabs(fn.z) ? 1 : 2);
        float sgn = fn[ax] > 0 ? 1.0f : -1.0f;
        int cx = 0, cy = 1;
        if (ax == 0) cx = sgn > 0 ? 2 : 0;
        if (ax == 2) cx = sgn > 0 ? 3 : 1;
        if (ax == 1) { cx = 1; cy = sgn > 0 ? 2 : 0; }
        for (uint32_t i = 0; i < n; i++) {
          Vec3 p = ps[i] / size + Vec3(0.5f);
          float u = 0, v = 0;
          if (ax == 0) { u = sgn > 0 ? 1 - p.z : p.z; v = p.y; }
          if (ax == 2) { u = sgn > 0 ? p.x : 1 - p.x; v = p.y; }
          if (ax == 1) { u = 1 - p.x; v = sgn > 0 ? 1 - p.z : p.z; }
          m.uvs[b + i] = {(cx + u) / 4.0f, (cy + v) / 3.0f};
        }
        continue;
      }
      case UvKind::PlaneXZ:
        for (uint32_t i = 0; i < n; i++) m.uvs[b + i] = {ps[i].x / size + 0.5f, ps[i].z / size + 0.5f};
        continue;
      case UvKind::PlaneXY:
        for (uint32_t i = 0; i < n; i++) m.uvs[b + i] = {1.0f - (ps[i].x / size + 0.5f), ps[i].y / size + 0.5f};
        continue;
      case UvKind::Sphere: {
        float r = std::max(1e-6f, length(ps[0]));
        int pole = -1;
        for (uint32_t i = 0; i < n; i++) {
          Vec3 d = normalize(ps[i]);
          us[i] = 0.5f + std::atan2(d.z, d.x) / (2 * kPi);
          if (std::fabs(d.y) > 0.9999f) pole = (int)i;
        }
        unwrap(us);
        if (pole >= 0) {  // poles take the average u of their neighbours
          float s2 = 0;
          int c = 0;
          for (uint32_t i = 0; i < n; i++)
            if ((int)i != pole) { s2 += us[i]; c++; }
          us[pole] = c ? s2 / c : 0.5f;
        }
        for (uint32_t i = 0; i < n; i++) m.uvs[b + i] = {us[i], 0.5f + std::asin(clampf(ps[i].y / r, -1, 1)) / kPi};
        (void)r;
        continue;
      }
      case UvKind::Cylinder: {
        if (std::fabs(fn.y) > 0.9f) {  // caps into the lower-right corner area
          for (uint32_t i = 0; i < n; i++) {
            Vec2 c{ps[i].x / size * 0.25f + 0.25f, ps[i].z / size * 0.25f + 0.25f};
            m.uvs[b + i] = fn.y > 0 ? Vec2(c.x + 0.5f, c.y) : Vec2(c.x, c.y);
          }
          continue;
        }
        for (uint32_t i = 0; i < n; i++) us[i] = 0.5f + std::atan2(ps[i].z, ps[i].x) / (2 * kPi);
        unwrap(us);
        for (uint32_t i = 0; i < n; i++) m.uvs[b + i] = {us[i], 0.5f + 0.5f * (ps[i].y / height + 0.5f)};
        continue;
      }
      case UvKind::Torus: {
        std::vector<float> vs(n);
        for (uint32_t i = 0; i < n; i++) {
          Vec3 p = ps[i];
          us[i] = 0.5f + std::atan2(p.z, p.x) / (2 * kPi);
          Vec3 ring = normalize(Vec3(p.x, 0, p.z)) * size;
          Vec3 d = p - ring;
          vs[i] = 0.5f + std::atan2(d.y, dot(d, normalize(Vec3(p.x, 0, p.z)))) / (2 * kPi);
        }
        unwrap(us);
        unwrap(vs);
        for (uint32_t i = 0; i < n; i++) m.uvs[b + i] = {us[i], vs[i]};
        continue;
      }
    }
  }
}

/* Flip any face whose normal points toward `center` (valid for star-shaped meshes). */
static void orient_outward(Mesh &m, Vec3 center = Vec3(0.0f)) {
  for (size_t f = 0; f < m.face_count(); f++) {
    if (dot(m.face_normal(f), m.face_center(f) - center) < 0) reverse_face(m, f);
  }
}

MeshPtr cube(float size) {
  auto m = std::make_shared<Mesh>();
  m->name = "Cube";
  float h = size * 0.5f;
  for (int i = 0; i < 8; i++) m->add_vert({i & 1 ? h : -h, i & 2 ? h : -h, i & 4 ? h : -h});
  m->add_face({0, 1, 3, 2});
  m->add_face({4, 6, 7, 5});
  m->add_face({0, 4, 5, 1});
  m->add_face({2, 3, 7, 6});
  m->add_face({0, 2, 6, 4});
  m->add_face({1, 5, 7, 3});
  orient_outward(*m);
  assign_uvs(*m, UvKind::CubeCross, size);
  return m;
}

MeshPtr grid(float size, int nx, int nz) {
  auto m = std::make_shared<Mesh>();
  m->name = "Grid";
  nx = std::max(1, nx);
  nz = std::max(1, nz);
  for (int z = 0; z <= nz; z++)
    for (int x = 0; x <= nx; x++) m->add_vert({(x / (float)nx - 0.5f) * size, 0.0f, (z / (float)nz - 0.5f) * size});
  for (int z = 0; z < nz; z++)
    for (int x = 0; x < nx; x++) {
      uint32_t a = z * (nx + 1) + x, b = a + 1, c = a + (nx + 1), d = c + 1;
      m->add_face({a, c, d, b});  // normal +Y
    }
  assign_uvs(*m, UvKind::PlaneXZ, size);
  return m;
}

MeshPtr plane(float size, int subdivisions) {
  auto m = grid(size, subdivisions, subdivisions);
  m->name = "Plane";
  return m;
}

MeshPtr quad(float size) {
  auto m = std::make_shared<Mesh>();
  m->name = "Quad";
  float h = size * 0.5f;
  m->add_vert({-h, -h, 0});
  m->add_vert({h, -h, 0});
  m->add_vert({h, h, 0});
  m->add_vert({-h, h, 0});
  m->add_face({0, 3, 2, 1});
  if (m->face_normal(0).z > 0) std::reverse(m->corner_verts.begin(), m->corner_verts.end());  // face -Z like Unity
  assign_uvs(*m, UvKind::PlaneXY, size);
  return m;
}

MeshPtr uv_sphere(float r, int segments, int rings) {
  auto m = std::make_shared<Mesh>();
  m->name = "Sphere";
  segments = std::max(3, segments);
  rings = std::max(2, rings);
  uint32_t top = m->add_vert({0, r, 0});
  for (int i = 1; i < rings; i++) {
    float phi = kPi * i / rings;
    for (int j = 0; j < segments; j++) {
      float th = 2.0f * kPi * j / segments;
      m->add_vert({r * std::sin(phi) * std::cos(th), r * std::cos(phi), r * std::sin(phi) * std::sin(th)});
    }
  }
  uint32_t bottom = m->add_vert({0, -r, 0});
  auto ring = [&](int i, int j) { return (uint32_t)(1 + (i - 1) * segments + (j % segments)); };
  for (int j = 0; j < segments; j++) m->add_face({top, ring(1, j + 1), ring(1, j)});
  for (int i = 1; i < rings - 1; i++)
    for (int j = 0; j < segments; j++) m->add_face({ring(i, j), ring(i, j + 1), ring(i + 1, j + 1), ring(i + 1, j)});
  for (int j = 0; j < segments; j++) m->add_face({bottom, ring(rings - 1, j), ring(rings - 1, j + 1)});
  orient_outward(*m);
  m->smooth = true;
  assign_uvs(*m, UvKind::Sphere);
  return m;
}

MeshPtr ico_sphere(float r, int subdivisions) {
  auto m = std::make_shared<Mesh>();
  m->name = "Icosphere";
  const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
  Vec3 v[12] = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t},
                {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
  for (auto &p : v) m->add_vert(normalize(p) * r);
  const uint32_t f[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4},
                             {11, 10, 2}, {10, 7, 6}, {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8},
                             {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
  for (auto &tri : f) m->add_face({tri[0], tri[1], tri[2]});
  for (int s = 0; s < subdivisions; s++) {
    Mesh next;
    next.positions = m->positions;
    std::unordered_map<uint64_t, uint32_t> mid;
    auto midpoint = [&](uint32_t a, uint32_t b) {
      uint64_t key = a < b ? ((uint64_t)a << 32) | b : ((uint64_t)b << 32) | a;
      auto it = mid.find(key);
      if (it != mid.end()) return it->second;
      uint32_t i = next.add_vert(normalize((next.positions[a] + next.positions[b]) * 0.5f) * r);
      mid[key] = i;
      return i;
    };
    for (size_t fi = 0; fi < m->face_count(); fi++) {
      const uint32_t *fv = m->face_verts(fi);
      uint32_t a = fv[0], b = fv[1], c = fv[2];
      uint32_t ab = midpoint(a, b), bc = midpoint(b, c), ca = midpoint(c, a);
      next.add_face({a, ab, ca});
      next.add_face({b, bc, ab});
      next.add_face({c, ca, bc});
      next.add_face({ab, bc, ca});
    }
    m->positions = std::move(next.positions);
    m->face_offsets = std::move(next.face_offsets);
    m->corner_verts = std::move(next.corner_verts);
  }
  orient_outward(*m);
  m->smooth = true;
  assign_uvs(*m, UvKind::Sphere);
  m->touch();
  return m;
}

/* Quad Sphere (round 535): a cube of `segments` quads along each edge pushed onto a sphere, all quads. Ported from
 * Blender's bmo_create_quadsphere_exec (blender/source/blender/bmesh/operators/bmo_primitive.cc, Blender Authors,
 * GPL-2.0-or-later): the same vertex order (Z layers: full bottom and top grids, rings between), the same face
 * layout, the two mappings (method 0 Even Area, 1 Even Angle) and the cube UV layout. Blender is Z-up, so its Z
 * becomes our Y (a rotation, so the winding stays). The vertex and face tables below are our own write-up. */
int quad_sphere_segments(int requested) { return std::max(1, std::min(requested, 500)); }  // (Blender's own limit is 500 too)

MeshPtr quad_sphere(float r, int segments, int method) {
  auto m = std::make_shared<Mesh>();
  m->name = "Quad Sphere";
  if (!std::isfinite(r) || r <= 0.0f) r = 0.5f;
  const int seg = quad_sphere_segments(segments);
  const int seg_vert = seg + 1;
  const int layer_full = seg_vert * seg_vert, layer_ring = seg * 4;

  /* Where a cube vertex goes on the sphere: a face axis maps to itself, the other two through a warp that depends
   * only on the axis (the angle is 0.8687 rad with 1 / tan(angle) as the scale for Even Area, pi/4 for Even Angle). */
  const float angle = method == 1 ? kPi * 0.25f : 0.8687f;
  const float angle_scale = method == 1 ? 1.0f : 0.845878184f;
  auto cube_co = [seg](int i) { return float(i * 2 - seg) / float(seg); };
  std::vector<float> warp(seg_vert);
  for (int i = 0; i <= seg; i++) warp[i] = (i == 0 || i == seg) ? cube_co(i) : std::tan(cube_co(i) * angle) * angle_scale;

  /* The vertex index of a grid point (each axis in [0, seg], one of them at an extreme). */
  auto vert_index = [&](int x, int y, int z) -> uint32_t {
    if (z == 0) return (uint32_t)(y * seg_vert + x);
    if (z == seg) return (uint32_t)(layer_full + layer_ring * (seg - 1) + y * seg_vert + x);
    int ring;
    if (y == 0) ring = x;
    else if (x == seg) ring = seg + y;
    else if (y == seg) ring = seg * 3 - x;
    else ring = seg * 4 - y;
    return (uint32_t)(layer_full + layer_ring * (z - 1) + ring);
  };
  auto add_vertex = [&](int x, int y, int z) {
    const int g[3] = {x, y, z};
    const int face_axis = (x == 0 || x == seg) ? 0 : ((y == 0 || y == seg) ? 1 : 2);
    float c[3];
    for (int a = 0; a < 3; a++) c[a] = a == face_axis ? cube_co(g[a]) : warp[g[a]];
    const Vec3 d = normalize(Vec3(c[0], c[1], c[2])) * r;
    m->add_vert({d.x, d.z, -d.y});  // Blender's Z up to our Y up
  };
  for (int z = 0; z <= seg; z++) {
    if (z == 0 || z == seg) {
      for (int y = 0; y <= seg; y++)
        for (int x = 0; x <= seg; x++) add_vertex(x, y, z);
      continue;
    }
    for (int x = 0; x <= seg; x++) add_vertex(x, 0, z);
    for (int y = 1; y <= seg; y++) add_vertex(seg, y, z);
    for (int x = seg - 1; x >= 0; x--) add_vertex(x, seg, z);
    for (int y = seg - 1; y >= 1; y--) add_vertex(0, y, z);
  }

  /* The six cube faces as corner indices (bit 2 = x, bit 1 = y, bit 0 = z) and the lower left of each in the UV
   * layout, each face a quarter-wide square. */
  static const int kCubeFaces[6][4] = {{0, 1, 3, 2}, {2, 3, 7, 6}, {6, 7, 5, 4}, {4, 5, 1, 0}, {2, 6, 4, 0}, {7, 3, 1, 5}};
  static const float kFaceUv[6][2] = {{0.375f, 0.0f}, {0.375f, 0.25f}, {0.375f, 0.5f}, {0.375f, 0.75f}, {0.125f, 0.5f}, {0.625f, 0.5f}};
  auto corner = [](int cube_vert, int out[3]) {
    out[0] = (cube_vert >> 2) & 1;
    out[1] = (cube_vert >> 1) & 1;
    out[2] = cube_vert & 1;
  };
  const float uv_step = 0.25f / float(seg);
  std::vector<Vec2> uvs;
  for (int f = 0; f < 6; f++) {
    int c0[3], c1[3], c3[3], su[3], sv[3];
    corner(kCubeFaces[f][0], c0);
    corner(kCubeFaces[f][1], c1);
    corner(kCubeFaces[f][3], c3);
    for (int a = 0; a < 3; a++) su[a] = c1[a] - c0[a], sv[a] = c3[a] - c0[a];
    for (int v = 0; v < seg; v++) {
      for (int u = 0; u < seg; u++) {
        int g[3];
        for (int a = 0; a < 3; a++) g[a] = c0[a] * seg + su[a] * u + sv[a] * v;
        auto at = [&](int du, int dv) { return vert_index(g[0] + su[0] * du + sv[0] * dv, g[1] + su[1] * du + sv[1] * dv, g[2] + su[2] * du + sv[2] * dv); };
        const float u0 = kFaceUv[f][0] + uv_step * float(u), u1 = kFaceUv[f][0] + uv_step * float(u + 1);
        const float v0 = kFaceUv[f][1] + uv_step * float(v), v1 = kFaceUv[f][1] + uv_step * float(v + 1);
        uint32_t q[4] = {at(0, 0), at(1, 0), at(1, 1), at(0, 1)};
        Vec2 t[4] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
        /* Quads on two of the four corners swap their diagonal, so a triangulated sphere is rounder. */
        if ((((u * 2) + 1) < seg) != (((v * 2) + 1) < seg)) {
          std::rotate(q, q + 1, q + 4);
          std::rotate(t, t + 1, t + 4);
        }
        m->add_face({q[0], q[1], q[2], q[3]});
        uvs.insert(uvs.end(), t, t + 4);
      }
    }
  }
  m->uvs = std::move(uvs);
  orient_outward(*m);  // (the UVs are set first: a flipped face takes its UVs along)
  m->smooth = true;
  m->touch();
  return m;
}

MeshPtr capsule(float r, float height, int segments, int rings) {
  auto m = std::make_shared<Mesh>();
  m->name = "Capsule";
  segments = std::max(3, segments);
  rings = std::max(2, rings + (rings & 1));  // (even: the equator splits into the two caps' rims)
  const float half = std::max(0.0f, height * 0.5f - r);  // (the straight part's half height)
  std::vector<std::pair<float, float>> rows;  // each ring's height and radius, top to bottom
  for (int i = 1; i < rings; i++) {
    const float phi = kPi * i / rings;
    if (i == rings / 2) {  // (no straight part, when it's as short as it's wide: one rim, as a sphere's - review 367)
      rows.push_back({half, r});
      if (half > 0.0f) rows.push_back({-half, r});
      continue;
    }
    rows.push_back({r * std::cos(phi) + (i < rings / 2 ? half : -half), r * std::sin(phi)});
  }
  const uint32_t top = m->add_vert({0, r + half, 0});
  for (const auto &[y, rr] : rows)
    for (int j = 0; j < segments; j++) {
      const float th = 2.0f * kPi * j / segments;
      m->add_vert({rr * std::cos(th), y, rr * std::sin(th)});
    }
  const uint32_t bottom = m->add_vert({0, -r - half, 0});
  const int n = (int)rows.size();
  auto ring = [&](int i, int j) { return (uint32_t)(1 + (i - 1) * segments + (j % segments)); };
  for (int j = 0; j < segments; j++) m->add_face({top, ring(1, j + 1), ring(1, j)});
  for (int i = 1; i < n; i++)
    for (int j = 0; j < segments; j++) m->add_face({ring(i, j), ring(i, j + 1), ring(i + 1, j + 1), ring(i + 1, j)});
  for (int j = 0; j < segments; j++) m->add_face({bottom, ring(n, j), ring(n, j + 1)});
  orient_outward(*m);
  m->smooth = true;
  assign_uvs(*m, UvKind::Sphere);
  return m;
}

MeshPtr cylinder(float r, float height, int seg) {
  auto m = std::make_shared<Mesh>();
  m->name = "Cylinder";
  seg = std::max(3, seg);
  float h = height * 0.5f;
  for (int i = 0; i < seg; i++) {
    float a = 2.0f * kPi * i / seg;
    m->add_vert({r * std::cos(a), -h, r * std::sin(a)});
    m->add_vert({r * std::cos(a), h, r * std::sin(a)});
  }
  std::vector<uint32_t> bottom, top;
  for (int i = 0; i < seg; i++) {
    uint32_t b0 = i * 2, t0 = b0 + 1, b1 = ((i + 1) % seg) * 2, t1 = b1 + 1;
    m->add_face({b0, t0, t1, b1});
    bottom.push_back(b0);
    top.push_back(t0);
  }
  m->add_face(bottom.data(), bottom.size());
  m->add_face(top.data(), top.size());
  orient_outward(*m);
  assign_uvs(*m, UvKind::Cylinder, r * 2.0f, height);
  return m;
}

MeshPtr cone(float r, float height, int seg) {
  auto m = std::make_shared<Mesh>();
  m->name = "Cone";
  seg = std::max(3, seg);
  std::vector<uint32_t> base;
  for (int i = 0; i < seg; i++) {
    float a = 2.0f * kPi * i / seg;
    base.push_back(m->add_vert({r * std::cos(a), -height * 0.5f, r * std::sin(a)}));
  }
  uint32_t apex = m->add_vert({0, height * 0.5f, 0});
  for (int i = 0; i < seg; i++) m->add_face({base[i], apex, base[(i + 1) % seg]});
  m->add_face(base.data(), base.size());
  orient_outward(*m, {0, -height * 0.1f, 0});
  assign_uvs(*m, UvKind::Cylinder, r * 2.0f, height);
  return m;
}

MeshPtr torus(float R, float r, int ms, int ns) {
  auto m = std::make_shared<Mesh>();
  m->name = "Torus";
  for (int i = 0; i < ms; i++) {
    float u = 2.0f * kPi * i / ms;
    for (int j = 0; j < ns; j++) {
      float v = 2.0f * kPi * j / ns;
      m->add_vert({(R + r * std::cos(v)) * std::cos(u), r * std::sin(v), (R + r * std::cos(v)) * std::sin(u)});
    }
  }
  for (int i = 0; i < ms; i++)
    for (int j = 0; j < ns; j++) {
      uint32_t a = i * ns + j, b = ((i + 1) % ms) * ns + j, c = ((i + 1) % ms) * ns + (j + 1) % ns, d = i * ns + (j + 1) % ns;
      m->add_face({a, b, c, d});
    }
  /* Orient relative to the tube centre line. */
  for (size_t f = 0; f < m->face_count(); f++) {
    Vec3 c = m->face_center(f);
    Vec3 ring = normalize(Vec3(c.x, 0, c.z)) * R;
    if (dot(m->face_normal(f), c - ring) < 0)
      std::reverse(m->corner_verts.begin() + m->face_offsets[f], m->corner_verts.begin() + m->face_offsets[f + 1]);
  }
  m->smooth = true;
  assign_uvs(*m, UvKind::Torus, R);
  return m;
}

}  // namespace primitives

/* ===================================================================== */
/* Operators                                                              */
/* ===================================================================== */

namespace meshops {

std::vector<Vec3> vertex_normals(const Mesh &m) {
  std::vector<Vec3> n(m.vert_count(), Vec3(0.0f));
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    uint32_t k = m.face_size(f);
    /* Area-weighted (unnormalized Newell vector). */
    Vec3 fn(0.0f);
    for (uint32_t i = 0; i < k; i++) {
      Vec3 a = m.positions[v[i]], b = m.positions[v[(i + 1) % k]];
      fn.x += (a.y - b.y) * (a.z + b.z);
      fn.y += (a.z - b.z) * (a.x + b.x);
      fn.z += (a.x - b.x) * (a.y + b.y);
    }
    for (uint32_t i = 0; i < k; i++) n[v[i]] += fn;
  }
  for (auto &x : n) x = normalize(x);
  return n;
}

void vertex_neighbors(const Mesh &m, std::vector<uint32_t> &offsets, std::vector<uint32_t> &nbrs) {
  std::vector<std::pair<uint32_t, uint32_t>> e;
  m.edges(e);
  offsets.assign(m.vert_count() + 1, 0);
  for (auto &p : e) { offsets[p.first + 1]++; offsets[p.second + 1]++; }
  for (size_t i = 0; i < m.vert_count(); i++) offsets[i + 1] += offsets[i];
  nbrs.resize(offsets.back());
  std::vector<uint32_t> fill(offsets.begin(), offsets.end() - 1);
  for (auto &p : e) {
    nbrs[fill[p.first]++] = p.second;
    nbrs[fill[p.second]++] = p.first;
  }
}

/* Shared topology pass for both subdivision flavours.
 * Optimised after profiling (docs/PERFORMANCE.md): the edge table is built
 * in linear time by bucketing corners on their lower vertex (no global sort),
 * each bucket directly yields the corners sharing an edge (no extra scatter),
 * and the independent per-face / per-edge / per-corner stages run in parallel. */
static Mesh subdivide_impl(const Mesh &in, bool smooth) {
  const size_t nv = in.vert_count(), nf = in.face_count(), nc = in.corner_count();
  JobSystem &js = JobSystem::global();

  /* corner -> face lookup and face points (parallel). */
  std::vector<uint32_t> corner_face(nc);
  std::vector<Vec3> fp(nf);
  js.parallel_for((int64_t)nf, 4096, [&](int64_t b, int64_t e) {
    for (int64_t f = b; f < e; f++) {
      Vec3 c(0.0f);
      for (uint32_t k = in.face_offsets[f]; k < in.face_offsets[f + 1]; k++) {
        corner_face[k] = (uint32_t)f;
        c += in.positions[in.corner_verts[k]];
      }
      uint32_t n = in.face_offsets[f + 1] - in.face_offsets[f];
      fp[f] = n ? c / (float)n : c;
    }
  });
  auto next_vert = [&](uint32_t c) {
    uint32_t f = corner_face[c], b = in.face_offsets[f], n = in.face_offsets[f + 1] - b;
    return in.corner_verts[b + (c - b + 1) % n];
  };

  /* 1. Edge table: counting sort of corners by min(vertex) (CSR buckets). */
  std::vector<uint32_t> offs(nv + 1, 0);
  for (uint32_t c = 0; c < (uint32_t)nc; c++) offs[std::min(in.corner_verts[c], next_vert(c)) + 1]++;
  for (size_t i = 0; i < nv; i++) offs[i + 1] += offs[i];
  struct Entry {
    uint32_t hi, corner;
  };
  std::vector<Entry> bucket(nc);
  {
    std::vector<uint32_t> fill(offs.begin(), offs.end() - 1);
    for (uint32_t c = 0; c < (uint32_t)nc; c++) {
      uint32_t a = in.corner_verts[c], d = next_vert(c);
      bucket[fill[std::min(a, d)]++] = {std::max(a, d), c};
    }
  }
  std::vector<uint32_t> corner_edge(nc);
  std::vector<uint32_t> edge_lo, edge_hi;
  std::vector<uint8_t> edge_faces;
  std::vector<Vec3> edge_face_sum;
  edge_lo.reserve(nc / 2 + 8);
  edge_hi.reserve(nc / 2 + 8);
  edge_faces.reserve(nc / 2 + 8);
  edge_face_sum.reserve(nc / 2 + 8);
  for (uint32_t lo = 0; lo < (uint32_t)nv; lo++) {
    Entry *b = bucket.data() + offs[lo], *e = bucket.data() + offs[lo + 1];
    for (Entry *p = b + 1; p < e; p++)
      for (Entry *q = p; q > b && q[-1].hi > q[0].hi; q--) std::swap(q[-1], q[0]);
    for (Entry *p = b; p < e; p++) {
      if (p == b || p[-1].hi != p->hi) {
        edge_lo.push_back(lo);
        edge_hi.push_back(p->hi);
        edge_faces.push_back(0);
        edge_face_sum.push_back(Vec3(0.0f));
      }
      uint32_t id = (uint32_t)edge_lo.size() - 1;
      corner_edge[p->corner] = id;
      if (edge_faces[id] < 255) edge_faces[id]++;
      edge_face_sum[id] += fp[corner_face[p->corner]];
    }
  }
  const size_t ne = edge_lo.size();

  /* 2. Edge points (parallel). */
  std::vector<Vec3> ep(ne);
  js.parallel_for((int64_t)ne, 8192, [&](int64_t b, int64_t e) {
    for (int64_t i = b; i < e; i++) {
      Vec3 pa = in.positions[edge_lo[i]], pb = in.positions[edge_hi[i]];
      ep[i] = (smooth && edge_faces[i] == 2) ? (pa + pb + edge_face_sum[i]) * 0.25f : (pa + pb) * 0.5f;
    }
  });

  /* 3. Moved original vertices. */
  std::vector<Vec3> vp = in.positions;
  if (smooth) {
    std::vector<Vec3> fsum(nv, Vec3(0.0f)), esum(nv, Vec3(0.0f)), bsum(nv, Vec3(0.0f));
    std::vector<uint32_t> fcount(nv, 0), ecount(nv, 0), bcount(nv, 0);
    for (size_t c = 0; c < nc; c++) {
      uint32_t v = in.corner_verts[c];
      fsum[v] += fp[corner_face[c]];
      fcount[v]++;
    }
    for (size_t e = 0; e < ne; e++) {
      uint32_t a = edge_lo[e], b = edge_hi[e];
      Vec3 mid = (in.positions[a] + in.positions[b]) * 0.5f;
      esum[a] += mid; esum[b] += mid;
      ecount[a]++; ecount[b]++;
      if (edge_faces[e] == 1) {
        bsum[a] += mid; bsum[b] += mid;
        bcount[a]++; bcount[b]++;
      }
    }
    js.parallel_for((int64_t)nv, 8192, [&](int64_t b, int64_t e) {
      for (int64_t v = b; v < e; v++) {
        if (bcount[v] == 2) vp[v] = bsum[v] * 0.25f + in.positions[v] * 0.5f;  // boundary rule
        else if (bcount[v] == 0 && fcount[v] >= 3) {
          float n = (float)fcount[v];
          Vec3 F = fsum[v] / n, R = esum[v] / (float)ecount[v];
          vp[v] = (F + R * 2.0f + in.positions[v] * (n - 3.0f)) / n;
        }
      }
    });
  }

  /* 4. Assemble [verts | edge points | face points]; corner c becomes quad c.
   * Face-corner attributes are subdivided linearly per face (UVs stay
   * continuous inside each face; Blender's default "Keep Boundaries" UV smooth
   * is approximated by linear interpolation). */
  Mesh out;
  out.name = in.name;
  out.smooth = in.smooth || smooth;
  out.smooth_angle = in.smooth_angle;
  out.positions.resize(nv + ne + nf);
  std::copy(vp.begin(), vp.end(), out.positions.begin());
  std::copy(ep.begin(), ep.end(), out.positions.begin() + nv);
  std::copy(fp.begin(), fp.end(), out.positions.begin() + nv + ne);
  out.corner_verts.resize(nc * 4);
  out.face_offsets.resize(nc + 1);
  const bool uv = in.has_uvs();
  if (uv) out.uvs.resize(nc * 4);
  if (!in.face_material.empty()) out.face_material.resize(nc);
  if (!in.face_smooth.empty()) out.face_smooth.resize(nc);
  if (in.face_group.size() == nf) out.face_group.resize(nc);  // (task 0238: a child face keeps its parent's group, hidden stays hidden)
  const uint32_t ebase = (uint32_t)nv, fbase = (uint32_t)(nv + ne);
  js.parallel_for((int64_t)nf, 2048, [&](int64_t b, int64_t e) {
    for (int64_t f = b; f < e; f++) {
      uint32_t first = in.face_offsets[f], n = in.face_offsets[f + 1] - first;
      Vec2 fuv(0.0f, 0.0f);
      if (uv) {
        for (uint32_t i = 0; i < n; i++) fuv += in.uvs[first + i];
        fuv = fuv / (float)n;
      }
      for (uint32_t i = 0; i < n; i++) {
        uint32_t c = first + i, cprev = first + (i + n - 1) % n, cnext = first + (i + 1) % n;
        uint32_t *q = &out.corner_verts[(size_t)c * 4];
        q[0] = in.corner_verts[c];
        q[1] = ebase + corner_edge[c];
        q[2] = fbase + (uint32_t)f;
        q[3] = ebase + corner_edge[cprev];
        out.face_offsets[c + 1] = (c + 1) * 4;
        if (uv) {
          Vec2 *t = &out.uvs[(size_t)c * 4];
          t[0] = in.uvs[c];
          t[1] = (in.uvs[c] + in.uvs[cnext]) * 0.5f;
          t[2] = fuv;
          t[3] = (in.uvs[cprev] + in.uvs[c]) * 0.5f;
        }
        if (!out.face_material.empty()) out.face_material[c] = in.material_of((size_t)f);
        if (!out.face_smooth.empty()) out.face_smooth[c] = in.smooth_of((size_t)f) ? 1 : 0;
        if (!out.face_group.empty()) out.face_group[c] = in.face_group[(size_t)f];
      }
    }
  });
  out.face_offsets[0] = 0;
  for (size_t index : valid_corner_layers(in)) {
    const auto &layer = in.color_attributes[index];
    auto child = out.make_color(layer.name, layer.domain, {});
    for (size_t f = 0; f < nf; ++f) {
      const uint32_t first = in.face_offsets[f], n = in.face_size(f);
      Vec4 center;
      for (uint32_t k = 0; k < n; ++k) center = center + layer.rgba[first + k];
      if (n) center = center * (1.0f / float(n));
      for (uint32_t k = 0; k < n; ++k) {
        const uint32_t corner = first + k;
        auto *rgba = &child.rgba[(size_t)corner * 4];
        rgba[0] = layer.rgba[corner];
        rgba[1] = (rgba[0] + layer.rgba[first + (k + 1) % n]) * 0.5f;
        rgba[2] = center;
        rgba[3] = (rgba[0] + layer.rgba[first + (k + n - 1) % n]) * 0.5f;
      }
    }
    out.color_attributes.push_back(std::move(child));
  }
  restore_color_choices(in, out);
  /* Seams and sharp edges split along with their edge. */
  auto split = [&](const std::vector<uint64_t> &src, std::vector<uint64_t> &dst) {
    for (uint64_t k : src) {
      uint32_t a = (uint32_t)(k >> 32), bb = (uint32_t)(k & 0xFFFFFFFF);
      auto lo = std::lower_bound(edge_lo.begin(), edge_lo.end(), a);
      for (size_t e = (size_t)(lo - edge_lo.begin()); e < ne && edge_lo[e] == a; e++)
        if (edge_hi[e] == bb) {
          dst.push_back(Mesh::edge_key(a, ebase + (uint32_t)e));
          dst.push_back(Mesh::edge_key(ebase + (uint32_t)e, bb));
        }
    }
    std::sort(dst.begin(), dst.end());
  };
  split(in.seams, out.seams);
  split(in.sharp_edges, out.sharp_edges);
  out.seams_sharp = in.seams_sharp;
  out.touch();
  return out;
}

Mesh subdivide_catmull_clark(const Mesh &in) { return subdivide_impl(in, true); }
Mesh subdivide_simple(const Mesh &in) { return subdivide_impl(in, false); }

/* Ear-clipping triangulation of one face: local corner indices, 3 per triangle. */
void triangulate_face_local(const Mesh &m, size_t f, std::vector<uint32_t> &local) { bl::triangulate_face(m, f, local); }

void triangulate(Mesh &m) {
  FaceBuilder fb(m);
  std::vector<uint32_t> local;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    triangulate_face(m, f, local);
    for (size_t i = 0; i < local.size(); i += 3) {
      uint32_t tv[3] = {v[local[i]], v[local[i + 1]], v[local[i + 2]]};
      Vec2 tt[3];
      if (fb.has_uv)
        for (int k = 0; k < 3; k++) tt[k] = m.uvs[m.face_offsets[f] + local[i + k]];
      fb.add(tv, 3, fb.has_uv ? tt : nullptr, m.material_of(f), m.smooth_of(f), f);
    }
  }
  fb.commit(m);
  m.touch();
}

void flip_normals(Mesh &m) {
  for (size_t f = 0; f < m.face_count(); f++) reverse_face(m, f);
  m.touch();
}

bool apply_rotation_scale(MeshPtr &mesh, Quat rotation, Vec3 scale) {
  if (!mesh) return false;
  for (int i = 0; i < 3; ++i)
    if (!finite_bits(scale[i]) || scale[i] == 0) return false;
  const Mat4 rs = Mat4::trs(Vec3(0), rotation, scale);
  for (float value : rs.m)
    if (!finite_bits(value)) return false;

  Mesh &m = *mesh_make_mutable(mesh);
  for (Vec3 &p : m.positions) p = rs.point(p);
  for (ShapeKey &k : m.shape_keys)
    for (Vec3 &d : k.delta) d = rs.dir(d);
  if (m.custom_normals_fit()) {
    for (Vec3 &n : m.custom_normals) {
      // A zero normal requests the face normal (Mesh::corner_normals).
      const float len = length(n);
      if (!finite_bits(len) || len <= 1e-12f) {
        n = {};
        continue;
      }
      // (R S)^-T = R S^-1. Divide in double so a small but valid axis
      // cannot overflow the squared length used for normalization.
      const double x = double(n.x) / scale.x, y = double(n.y) / scale.y, z = double(n.z) / scale.z;
      const double norm = std::sqrt(x*x + y*y + z*z);
      n = rotation.rotate({float(x/norm), float(y/norm), float(z/norm)});
    }
  }
  const bool mirrored = (scale.x < 0) ^ (scale.y < 0) ^ (scale.z < 0);
  if (mirrored) flip_normals(m);  // also reverses UVs and corner colours
  else m.touch();
  return true;
}

/* Seams and sharp edges follow their vertices to new indices. */
static void remap_seams(Mesh &m, const std::vector<uint32_t> &remap) {
  for (std::vector<uint64_t> *edges : {&m.seams, &m.sharp_edges, &m.loose_edges}) {
    std::vector<uint64_t> out;
    for (uint64_t k : *edges) {
      uint32_t a = remap[(size_t)(k >> 32)], b = remap[(size_t)(k & 0xFFFFFFFF)];
      if (a != UINT32_MAX && b != UINT32_MAX && a != b) out.push_back(Mesh::edge_key(a, b));
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    *edges = std::move(out);
  }
}

std::vector<uint32_t> remove_loose_verts(Mesh &m) {
  std::vector<uint32_t> remap(m.vert_count(), UINT32_MAX);
  std::vector<uint8_t> used(m.vert_count(), 0);
  for (uint32_t v : m.corner_verts) used[v] = 1;
  for (uint64_t k : m.loose_edges)  // wire edges keep their vertices
    if ((k >> 32) < used.size() && (k & 0xFFFFFFFF) < used.size()) used[(size_t)(k >> 32)] = used[(size_t)(k & 0xFFFFFFFF)] = 1;
  std::vector<Vec3> np;
  np.reserve(m.vert_count());
  for (size_t i = 0; i < m.vert_count(); i++)
    if (used[i]) {
      remap[i] = (uint32_t)np.size();
      np.push_back(m.positions[i]);
    }
  for (uint32_t &v : m.corner_verts) v = remap[v];
  for (VertexGroup &g : m.vertex_groups) {  // groups that fitted the old numbering follow the remap
    if (g.weights.size() != remap.size()) continue;
    std::vector<float> w(np.size(), 0.0f);
    for (size_t i = 0; i < remap.size(); i++)
      if (remap[i] != UINT32_MAX) w[remap[i]] = g.weights[i];
    g.weights = std::move(w);
  }
  m.remap_color_vertices(remap, np.size());  // (ADR 0152)
  for (ShapeKey &k : m.shape_keys) {  // (round 358: keys that fitted follow the remap too)
    if (k.delta.size() != remap.size()) continue;
    std::vector<Vec3> d(np.size(), Vec3(0.0f));
    for (size_t i = 0; i < remap.size(); i++)
      if (remap[i] != UINT32_MAX) d[remap[i]] = k.delta[i];
    k.delta = std::move(d);
  }
  m.positions = std::move(np);
  remap_seams(m, remap);
  m.touch();
  return remap;
}

/* After remapping vertices, collapse repeated consecutive corners and drop
 * faces that degenerate below 3 corners. */
static void cleanup_faces_impl(Mesh &m, const std::vector<uint8_t> &collapsed) {
  FaceBuilder fb(m);
  std::vector<uint32_t> v;
  std::vector<Vec2> t;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (!collapsed.empty() && collapsed[f]) continue;
    v.clear();
    t.clear();
    uint32_t b = m.face_offsets[f], n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++)
      if (v.empty() || v.back() != m.corner_verts[b + i]) {
        v.push_back(m.corner_verts[b + i]);
        if (fb.has_uv) t.push_back(m.uvs[b + i]);
      }
    while (v.size() > 1 && v.back() == v.front()) {
      v.pop_back();
      if (fb.has_uv) t.pop_back();
    }
    if (v.size() >= 3) fb.add(v.data(), v.size(), fb.has_uv ? t.data() : nullptr, m.material_of(f), m.smooth_of(f), f);
  }
  fb.commit(m);
}

void cleanup_faces(Mesh &m) { cleanup_faces_impl(m, {}); }

static size_t finish_merge(Mesh &m, const std::vector<uint32_t> &target, bool selected = false) {
  size_t merged = 0;
  for (size_t i = 0; i < target.size(); i++) merged += target[i] != i;
  /* Opposite corners welded together leave A-B-A-C, two backtracking
   * edges with no surface. Leave pre-existing pinches elsewhere alone. */
  std::vector<uint8_t> collapsed;
  if (selected && merged)
    for (size_t f = 0; f < m.face_count(); f++) {
      if (m.face_size(f) != 4) continue;
      const uint32_t *v = m.face_verts(f);
      if ((v[0] != v[2] && target[v[0]] == target[v[2]]) || (v[1] != v[3] && target[v[1]] == target[v[3]])) {
        if (collapsed.empty()) collapsed.resize(m.face_count());
        collapsed[f] = 1;
      }
    }
  for (size_t i : valid_corner_layers(m))
    for (uint32_t &v : m.color_attributes[i].corners) v = target[v];
  for (uint32_t &v : m.corner_verts) v = target[v];
  remap_seams(m, target);
  cleanup_faces_impl(m, collapsed);
  remove_loose_verts(m);
  return merged;
}

size_t merge_by_distance(Mesh &m, float dist) {
  const float cell = std::max(dist, 1e-6f), d2 = dist * dist;
  auto key = grid_key;
  auto cell_of = [&](float v) { return grid_cell((double)v / cell); };
  std::unordered_map<uint64_t, uint32_t> head;  // cell -> first kept vertex
  head.reserve(m.vert_count() * 2);
  std::vector<uint32_t> next(m.vert_count(), UINT32_MAX);
  std::vector<uint32_t> target(m.vert_count());
  for (uint32_t i = 0; i < (uint32_t)m.vert_count(); i++) {
    Vec3 p = m.positions[i];
    const int64_t cx = cell_of(p.x), cy = cell_of(p.y), cz = cell_of(p.z);
    uint32_t found = UINT32_MAX;
    for (int64_t dz = -1; dz <= 1 && found == UINT32_MAX; dz++)
      for (int64_t dy = -1; dy <= 1 && found == UINT32_MAX; dy++)
        for (int64_t dx = -1; dx <= 1 && found == UINT32_MAX; dx++) {
          auto it = head.find(key(cx + dx, cy + dy, cz + dz));
          if (it == head.end()) continue;
          for (uint32_t k = it->second; k != UINT32_MAX; k = next[k])
            if (length_sq(m.positions[k] - p) <= d2) { found = k; break; }
        }
    if (found != UINT32_MAX) { target[i] = found; continue; }
    target[i] = i;
    uint64_t k = key(cx, cy, cz);
    auto it = head.find(k);
    next[i] = it == head.end() ? UINT32_MAX : it->second;
    head[k] = i;
  }
  return finish_merge(m, target);
}

/* Blender's Merge by Distance on a selection: selected vertices closer than dist weld
 * (to the first of them); with `unselected`, a selected vertex may also weld onto an
 * unselected one nearby (Blender: Merge > By Distance > Unselected). */
size_t merge_by_distance_selected(Mesh &m, float dist, const std::vector<uint8_t> &sel, bool unselected) {
  if (!std::isfinite(dist) || dist < 0) return 0;
  const float cell = std::max(dist, 1e-6f), d2 = dist * dist;
  auto key = grid_key;
  auto is_sel = [&](uint32_t v) { return v < sel.size() && sel[v]; };
  std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
  std::vector<uint32_t> target(m.vert_count());
  for (uint32_t i = 0; i < (uint32_t)m.vert_count(); i++) target[i] = i;
  auto cell_of = [&](Vec3 p, int64_t &cx, int64_t &cy, int64_t &cz) {
    cx = grid_cell((double)p.x / cell);
    cy = grid_cell((double)p.y / cell);
    cz = grid_cell((double)p.z / cell);
  };
  /* Unselected targets first (they stay where they are), then selected ones in order. */
  if (unselected)
    for (uint32_t i = 0; i < (uint32_t)m.vert_count(); i++)
      if (!is_sel(i)) {
        int64_t cx, cy, cz;
        cell_of(m.positions[i], cx, cy, cz);
        grid[key(cx, cy, cz)].push_back(i);
      }
  for (uint32_t i = 0; i < (uint32_t)m.vert_count(); i++) {
    if (!is_sel(i)) continue;
    const Vec3 p = m.positions[i];
    int64_t cx, cy, cz;
    cell_of(p, cx, cy, cz);
    uint32_t found = UINT32_MAX;
    for (int64_t dz = -1; dz <= 1 && found == UINT32_MAX; dz++)
      for (int64_t dy = -1; dy <= 1 && found == UINT32_MAX; dy++)
        for (int64_t dx = -1; dx <= 1 && found == UINT32_MAX; dx++) {
          auto it = grid.find(key(cx + dx, cy + dy, cz + dz));
          if (it == grid.end()) continue;
          for (uint32_t k : it->second)
            if (length_sq(m.positions[k] - p) <= d2) {
              found = k;
              break;
            }
        }
    if (found != UINT32_MAX) target[i] = found;
    else grid[key(cx, cy, cz)].push_back(i);
  }
  return finish_merge(m, target, true);
}

size_t merge_by_distance_naive(Mesh &m, float dist) {
  const float d2 = dist * dist;
  std::vector<uint32_t> target(m.vert_count());
  std::vector<uint32_t> kept;
  for (uint32_t i = 0; i < (uint32_t)m.vert_count(); i++) {
    target[i] = i;
    for (uint32_t k : kept)
      if (length_sq(m.positions[k] - m.positions[i]) <= d2) { target[i] = k; break; }
    if (target[i] == i) kept.push_back(i);
  }
  return finish_merge(m, target);
}

std::vector<uint32_t> region_wedges(const Mesh &m, const std::vector<uint8_t> &face_sel) {
  std::vector<uint32_t> parent(m.corner_count(), UINT32_MAX);
  std::unordered_map<uint64_t, std::vector<std::pair<uint32_t, uint32_t>>> by_edge;  // edge -> (face, corner of its start)
  for (size_t f = 0; f < m.face_count(); f++) {
    if (f >= face_sel.size() || !face_sel[f]) continue;
    const uint32_t b = m.face_offsets[f], n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++) {
      parent[b + i] = b + i;
      by_edge[Mesh::edge_key(m.corner_verts[b + i], m.corner_verts[b + (i + 1) % n])].push_back({(uint32_t)f, b + i});
    }
  }
  std::function<uint32_t(uint32_t)> find = [&](uint32_t c) {
    while (parent[c] != c) c = parent[c] = parent[parent[c]];
    return c;
  };
  auto next_corner = [&](uint32_t f, uint32_t c) { return m.face_offsets[f] + (c - m.face_offsets[f] + 1) % m.face_size(f); };
  for (auto &[k, uses] : by_edge) {
    if (uses.size() != 2) continue;  // the outline (or a non-manifold edge): faces stay apart there
    const auto [f, c] = uses[0];
    const auto [g, d] = uses[1];
    /* f runs a -> b from c, g the other way (or the same way, when the region is inconsistently wound). */
    const uint32_t fa = c, fb = next_corner(f, c), ga = d, gb = next_corner(g, d);
    const bool opposite = m.corner_verts[ga] == m.corner_verts[fb];
    const uint32_t pairs[2][2] = {{fa, opposite ? gb : ga}, {fb, opposite ? ga : gb}};
    for (auto &p : pairs) {
      const uint32_t x = find(p[0]), y = find(p[1]);
      if (x != y) parent[std::max(x, y)] = std::min(x, y);
    }
  }
  for (uint32_t c = 0; c < parent.size(); c++)
    if (parent[c] != UINT32_MAX) parent[c] = find(c);
  return parent;
}

struct ExtrudeSide {
  uint32_t v[4];
  Vec2 t[4];
  int mat;
  uint32_t corners[4];
};

static ExtrudeSide make_extrude_side(const Mesh &m, size_t f, uint32_t a_corner, uint32_t b_corner,
                                    uint32_t new_a, uint32_t new_b, float distance, bool uv) {
  const uint32_t a = m.corner_verts[a_corner], b = m.corner_verts[b_corner];
  ExtrudeSide side{{a, b, new_b, new_a}, {}, m.material_of(f), {a_corner, b_corner, b_corner, a_corner}};
  if (uv) {
    /* Offset the boundary edge's UVs perpendicular by the extrusion length, keeping texel density. */
    const Vec2 ta = m.uvs[a_corner], tb = m.uvs[b_corner], d = tb - ta;
    const float l = length(d);
    const Vec2 perp = l > 1e-8f ? Vec2(-d.y, d.x) / l : Vec2(0, 0);
    const float uv_per_unit = l / std::max(1e-6f, length(m.positions[b] - m.positions[a]));
    const Vec2 off = perp * (distance * uv_per_unit);
    side.t[0] = ta, side.t[1] = tb, side.t[2] = tb - off, side.t[3] = ta - off;
  }
  return side;
}

static void append_extrude_side(Mesh &m, const ExtrudeSide &side, const std::vector<size_t> &layers, bool uv) {
  m.add_face(side.v, 4, uv ? side.t : nullptr, side.mat);
  append_corner_copies(m, layers, side.corners, 4);
}

void extrude_faces(Mesh &m, std::vector<uint8_t> &face_sel, float distance) {
  const size_t nf = m.face_count();
  face_sel.resize(nf, 0);
  /* Count each undirected edge among selected faces; count==1 means boundary. */
  std::unordered_map<uint64_t, int> count;
  bool any = false;
  for (size_t f = 0; f < nf; f++) {
    if (!face_sel[f]) continue;
    any = true;
    const uint32_t *v = m.face_verts(f);
    uint32_t n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++) count[Mesh::edge_key(v[i], v[(i + 1) % n])]++;
  }
  if (!any) return;
  /* One new vertex per wedge (a vertex the region touches twice gets two). */
  const std::vector<uint32_t> wedge = region_wedges(m, face_sel);
  std::unordered_map<uint32_t, Vec3> wnorm;
  for (size_t f = 0; f < nf; f++) {
    if (!face_sel[f]) continue;
    const Vec3 fn = m.face_normal(f);
    for (uint32_t i = 0; i < m.face_size(f); i++) wnorm[wedge[m.face_offsets[f] + i]] += fn;
  }
  std::unordered_map<uint32_t, uint32_t> neww;
  for (size_t f = 0; f < nf; f++) {
    if (!face_sel[f]) continue;
    for (uint32_t i = 0; i < m.face_size(f); i++) {
      const uint32_t w = wedge[m.face_offsets[f] + i];
      if (!neww.count(w)) neww[w] = m.add_vert(m.positions[m.corner_verts[w]] + normalize(wnorm[w]) * distance);
    }
  }
  auto newc = [&](uint32_t corner) { return neww[wedge[corner]]; };
  std::vector<ExtrudeSide> sides;
  const auto layers = valid_corner_layers(m);
  const bool uv = m.has_uvs();
  for (size_t f = 0; f < nf; f++) {
    if (!face_sel[f]) continue;
    uint32_t b = m.face_offsets[f], n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++) {
      const uint32_t a = b + i, c = b + (i + 1) % n;
      if (count[Mesh::edge_key(m.corner_verts[a], m.corner_verts[c])] == 1)
        sides.push_back(make_extrude_side(m, f, a, c, newc(a), newc(c), distance, uv));
    }
    for (uint32_t i = 0; i < n; i++) m.corner_verts[b + i] = newc(b + i);
  }
  for (size_t i : layers) m.color_attributes[i].corners = m.corner_verts;
  for (const ExtrudeSide &side : sides) append_extrude_side(m, side, layers, uv);
  face_sel.resize(m.face_count(), 0);
  /* Fully-enclosed regions leave the old vertices unused. */
  std::vector<uint8_t> used(m.vert_count(), 0);
  for (uint32_t v : m.corner_verts) used[v] = 1;
  if (std::find(used.begin(), used.end(), 0) != used.end()) remove_loose_verts(m);
  m.touch();
}

static bool can_batch_individual_faces(const Mesh &m, const std::vector<uint32_t> &faces) {
  /* The former per-face extrusion can compact the mesh if any vertex has no face.
   * A face with repeated vertices can also suppress walls and join wedges. */
  std::vector<uint32_t> seen(m.vert_count(), UINT32_MAX);
  for (uint32_t v : m.corner_verts) {
    if (v >= seen.size()) return false;
    seen[v] = 0;
  }
  if (std::find(seen.begin(), seen.end(), UINT32_MAX) != seen.end()) return false;
  std::fill(seen.begin(), seen.end(), UINT32_MAX);
  for (uint32_t f : faces) {
    const uint32_t n = m.face_size(f), *verts = m.face_verts(f);
    if (n < 3) return false;
    for (uint32_t i = 0; i < n; i++) {
      const uint32_t v = verts[i];
      if (seen[v] == f) return false;
      seen[v] = f;
    }
  }
  return true;
}

static bool batch_individual_faces(Mesh &m, const std::vector<uint32_t> &faces, float distance) {
  const bool uv = m.has_uvs();
  if (faces.size() < 2 || (!uv && !m.uvs.empty()) || !can_batch_individual_faces(m, faces)) return false;
  const auto layers = valid_corner_layers(m);
  const size_t corner_layers = std::count_if(m.color_attributes.begin(), m.color_attributes.end(),
                                             [](const ColorAttribute &col) { return col.domain == ColorAttribute::Domain::Corner; });
  if (layers.size() != corner_layers) return false;

  std::vector<uint32_t> front;
  for (uint32_t f : faces) {
    const uint32_t base = m.face_offsets[f], n = m.face_size(f);
    /* The old path accumulates one face normal per wedge, starting at zero. */
    Vec3 normal;
    normal += m.face_normal(f);
    const Vec3 shift = normalize(normal) * distance;
    front.clear();
    for (uint32_t i = 0; i < n; i++) front.push_back(m.add_vert(m.positions[m.corner_verts[base + i]] + shift));
    for (uint32_t i = 0; i < n; i++) {
      const uint32_t next = (i + 1) % n;
      append_extrude_side(m, make_extrude_side(m, f, base + i, base + next, front[i], front[next], distance, uv), layers, uv);
    }
    std::copy(front.begin(), front.end(), m.corner_verts.begin() + base);
    for (size_t layer : layers)
      std::copy(front.begin(), front.end(), m.color_attributes[layer].corners.begin() + base);
    m.touch();
  }
  return true;
}

size_t extrude_individual(Mesh &m, std::vector<uint8_t> &face_sel, float distance) {
  face_sel.resize(m.face_count(), 0);
  std::vector<uint32_t> faces;
  for (size_t f = 0; f < face_sel.size(); f++)
    if (face_sel[f]) faces.push_back((uint32_t)f);
  if (!batch_individual_faces(m, faces, distance))
    for (uint32_t f : faces) {
      std::vector<uint8_t> one(m.face_count(), 0);
      one[f] = 1;
      extrude_faces(m, one, distance);  // face f keeps its index; walls are appended
    }
  face_sel.assign(m.face_count(), 0);
  for (uint32_t f : faces) face_sel[f] = 1;
  return faces.size();
}

void inset_faces(Mesh &m, std::vector<uint8_t> &face_sel, float amount) {
  face_sel.resize(m.face_count(), 0);
  FaceBuilder fb(m);
  std::vector<uint8_t> sel;
  amount = clampf(amount, 0.0f, 1.0f);
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    uint32_t b = m.face_offsets[f], n = m.face_size(f);
    const Vec2 *t = fb.has_uv ? &m.uvs[b] : nullptr;
    if (!face_sel[f]) {
      fb.add(v, n, t, m.material_of(f), m.smooth_of(f), f);
      sel.push_back(0);
      continue;
    }
    Vec3 c = m.face_center(f);
    Vec2 tc(0.0f, 0.0f);
    if (t) {
      for (uint32_t i = 0; i < n; i++) tc += t[i];
      tc = tc / (float)n;
    }
    std::vector<uint32_t> inner(n);
    std::vector<Vec2> tin(n);
    for (uint32_t i = 0; i < n; i++) {
      inner[i] = m.add_vert(lerp(m.positions[v[i]], c, amount));
      if (t) tin[i] = t[i] + (tc - t[i]) * amount;
    }
    for (uint32_t i = 0; i < n; i++) {
      uint32_t j = (i + 1) % n;
      uint32_t q[4] = {v[i], v[j], inner[j], inner[i]};
      Vec2 tq[4];
      if (t) { tq[0] = t[i]; tq[1] = t[j]; tq[2] = tin[j]; tq[3] = tin[i]; }
      fb.add(q, 4, t ? tq : nullptr, m.material_of(f), m.smooth_of(f), f);
      fb.face_point(f,fb.cv.size()-2,b+j,amount);
      fb.face_point(f,fb.cv.size()-1,b+i,amount);
      sel.push_back(0);
    }
    fb.add(inner.data(), n, t ? tin.data() : nullptr, m.material_of(f), m.smooth_of(f), f);
    if (!fb.layers.empty())
      for (uint32_t i = 0; i < n; ++i) fb.face_point(f,fb.cv.size()-n+i,b+i,amount);
    sel.push_back(1);
  }
  fb.commit(m);
  face_sel = std::move(sel);
  m.touch();
}

void delete_faces(Mesh &m, const std::vector<uint8_t> &face_sel) {
  FaceBuilder fb(m);
  for (size_t f = 0; f < m.face_count(); f++) {
    if (f < face_sel.size() && face_sel[f]) continue;
    fb.add(m.face_verts(f), m.face_size(f), fb.has_uv ? &m.uvs[m.face_offsets[f]] : nullptr, m.material_of(f), m.smooth_of(f), f);
  }
  fb.commit(m);
  remove_loose_verts(m);
}

void smooth_laplacian(Mesh &m, float factor, int iterations, const std::vector<uint8_t> *mask) {
  std::vector<uint32_t> off, nb;
  vertex_neighbors(m, off, nb);
  std::vector<Vec3> next(m.vert_count());
  for (int it = 0; it < iterations; it++) {
    for (size_t v = 0; v < m.vert_count(); v++) {
      uint32_t b = off[v], e = off[v + 1];
      if (b == e || (mask && (v >= mask->size() || !(*mask)[v]))) { next[v] = m.positions[v]; continue; }
      Vec3 avg(0.0f);
      for (uint32_t k = b; k < e; k++) avg += m.positions[nb[k]];
      avg = avg / (float)(e - b);
      next[v] = m.positions[v] + (avg - m.positions[v]) * factor;
    }
    m.positions.swap(next);
  }
  m.touch();
}

void randomize(Mesh &m, float amount, uint32_t seed) {
  auto n = vertex_normals(m);
  uint32_t s = seed ? seed : 1;
  for (size_t v = 0; v < m.vert_count(); v++) {
    s = s * 1664525u + 1013904223u;
    float r = ((s >> 8) / 16777216.0f) * 2.0f - 1.0f;
    m.positions[v] += n[v] * (r * amount);
  }
  m.touch();
}


/* ===================================================================== */
/* Edit-mode topology tools (Blender: bmesh/tools + editors/mesh)         */
/* ===================================================================== */

static int corner_in_face(const Mesh &m, size_t f, uint32_t vert) {
  const uint32_t *v = m.face_verts(f);
  for (uint32_t i = 0; i < m.face_size(f); i++)
    if (v[i] == vert) return (int)i;
  return -1;
}

std::vector<uint32_t> edge_loop(const Mesh &m, uint32_t a, uint32_t b) {
  const EdgeFaces ef(m, EdgeFaces::Table::MainThreadCache);
  if (ef.at(a, b).empty()) return {};
  std::vector<uint32_t> nb;
  /* Next vertex after u -> v (Blender's BMW_EDGELOOP walker): through a
   * valence-4 vertex take the edge that shares no face with (u, v); along a
   * boundary take the other boundary edge. Poles end the loop. */
  auto step = [&](uint32_t u, uint32_t v) -> uint32_t {
    const FaceList fs = ef.at(u, v);
    const bool boundary = fs.size() == 1;
    ef.neighbors(v, nb);
    if (!boundary && (fs.size() != 2 || nb.size() != 4)) return UINT32_MAX;
    uint32_t found = UINT32_MAX;
    int count = 0;
    for (uint32_t w : nb) {
      if (w == u) continue;
      FaceList other = ef.at(v, w);
      if (other.empty()) continue;
      if (boundary) {
        if (other.size() != 1) continue;
      }
      else {
        bool shares = false;
        for (uint32_t f : fs) shares = shares || corner_in_face(m, f, w) >= 0;
        if (shares) continue;
      }
      found = w;
      count++;
    }
    return count == 1 ? found : UINT32_MAX;
  };
  std::vector<uint8_t> seen(m.vert_count(), 0);
  std::vector<uint32_t> fwd{a, b};
  seen[a] = seen[b] = 1;
  bool closed = false;
  for (uint32_t u = a, v = b;;) {
    uint32_t w = step(u, v);
    if (w == UINT32_MAX) break;
    if (w == a) { closed = true; break; }
    if (seen[w]) break;
    seen[w] = 1;
    fwd.push_back(w);
    u = v;
    v = w;
  }
  if (closed) return fwd;
  std::vector<uint32_t> back;
  for (uint32_t u = b, v = a;;) {
    uint32_t w = step(u, v);
    if (w == UINT32_MAX || seen[w]) break;
    seen[w] = 1;
    back.push_back(w);
    u = v;
    v = w;
  }
  std::reverse(back.begin(), back.end());
  back.insert(back.end(), fwd.begin(), fwd.end());
  return back;
}

/* Faces of the quad ring crossing edge (a, b), each with the corner index
 * where its entry edge starts (Blender: BMW_EDGERING). */
struct RingFace {
  uint32_t face;
  uint32_t entry;  // local corner i: entry edge = (i, i+1), exit = (i+2, i+3)
  /* Vertex of the entry / exit edge on the ring's "start" side, so a slid
   * cut stays parallel all the way round. */
  uint32_t side_in, side_out;
};
static std::vector<RingFace> edge_ring(const Mesh &m, const EdgeFaces &ef, uint32_t a, uint32_t b) {
  std::vector<RingFace> ring;
  const FaceList starts = ef.at(a, b);
  if (starts.empty()) return ring;
  std::vector<uint8_t> used(m.face_count(), 0);
  for (uint32_t start : starts) {
    uint32_t ea = a, eb = b, f = start;
    while (!used[f] && m.face_size(f) == 4) {
      used[f] = 1;
      const uint32_t *v = m.face_verts(f);
      int i = corner_in_face(m, f, ea);
      if (i < 0) break;
      /* Entry edge as stored in the face, whatever direction we came from. */
      uint32_t entry = v[(i + 1) % 4] == eb ? (uint32_t)i : (uint32_t)((i + 3) % 4);
      uint32_t c0 = v[entry], c2 = v[(entry + 2) % 4], c3 = v[(entry + 3) % 4];
      /* c0-c3 and c1-c2 are the quad's sides: the start side continues there. */
      uint32_t xa = c0 == ea ? c3 : c2, xb = c0 == ea ? c2 : c3;
      ring.push_back({f, entry, ea, xa});
      const FaceList across = ef.at(xa, xb);
      uint32_t next = UINT32_MAX;
      if (across.size() == 2) next = across[0] == f ? across[1] : across[0];
      if (next == UINT32_MAX) break;
      ea = xa;
      eb = xb;
      f = next;
    }
  }
  return ring;
}

std::vector<uint32_t> loop_cut(Mesh &m, uint32_t a, uint32_t b, int cuts, float factor) {
  cuts = std::max(1, std::min(cuts, 64));
  std::vector<RingFace> ring = edge_ring(m, EdgeFaces(m), a, b);
  if (ring.empty()) return {};
  /* New vertices per split edge, ordered from its start-side vertex. */
  struct Split {
    uint32_t from;
    std::vector<uint32_t> verts;
  };
  std::unordered_map<uint64_t, Split> split;
  std::vector<uint32_t> created;
  auto t_of = [&](int k) {
    /* One cut honours the slide factor (Blender: Loop Cut and Slide). */
    return cuts == 1 ? std::clamp(factor, 0.02f, 0.98f) : (k + 1) / (float)(cuts + 1);
  };
  const bool seams = !m.seams.empty();
  /* p = start-side vertex: the slide factor is measured from it. */
  auto split_edge = [&](uint32_t p, uint32_t q) {
    uint64_t key = Mesh::edge_key(p, q);
    if (split.count(key)) return;
    std::vector<uint32_t> vs;
    for (int k = 0; k < cuts; k++) {
      vs.push_back(m.add_vert(lerp(m.positions[p], m.positions[q], t_of(k))));
      created.push_back(vs.back());
    }
    if (seams && m.is_seam(p, q)) {
      m.set_seam(p, vs.front(), true);
      for (size_t k = 0; k + 1 < vs.size(); k++) m.set_seam(vs[k], vs[k + 1], true);
      m.set_seam(vs.back(), q, true);
      m.set_seam(p, q, false);
    }
    split[key] = {p, std::move(vs)};
  };
  for (const RingFace &rf : ring) {
    const uint32_t *v = m.face_verts(rf.face);
    uint32_t e0 = v[rf.entry], e1 = v[(rf.entry + 1) % 4], x0 = v[(rf.entry + 2) % 4], x1 = v[(rf.entry + 3) % 4];
    split_edge(rf.side_in, rf.side_in == e0 ? e1 : e0);
    split_edge(rf.side_out, rf.side_out == x0 ? x1 : x0);
  }
  std::vector<int> ring_entry(m.face_count(), -1);
  for (const RingFace &rf : ring) ring_entry[rf.face] = (int)rf.entry;
  const bool has_uv = m.has_uvs();
  /* Points of a split edge in the direction p -> q, with interpolated UVs. */
  auto points = [&](uint32_t p, uint32_t q, Vec2 up, Vec2 uq, std::vector<uint32_t> &ov, std::vector<Vec2> &ot) {
    const Split &s = split[Mesh::edge_key(p, q)];
    const auto &vs = s.verts;
    for (int k = 0; k < cuts; k++) {
      int idx = p == s.from ? k : cuts - 1 - k;
      float t = p == s.from ? t_of(idx) : 1.0f - t_of(idx);
      ov.push_back(vs[(size_t)idx]);
      ot.push_back(up + (uq - up) * t);
    }
  };
  FaceBuilder fb(m);
  std::vector<uint32_t> fv;
  std::vector<Vec2> ft;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    const uint32_t base = m.face_offsets[f], n = m.face_size(f);
    auto uv = [&](uint32_t i) { return has_uv ? m.uvs[base + i % n] : Vec2(0.0f, 0.0f); };
    if (ring_entry[f] >= 0) {
      /* Quad [c0 c1 c2 c3], entry (c0,c1), exit (c2,c3): cut into cuts+1 strips. */
      uint32_t e = (uint32_t)ring_entry[f];
      uint32_t c[4] = {v[e], v[(e + 1) % 4], v[(e + 2) % 4], v[(e + 3) % 4]};
      Vec2 t[4] = {uv(e), uv(e + 1), uv(e + 2), uv(e + 3)};
      std::vector<uint32_t> side0, side1;  // along c0->c1 and c3->c2
      std::vector<Vec2> uv0, uv1;
      side0.push_back(c[0]); uv0.push_back(t[0]);
      side1.push_back(c[3]); uv1.push_back(t[3]);
      points(c[0], c[1], t[0], t[1], side0, uv0);
      points(c[3], c[2], t[3], t[2], side1, uv1);
      side0.push_back(c[1]); uv0.push_back(t[1]);
      side1.push_back(c[2]); uv1.push_back(t[2]);
      for (size_t k = 0; k + 1 < side0.size(); k++) {
        uint32_t q[4] = {side0[k], side0[k + 1], side1[k + 1], side1[k]};
        Vec2 qt[4] = {uv0[k], uv0[k + 1], uv1[k + 1], uv1[k]};
        fb.add(q, 4, has_uv ? qt : nullptr, m.material_of(f), m.smooth_of(f), f);
      }
      continue;
    }
    /* Other faces touching a split edge get the new vertices inserted so the
     * mesh stays free of T-junctions (n-gon caps, triangles). */
    fv.clear();
    ft.clear();
    for (uint32_t i = 0; i < n; i++) {
      fv.push_back(v[i]);
      ft.push_back(uv(i));
      uint32_t w = v[(i + 1) % n];
      if (split.count(Mesh::edge_key(v[i], w))) points(v[i], w, uv(i), uv(i + 1), fv, ft);
    }
    fb.add(fv.data(), fv.size(), has_uv ? ft.data() : nullptr, m.material_of(f), m.smooth_of(f), f);
  }
  fb.commit(m);
  m.touch();
  return created;
}

bool fill(Mesh &m, const std::vector<uint8_t> &vert_sel) {
  std::vector<uint32_t> sel;
  for (size_t i = 0; i < m.vert_count() && i < vert_sel.size(); i++)
    if (vert_sel[i]) sel.push_back((uint32_t)i);
  if (sel.size() < 3) return false;
  EdgeFaces ef(m);
  /* Boundary edges between selected vertices, with the direction the
   * existing face uses (the new face must run the other way). */
  std::unordered_map<uint32_t, std::vector<uint32_t>> adj;
  std::unordered_map<uint64_t, bool> dir_lo_hi;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *fv = m.face_verts(f);
    uint32_t n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++) {
      uint32_t a = fv[i], b = fv[(i + 1) % n];
      if (!vert_sel[a] || !vert_sel[b] || ef.at(a, b).size() != 1) continue;
      adj[a].push_back(b);
      adj[b].push_back(a);
      dir_lo_hi[Mesh::edge_key(a, b)] = a < b;  // the face runs a -> b
    }
  }
  std::vector<uint32_t> order;
  bool chain = adj.size() == sel.size();
  int ends = 0;
  for (auto &[v, n] : adj) {
    if (n.size() > 2) chain = false;
    ends += n.size() == 1;
  }
  if (chain && (ends == 0 || ends == 2)) {
    uint32_t start = adj.begin()->first;
    for (auto &[v, n] : adj)
      if (n.size() == 1) start = v;
    std::unordered_map<uint32_t, uint8_t> seen;
    for (uint32_t v = start, prev = UINT32_MAX;;) {
      order.push_back(v);
      seen[v] = 1;
      uint32_t next = UINT32_MAX;
      for (uint32_t w : adj[v])
        if (w != prev && !seen.count(w)) { next = w; break; }
      if (next == UINT32_MAX) break;
      prev = v;
      v = next;
    }
    if (order.size() != sel.size()) order.clear();
  }
  Vec3 c(0.0f);
  for (uint32_t v : sel) c += m.positions[v];
  c = c / (float)sel.size();
  if (order.empty()) {
    /* Not a boundary loop: order around the best-fit plane (Newell normal of
     * the points sorted by angle around their centroid). */
    Vec3 n(0.0f);
    for (size_t i = 0; i < sel.size(); i++) {
      Vec3 p = m.positions[sel[i]] - c, q = m.positions[sel[(i + 1) % sel.size()]] - c;
      Vec3 x = cross(p, q);
      n += dot(x, n) < 0 ? -x : x;
    }
    if (length_sq(n) < 1e-20f) return false;
    n = normalize(n);
    Vec3 t = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), bt = cross(n, t);
    order = sel;
    std::sort(order.begin(), order.end(), [&](uint32_t x, uint32_t y) {
      Vec3 px = m.positions[x] - c, py = m.positions[y] - c;
      return std::atan2(dot(px, bt), dot(px, t)) < std::atan2(dot(py, bt), dot(py, t));
    });
  }
  /* Winding: oppose a neighbouring boundary edge; else face away from the mesh centre. */
  int vote = 0;
  for (size_t i = 0; i < order.size(); i++) {
    uint32_t p = order[i], q = order[(i + 1) % order.size()];
    auto it = dir_lo_hi.find(Mesh::edge_key(p, q));
    if (it == dir_lo_hi.end()) continue;
    bool existing_p_to_q = (p < q) == it->second;
    vote += existing_p_to_q ? -1 : 1;
  }
  if (vote == 0) {
    Vec3 mc = m.bounds().center();
    Vec3 n(0.0f);
    for (size_t i = 0; i < order.size(); i++)
      n += cross(m.positions[order[i]], m.positions[order[(i + 1) % order.size()]]);
    vote = dot(n, c - mc) >= 0 ? 1 : -1;
  }
  if (vote < 0) std::reverse(order.begin(), order.end());
  /* Material of a neighbouring face, so a filled hole matches its surroundings. */
  int mat = 0;
  for (size_t i = 0; i < order.size(); i++) {
    FaceList fs = ef.at(order[i], order[(i + 1) % order.size()]);
    if (!fs.empty()) { mat = m.material_of(fs[0]); break; }
  }
  BoundaryColors boundary(m);
  m.add_face(order.data(), order.size(), nullptr, mat);
  boundary.fill(m, order);
  m.touch();
  return true;
}

size_t merge_at_center(Mesh &m, const std::vector<uint8_t> &vert_sel) {
  std::vector<uint32_t> target(m.vert_count());
  std::iota(target.begin(), target.end(), 0u);
  Vec3 c(0.0f);
  uint32_t first = UINT32_MAX;
  size_t n = 0;
  for (uint32_t i = 0; i < (uint32_t)m.vert_count() && i < vert_sel.size(); i++)
    if (vert_sel[i]) {
      c += m.positions[i];
      n++;
      if (first == UINT32_MAX) first = i;
      target[i] = first;
    }
  if (n < 2) return 0;
  m.positions[first] = c / (float)n;
  return finish_merge(m, target);
}

void recalc_normals_outside(Mesh &m) {
  const size_t nf = m.face_count();
  if (!nf) return;
  EdgeFaces ef(m);  // stays valid: reversing a face keeps its vertices
  /* Does face f traverse a -> b (rather than b -> a)? */
  auto forward = [&](size_t f, uint32_t a, uint32_t b) {
    int i = corner_in_face(m, f, a);
    return i >= 0 && m.face_verts(f)[(i + 1) % m.face_size(f)] == b;
  };
  /* 1. Consistent winding per connected component: neighbours across a
   *    manifold edge must use it in opposite directions (BFS, Blender's
   *    bmo_recalc_face_normals does the same with a face stack). */
  std::vector<int> comp(nf, -1);
  std::vector<uint8_t> closed;
  int ncomp = 0;
  std::vector<uint32_t> stack;
  for (size_t s = 0; s < nf; s++) {
    if (comp[s] >= 0) continue;
    bool shell_closed = true;
    comp[s] = ncomp;
    stack.assign(1, (uint32_t)s);
    while (!stack.empty()) {
      uint32_t f = stack.back();
      stack.pop_back();
      const uint32_t *v = m.face_verts(f);
      uint32_t n = m.face_size(f);
      for (uint32_t i = 0; i < n; i++) {
        uint32_t a = v[i], b = v[(i + 1) % n];
        const FaceList fs = ef.at(a, b);
        if (fs.size() != 2) {
          shell_closed = false;
          continue;
        }
        uint32_t g = fs[0] == f ? fs[1] : fs[0];
        if (comp[g] >= 0) continue;
        comp[g] = ncomp;
        if (forward(g, a, b)) reverse_face(m, g);
        stack.push_back(g);
        v = m.face_verts(f);
      }
    }
    closed.push_back(shell_closed);
    ncomp++;
  }
  /* 2. Point each component outward: signed volume for closed shells,
   *    otherwise the face farthest from the centre must face away from it. */
  std::vector<double> vol(ncomp, 0.0);
  std::vector<Vec3> csum(ncomp, Vec3(0.0f));
  std::vector<int> ccount(ncomp, 0);
  for (size_t f = 0; f < nf; f++) {
    const uint32_t *v = m.face_verts(f);
    for (uint32_t k = 1; k + 1 < m.face_size(f); k++)
      vol[comp[f]] += dot(m.positions[v[0]], cross(m.positions[v[k]], m.positions[v[k + 1]]));
    csum[comp[f]] += m.face_center(f);
    ccount[comp[f]]++;
  }
  std::vector<uint8_t> use_volume(ncomp);
  std::vector<uint8_t> flip(ncomp);
  bool needs_fallback = false;
  for (int c = 0; c < ncomp; c++) {
    use_volume[c] = closed[c] && std::fabs(vol[c]) > 1e-12;
    flip[c] = use_volume[c] && vol[c] < 0;
    needs_fallback |= !use_volume[c];
  }
  if (needs_fallback) {
    std::vector<float> far_d(ncomp, -1.0f);
    for (size_t f = 0; f < nf; f++) {
      int c = comp[f];
      if (use_volume[c]) continue;
      Vec3 ctr = csum[c] / (float)ccount[c];
      Vec3 d = m.face_center(f) - ctr;
      float l = length_sq(d);
      if (!(l > far_d[c])) continue;
      far_d[c] = l;
      flip[c] = !(dot(m.face_normal(f), d) >= 0);
    }
  }
  for (size_t f = 0; f < nf; f++)
    if (flip[comp[f]]) reverse_face(m, f);
  m.touch();
}

/* ------------------------------------------------- generative modifiers */

void mirror(Mesh &m, bool x, bool y, bool z, float merge_dist) {
  const auto layers = valid_corner_layers(m);
  std::vector<uint32_t> source_corners;
  const bool axes[3] = {x, y, z};
  for (int ax = 0; ax < 3; ax++) {
    if (!axes[ax]) continue;
    const uint32_t nv = (uint32_t)m.vert_count();
    const size_t nfaces = m.face_count();
    /* Vertices on the mirror plane are shared by both halves (Blender: Merge). */
    std::vector<uint32_t> twin(nv);
    for (uint32_t i = 0; i < nv; i++) {
      Vec3 p = m.positions[i];
      if (merge_dist > 0 && std::fabs(p[ax]) <= merge_dist) {
        m.positions[i][ax] = 0.0f;
        twin[i] = i;
        continue;
      }
      p[ax] = -p[ax];
      twin[i] = m.add_vert(p);
      m.copy_vertex_weights(i);
    }
    std::vector<uint32_t> fv;
    std::vector<Vec2> ft;
    const bool has_uv = m.has_uvs();
    for (size_t f = 0; f < nfaces; f++) {
      const uint32_t base = m.face_offsets[f], n = m.face_size(f);
      fv.clear();
      source_corners.clear();
      ft.clear();
      bool in_plane = true;
      for (uint32_t i = 0; i < n; i++) in_plane = in_plane && twin[m.corner_verts[base + i]] == m.corner_verts[base + i];
      if (in_plane) continue;  // its mirror image is the same face, back-facing
      for (uint32_t i = n; i-- > 0;) {  // reversed: mirroring flips winding
        if (!layers.empty()) source_corners.push_back(base + i);
        fv.push_back(twin[m.corner_verts[base + i]]);
        if (has_uv) ft.push_back(m.uvs[base + i]);
      }
      m.add_face(fv.data(), fv.size(), has_uv ? ft.data() : nullptr, m.material_of(f));
      append_corner_copies(m, layers, source_corners.data(), fv.size());
    }
    std::vector<uint64_t> seams = m.seams;
    for (uint64_t k : seams) m.set_seam(twin[(size_t)(k >> 32)], twin[(size_t)(k & 0xFFFFFFFF)], true);
  }
  m.touch();
}

void make_array(Mesh &m, int count, Vec3 relative, Vec3 constant, float merge_dist) {
  count = std::max(1, std::min(count, 1000));
  if (count == 1) return;
  AABB b = m.bounds();
  Vec3 size = b.max - b.min;
  Vec3 step = Vec3(relative.x * size.x, relative.y * size.y, relative.z * size.z) + constant;
  /* Task 0211: each copy appended array by array, as Blender's Array copies them (each vertex and face was added one
   * at a time, from a copy of the whole mesh). What a face gets is what add_face gave it: the source's UVs and
   * material, the mesh's smooth flag where faces keep their own; a material or smooth list of the wrong length is
   * fitted to the faces first, as add_face fitted it. The arrays are reserved first, so reading the original's part
   * while appending is safe. */
  const uint32_t nv = (uint32_t)m.vert_count();
  const size_t nc = m.corner_verts.size(), nf = m.face_count();
  const bool has_uv = m.has_uvs(), has_mat = !m.face_material.empty(), has_smooth = !m.face_smooth.empty(), has_group = m.face_group.size() == nf;
  if (has_mat) m.face_material.resize(nf, 0);
  if (has_smooth) m.face_smooth.resize(nf, m.smooth ? 1 : 0);
  const std::vector<uint64_t> seams = m.seams;
  /* Seams between the original's vertices: each copy's follow every earlier one in order. Any other (a stale one)
   * goes through set_seam, as before. */
  const bool seams_inside = std::all_of(seams.begin(), seams.end(), [&](uint64_t k) { return (k & 0xFFFFFFFF) < nv; });
  m.positions.reserve(nv * (size_t)count);
  m.corner_verts.reserve(nc * (size_t)count);
  m.face_offsets.reserve(nf * (size_t)count + 1);
  if (has_uv) m.uvs.reserve(nc * (size_t)count);
  if (has_mat) m.face_material.reserve(nf * (size_t)count);
  if (has_smooth) m.face_smooth.reserve(nf * (size_t)count);
  if (has_group) m.face_group.reserve(nf * (size_t)count);  // (task 0238: a copy keeps its groups and hidden faces)
  m.seams.reserve(seams.size() * (size_t)count);
  const auto layers = valid_corner_layers(m);
  for (int c = 1; c < count; c++) {
    const uint32_t off = nv * (uint32_t)c, corner_off = (uint32_t)(nc * (size_t)c);
    const Vec3 shift = step * (float)c;
    for (uint32_t i = 0; i < nv; i++) {
      m.positions.push_back(m.positions[i] + shift);
      m.copy_vertex_weights(i);
    }
    for (size_t i = 0; i < nc; i++) m.corner_verts.push_back(m.corner_verts[i] + off);
    for (size_t index : layers) {
      auto &layer = m.color_attributes[index];
      layer.rgba.resize(nc * (size_t)(c + 1));
      std::copy_n(layer.rgba.begin(), nc, layer.rgba.begin() + corner_off);
      layer.corners.insert(layer.corners.end(), m.corner_verts.begin() + corner_off, m.corner_verts.end());
    }
    for (size_t f = 1; f <= nf; f++) m.face_offsets.push_back(m.face_offsets[f] + corner_off);
    for (size_t i = 0; has_uv && i < nc; i++) m.uvs.push_back(m.uvs[i]);
    for (size_t f = 0; has_mat && f < nf; f++) m.face_material.push_back(m.face_material[f]);
    if (has_smooth) m.face_smooth.insert(m.face_smooth.end(), nf, m.smooth ? 1 : 0);
    for (size_t f = 0; has_group && f < nf; f++) m.face_group.push_back(m.face_group[f]);
    for (uint64_t k : seams) {
      const uint32_t a = (uint32_t)(k >> 32) + off, b = (uint32_t)(k & 0xFFFFFFFF) + off;
      if (seams_inside) m.seams.push_back(Mesh::edge_key(a, b));
      else m.set_seam(a, b, true);
    }
  }
  /* Blender merges only neighbouring copies; welding everything within the
   * distance gives the same result for ordinary arrays. */
  if (merge_dist > 0) merge_by_distance(m, merge_dist);
  m.touch();
}

void solidify(Mesh &m, float thickness, float offset, bool even, bool rim) {
  if (m.face_count() == 0 || thickness == 0.0f) return;
  std::vector<Vec3> vn = vertex_normals(m);
  const auto layers = valid_corner_layers(m);
  std::vector<uint32_t> source_corners;
  const uint32_t nv = (uint32_t)m.vert_count();
  const size_t nfaces = m.face_count();
  /* Even thickness: divide by the cosine to the most tilted adjacent face
   * (Blender: Solidify > Even Thickness). */
  std::vector<float> scale(nv, 1.0f);
  if (even) {
    std::vector<float> mind(nv, 1.0f);
    for (size_t f = 0; f < nfaces; f++) {
      Vec3 fn = m.face_normal(f);
      for (uint32_t k = 0; k < m.face_size(f); k++) {
        uint32_t v = m.face_verts(f)[k];
        mind[v] = std::min(mind[v], dot(vn[v], fn));
      }
    }
    for (uint32_t v = 0; v < nv; v++) scale[v] = 1.0f / std::max(0.25f, mind[v]);
  }
  /* offset -1: shell grows inward (Blender default), +1 outward, 0 centred. */
  const float outer = thickness * (offset + 1.0f) * 0.5f, inner = thickness * (offset - 1.0f) * 0.5f;
  for (uint32_t v = 0; v < nv; v++) m.add_vert(m.positions[v] + vn[v] * (inner * scale[v]));
  for (uint32_t v = 0; v < nv; v++) m.positions[v] += vn[v] * (outer * scale[v]);
  std::unique_ptr<EdgeFaces> ef = rim ? std::make_unique<EdgeFaces>(m) : nullptr;  // the original faces only
  const bool has_uv = m.has_uvs();
  std::vector<uint32_t> fv;
  std::vector<Vec2> ft;
  for (size_t f = 0; f < nfaces; f++) {
    const uint32_t base = m.face_offsets[f], n = m.face_size(f);
    fv.clear();
    source_corners.clear();
    ft.clear();
    for (uint32_t i = n; i-- > 0;) {
      if (!layers.empty()) source_corners.push_back(base + i);
      fv.push_back(m.corner_verts[base + i] + nv);
      if (has_uv) ft.push_back(m.uvs[base + i]);
    }
    m.add_face(fv.data(), fv.size(), has_uv ? ft.data() : nullptr, m.material_of(f));
    append_corner_copies(m, layers, source_corners.data(), fv.size());
  }
  if (rim) {
    for (size_t f = 0; f < nfaces; f++) {
      const uint32_t base = m.face_offsets[f], n = m.face_size(f);
      for (uint32_t i = 0; i < n; i++) {
        uint32_t a = m.corner_verts[base + i], b = m.corner_verts[base + (i + 1) % n];
        if (ef->at(a, b).size() != 1) continue;
        uint32_t q[4] = {b, a, a + nv, b + nv};
        m.add_face(q, 4, nullptr, m.material_of(f));
        const uint32_t corners[]{base+(i+1)%n, base+i, base+i, base+(i+1)%n};
        append_corner_copies(m, layers, corners, 4);
      }
    }
  }
  std::vector<uint64_t> seams = m.seams;
  for (uint64_t k : seams) m.set_seam((uint32_t)(k >> 32) + nv, (uint32_t)(k & 0xFFFFFFFF) + nv, true);
  m.touch();
}

}  // namespace meshops
}  // namespace bl
