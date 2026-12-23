// SPDX-License-Identifier: GPL-2.0-or-later
#include "voids.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace bl::ac123 {
namespace {

// Keep projections in double until materializing the temporary display boxes.
struct Axis {
  double x, y, z;
  double project(Vec3 p) const { return x*p.x + y*p.y + z*p.z; }
  double project(Axis p) const { return x*p.x + y*p.y + z*p.z; }
};
using Basis = std::array<Axis, 3>;

Basis basis(Quat q) {
  const double x = q.x, y = q.y, z = q.z, w = q.w;
  const double s = 2 / (x*x + y*y + z*z + w*w);
  return {{{1-s*(y*y+z*z), s*(x*y+w*z), s*(x*z-w*y)},
           {s*(x*y-w*z), 1-s*(x*x+z*z), s*(y*z+w*x)},
           {s*(x*z+w*y), s*(y*z-w*x), 1-s*(x*x+y*y)}}};
}

bool same_frame(Quat a, Quat b) {
  return (a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w) ||
         (a.x == -b.x && a.y == -b.y && a.z == -b.z && a.w == -b.w);
}

struct Span { double lo, hi; };

Span project_part(const Part &p, const Basis &frame, Axis axis) {
  const double center = axis.project(p.center);
  const Axis d{axis.project(frame[0]), axis.project(frame[1]), axis.project(frame[2])};
  double radius = p.radius;
  if (p.shape == Shape::Box)
    radius = (std::abs(d.x)*p.size.x + std::abs(d.y)*p.size.y + std::abs(d.z)*p.size.z) / 2;
  else if (p.shape == Shape::Capsule)
    radius += std::abs(d.y) * (0.5*p.height - p.radius);
  else if (p.shape == Shape::Hull) {
    const double first = center + d.project(p.hull.vertices.front());
    Span range{first, first};
    for (Vec3 v : p.hull.vertices) {
      const double point = center + d.project(v);
      range = {std::min(range.lo, point), std::max(range.hi, point)};
    }
    return range;
  }
  return {center-radius, center+radius};
}

bool separated(const Part &a, const Basis &u, const Part &b) {
  const Basis v = basis(b.rotation);
  auto separates = [&](Axis axis) {
    const Span p = project_part(a, u, axis), q = project_part(b, v, axis);
    // Never allow the contact tolerance to swallow an entire thin feature.
    const double eps = std::min({kDistanceTolerance, (p.hi-p.lo)/4, (q.hi-q.lo)/4});
    return p.hi <= q.lo + eps || q.hi <= p.lo + eps;
  };
  // Complete separating axis set for boxes. Other shapes only pass on proof
  // of separation along one of these directions.
  for (int i = 0; i < 3; ++i)
    if (separates(u[i]) || separates(v[i])) return true;
  for (Axis x : u) for (Axis y : v) {
    Axis n{x.y*y.z-x.z*y.y, x.z*y.x-x.x*y.z, x.x*y.y-x.y*y.x};
    const double length = std::sqrt(n.project(n));
    if (length > 1e-10 && separates({n.x/length, n.y/length, n.z/length})) return true;
  }
  return false;
}
}  // namespace

VoidMap detect_openings(const std::vector<Part> &solids, const std::vector<Part> &exclusions) {
  if (solids.size() > kMaxParts || exclusions.size() > kMaxParts) return {};
  for (const Part &p : exclusions)
    if (!valid_part(p)) return {};
  VoidMap result{true, {}, exclusions};
  if (solids.empty()) return result;
  const Quat rotation = solids.front().rotation;
  for (const Part &p : solids)
    if (!valid_part(p) || p.shape != Shape::Box || !same_frame(rotation, p.rotation)) return {};

  const Basis frame = basis(rotation);
  struct Wall { Span x, y; };
  std::vector<Wall> walls;
  std::vector<double> levels;
  Span depth{};
  for (const Part &p : solids) {
    auto extent = [&](int i) {
      const double c = frame[i].project(p.center), r = 0.5*p.size[i];
      return Span{c-r, c+r};
    };
    const Span x = extent(0), y = extent(1), z = extent(2);
    if (x.lo >= x.hi || y.lo >= y.hi || z.lo >= z.hi) return {};
    if (walls.empty()) depth = z;
    depth = {std::min(depth.lo, z.lo), std::max(depth.hi, z.hi)};
    walls.push_back({x, y});
    levels.push_back(y.lo);
    levels.push_back(y.hi);
  }

  // At each height band, union all occupied intervals regardless of depth.
  // Even a thin rear panel blocks a through hole. Ignore unbounded exterior air.
  std::sort(levels.begin(), levels.end());
  std::sort(walls.begin(), walls.end(), [](Wall a, Wall b) { return a.x.lo < b.x.lo; });
  std::vector<Wall> gaps;
  std::map<std::pair<double, double>, size_t> latest;
  levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
  if (levels.size() > 8000000 / walls.size()) return {};
  for (size_t i = 1; i < levels.size(); ++i) {
    const double bottom = levels[i-1], top = levels[i];
    if (top == bottom) continue;
    std::optional<double> right;
    for (const Wall &wall : walls) {
      if (wall.y.hi <= bottom || wall.y.lo >= top) continue;
      if (right && wall.x.lo > *right + kDistanceTolerance) {
        // An unrelated wall edge can split a doorway into arbitrarily
        // thin bands. Join matching neighbours before applying part limits.
        const auto key = std::make_pair(*right, wall.x.lo);
        auto previous = latest.find(key);
        if (previous != latest.end() && gaps[previous->second].y.hi == bottom) {
          gaps[previous->second].y.hi = top;
        } else {
          latest[key] = gaps.size();
          gaps.push_back({{*right, wall.x.lo}, {bottom, top}});
        }
      }
      right = std::max(right.value_or(wall.x.hi), wall.x.hi);
    }
  }
  for (const Wall &gap : gaps) {
    const double left = gap.x.lo, right = gap.x.hi, bottom = gap.y.lo, top = gap.y.hi;
    // Apply the same contact tolerance vertically as across the wall, after
    // merging bands. A shared floor or ceiling can round to two float planes.
    if (top - bottom <= kDistanceTolerance) continue;
    const double x = (left + right)/2, y = (bottom + top)/2, z = (depth.lo + depth.hi)/2;
    Part hole;
    hole.id = result.openings.size() + 1;
    hole.rotation = rotation;
    hole.size = {float(right-left), float(top-bottom), float(depth.hi-depth.lo)};
    hole.center = {float(frame[0].x*x + frame[1].x*y + frame[2].x*z),
                   float(frame[0].y*x + frame[1].y*y + frame[2].y*z),
                   float(frame[0].z*x + frame[1].z*y + frame[2].z*z)};
    if (!valid_part(hole)) return {};
    // The fit result stores float Parts. Refuse if rounding could move
    // either face beyond the predicate tolerance, e.g. far from the origin.
    const double centers[] = {x, y, z};
    const double widths[] = {right-left, top-bottom, depth.hi-depth.lo};
    for (int j = 0; j < 3; ++j) {
      const double shift = std::abs(frame[j].project(hole.center) - centers[j]);
      const double resize = std::abs(hole.size[j] - widths[j]) / 2;
      if (shift + resize > kDistanceTolerance) return {};
    }
    result.openings.push_back(hole);
  }
  return result;
}

bool preserves_openings(const VoidMap &map, const Part &candidate) {
  if (!map.complete || !valid_part(candidate)) return false;
  const Basis frame = basis(candidate.rotation);
  auto clear = [&](const Part &p) { return valid_part(p) && separated(candidate, frame, p); };
  return std::all_of(map.openings.begin(), map.openings.end(), clear) &&
         std::all_of(map.exclusions.begin(), map.exclusions.end(), clear);
}
}  // namespace bl::ac123
