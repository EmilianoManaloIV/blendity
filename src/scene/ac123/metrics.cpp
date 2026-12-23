// SPDX-License-Identifier: GPL-2.0-or-later
#include "metrics.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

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
namespace {
// Distance to a convex set is convex. Bounding all vertices against ONE
// target bounds the whole convex piece, including points between probes.
struct Triangle {
  Point a, b, c;
};

// A triangle vertex, or its translation along an axis-parallel edge of
// that triangle, is exactly coplanar. Recognize this incidence before the
// triple product: contraction can otherwise leave a signed residual even
// when its two nonzero terms are mathematically equal and opposite.
bool incident(const Triangle &t, Point p) {
  auto same = [](Point a, Point b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
  if (same(p, t.a) || same(p, t.b) || same(p, t.c)) return true;
  auto parallel = [&](Point a, Point b, Point c) {
    return (a.y == b.y && a.z == b.z && p.y == c.y && p.z == c.z) ||
           (a.x == b.x && a.z == b.z && p.x == c.x && p.z == c.z) ||
           (a.x == b.x && a.y == b.y && p.x == c.x && p.y == c.y);
  };
  return parallel(t.a, t.b, t.c) || parallel(t.b, t.c, t.a) || parallel(t.c, t.a, t.b);
}

// Round each product before adding, independent of which axis the compiler
// might otherwise fuse. Keep the rounding barrier local to plane decisions.
double plane_product(Point n, Point delta) {
  const volatile double x = n.x * delta.x, y = n.y * delta.y, z = n.z * delta.z;
  return x + y + z;
}

// Each tested point is a convex combination on the triangle. Even a poorly
// conditioned projection can only make this upper estimate more conservative.
double triangle_distance(Point p, Triangle t) {
  Point u = t.b - t.a, v = t.c - t.a, n = normal(u, v);
  const double nn = product(n, n);
  double best = norm(p - t.a);
  auto edge = [&](Point a, Point b) {
    Point e = b - a;
    double s = std::clamp(product(p - a, e) / product(e, e), 0.0, 1.0);
    best = std::min(best, norm((p - a) - e * s));
  };
  edge(t.a, t.b);
  edge(t.b, t.c);
  edge(t.c, t.a);
  if (nn > 0) {
    double x = std::clamp(product(normal(p - t.a, v), n) / nn, 0.0, 1.0);
    double y = std::clamp(product(normal(u, p - t.a), n) / nn, 0.0, 1.0 - x);
    best = std::min(best, norm((p - t.a) - u * x - v * y));
  }
  return best;
}

double box_distance(Point p, Point half) {
  return norm({std::max(0., std::abs(p.x) - half.x), std::max(0., std::abs(p.y) - half.y),
               std::max(0., std::abs(p.z) - half.z)});
}

double part_distance(Point p, const Part &part) {
  p = turn(part.rotation.conjugate(), p - part.center);
  if (part.shape == Shape::Box) return box_distance(p, Point(part.size) * .5);
  if (part.shape == Shape::Hull) {
    const auto &v = part.hull.vertices;
    bool inside = true;
    double best = Bounds::inf;
    for (auto f : part.hull.triangles) {
      Triangle t{v[f[0]], v[f[1]], v[f[2]]};
      inside &= product(normal(t.b - t.a, t.c - t.a), p - t.a) <= 0;
      best = std::min(best, triangle_distance(p, t));
    }
    return inside ? 0 : best;
  }
  double h = part.shape == Shape::Capsule ? part.height * .5 - part.radius : 0;
  p.y = std::max(0., std::abs(p.y) - h);
  return std::max(0., norm(p) - part.radius);
}

template <class Visit> void corners(Bounds b, Visit visit) {
  for (double x : {b.lo.x, b.hi.x})
    for (double y : {b.lo.y, b.hi.y})
      for (double z : {b.lo.z, b.hi.z})
        visit(Point{x, y, z});
}

using Cuts = std::array<std::vector<double>, 3>;

// Split at actual source planes. Intervals outside the source bounds are
// retained for padded parts. No lattice resolution enters the proof.
template <class Visit> bool partition(const Cuts &cuts, Bounds b, Visit visit) {
  auto intervals = [](const auto &planes, double lo, double hi, auto fn) {
    for (double v : planes) {
      if (v <= lo) continue;
      if (v >= hi) break;
      if (!fn(lo, v)) return false;
      lo = v;
    }
    return fn(lo, hi);
  };
  return intervals(cuts[0], b.lo.x, b.hi.x, [&](double x, double X) {
    return intervals(cuts[1], b.lo.y, b.hi.y, [&](double y, double Y) {
      return intervals(cuts[2], b.lo.z, b.hi.z,
                       [&](double z, double Z) { return visit(Bounds{{x, y, z}, {X, Y, Z}}); });
    });
  });
}

// A closed, constant-depth extrusion has two caps and vertical side walls.
// Between consecutive projected vertices its boundary edges are linear.
// Accept only one continuous interval of material per strip.
struct Strip {
  double left, right, near_z, far_z;
  struct Edge { double lo, hi; };
  Edge bottom{}, top{};

  double distance(Point p) const {
    const double dz = p.z - std::clamp(p.z, near_z, far_z);
    double u = (p.x - left) / (right - left);
    if (u >= 0 && u <= 1 && p.y >= bottom.lo + u * (bottom.hi - bottom.lo) &&
        p.y <= top.lo + u * (top.hi - top.lo))
      return std::abs(dz);
    Point a{left, bottom.lo, 0}, b{right, bottom.hi, 0}, c{right, top.hi, 0}, d{left, top.lo, 0};
    p.z = dz;
    return std::min(triangle_distance(p, {a, b, c}), triangle_distance(p, {a, c, d}));
  }
};

template <class Spend>
FitDistanceBounds extrusion_bounds(const std::vector<Triangle> &tris, Cuts &cuts,
                                   const std::vector<Part> &parts, size_t cost, bool along_x,
                                   const Cancellation &cancel, Spend spend) {
  auto project = [along_x](Point p) { return along_x ? Point{p.z, p.y, p.x} : p; };
  auto &xs = cuts[along_x ? 2 : 0];
  const auto &zs = cuts[along_x ? 0 : 2];
  const auto planes = std::minmax_element(zs.begin(), zs.end());
  const double front = *planes.first, back = *planes.second;
  if (!(front < back)) return {};
  std::sort(xs.begin(), xs.end());
  xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
  if (xs.size() < 2) return {};
  std::vector<double> excess(parts.size(), Bounds::inf);
  FitDistanceBounds out{Status::Ready};
  for (size_t i = 1; i < xs.size(); ++i) {
    if (!spend(tris.size() + 8 * cost)) return {Status::BudgetExceeded};
    Strip strip{xs[i - 1], xs[i], front, back};
    int edges = 0;
    for (auto t : tris) {
      Point a = project(t.a), b = project(t.b), c = project(t.c);
      for (Point p : {a, b, c})
        if (p.z != front && p.z != back) return {};
      if (a.z == b.z && b.z == c.z) continue;
      // Put the two vertices on the same cap first. The third must
      // project onto one of them or this is a taper, not an extrusion.
      if (a.z == c.z) std::swap(b, c);
      else if (b.z == c.z) std::swap(a, c);
      if ((c.x != a.x || c.y != a.y) && (c.x != b.x || c.y != b.y)) return {};
      if (a.z != front) continue;
      if (a.x > b.x) std::swap(a, b);
      if (a.x > strip.left || b.x < strip.right) continue;
      auto height = [&](double x) {
        if (x == a.x) return a.y;
        if (x == b.x) return b.y;
        return a.y + ((x - a.x) / (b.x - a.x)) * (b.y - a.y);
      };
      if (++edges > 2) return {};
      const Strip::Edge edge{height(strip.left), height(strip.right)};
      (edges == 1 ? strip.bottom : strip.top) = edge;
    }
    if (edges != 2) return {};
    if (strip.bottom.lo > strip.top.lo) std::swap(strip.bottom, strip.top);
    if (!(strip.bottom.lo < strip.top.lo && strip.bottom.hi < strip.top.hi)) return {};

    // Each direction needs a single convex witness for all vertices of
    // the piece. Pair by geometry, independent of part order or IDs.
    double best = Bounds::inf;
    for (size_t j = 0; j < parts.size(); ++j) {
      if (cancel.cancelled()) return {Status::Cancelled};
      const Part &part = parts[j];
      if (part.trigger) continue;
      double miss = 0;
      for (double z : {front, back})
        for (auto edge : {strip.bottom, strip.top}) {
          miss = std::max(miss, part_distance(project({strip.left, edge.lo, z}), part));
          miss = std::max(miss, part_distance(project({strip.right, edge.hi, z}), part));
        }
      best = std::min(best, miss);
      double extra = 0;
      auto check = [&](Point p) { extra = std::max(extra, strip.distance(project(p))); };
      if (part.shape == Shape::Hull) {
        for (Vec3 v : part.hull.vertices) check(Point(part.center) + turn(part.rotation, v));
      } else {
        Bounds box;
        box.include(part);
        corners(box, check);
      }
      excess[j] = std::min(excess[j], extra);
    }
    out.missed = std::max(out.missed, best);
  }
  for (size_t j = 0; j < parts.size(); ++j)
    if (!parts[j].trigger) out.excess = std::max(out.excess, excess[j]);
  return out;
}
}  // namespace

FitDistanceBounds fit_distance_bounds(const FitInput &in, const std::vector<Part> &parts, bool solid,
                                      const Cancellation &cancel) {
  if (cancel.cancelled()) return {Status::Cancelled};
  const auto &offset = in.face_offsets;
  const size_t count = in.corner_verts.size();
  if (parts.empty() || parts.size() > kMaxParts || offset.size() < 2 || offset.front() ||
      offset.back() != count || !in.selected_faces.empty() || !in.excluded_faces.empty())
    return {Status::Invalid};
  uint64_t work = in.work_limit;
  auto spend = [&](uint64_t amount) {
    if (cancel.cancelled() || amount > work) return false;
    work -= amount;
    return true;
  };
  auto stopped = [&]() -> FitDistanceBounds {
    return {cancel.cancelled() ? Status::Cancelled : Status::BudgetExceeded};
  };
  size_t cost = 0;
  for (const auto &part : parts) {
    if (!valid_part(part)) return {Status::Invalid};
    if (!part.trigger) cost += 1 + part.hull.triangles.size();
  }
  if (!cost) return {};
  constexpr size_t stride = sizeof(Triangle) + 3 * sizeof(double);
  if (count > in.byte_limit / stride || !spend(count)) return stopped();
  Cuts cuts;
  for (auto &axis : cuts)
    axis.reserve(count);
  std::vector<Triangle> tris;
  tris.reserve(count);
  Bounds source;
  bool orthogonal = solid;
  auto vertex = [&](size_t i) -> Point { return in.positions[in.corner_verts[i]]; };
  for (size_t f = 1; f < offset.size(); ++f) {
    size_t start = offset[f - 1], end = offset[f];
    if (end > count || end < start + 3) return {Status::Invalid};
    for (size_t j = start; j < end; ++j) {
      if (cancel.cancelled()) return stopped();
      if (in.corner_verts[j] >= in.positions.size() || !finite_point(vertex(j))) return {Status::Invalid};
      Point p = vertex(j);
      if (std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) > 1e6) return {Status::Invalid};
      source.add(p);
      cuts[0].push_back(p.x);
      cuts[1].push_back(p.y);
      cuts[2].push_back(p.z);
      if (j < start + 2) continue;
      Triangle t{vertex(start), vertex(j - 1), p};
      if (norm(normal(t.b - t.a, t.c - t.a)) == 0) return {Status::Invalid};
      orthogonal &= (t.a.x == t.b.x && t.b.x == p.x) || (t.a.y == t.b.y && t.b.y == p.y) ||
                    (t.a.z == t.b.z && t.b.z == p.z);
      tris.push_back(t);
    }
  }
  FitDistanceBounds out{Status::Ready};
  if (orthogonal) {
    // Split source coverage at candidate seams too. Adjacent parts can
    // cover a single source cell together without either covering it alone.
    Cuts seams;
    const size_t bytes = parts.size() * 6 * sizeof(double);
    if (bytes > in.byte_limit - stride * count) return stopped();
    const size_t capacity = (in.byte_limit - stride * count - bytes) / sizeof(Bounds);
    for (auto &axis : seams)
      axis.reserve(parts.size() * 2);
    for (const auto &part : parts) {
      if (part.trigger) continue;
      Bounds b;
      b.include(part);
      seams[0].insert(seams[0].end(), {b.lo.x, b.hi.x});
      seams[1].insert(seams[1].end(), {b.lo.y, b.hi.y});
      seams[2].insert(seams[2].end(), {b.lo.z, b.hi.z});
    }
    for (auto &axis : seams) {
      std::sort(axis.begin(), axis.end());
      axis.erase(std::unique(axis.begin(), axis.end()), axis.end());
    }
    size_t cells = 1;
    for (auto &axis : cuts) {
      std::sort(axis.begin(), axis.end());
      axis.erase(std::unique(axis.begin(), axis.end()), axis.end());
      if (axis.size() < 2) return {Status::Invalid};
      if (cells > capacity / (axis.size() - 1)) return stopped();
      cells *= axis.size() - 1;
    }
    if (cells > work / tris.size()) return stopped();
    std::vector<Bounds> filled;
    filled.reserve(cells);
    // Every boundary lies on a cut, so parity is constant in each open cell.
    if (!partition(cuts, source, [&](Bounds cell) {
          if (!spend(tris.size())) return false;
          Point mid = (cell.lo + cell.hi) * .5;
          bool inside = false;
          for (auto t : tris)
            inside ^= crosses(t.a, t.b, t.c, mid);
          if (!inside) return true;
          filled.push_back(cell);
          return partition(seams, cell, [&](Bounds piece) {
            if (!spend(8 * cost)) return false;
            double best = Bounds::inf;
            for (const auto &part : parts) {
              if (part.trigger) continue;
              double worst = 0;
              corners(piece, [&](Point p) { worst = std::max(worst, part_distance(p, part)); });
              best = std::min(best, worst);
            }
            out.missed = std::max(out.missed, best);
            return true;
          });
        }))
      return stopped();
    if (filled.empty()) return {};
    for (const auto &part : parts) {
      if (part.trigger) continue;
      Bounds box;
      box.include(part);
      if (!partition(cuts, box, [&](Bounds cell) {
            if (!spend(filled.size())) return false;
            double best = Bounds::inf;
            for (auto target : filled) {
              if (cancel.cancelled()) return false;
              Point a = target.lo - cell.lo, b = cell.hi - target.hi;
              best = std::min(
                  best, norm({std::max({0., a.x, b.x}), std::max({0., a.y, b.y}), std::max({0., a.z, b.z})}));
            }
            out.excess = std::max(out.excess, best);
            return true;
          }))
        return stopped();
    }
    return cancel.cancelled() ? stopped() : out;
  }

  // A closed convex source has every vertex on the inner side of each
  // supporting plane. An open planar patch also needs convex boundary edges.
  for (auto &t : tris) {
    if (!spend(count)) return stopped();
    Point n = normal(t.b - t.a, t.c - t.a);
    bool pos = false, neg = false;
    for (size_t i = 0; i < count; ++i) {
      const auto p = vertex(i);
      const double side = incident(t, p) ? 0.0 : plane_product(n, p - t.a);
      pos |= side > 0;
      neg |= side < 0;
    }
    if (solid) {
      if (pos == neg) {
        if (parts.size() > (in.byte_limit - stride * count) / sizeof(double)) return stopped();
        auto proof = extrusion_bounds(tris, cuts, parts, cost, false, cancel, spend);
        if (proof.status == Status::Unresolved)
          proof = extrusion_bounds(tris, cuts, parts, cost, true, cancel, spend);
        return cancel.cancelled() ? stopped() : proof;
      }
      if (pos) std::swap(t.b, t.c);
    } else {
      if (pos || neg) return {};
      for (auto edge : {std::pair{t.a, t.b}, std::pair{t.b, t.c}, std::pair{t.c, t.a}}) {
        if (!spend(count + tris.size())) return stopped();
        auto same = [](Point a, Point b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
        bool paired = false;
        for (auto other : tris) {
          auto has = [&](Point p) { return same(other.a, p) || same(other.b, p) || same(other.c, p); };
          if (!has(edge.first) || !has(edge.second)) continue;
          for (Point v : {other.a, other.b, other.c})
            if (product(normal(edge.second - edge.first, v - edge.first), n) < 0) paired = true;
        }
        if (paired) continue;
        for (size_t i = 0; i < count; ++i)
          if (product(normal(edge.second - edge.first, vertex(i) - edge.first), n) < 0) return {};
      }
    }
  }
  if (!spend(cost * count)) return stopped();
  out.missed = Bounds::inf;
  for (const Part &part : parts) {
    if (part.trigger) continue;
    double worst = 0;
    for (size_t i = 0; i < count; ++i) {
      if ((i & 255) == 0 && cancel.cancelled()) return stopped();
      worst = std::max(worst, part_distance(vertex(i), part));
    }
    out.missed = std::min(out.missed, worst);
    if (!spend(tris.size() * std::max<size_t>(8, part.hull.vertices.size()))) return stopped();
    auto check = [&](Point p) {
      if (cancel.cancelled()) return;
      bool inside = solid;
      double best = Bounds::inf;
      for (auto t : tris) {
        if (cancel.cancelled()) return;
        inside &= product(normal(t.b - t.a, t.c - t.a), p - t.a) <= 0;
        best = std::min(best, triangle_distance(p, t));
      }
      if (!inside) out.excess = std::max(out.excess, best);
    };
    if (part.shape == Shape::Hull) {
      for (Vec3 v : part.hull.vertices)
        check(Point(part.center) + turn(part.rotation, v));
    } else {
      Bounds box;
      box.include(part);
      corners(box, check);
    }
  }
  return cancel.cancelled() ? stopped() : out;
}
}  // namespace bl::ac123
