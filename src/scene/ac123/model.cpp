// SPDX-License-Identifier: GPL-2.0-or-later
#include "api.h"

#include "../colliders.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <tuple>

namespace bl::ac123 {
static_assert(kMaxParts == bl::kCompoundLimit);
namespace {
bool bounded(Vec3 v) {
  for (float n : {v.x, v.y, v.z})
    if (!bl::finite_bits(n) || std::abs(n) > 1e6f) return false;
  return true;
}

struct Point {
  double x, y, z;
  Point operator*(double k) const { return {x*k, y*k, z*k}; }
  Point operator-(Point b) const { return {x-b.x, y-b.y, z-b.z}; }
  double dot(Point b) const { return x*b.x + y*b.y + z*b.z; }
  Point cross(Point b) const { return {y*b.z-z*b.y, z*b.x-x*b.z, x*b.y-y*b.x}; }
  double norm() const { return std::sqrt(dot(*this)); }
};
Point point(Vec3 p) { return {p.x, p.y, p.z}; }

// Dividing by the actual squared norm avoids a false shear from rounding a
// quarter turn to float before multiplying by anisotropic scale.
Point rotated(Quat q, Vec3 v) {
  const Point u{q.x, q.y, q.z};
  const Point t = u.cross(point(v)), r = u.cross(t);
  const double k = 2 / (u.dot(u) + double(q.w)*q.w);
  return {v.x + k*(q.w*t.x + r.x), v.y + k*(q.w*t.y + r.y), v.z + k*(q.w*t.z + r.z)};
}

Point transformed(const Mat4 &m, Point v, bool position) {
  const auto row = [&](int i) {
    return m.at(i,0)*v.x + m.at(i,1)*v.y + m.at(i,2)*v.z + (position ? m.at(i,3) : 0);
  };
  return {row(0),row(1),row(2)};
}

bool store_point(Point p, Vec3 &out) {
  if (std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) > 1e6) return false;
  out = {float(p.x),float(p.y),float(p.z)};
  return (point(out)-p).norm() <= kDistanceTolerance;
}

void canonical_hull(Hull &h) {
  std::vector<uint32_t> order(h.vertices.size());
  std::iota(order.begin(), order.end(), 0u);
  auto &v = h.vertices;
  std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
    return std::tie(v[a].x,v[a].y,v[a].z) < std::tie(v[b].x,v[b].y,v[b].z);
  });
  const auto old = v;
  uint32_t map[kMaxHullVertices]{};
  for (uint32_t i = 0; i < order.size(); ++i) {
    v[i] = old[order[i]];
    map[order[i]] = i;
  }
  for (auto &t : h.triangles) {
    for (auto &i : t) i = map[i];
    std::rotate(t.begin(), std::min_element(t.begin(), t.end()), t.end());
  }
  std::sort(h.triangles.begin(), h.triangles.end());
}

float clean(float n) { return n == 0 ? 0.f : n; }
Vec3 clean(Vec3 v) { return {clean(v.x), clean(v.y), clean(v.z)}; }

Quat canonical_rotation(Quat q) {
  q = bl::normalize(q);
  for (float n : {q.w, q.x, q.y, q.z}) {
    if (!n) continue;
    if (n < 0) q = {-q.x,-q.y,-q.z,-q.w};
    break;
  }
  return {clean(q.x), clean(q.y), clean(q.z), clean(q.w)};
}
}  // namespace

namespace detail {
static bool check_hull(const Hull &h, const Cancellation *cancel) {
  const auto &v = h.vertices;
  if (v.size() < 4 || v.size() > kMaxHullVertices || h.triangles.size() > kMaxHullTriangles ||
      h.triangles.size() != 2 * v.size() - 4) return false;
  for (size_t i = 0; i < v.size(); ++i) {
    if ((cancel && cancel->cancelled()) || !bounded(v[i])) return false;
    for (size_t j = 0; j < i; ++j)
      if ((point(v[i])-point(v[j])).norm() <= kDistanceTolerance) return false;
  }

  // Each face must support the entire solid. A strictly interior witness on the
  // negative side distinguishes outward faces from a flat double-sided sheet.
  bool edge[kMaxHullVertices][kMaxHullVertices]{};
  for (const auto &t : h.triangles) {
    if (cancel && cancel->cancelled()) return false;
    for (auto i : t) if (i >= v.size()) return false;
    const Point a = point(v[t[0]]), b = point(v[t[1]]), c = point(v[t[2]]);
    const Point n = (b-a).cross(c-a);
    const double length = n.norm();
    if (length <= kDistanceTolerance * std::max({(b-a).norm(), (c-a).norm(), (c-b).norm()})) return false;
    bool interior = false;
    for (const auto &p : v) {
      const double d = n.dot(point(p)-a) / length;
      if (d > kDistanceTolerance) return false;
      if (d < -kDistanceTolerance) interior = true;
    }
    if (!interior) return false;
    for (int i = 0; i < 3; ++i) {
      auto &seen = edge[t[i]][t[(i+1)%3]];
      if (seen) return false;
      seen = true;
    }
  }
  bool reached[kMaxHullVertices]{true};
  for (size_t pass = 0; pass < v.size(); ++pass) {
    bool changed = false;
    for (size_t i = 0; i < v.size(); ++i) {
      if (cancel && cancel->cancelled()) return false;
      if (!reached[i]) continue;
      for (size_t j = 0; j < v.size(); ++j) {
        if (edge[i][j] != edge[j][i]) return false;
        if (edge[i][j] && !reached[j]) reached[j] = changed = true;
      }
    }
    if (!changed) break;
  }
  return std::all_of(reached, reached + v.size(), [](bool b) { return b; });
}

bool check_part(const Part &p, const Cancellation *cancel) {
  if (cancel && cancel->cancelled()) return false;
  if (!p.id || !bounded(p.center) || !bounded(p.size) || !bl::finite_bits(p.radius) ||
      !bl::finite_bits(p.height) || p.radius < 0 || p.radius > 1e6f || p.height < 0 || p.height > 1e6f ||
      (p.layer && (*p.layer < 0 || *p.layer > 31)) || p.material.find('\0') != std::string::npos) return false;
  double norm = 0;
  for (float n : {p.rotation.x, p.rotation.y, p.rotation.z, p.rotation.w}) {
    if (!bl::finite_bits(n)) return false;
    norm += double(n)*n;
  }
  if (std::abs(norm-1) >= 1e-4) return false;
  if (p.shape == Shape::Hull) return check_hull(p.hull, cancel);
  if (!p.hull.vertices.empty() || !p.hull.triangles.empty()) return false;
  if (p.shape == Shape::Box) return std::min({p.size.x,p.size.y,p.size.z}) >= 0.002f;
  return p.radius >= 0.001f && (p.shape == Shape::Sphere ||
         (p.shape == Shape::Capsule && p.height > 2*p.radius));
}

bool check_set(const Compound &s, const Cancellation *cancel) {
  if (s.version != 2 || s.algorithm != 1 || !s.owner || !s.source || s.limit < 1 || s.limit > kMaxParts ||
      s.parts.empty() || s.parts.size() > size_t(s.limit) || !bl::finite_bits(s.padding) ||
      s.padding < 0 || s.padding > 1) return false;
  bool solid = false;
  for (size_t i = 0; i < s.parts.size(); ++i) {
    const auto &p = s.parts[i];
    if (p.id > s.high_water || !check_part(p, cancel)) return false;
    for (size_t j = 0; j < i; ++j) if (p.id == s.parts[j].id) return false;
    solid |= !p.trigger;
  }
  return !s.moving || solid;
}

static bool canonical(const Part &part, Part &out, const Cancellation *cancel) {
  if (!check_part(part, cancel)) return false;
  Part p = part;
  p.rotation = canonical_rotation(p.rotation);
  p.center = clean(p.center);
  p.size = p.shape == Shape::Box ? clean(p.size) : Vec3{};
  if (p.shape != Shape::Capsule) p.height = 0;
  if (p.shape != Shape::Capsule && p.shape != Shape::Sphere) p.radius = 0;
  if (p.shape == Shape::Hull) {
    for (auto &v : p.hull.vertices) v = clean(v);
    canonical_hull(p.hull);
  }
  out = std::move(p);
  return true;
}

// Bound displacement after decoding the stored float dimensions and rotation.
// Box corners are sums of signed half-axes. A sphere maps the unit ball, so
// the Frobenius norm bounds its error. A capsule adds the center segment.
static bool within_tolerance(const Mat4 &m, const Part &local, const Part &stored, bool mirror) {
  double error = (transformed(m, point(local.center), true) - point(stored.center)).norm();
  double ball_error2 = 0;
  for (int i = 0; i < 3; ++i) {
    Vec3 unit;
    unit[i] = 1;
    const Point exact = transformed(m, rotated(local.rotation, unit), false);
    if (mirror && i == 2) unit[i] = -1;
    const Point decoded = rotated(stored.rotation, unit);
    if (local.shape == Shape::Box) {
      error += (exact * local.size[i] - decoded * stored.size[i]).norm() * 0.5;
      continue;
    }
    const Point d = exact * local.radius - decoded * stored.radius;
    ball_error2 += d.dot(d);
    if (local.shape == Shape::Capsule && i == 1)
      error += (exact * (0.5*local.height-local.radius) - decoded * (0.5*stored.height-stored.radius)).norm();
  }
  return error + std::sqrt(ball_error2) <= kDistanceTolerance;
}

bool convert_part(const Mat4 &m, const Part &local, Part &out, const Cancellation *cancel) {
  for (float n : m.m) if (!bl::finite_bits(n)) return false;
  if (m.m[3] || m.m[7] || m.m[11] || m.m[15] != 1) return false;
  Part p;
  if (!canonical(local, p, cancel)) return false;
  if (!store_point(transformed(m, point(p.center), true), p.center)) return false;
  Vec3 axes[3], scale;
  for (int i = 0; i < 3; ++i) {
    Vec3 unit;
    unit[i] = 1;
    if (!store_point(transformed(m, rotated(local.rotation, unit), false), axes[i])) return false;
    if (!bounded(axes[i])) return false;
    scale[i] = bl::length(axes[i]);
    if (scale[i] <= kDistanceTolerance) return false;
    axes[i] = axes[i] / scale[i];
  }
  const double det = point(axes[0]).cross(point(axes[1])).dot(point(axes[2]));
  if (std::abs(det) <= kDistanceTolerance) return false;
  if (p.shape == Shape::Hull) {
    const double center_error = (transformed(m, point(local.center), true) - point(p.center)).norm();
    for (auto &v : p.hull.vertices) {
      const auto exact = transformed(m, rotated(local.rotation, v), false);
      if (!store_point(exact, v) || (exact-point(v)).norm() + center_error > kDistanceTolerance) return false;
    }
    if (det < 0) for (auto &t : p.hull.triangles) std::swap(t[1], t[2]);
    p.rotation = {};
    return canonical(p, out, cancel);
  }

  const float lo = std::min({scale.x,scale.y,scale.z}), hi = std::max({scale.x,scale.y,scale.z});
  if (p.shape == Shape::Box) p.size = p.size * scale;
  else {
    if (hi > 1.0001 * lo || double(hi-lo) * p.radius > kDistanceTolerance) return false;
    p.radius *= scale.x;
    p.height *= scale.y;
  }
  const double extent = std::max({p.size.x,p.size.y,p.size.z,p.height,2*p.radius}) * 0.5;
  for (int i = 0; i < 3; ++i) {
    const double d = std::abs(point(axes[i]).dot(point(axes[(i+1)%3])));
    if (d >= 1e-4 || d * extent > kDistanceTolerance) return false;
  }
  if (det < 0) axes[2] = -axes[2];
  p.rotation = bl::quat_from_axes(axes[0],axes[1],axes[2]);
  if (!canonical(p, p, cancel) || !within_tolerance(m, local, p, det < 0)) return false;
  out = std::move(p);
  return true;
}
}  // namespace detail

bool valid_hull(const Hull &h) { return detail::check_hull(h, nullptr); }
bool valid_part(const Part &p) { return detail::check_part(p, nullptr); }
bool valid_compound(const Compound &s) { return detail::check_set(s, nullptr); }
bool canonical_part(const Part &p, Part &out) { return detail::canonical(p, out, nullptr); }
bool world_part(const Mat4 &m, const Part &p, Part &out) { return detail::convert_part(m, p, out, nullptr); }

bool migrate_legacy(const bl::ColliderFit &fit, uint64_t owner, uint64_t source, Compound &out) {
  if ((fit.owner && fit.owner != owner) || fit.source != source || fit.parts.size() > kMaxParts) return false;
  Compound s;
  s.owner = owner;
  s.source = source;
  s.limit = fit.limit;
  s.padding = fit.padding;
  s.sampled = fit.sampled;
  for (const auto &old : fit.parts) {
    if (old.shape < 0 || old.shape > 2) return false;
    Part p;
    p.id = old.id;
    p.shape = static_cast<Shape>(old.shape);
    p.center = old.center;
    p.size = old.size;
    p.rotation = old.rotation;
    p.radius = old.radius;
    p.height = old.height;
    p.manual = p.locked = old.manual;
    s.high_water = std::max(s.high_water, p.id);
    s.parts.push_back(p);
  }
  if (!valid_compound(s)) return false;
  out = std::move(s);
  return true;
}

std::optional<uint64_t> allocate_id(uint64_t &high_water) {
  if (high_water == UINT64_MAX) return std::nullopt;
  return ++high_water;
}
}  // namespace bl::ac123
