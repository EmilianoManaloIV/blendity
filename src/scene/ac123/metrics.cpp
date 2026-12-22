// SPDX-License-Identifier: GPL-2.0-or-later
#include "metrics.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bl::ac123 {
namespace {
// Keep interpolation and ray predicates in double even for translated meshes.
struct Point {
  double x, y, z;
  Point(double a, double b, double c) : x(a), y(b), z(c) {}
  Point(Vec3 v) : Point(v.x, v.y, v.z) {}
  Point operator+(Point b) const { return {x + b.x, y + b.y, z + b.z}; }
  Point operator-(Point b) const { return {x - b.x, y - b.y, z - b.z}; }
  Point operator*(double t) const { return {x * t, y * t, z * t}; }
};

double product(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Point normal(Point a, Point b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double norm(Point v) { return std::sqrt(product(v, v)); }
bool finite_point(Point p) { return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z); }

Point turn(Quat q, Point p) {
  Point axis(q.x, q.y, q.z);
  Point t = normal(axis, p);
  return p + (t * q.w + normal(axis, t)) * (2.0 / (product(axis, axis) + double(q.w) * q.w));
}

bool contains(const Part &part, Point sample, double eps) {
  const Point p = turn(part.rotation.conjugate(), sample - part.center);
  if (part.shape == Shape::Box)
    return std::abs(p.x) <= part.size.x * 0.5 + eps && std::abs(p.y) <= part.size.y * 0.5 + eps &&
           std::abs(p.z) <= part.size.z * 0.5 + eps;
  if (part.shape == Shape::Hull) {
    const auto &v = part.hull.vertices;
    for (auto f : part.hull.triangles) {
      Point a = v[f[0]];
      Point n = normal(Point(v[f[1]]) - a, Point(v[f[2]]) - a);
      if (product(n, p - a) > eps * norm(n)) return false;
    }
    return true;
  }
  const double segment = part.shape == Shape::Capsule ? part.height * 0.5 - part.radius : 0;
  return norm({p.x, std::max(0.0, std::abs(p.y) - segment), p.z}) <= part.radius + eps;
}

struct Bounds {
  static constexpr double inf = std::numeric_limits<double>::infinity();
  Point lo{inf, inf, inf}, hi{-inf, -inf, -inf};
  void add(Point p) {
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
  void include(const Part &part) {
    Point center = part.center;
    if (part.shape == Shape::Hull) {
      for (Vec3 v : part.hull.vertices)
        add(center + turn(part.rotation, v));
    } else if (part.shape == Shape::Box) {
      for (double x : {-0.5, 0.5})
        for (double y : {-0.5, 0.5})
          for (double z : {-0.5, 0.5})
            add(center + turn(part.rotation, {x * part.size.x, y * part.size.y, z * part.size.z}));
    } else {
      double r = part.radius;
      double h = part.shape == Shape::Capsule ? part.height * 0.5 - r : 0;
      Point axis = turn(part.rotation, {0, h, 0});
      Point extent(std::abs(axis.x) + r, std::abs(axis.y) + r, std::abs(axis.z) + r);
      add(center - extent);
      add(center + extent);
    }
  }
};

// Half-open projected edges give exactly one crossing on shared diagonals.
bool crosses(Point a, Point b, Point c, Point p) {
  Point n = normal(b - a, c - a);
  if (n.x == 0 || product(n, a - p) / n.x <= 0) return false;
  if (n.x < 0) std::swap(b, c);
  auto inside = [p](Point u, Point v) {
    // Evaluate both uses of a shared edge in the same direction. With
    // fused multiply-add, reversing the products need not negate the result.
    const bool forward = u.y < v.y || (u.y == v.y && u.z < v.z);
    if (!forward) std::swap(u, v);
    const Point a = u - p, b = v - p;
    const double left = a.y * b.z, right = a.z * b.y;
    // Contraction can also vary between inlined calls. Treat differences
    // within product roundoff as a tie, owned by the forward edge.
    const double roundoff = 8 * std::numeric_limits<double>::epsilon() *
                            (std::abs(left) + std::abs(right));
    const bool owned = left - right >= -roundoff;
    return forward == owned;
  };
  return inside(a, b) && inside(b, c) && inside(c, a);
}

FitMetrics failure(Status status) {
  FitMetrics result;
  result.status = status;
  return result;
}
}  // namespace

FitMetrics measure_fit(const FitInput &in, const std::vector<Part> &parts, bool solid, int resolution,
                       const Cancellation &cancel) {
  if (cancel.cancelled()) return failure(Status::Cancelled);
  const auto &offset = in.face_offsets;
  if (resolution < 1 || parts.size() > kMaxParts || offset.size() < 2 || offset.front() != 0 ||
      offset.back() != in.corner_verts.size())
    return {};
  if (resolution > 128) return failure(Status::BudgetExceeded);
  if (!in.selected_faces.empty() || !in.excluded_faces.empty()) return failure(Status::Unsupported);

  uint64_t remaining = in.work_limit;
  auto spend = [&](size_t count) {
    if (cancel.cancelled() || count > remaining) return false;
    remaining -= count;
    return true;
  };
  auto stopped = [&] { return failure(cancel.cancelled() ? Status::Cancelled : Status::BudgetExceeded); };
  Bounds bounds;
  size_t probes = 1;
  for (const Part &part : parts) {
    if (!valid_part(part)) return {};
    if (part.trigger) continue;
    bounds.include(part);
    probes += 1 + part.hull.triangles.size();
  }
  auto hits = [&](Point p, double eps = kDistanceTolerance) {
    int count = 0;
    for (const Part &part : parts)
      if (!part.trigger && contains(part, p, eps) && ++count == 2) break;
    return count;
  };
  FitMetrics out;
  for (const Part &volume : in.protected_volumes) {
    if (!spend(probes)) return stopped();
    if (!valid_part(volume)) return {};
    Point center = volume.center;
    if (volume.shape == Shape::Hull) {
      // The part origin can lie outside an offset convex hull.
      Point sum(0, 0, 0);
      for (Vec3 v : volume.hull.vertices) sum = sum + v;
      center = center + turn(volume.rotation, sum * (1.0 / volume.hull.vertices.size()));
    }
    out.blocked |= hits(center) != 0;
  }
  for (const auto &route : in.routes) {
    if (route.empty()) return {};
    for (Vec3 p : route) {
      if (!spend(probes)) return stopped();
      if (!finite_point(p)) return {};
      // A route foot resting on a floor is not embedded in it.
      out.blocked |= hits(p, -kDistanceTolerance) != 0;
    }
  }

  auto vertex = [&](size_t i) -> Point { return in.positions[in.corner_verts[i]]; };
  double area = 0, missed = 0;
  for (size_t f = 1; f < offset.size(); ++f) {
    size_t start = offset[f - 1], end = offset[f];
    if (end > in.corner_verts.size() || end < start + 3) return {};
    for (size_t j = start; j < end; ++j) {
      if (!spend(1)) return stopped();
      if (in.corner_verts[j] >= in.positions.size() || !finite_point(vertex(j))) return {};
      bounds.add(vertex(j));
    }
    for (size_t j = start + 2; j < end; ++j) {
      if (!spend(4 * probes)) return stopped();
      Point a = vertex(start), b = vertex(j - 1), c = vertex(j);
      double weight = norm(normal(b - a, c - a));
      if (weight == 0) return {};
      area += weight;
      // Four equal-area subtriangles, independent of the volume lattice.
      Point g = (a + b + c) * (1.0 / 3);
      if (!hits(g)) missed += weight * 0.25;
      for (Point v : {a, b, c}) {
        out.face_radius = std::max(out.face_radius, norm(v - g) * 0.5);
        if (!hits((g + v) * 0.5)) missed += weight * 0.25;
      }
    }
  }
  out.missed = std::min(1.0, missed / area);
  out.observation = out.blocked ? Observation::Blocked : Observation::Unknown;
  out.status = Status::Unresolved;
  if (!solid) return out;

  Point step = (bounds.hi - bounds.lo) * (1.0 / resolution);
  if (std::min({step.x, step.y, step.z}) <= 0) return {};
  out.uncertainty = norm(step) * 0.5;
  int extra = 0, overlap = 0;
  for (int i = 0; i < resolution * resolution * resolution; ++i) {
    if (!spend(probes)) return stopped();
    Point p = bounds.lo + Point((i % resolution + 0.5) * step.x, (i / resolution % resolution + 0.5) * step.y,
                                (i / resolution / resolution + 0.5) * step.z);
    // Boundary contact alone contributes neither excess nor overlap.
    // A parity ray starting on a jamb can otherwise classify it as a void.
    int count = hits(p, -kDistanceTolerance);
    if (!count) continue;
    if (count > 1) ++overlap;
    bool inside = false;
    for (size_t f = 1; f < offset.size(); ++f) {
      size_t start = offset[f - 1];
      if (!spend(offset[f] - start - 2)) return stopped();
      for (size_t j = start + 2; j < offset[f]; ++j) {
        if ((j & 255) == 0 && cancel.cancelled()) return stopped();
        inside ^= crosses(vertex(start), vertex(j - 1), vertex(j), p);
      }
    }
    if (!inside) ++extra;
  }
  double cell = step.x * step.y * step.z;
  out.excess = extra * cell;
  out.overlap = overlap * cell;
  out.status = Status::Ready;
  out.observation = out.blocked ? Observation::Blocked : Observation::Caution;
  return out;
}
}  // namespace bl::ac123
