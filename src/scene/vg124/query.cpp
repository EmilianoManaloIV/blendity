// SPDX-License-Identifier: GPL-2.0-or-later
#include "query.h"
#include "blend.h"

#include <array>
#include <limits>
#include <map>
#include <set>

namespace bl::vg124 {
namespace {

using blockout::detail::V3;
using Cell = std::array<double, 3>;
using Grid = std::map<Cell, std::set<MemberId>>;

using Face = BlendFace;
struct Region : BlendSolid {
  V3 lo, hi;
  bool aligned = false;

  double width = 1;
  std::vector<Cell> cells;
};

V3 wide(Vec3 p) { return {p.x, p.y, p.z}; }
Vec3 narrow(V3 p) { return {float(p.x), float(p.y), float(p.z)}; }

bool valid_point(const Point &p) {
  return p.actor && p.layer < 32 && finite_bits(p.position.x) && finite_bits(p.position.y) &&
         finite_bits(p.position.z) &&
         (p.target == Target::Actor || p.target == Target::Camera || p.target == Target::Listener);
}

bool affine(const Mat4 &m) {
  for (float v : m.m)
    if (!finite_bits(v)) return false;
  return m.m[3] == 0 && m.m[7] == 0 && m.m[11] == 0 && m.m[15] == 1;
}

bool geometry(const Member &m, const Mat4 &world, Region &out) {
  if (!affine(world) || !affine(m.local)) return false;
  const Mat4 transform = world * m.local;
  if (!affine(transform)) return false;
  V3 x = wide(transform.column(0)), y = wide(transform.column(1)), z = wide(transform.column(2));
  if (std::abs(dot(x, cross(y, z))) <= 1e-12 * length(x) * length(y) * length(z)) return false;

  blockout::detail::Hull hull;
  if (m.shape == Shape::Box) {
    const Vec3 e = m.half_extents;
    if (!finite_bits(e.x) || !finite_bits(e.y) || !finite_bits(e.z) ||
        e.x <= 0 || e.y <= 0 || e.z <= 0) return false;
    for (int i = 0; i < 8; ++i)
      hull.verts.emplace_back(i & 1 ? e.x : -e.x, i & 2 ? e.y : -e.y, i & 4 ? e.z : -e.z);
    hull.faces = {{0,1,3,2}, {4,5,7,6}, {0,2,6,4}, {1,3,7,5}, {0,1,5,4}, {2,3,7,6}};
    auto axis = [](V3 v) { return (v.x != 0) + (v.y != 0) + (v.z != 0) == 1; };
    out.aligned = axis(x) && axis(y) && axis(z);
  } else if (m.shape != Shape::Convex || m.vertices.size() > 64 ||
             blockout::detail::convex_hull(m.vertices, hull)) {
    return false;
  }

  V3 centre;
  for (V3 &v : hull.verts) {
    // Match Mat4::point and axis_box at float boundaries, including grid seams.
    // Keep oblique faces planar by retaining their double precision corners.
    if (out.aligned) {
      Vec3 corner = transform.point(narrow(v));
      if (!finite_bits(corner.x) || !finite_bits(corner.y) || !finite_bits(corner.z)) return false;
      v = wide(corner);
    } else {
      v = wide(transform.translation()) + x * v.x + y * v.y + z * v.z;
    }
    centre = centre + v;
  }
  centre = centre * (1.0 / hull.verts.size());
  out.lo = out.hi = hull.verts.front();
  for (V3 v : hull.verts) {
    for (int i = 0; i < 3; ++i) {
      if (std::abs(v[i]) > std::numeric_limits<float>::max()) return false;
      out.lo[i] = std::min(out.lo[i], v[i]);
      out.hi[i] = std::max(out.hi[i], v[i]);
    }
  }
  // Include representable boundary samples even when rounding crosses a cell.
  out.lo = wide(narrow(out.lo));
  out.hi = wide(narrow(out.hi));
  for (const auto &indices : hull.faces) {
    Face face;
    for (auto i : indices) face.corners.push_back(hull.verts[i]);
    const auto &c = face.corners;
    V3 n = cross(c[1] - c[0], c[2] - c[0]);
    double side = dot(n, centre - c[0]);
    if (side == 0 || length(n) == 0) return false;
    face.normal = n * ((side < 0 ? 1 : -1) / length(n));
    out.faces.push_back(std::move(face));
  }
  return true;
}

// A sphere near a corner may pass every offset plane while missing the solid.
// Test projected containment and the closest point on each finite edge.
bool touches(const Face &face, V3 p, double radius) {
  bool positive = false, negative = false;
  V3 a = face.corners.back();
  for (V3 b : face.corners) {
    V3 edge = b - a;
    double side = dot(cross(edge, p - a), face.normal);
    positive |= side > 0;
    negative |= side < 0;
    double t = std::clamp(dot(p - a, edge) / dot(edge, edge), 0.0, 1.0);
    if (length((p - a) - edge * t) <= radius) return true;
    a = b;
  }
  return !(positive && negative);
}

// A scene point represents the interval rounding to each float component.
// Project its inward half-width onto the face normal, including oblique faces
// whose world coordinates have very different float spacing.
double rounding_support(V3 p, V3 normal) {
  double support = 0;
  constexpr float limit = std::numeric_limits<float>::max();
  for (int i = 0; i < 3; ++i) {
    if (normal[i] == 0) continue;
    float adjacent = std::nextafter(float(p[i]), normal[i] > 0 ? -limit : limit);
    support += std::abs(normal[i] * (p[i] - adjacent)) * 0.5;
  }
  return support;
}

double overlap(const Region &region, V3 p, double radius) {
  double depth = std::numeric_limits<float>::max();
  for (const Face &face : region.faces) {
    double d = dot(face.normal, face.corners.front() - p);
    if (d < 0 && -d <= rounding_support(p, face.normal)) d = 0;
    if (d < -radius) return -1;
    depth = std::min(depth, d);
  }
  if (depth >= 0) return depth;
  for (const Face &face : region.faces) {
    double d = dot(face.normal, p - face.corners.front());
    if (d > 0 && touches(face, p, radius)) return 0;
  }
  return -1;
}

Cell cell(V3 p, double width) {
  return {std::floor(p.x / width), std::floor(p.y / width), std::floor(p.z / width)};
}

// Bound work even for a query sphere vastly larger than the occupied grid.
template<class Visit>
bool visit_cells(Cell lo, Cell hi, Visit visit) {
  for (int i = 0; i < 3; ++i)
    if (hi[i] - lo[i] > 8) return false;
  for (int i = 0; i <= hi[0] - lo[0]; ++i)
    for (int j = 0; j <= hi[1] - lo[1]; ++j)
      for (int k = 0; k <= hi[2] - lo[2]; ++k)
        visit(Cell{lo[0] + i, lo[1] + j, lo[2] + k});
  return true;
}

} // namespace

struct SpatialIndex::Data {
  std::map<MemberId, Region> regions;
  std::map<double, Grid> grids;
};

SpatialIndex::Data &SpatialIndex::writable() {
  if (!data_) data_ = std::make_shared<Data>();
  else if (data_.use_count() > 1) data_ = std::make_shared<Data>(*data_);
  return *data_;
}

bool accepts_target(const Group &g, const Point &p) {
  if (!g.enabled || !g.id || !valid_point(p) || !(g.layer_mask & (1u << p.layer))) return false;
  return p.target == Target::Actor ? g.actors : p.target == Target::Camera ? g.cameras : g.listeners;
}

bool SpatialIndex::upsert(const Member &m, const Mat4 &world) {
  erase(m.id);
  Region r;
  if (!m.enabled || !m.id || !m.owner || m.part || !geometry(m, world, r)) return false;
  // Each level fits a complete region within one cell width on every axis.
  for (int i = 0; i < 3; ++i)
    while (r.width < r.hi[i] - r.lo[i]) r.width *= 2;
  if (!visit_cells(cell(r.lo, r.width), cell(r.hi, r.width),
                   [&](Cell c) { r.cells.push_back(c); })) return false;
  Data &data = writable();
  Grid &grid = data.grids[r.width];
  for (Cell c : r.cells) grid[c].insert(m.id);
  data.regions.emplace(m.id, std::move(r));
  return true;
}

void SpatialIndex::erase(MemberId id) {
  if (!data_ || !data_->regions.count(id)) return;
  Data &data = writable();
  const Region &r = data.regions.at(id);
  Grid &grid = data.grids.at(r.width);
  for (Cell c : r.cells) {
    auto it = grid.find(c);
    it->second.erase(id);
    if (it->second.empty()) grid.erase(it);
  }
  if (grid.empty()) data.grids.erase(r.width);
  data.regions.erase(id);
}

void SpatialIndex::clear() { data_.reset(); }

const BlendSolid *SpatialIndex::blend_solid(MemberId id) const {
  if (!data_) return nullptr;
  auto it = data_->regions.find(id);
  return it == data_->regions.end() ? nullptr : &it->second;
}
bool SpatialIndex::axis_box(MemberId id, Vec3 &lo, Vec3 &hi) const {
  if (!data_) return false;
  auto it = data_->regions.find(id);
  if (it == data_->regions.end() || !it->second.aligned) return false;
  lo = narrow(it->second.lo);
  hi = narrow(it->second.hi);
  return true;
}

std::vector<QueryHit> SpatialIndex::sample(const Point &point, float actor_radius,
                                           std::size_t *candidate_count) const {
  if (candidate_count) *candidate_count = 0;
  if (!data_ || !valid_point(point)) return {};
  if (point.target != Target::Actor) actor_radius = 0;
  if (!finite_bits(actor_radius) || actor_radius < 0) return {};
  V3 p = wide(point.position), extent{actor_radius, actor_radius, actor_radius};
  std::set<MemberId> candidates;
  for (const auto &level : data_->grids) {
    const double width = level.first;
    const Grid &grid = level.second;
    auto collect = [&](Cell c) {
      auto it = grid.find(c);
      if (it != grid.end()) candidates.insert(it->second.begin(), it->second.end());
    };
    Cell lo = cell(p - extent, width), hi = cell(p + extent, width);
    if (visit_cells(lo, hi, collect)) continue;
    // For wide spheres seek occupied x slabs and skip unrelated rows and columns.
    auto it = grid.lower_bound(lo);
    const double inf = std::numeric_limits<double>::infinity();
    while (it != grid.end() && it->first[0] <= hi[0]) {
      auto [x, y, z] = it->first;
      if (y < lo[1]) it = grid.lower_bound({x, lo[1], lo[2]});
      else if (y > hi[1]) it = grid.upper_bound({x, inf, inf});
      else if (z < lo[2]) it = grid.lower_bound({x, y, lo[2]});
      else if (z > hi[2]) it = grid.upper_bound({x, y, inf});
      else {
        candidates.insert(it->second.begin(), it->second.end());
        ++it;
      }
    }
  }
  if (candidate_count) *candidate_count = candidates.size();
  std::vector<QueryHit> hits;
  for (MemberId id : candidates) {
    double depth = overlap(data_->regions.at(id), p, actor_radius);
    if (depth >= 0) hits.push_back({id, float(depth)});
  }
  return hits;
}

} // namespace bl::vg124
