// SPDX-License-Identifier: GPL-2.0-or-later
#include "sweep.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace bl::ac123 {
namespace {
struct Point {
  double x, y, z;
  Point(double a, double b, double c) : x(a), y(b), z(c) {}
  Point(Vec3 v) : Point(v.x, v.y, v.z) {}
  Point operator+(Point b) const { return {x + b.x, y + b.y, z + b.z}; }
  Point operator-(Point b) const { return {x - b.x, y - b.y, z - b.z}; }
  Point operator*(double s) const { return {x * s, y * s, z * s}; }
  double dot(Point b) const { return x * b.x + y * b.y + z * b.z; }
  Point cross(Point b) const { return {y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x}; }
  double length() const { return std::sqrt(dot(*this)); }
  bool bounded() const {
    return std::max({std::abs(x), std::abs(y), std::abs(z)}) <= 1e6 && finite_bits(x) &&
           finite_bits(y) && finite_bits(z);
  }
};

double hull_distance(const Hull &hull, Point p) {
  double plane = -INFINITY, surface = INFINITY;
  for (auto tri : hull.triangles) {
    Point a = hull.vertices[tri[0]], b = hull.vertices[tri[1]], c = hull.vertices[tri[2]];
    Point n = (b - a).cross(c - a);
    double offset = n.dot(p - a) / n.length();
    plane = std::max(plane, offset);
    bool inside = true;
    auto edge = [&](Point u, Point v) {
      Point d = v - u, q = p - u;
      if (d.cross(q).dot(n) < 0)
        inside = false;
      double t = std::clamp(q.dot(d) / d.dot(d), 0., 1.);
      surface = std::min(surface, (q - d * t).length());
    };
    edge(a, b);
    edge(b, c);
    edge(c, a);
    if (inside)
      surface = std::min(surface, std::abs(offset));
  }
  return plane <= 0 ? plane : surface;
}

Point local_vector(Quat q, Point v) {
  Point axis(-q.x, -q.y, -q.z);
  return v + axis.cross(axis.cross(v) + v * q.w) * (2. / (axis.dot(axis) + double(q.w) * q.w));
}

double distance_to(const Part &part, Point p) {
  switch (part.shape) {
  case Shape::Sphere:
    return p.length() - part.radius;
  case Shape::Capsule: {
    double h = part.height * .5 - part.radius;
    p.y -= std::clamp(p.y, -h, h);
    return p.length() - part.radius;
  }
  case Shape::Box: {
    Point d = Point(std::abs(p.x), std::abs(p.y), std::abs(p.z)) - Point(part.size) * .5;
    return Point(std::max(0., d.x), std::max(0., d.y), std::max(0., d.z)).length() +
           std::min(0., std::max({d.x, d.y, d.z}));
  }
  case Shape::Hull:
    return hull_distance(part.hull, p);
  }
  return NAN;
}

// Signed distance to a convex solid is convex, as is its minimum along
// a translated segment. Search the spine and route continuously, including
// both endpoints. 72 golden contractions leave < 2e-15 of the interval.
struct Minimum {
  double x, value;
};
template <class F> Minimum minimize(double lo, double hi, F f) {
  Minimum best{lo, f(lo)};
  if (lo == hi)
    return best;
  auto sample = [&](double x) {
    double v = f(x);
    if (v < best.value)
      best = {x, v};
    return v;
  };
  sample(hi);
  constexpr double ratio = .61803398874989485;
  double a = hi - (hi - lo) * ratio, b = lo + (hi - lo) * ratio, fa = sample(a), fb = sample(b);
  for (int i = 0; i < 72; ++i) {
    if (fa <= fb) {
      hi = b;
      b = a;
      fb = fa;
      a = hi - (hi - lo) * ratio;
      fa = sample(a);
    } else {
      lo = a;
      a = b;
      fa = fb;
      b = lo + (hi - lo) * ratio;
      fb = sample(b);
    }
  }
  return best;
}

template <class F> double entry(double lo, double hi, F gap) {
  if (gap(lo) <= 0)
    return lo;
  for (int i = 0; i < 60; ++i) {
    double m = (lo + hi) * .5;
    if (gap(m) > 0)
      lo = m;
    else
      hi = m;
  }
  return hi;
}

// Lift the bottom sphere until it touches. A solid already at the
// lower cap is a lateral or floor obstruction, not an overhead limit.
template <class F> double headroom(double lower, F gap) {
  if (gap(lower) <= 0)
    return INFINITY;
  // Bounds on part centres, local vertices and route coordinates put
  // every possible contact below this upper limit in metres.
  Minimum m = minimize(lower, 1e7, gap);
  if (m.value > kDistanceTolerance)
    return INFINITY;
  return m.value > 0 ? m.x : entry(lower, m.x, gap);
}

// Common level routes reduce to horizontal distance and a circular cap.
double level_ceiling(const Part &part, Point origin, Point motion, double end, const SweepProfile &p) {
  bool box = part.shape == Shape::Box;
  double half = box                            ? part.size.y * .5
                : part.shape == Shape::Capsule ? part.height * .5 - part.radius
                                               : 0.;
  double radius = double(p.radius) + (box ? 0 : part.radius);
  if (-origin.y - half <= p.radius)
    return INFINITY;
  auto horizontal = [&](double t) {
    Point v = origin + motion * t;
    double x = std::max(0., std::abs(v.x) - (box ? part.size.x * .5 : 0.));
    double z = std::max(0., std::abs(v.z) - (box ? part.size.z * .5 : 0.));
    return x * x + z * z;
  };
  double d2 = minimize(0, end, horizontal).value;
  if (d2 > radius * radius)
    return INFINITY;
  double contact = -origin.y - half - std::sqrt(radius * radius - d2);
  return contact <= p.radius ? INFINITY : contact + p.radius - p.height;
}
} // namespace

SweepResult sweep_route(const std::vector<Part> &obstacles, const std::vector<Vec3> &feet,
                        const SweepProfile &p) {
  if (feet.empty() || p.radius <= 0 || p.height < 2. * p.radius || p.max_slope > 90)
    return {};
  for (float f : {p.radius, p.height, p.margin, p.max_step, p.max_drop, p.max_slope})
    if (!finite_bits(f) || !(f >= 0 && f <= 1e6))
      return {};
  for (Point v : feet)
    if (!v.bounded())
      return {};
  std::set<uint64_t> ids;
  for (const Part &part : obstacles) {
    if (!valid_part(part) || !ids.insert(part.id).second || !Point(part.center).bounded() ||
        !Point(part.size).bounded() || part.radius > 1e6 || part.height > 1e6)
      return {};
    for (Point v : part.hull.vertices)
      if (!v.bounded())
        return {};
  }

  SweepResult out;
  out.state = SweepState::Clear;
  double first = INFINITY;
  std::set<uint64_t> touched;
  for (size_t i = 0; i < std::max<size_t>(1, feet.size() - 1); ++i) {
    Point start = feet[i], delta = Point(feet[std::min(i + 1, feet.size() - 1)]) - start;
    double end = delta.length() == 0 ? 0 : 1;
    auto block = [&](double t, uint64_t id) {
      double order = double(i) + t;
      if (order < first || (order == first && id < out.blocker)) {
        first = order;
        out.blocker = id;
        Point q = start + delta * t;
        out.snag = {float(q.x), float(q.y), float(q.z)};
      }
      out.state = SweepState::Blocked;
    };
    double run = std::hypot(delta.x, delta.z);
    if (run == 0) {
      out.step = std::max(out.step, delta.y);
      out.drop = std::max(out.drop, -delta.y);
      if (delta.y > p.max_step + kDistanceTolerance || -delta.y > p.max_drop + kDistanceTolerance)
        block(0, 0);
    } else {
      double angle = std::atan2(std::abs(delta.y), run) * 180 / std::acos(-1.);
      out.slope = std::max(out.slope, angle);
      if (angle > p.max_slope + kAngleTolerance * 180 / std::acos(-1.))
        block(0, 0);
    }

    for (const Part &part : obstacles) {
      Point origin = local_vector(part.rotation, start - Point(part.center));
      Point motion = local_vector(part.rotation, delta), up = local_vector(part.rotation, {0, 1, 0});
      double top = double(p.height) - p.radius;
      bool upright = part.shape != Shape::Hull && up.y == 1 && up.x == 0 && up.z == 0;
      auto gap = [&](double t) {
        Point v = origin + motion * t;
        auto at = [&](double y) { return distance_to(part, v + up * y) - p.radius; };
        if (upright)
          return at(std::clamp(-v.y, double(p.radius), top));
        return minimize(p.radius, top, at).value;
      };
      Minimum m = minimize(0, end, gap);
      if (!finite_bits(m.value))
        return {};
      if (part.trigger) {
        if (m.value <= kDistanceTolerance)
          touched.insert(part.id);
        continue;
      }
      out.clearance = std::min(out.clearance, m.value);
      if (m.value < p.margin - kDistanceTolerance)
        block(entry(0, m.x, [&](double t) { return gap(t) - p.margin; }), part.id);
      else if (m.value <= p.margin + kDistanceTolerance && out.state == SweepState::Clear)
        out.state = SweepState::Caution;

      auto head = [&](double lift) {
        return minimize(0, end,
                        [&](double t) {
                          return distance_to(part, origin + motion * t + up * (top + lift)) - p.radius;
                        })
            .value;
      };
      out.ceiling =
          std::min(out.ceiling, upright && motion.y == 0 ? level_ceiling(part, origin, motion, end, p)
                                                         : headroom(p.radius - top, head));
    }
  }
  out.reserved = out.clearance - p.margin;
  out.penetration = out.clearance < -kDistanceTolerance;
  out.triggers.assign(touched.begin(), touched.end());
  return out;
}
} // namespace bl::ac123
