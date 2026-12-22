// SPDX-License-Identifier: GPL-2.0-or-later
#include "hulls.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace bl::ac123 {
namespace {
// Keep clipping and three-plane intersections in double until model validation.
struct Point {
  double x, y, z;
  Point operator+(Point b) const { return {x + b.x, y + b.y, z + b.z}; }
  Point operator-(Point b) const { return {x - b.x, y - b.y, z - b.z}; }
  Point operator*(double s) const { return {x * s, y * s, z * s}; }
};

Point point(Vec3 p) { return {p.x, p.y, p.z}; }
bool finite_point(Vec3 p) { return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z); }
double inner(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Point normal(Point a, Point b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double norm(Point a) { return std::sqrt(inner(a, a)); }
constexpr double eps = kDistanceTolerance;

struct Plane {
  Point n;
  double d;
  double distance(Point p) const { return inner(n, p) - d; }
};
struct Face {
  Plane plane;
  std::vector<Point> loop;
};

double volume(const Hull &h) {
  Point origin = point(h.vertices.front());
  double sum = 0;
  for (auto t : h.triangles) {
    auto v = [&](int i) { return point(h.vertices[t[i]]) - origin; };
    sum += inner(v(0), normal(v(1), v(2)));
  }
  return sum / 6;
}

// Discard coplanar boundary fragments. Each remaining fragment keeps its
// original outward plane even after clipping introduces new corners.
void partition(const Face &face, Plane cut, std::vector<Face> &back, std::vector<Face> &front) {
  Face lo{face.plane, {}}, hi{face.plane, {}};
  bool negative = false, positive = false;
  Point a = face.loop.back();
  for (Point b : face.loop) {
    double da = cut.distance(a), db = cut.distance(b);
    if ((da < -eps && db > eps) || (da > eps && db < -eps)) {
      Point p = a + (b - a) * (da / (da - db));
      lo.loop.push_back(p);
      hi.loop.push_back(p);
    }
    if (db <= eps) lo.loop.push_back(b);
    if (db >= -eps) hi.loop.push_back(b);
    negative |= db < -eps;
    positive |= db > eps;
    a = b;
  }
  if (negative) back.push_back(std::move(lo));
  if (positive) front.push_back(std::move(hi));
}

// Enumerate the corners of one convex leaf. Supporting planes may have
// become redundant after later cuts, contributing only an edge or a point.
bool make_piece(const std::vector<Plane> &bounds, Hull &out, int &work) {
  std::vector<Point> corners;
  for (size_t i = 0; i < bounds.size(); ++i)
    for (size_t j = 0; j < i; ++j)
      for (size_t k = 0; k < j; ++k) {
        if (--work < 0) return false;
        Plane a = bounds[i], b = bounds[j], c = bounds[k];
        Point bc = normal(b.n, c.n);
        double det = inner(a.n, bc);
        if (std::abs(det) < 1e-12) continue;
        Point p = (bc * a.d + normal(c.n, a.n) * b.d + normal(a.n, b.n) * c.d) * (1 / det);
        if (std::any_of(bounds.begin(), bounds.end(), [&](Plane f) { return f.distance(p) > eps; })) continue;
        if (std::any_of(corners.begin(), corners.end(), [&](Point q) { return norm(p - q) <= eps; }))
          continue;
        if (corners.size() >= kMaxHullVertices) return false;
        corners.push_back(p);
        out.vertices.emplace_back(float(p.x), float(p.y), float(p.z));
      }
  for (Plane f : bounds) {
    std::vector<uint32_t> ring;
    Point center{};
    for (uint32_t i = 0; i < corners.size(); ++i)
      if (std::abs(f.distance(corners[i])) <= eps) {
        ring.push_back(i);
        center = center + corners[i];
      }
    if (ring.size() < 3) continue;
    center = center * (1.0 / ring.size());
    Point u = corners[ring.front()] - center, v = normal(f.n, u);
    auto angle = [&](uint32_t i) {
      Point d = corners[i] - center;
      return std::atan2(inner(v, d), inner(u, d));
    };
    std::sort(ring.begin(), ring.end(), [&](uint32_t a, uint32_t b) { return angle(a) < angle(b); });
    for (size_t i = 2; i < ring.size(); ++i)
      out.triangles.push_back({ring[0], ring[i - 1], ring[i]});
  }
  return valid_hull(out) && volume(out) > 0;
}

bool excludes(const Hull &h, Point p) {
  for (auto t : h.triangles) {
    Point a = point(h.vertices[t[0]]);
    Point n = normal(point(h.vertices[t[1]]) - a, point(h.vertices[t[2]]) - a);
    if (inner(n, p - a) > eps * norm(n)) return true;
  }
  return false;
}

struct Splitter {
  int limit;
  const std::vector<Vec3> &protected_points;
  std::vector<Hull> result;
  std::vector<Plane> bounds;
  int work = 500000;

  // For a closed outward boundary, an empty back child is solid and an
  // empty front child is air. A plane crossing the boundary takes priority
  // so an L can split at the notch before processing its exterior walls.
  bool split(const std::vector<Face> &faces) {
    if (bounds.size() >= 128 || faces.size() > 4096) return false;
    Plane cut = faces.front().plane;
    for (const Face &candidate : faces) {
      bool lo = false, hi = false;
      for (const Face &f : faces) {
        if (--work < 0) return false;
        for (Point p : f.loop) {
          double d = candidate.plane.distance(p);
          lo |= d < -eps;
          hi |= d > eps;
        }
        if (lo && hi) break;
      }
      if (lo && hi) {
        cut = candidate.plane;
        break;
      }
    }
    std::vector<Face> back, front;
    for (const Face &f : faces)
      partition(f, cut, back, front);
    bounds.push_back(cut);
    if (!back.empty()) {
      if (!split(back)) return false;
    } else {
      if (int(result.size()) >= limit) return false;
      Hull h;
      if (!make_piece(bounds, h, work)) return false;
      for (Vec3 p : protected_points)
        if (!excludes(h, point(p))) return false;
      result.push_back(std::move(h));
    }
    bounds.back() = {cut.n * (-1), -cut.d};
    if (!front.empty() && !split(front)) return false;
    bounds.pop_back();
    return true;
  }
};
bool decompose_impl(const Hull &solid, const std::vector<Vec3> &cavity_points, int max_parts,
                    std::vector<Hull> &pieces) {

  if (max_parts < 1 || max_parts > kMaxParts || solid.vertices.size() < 4 || solid.vertices.size() > 4096 ||
      solid.triangles.size() < 4 || solid.triangles.size() > 4096 || cavity_points.size() > 4096)
    return false;
  for (Vec3 p : solid.vertices)
    if (!finite_point(p)) return false;
  for (Vec3 p : cavity_points)
    if (!finite_point(p)) return false;
  std::set<std::pair<uint32_t, uint32_t>> edges;
  std::vector<Face> faces;
  for (auto t : solid.triangles) {
    for (int i = 0; i < 3; ++i)
      if (t[i] >= solid.vertices.size() || !edges.emplace(t[i], t[(i + 1) % 3]).second) return false;
    Point a = point(solid.vertices[t[0]]), b = point(solid.vertices[t[1]]), c = point(solid.vertices[t[2]]);
    Point n = normal(b - a, c - a);
    double len = norm(n);
    if (len <= eps * std::max({norm(b - a), norm(c - a), norm(c - b)})) return false;
    n = n * (1 / len);
    faces.push_back({{n, inner(n, a)}, {a, b, c}});
  }
  for (auto e : edges)
    if (!edges.count({e.second, e.first})) return false;
  double expected = volume(solid);
  if (std::abs(expected) <= eps * eps * eps) return false;
  if (expected < 0)
    for (Face &f : faces)
      f.plane = {f.plane.n * (-1), -f.plane.d};
  if (valid_hull(solid)) {
    for (Vec3 p : cavity_points)
      if (!excludes(solid, point(p))) return false;
    pieces.push_back(solid);
    return true;
  }
  Splitter splitter{max_parts, cavity_points, {}, {}};
  if (!splitter.split(faces)) return false;
  double actual = 0;
  for (const Hull &h : splitter.result)
    actual += volume(h);
  if (std::abs(actual - std::abs(expected)) > 1e-5 * std::abs(expected)) return false;
  pieces = std::move(splitter.result);
  return true;
}
} // namespace

bool decompose_hulls(const Hull &solid, const std::vector<Vec3> &cavity_points, int max_parts,
                     std::vector<Hull> &pieces) {
  std::vector<Hull> result;
  bool ok = decompose_impl(solid, cavity_points, max_parts, result);
  pieces = std::move(result);
  return ok;
}
} // namespace bl::ac123
