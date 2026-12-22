// SPDX-License-Identifier: GPL-2.0-or-later
#include "stairs.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <map>
#include <set>

namespace bl::ac123 {
namespace {
struct Solid {
  Vec3 lo, hi;
  Hull mesh;
  bool wedge = false;
  int next = -1, direction = 0;
  bool predecessor = false;
};

bool near_m(double a, double b) { return std::abs(a - b) <= kDistanceTolerance; }

// A closed convex hull through all eight distinct corners is exactly the box.
// A wedge needs all four bottom corners and two adjacent high corners.
bool classify(Solid &s) {

  s.lo = s.hi = s.mesh.vertices.front();
  for (Vec3 p : s.mesh.vertices) {
    s.lo = vmin(s.lo, p);
    s.hi = vmax(s.hi, p);
  }
  if (!valid_hull(s.mesh))
    return false;
  unsigned mask = 0;
  for (Vec3 p : s.mesh.vertices) {
    int corner = 0;
    for (int k = 0; k < 3; ++k) {
      if (p[k] == s.hi[k])
        corner |= 1 << k;
      else if (p[k] != s.lo[k])
        return false;
    }
    if (mask & (1u << corner))
      return false;
    mask |= 1u << corner;
  }
  if (mask == 255)
    return true;
  s.wedge = true;
  return mask == 0x3f || mask == 0xf3 || mask == 0x77 || mask == 0xbb;
}

uint32_t root(std::vector<uint32_t> &parents, uint32_t i) {
  while (i != parents[i]) {
    parents[i] = parents[parents[i]];
    i = parents[i];
  }
  return i;
}

// Share connectivity only by source indices. Coincident landing seams stay separate.
bool split(const FitInput &in, std::vector<Solid> &solids) {
  const auto &offset = in.face_offsets;
  const auto &v = in.corner_verts;
  std::vector<uint32_t> parents(in.positions.size());
  std::iota(parents.begin(), parents.end(), 0u);
  for (size_t i = 1; i < offset.size(); ++i) {
    const uint32_t begin = offset[i - 1], end = offset[i];
    if (end - begin < 3 || end - begin > 4)
      return false;
    for (uint32_t j = begin + 1; j < end; ++j)
      parents[root(parents, v[j])] = root(parents, v[begin]);
  }
  std::vector<int> group(parents.size(), -1);
  std::vector<uint32_t> local(parents.size());
  for (uint32_t i = 0; i < parents.size(); ++i) {
    int &index = group[root(parents, i)];
    if (index < 0) {
      index = int(solids.size());
      solids.emplace_back();
    }
    auto &points = solids[index].mesh.vertices;

    local[i] = uint32_t(points.size());
    points.push_back(in.positions[i]);
  }
  for (size_t i = 1; i < offset.size(); ++i) {
    const uint32_t begin = offset[i - 1];
    auto &faces = solids[group[root(parents, v[begin])]].mesh.triangles;
    for (uint32_t j = begin + 2; j < offset[i]; ++j)
      faces.push_back({local[v[begin]], local[v[j - 1]], local[v[j]]});
  }
  return !solids.empty();
}

int ascending(const Solid &a, const Solid &b) {
  if (a.wedge || b.wedge || b.hi.y - a.hi.y <= kDistanceTolerance || a.lo.y != b.lo.y)
    return 0;
  for (int axis : {0, 2}) {
    int width = 2 - axis;
    if (a.lo[width] != b.lo[width] || a.hi[width] != b.hi[width] ||
        !near_m(a.hi[axis] - a.lo[axis], b.hi[axis] - b.lo[axis]))
      continue;
    if (near_m(a.hi[axis], b.lo[axis]))
      return axis + 1;
    if (near_m(a.lo[axis], b.hi[axis]))
      return -(axis + 1);
  }
  return 0;
}

bool shares_level_edge(const Solid &a, const Solid &b) {
  if (b.wedge || !near_m(a.hi.y, b.hi.y))
    return false;
  for (int axis : {0, 2}) {
    int width = 2 - axis;
    if (std::min(a.hi[width], b.hi[width]) <= std::max(a.lo[width], b.lo[width]))
      continue;
    if (near_m(a.lo[axis], b.hi[axis]) || near_m(a.hi[axis], b.lo[axis]))
      return true;
  }
  return false;
}

bool connect(std::vector<Solid> &solids, const Cancellation &cancel) {
  for (int i = 0; i < int(solids.size()); ++i) {
    if (cancel.cancelled())
      return false;
    Solid &a = solids[i];
    for (int j = 0; j < int(solids.size()); ++j) {
      int direction = ascending(a, solids[j]);
      if (!direction)
        continue;
      if (a.next >= 0 || solids[j].predecessor)
        return false;
      a.next = j;
      a.direction = direction;
      solids[j].predecessor = true;
    }
  }
  // A landing can have the exact footprint of the outgoing steps. Keep
  // the flat continuation of the incoming flight before starting the slope.
  for (auto &a : solids) {
    if (cancel.cancelled())
      return false;
    if (a.predecessor || a.next < 0)
      continue;
    if (std::any_of(solids.begin(), solids.end(), [&](const Solid &b) { return shares_level_edge(a, b); })) {
      solids[a.next].predecessor = false;
      a.next = -1;
    }
  }
  return true;
}

// Extrude a triangular or trapezoidal side. Orient triangles from an interior point
// so both descending coordinates and either horizontal axis use the same topology.
Hull incline(const Solid &s, int direction, float start) {
  Hull h;
  int axis = std::abs(direction) - 1, width = 2 - axis;
  Vec3 p = s.lo;
  p[axis] = direction > 0 ? s.lo[axis] : s.hi[axis];
  Vec3 q = s.hi;
  q[width] = s.lo[width];
  q[axis] = direction > 0 ? s.hi[axis] : s.lo[axis];
  Vec3 foot = q;
  foot.y = p.y;
  h.vertices = {p, foot, q};
  if (start > s.lo.y) {
    p.y = start;
    h.vertices.push_back(p);
  }
  uint32_t n = uint32_t(h.vertices.size());
  Vec3 inside{};
  for (uint32_t i = 0; i < n; ++i) {
    Vec3 other = h.vertices[i];
    other[width] = s.hi[width];
    h.vertices.push_back(other);
    inside = inside + (h.vertices[i] + other) / float(2 * n);
  }
  auto face = [&](uint32_t a, uint32_t b, uint32_t c) {
    const auto &v = h.vertices;
    if (dot(cross(v[b] - v[a], v[c] - v[a]), inside - v[a]) > 0)
      std::swap(b, c);
    h.triangles.push_back({a, b, c});
  };
  for (uint32_t i = 2; i < n; ++i) {
    face(0, i - 1, i);
    face(n, n + i - 1, n + i);
  }
  for (uint32_t i = 0; i < n; ++i) {
    uint32_t j = (i + 1) % n;
    face(i, j, j + n);
    face(i, j + n, i + n);
  }
  return h;
}

bool convert(Solid &flight, const std::vector<Solid> &solids) {
  const int direction = flight.direction;
  const double rise = double(solids[flight.next].hi.y) - flight.hi.y;
  double start = flight.hi.y - rise;
  // A lower landing spanning this entry determines the start height. A
  // steeper first rise is safe to smooth only downwards, never into headroom.
  int axis = std::abs(direction) - 1, width = 2 - axis;
  bool found = false;
  for (const auto &other : solids) {
    if (other.wedge || other.predecessor || other.next >= 0 || other.lo[width] > flight.lo[width] ||
        other.hi[width] < flight.hi[width])
      continue;
    if (!(direction > 0 ? near_m(other.hi[axis], flight.lo[axis]) : near_m(other.lo[axis], flight.hi[axis])))
      continue;
    if (other.hi.y < flight.lo.y || other.lo.y >= flight.hi.y)
      continue;
    if (found || other.hi.y > start + kDistanceTolerance)
      return false;
    start = other.hi.y;
    found = true;
  }
  if (near_m(start, flight.lo.y))
    start = flight.lo.y;
  if (start < flight.lo.y)
    return false;
  for (int i = flight.next; i >= 0; i = solids[i].next) {
    const Solid &step = solids[i];
    if ((step.next >= 0 && step.direction != direction) || !near_m(double(step.hi.y) - flight.hi.y, rise))
      return false;
    flight.lo = vmin(flight.lo, step.lo);
    flight.hi = vmax(flight.hi, step.hi);
  }
  flight.mesh = incline(flight, direction, float(start));
  flight.wedge = true;
  return true;
}

// A straight extrusion has two oppositely wound caps and a pair of triangles
// per outline edge. Only the upper edges define support intervals.
bool extrusion(const Solid &s, int width, std::vector<Solid> &out) {
  const auto &v = s.mesh.vertices;
  int axis = 2 - width;
  std::set<std::pair<uint32_t, uint32_t>> edges;
  std::map<std::pair<uint32_t, uint32_t>, int> sides;
  std::map<std::pair<float, float>, unsigned> corners;
  for (Vec3 p : v) {
    if (p[width] != s.lo[width] && p[width] != s.hi[width])
      return false;
    unsigned bit = p[width] == s.lo[width] ? 1u : 2u;
    auto &mask = corners[{p[axis], p.y}];
    if (mask & bit)
      return false;
    mask |= bit;
  }
  if (corners.size() * 2 != v.size() || s.mesh.triangles.size() != 2 * v.size() - 4)
    return false;
  std::vector<Solid> strips;
  for (auto t : s.mesh.triangles) {
    Vec3 a = v[t[0]], b = v[t[1]], c = v[t[2]];
    Vec3 n = cross(b - a, c - a);
    if (!(length(n) > 0))
      return false;
    for (int i = 0; i < 3; ++i)
      if (!edges.emplace(t[i], t[(i + 1) % 3]).second)
        return false;
    if (a[width] == b[width] && a[width] == c[width]) {
      if ((a[width] == s.hi[width]) != (n[width] > 0))
        return false;
      continue;
    }
    // Both triangles must share the same diagonal across the width.
    bool diagonal = false;
    for (int i = 0; i < 3; ++i) {
      auto x = t[i], y = t[(i + 1) % 3];
      if (v[x][width] == v[y][width] || (v[x].y == v[y].y && v[x][axis] == v[y][axis]))
        continue;
      if (diagonal)
        return false;
      diagonal = true;
      ++sides[std::minmax(x, y)];
    }
    if (!diagonal || n[width] != 0)
      return false;
    if (n.y < 0 && (a.y != s.lo.y || b.y != s.lo.y || c.y != s.lo.y))
      return false;
    if (n.y <= 0)
      continue;
    if (a[width] == b[width])
      c = b;
    else if (b[width] == c[width])
      a = b;
    if (a[width] != s.lo[width])
      continue;
    Solid strip;
    strip.lo = s.lo;
    strip.hi = s.hi;
    strip.lo[axis] = std::min(a[axis], c[axis]);
    strip.hi[axis] = std::max(a[axis], c[axis]);
    strip.hi.y = std::max(a.y, c.y);
    if (a.y != c.y) {
      if (std::min(a.y, c.y) != s.lo.y)
        return false;
      strip.wedge = true;
      int dir = (a.y < c.y) == (a[axis] < c[axis]) ? axis + 1 : -(axis + 1);
      strip.mesh = incline(strip, dir, s.lo.y);
    }
    strips.push_back(std::move(strip));
  }
  for (auto e : edges)
    if (!edges.count({e.second, e.first}))
      return false;
  for (auto &side : sides)
    if (side.second != 2)
      return false;
  if (sides.size() != corners.size() || strips.empty())
    return false;
  std::sort(strips.begin(), strips.end(),
            [axis](const Solid &a, const Solid &b) { return a.lo[axis] < b.lo[axis]; });
  float end = s.lo[axis];
  for (auto &strip : strips) {
    if (strip.lo[axis] != end)
      return false;
    end = strip.hi[axis];
  }
  if (end != s.hi[axis])
    return false;
  out.insert(out.end(), strips.begin(), strips.end());
  return true;
}

bool decompose(std::vector<Solid> &solids) {
  std::vector<Solid> out;
  for (auto &s : solids) {
    if (classify(s)) {
      out.push_back(std::move(s));
      continue;
    }
    if (!extrusion(s, 0, out) && !extrusion(s, 2, out))
      return false;
  }
  solids.swap(out);
  return true;
}
} // namespace

FitResult fit_stairs(const FitInput &in, const Cancellation &cancel, bool convert_to_ramp) {
  FitResult result;
  result.token = in.token;
  auto fail = [&](Status status, const char *repair) {
    result.status = cancel.cancelled() ? Status::Cancelled : status;
    Diagnostic d;
    d.owner = in.token.owner;
    d.stage = "stairs";
    d.code = "stairs.refused";
    d.repair = repair;
    result.diagnostics.push_back(std::move(d));
    return result;
  };
  auto status = validate_input(in, cancel);
  if (status != Status::Ready)
    return fail(status, "Check the stair mesh and request.");
  if (in.padding != 0 || !in.selected_faces.empty() || !in.excluded_faces.empty())
    return fail(Status::Unsupported, "Use complete stairs with zero padding.");
  uint64_t n = in.positions.size(), corners = in.corner_verts.size();
  if (n > 8192 || corners > 65536 || in.byte_limit < n * 1024 + corners * 128 ||
      in.work_limit < 16 * corners + (convert_to_ramp ? n * n : 0))
    return fail(Status::BudgetExceeded, "Split the stairs or increase fitting limits.");
  std::vector<Solid> solids;
  if (!split(in, solids) || !decompose(solids))
    return fail(Status::Unsupported, "Use closed boxes or straight extruded flights.");
  if (convert_to_ramp && !connect(solids, cancel))
    return fail(Status::Unresolved, "Separate branching flights or keep treads.");

  Compound set;
  set.owner = in.token.owner;
  set.source = in.token.source;
  set.limit = in.limit;
  set.moving = in.moving;
  set.dependencies = in.dependencies;
  set.options = in.options;
  set.high_water = std::max(in.allocation_floor, in.previous ? in.previous->high_water : uint64_t{0});
  bool ramp = false;
  for (auto &s : solids) {
    if (cancel.cancelled())
      return fail(Status::Cancelled, "Retry the stair fit.");
    if (s.predecessor)
      continue;
    if (s.next >= 0 && !convert(s, solids))
      return fail(Status::Unresolved, "Use regular flights with separate landings or keep treads.");
    auto id = allocate_id(set.high_water);
    if (!id || set.parts.size() >= size_t(set.limit))
      return fail(Status::BudgetExceeded, "Split the stairs or increase the part limit.");
    Part p;
    p.id = *id;
    p.center = (s.lo + s.hi) * 0.5f;
    if (s.wedge) {
      ramp = true;
      p.shape = Shape::Hull;
      p.hull = std::move(s.mesh);
      for (auto &v : p.hull.vertices) {
        Vec3 local = v - p.center;
        for (int k = 0; k < 3; ++k)
          if (!near_m(double(local[k]) + p.center[k], v[k]))
            return fail(Status::Unresolved, "Move the ramp origin closer to its steps.");
        v = local;
      }
    } else {
      p.size = s.hi - s.lo;
      for (int k = 0; k < 3; ++k) {
        if (!near_m(double(p.center[k]) - p.size[k] * 0.5, s.lo[k]) ||
            !near_m(double(p.center[k]) + p.size[k] * 0.5, s.hi[k]))
          return fail(Status::Unresolved, "Move the stair origin closer to its steps.");
      }
    }
    set.parts.push_back(std::move(p));
  }
  if (convert_to_ramp && !ramp)
    return fail(Status::Unsupported, "Use matching filled treads or keep steps.");
  if (!valid_compound(set))
    return fail(Status::Invalid, "Check stair scale and source.");
  result.cost = set.parts.size();
  result.compound = std::move(set);
  result.status = Status::Ready;
  return result;
}
} // namespace bl::ac123
