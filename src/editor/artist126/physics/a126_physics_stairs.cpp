// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_physics_stairs.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

#include "../../../scene/ac123/stairs.h"

namespace bl::artist126::physics {
using namespace ac123;
namespace {
using Point = std::array<double, 3>;

struct Bounds {
  Point lo, hi;
};

struct Strip {
  Bounds bounds;
  // A rise is linear along one horizontal axis. Boxes have a constant top.
  int axis = 0;
  double first = 0, last = 0;
};

Point point(Vec3 p) { return {p.x, p.y, p.z}; }

uint32_t root(std::vector<uint32_t> &parents, uint32_t i) {
  while (parents[i] != i) {
    parents[i] = parents[parents[i]];
    i = parents[i];
  }
  return i;
}

bool overlaps(const Bounds &a, const Bounds &b) {
  for (int axis = 0; axis < 3; ++axis)
    if (a.hi[axis] <= b.lo[axis] || b.hi[axis] <= a.lo[axis]) return false;
  return true;
}

void extend(Bounds &box, Point p) {
  for (int axis = 0; axis < 3; ++axis) {
    box.lo[axis] = std::min(box.lo[axis], p[axis]);
    box.hi[axis] = std::max(box.hi[axis], p[axis]);
  }
}

// A valid convex hull with exactly these corner columns is the filled extrusion.
bool strip(const Part &part, Strip &out) {
  if (part.rotation.x || part.rotation.y || part.rotation.z || std::abs(part.rotation.w) != 1)
    return false;
  auto &box = out.bounds;
  if (part.shape == Shape::Box) {
    for (int axis = 0; axis < 3; ++axis) {
      box.lo[axis] = double(part.center[axis]) - part.size[axis] * .5;
      box.hi[axis] = double(part.center[axis]) + part.size[axis] * .5;
    }
    out.first = out.last = box.hi[1];
    return true;
  }
  const auto &vertices = part.hull.vertices;
  if (part.shape != Shape::Hull || (vertices.size() != 6 && vertices.size() != 8)) return false;
  auto world = [&](Vec3 local) {
    return Point{double(part.center.x) + local.x, double(part.center.y) + local.y,
                 double(part.center.z) + local.z};
  };
  box.lo = box.hi = world(vertices.front());
  for (Vec3 v : vertices) extend(box, world(v));
  std::array<double, 4> tops{box.lo[1], box.lo[1], box.lo[1], box.lo[1]};
  unsigned floor = 0, roof = 0;
  for (Vec3 v : vertices) {
    auto p = world(v);
    if ((p[0] != box.lo[0] && p[0] != box.hi[0]) ||
        (p[2] != box.lo[2] && p[2] != box.hi[2])) return false;
    const unsigned i = (p[0] == box.hi[0]) + 2u * (p[2] == box.hi[2]);
    const unsigned bit = 1u << i;
    unsigned &seen = p[1] == box.lo[1] ? floor : roof;
    if (seen & bit) return false;
    seen |= bit;
    tops[i] = std::max(tops[i], p[1]);
  }
  if (floor != 15) return false;
  if (tops[0] == tops[2] && tops[1] == tops[3]) {
    out.axis = 0;
    out.last = tops[1];
  } else if (tops[0] == tops[1] && tops[2] == tops[3]) {
    out.axis = 2;
    out.last = tops[2];
  } else return false;
  out.first = tops[0];
  return true;
}

double top(const Strip &s, double run) {
  const double lo = s.bounds.lo[s.axis], hi = s.bounds.hi[s.axis];
  if (run == lo) return s.first;
  if (run == hi) return s.last;
  return s.first + (s.last - s.first) * ((run - lo) / (hi - lo));
}

// This is the distance to a specific point of the target solid. Its Euclidean
// distance bounds the distance to that solid even at an angled roof.
double witness_distance(const Strip &target, Point p) {
  double x = std::clamp(p[0], target.bounds.lo[0], target.bounds.hi[0]);
  double z = std::clamp(p[2], target.bounds.lo[2], target.bounds.hi[2]);
  double y = std::clamp(p[1], target.bounds.lo[1], top(target, target.axis == 0 ? x : z));
  return std::hypot(p[0] - x, p[1] - y, p[2] - z);
}

bool directed(const std::vector<Strip> &source, const std::vector<Strip> &targets,
              uint64_t &work, const Cancellation &cancel, double &bound) {
  for (const auto &s : source) {
    if (cancel.cancelled() || targets.size() > work) return false;
    work -= targets.size();
    const auto &b = s.bounds;
    const int axis = s.axis, width = 2 - axis;
    std::vector<double> cuts{b.lo[axis], b.hi[axis]};
    if (s.first != s.last) {
      for (const auto &t : targets)
        for (double edge : {t.bounds.lo[axis], t.bounds.hi[axis]})
          if (edge > b.lo[axis] && edge < b.hi[axis]) cuts.push_back(edge);
      std::sort(cuts.begin(), cuts.end());
      cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    }
    // A clipped strip is convex. One convex target for all its corners
    // supplies witnesses over the entire strip, including its interior.
    for (size_t i = 1; i < cuts.size(); ++i) {
      if (cancel.cancelled() || targets.size() > work / 8) return false;
      work -= 8 * targets.size();
      double best = std::numeric_limits<double>::infinity();
      for (const auto &t : targets) {
        double worst = 0;
        for (double run : {cuts[i - 1], cuts[i]})
          for (double cross : {b.lo[width], b.hi[width]})
            for (double y : {b.lo[1], top(s, run)}) {
              Point p;
              p[axis] = run;
              p[width] = cross;
              p[1] = y;
              worst = std::max(worst, witness_distance(t, p));
            }
        best = std::min(best, worst);
      }
      bound = std::max(bound, best);
    }
  }
  return true;
}
}  // namespace

bool valid_stair_choice(int choice) {
  return choice >= int(StairChoice::Automatic) && choice <= int(StairChoice::Mesh);
}

FitResult stair_candidate(const FitInput &source, bool ramp, int limit, const Cancellation &cancel) {
  auto in = source;
  in.previous.reset();
  in.allocation_floor = 0;
  in.limit = limit;
  // Triangulation changes the snapshot hash and face indices. The public
  // result still belongs to the untouched caller snapshot.
  in.token.source = geometry_source(in, cancel);
  auto result = fit_stairs(in, cancel, ramp);
  result.token = source.token;
  if (result.status == Status::Ready) result.compound.source = source.token.source;
  return result;
}

bool disjoint_stair_shells(const FitInput &in, const std::vector<Part> &exact, const Cancellation &cancel) {
  if (exact.empty() || exact.size() * 8 != in.positions.size() ||
      exact.size() > in.work_limit / exact.size()) return false;
  for (const auto &p : exact)
    if (p.shape != Shape::Box) return false;

  std::vector<uint32_t> parents(in.positions.size());
  std::iota(parents.begin(), parents.end(), 0u);
  for (size_t f = 1; f < in.face_offsets.size(); ++f) {
    if (cancel.cancelled()) return false;
    const auto i = in.face_offsets[f - 1];
    const uint32_t a = in.corner_verts[i], b = in.corner_verts[i + 1], c = in.corner_verts[i + 2];
    const auto p = in.positions[a], q = in.positions[b], r = in.positions[c];
    if (!((p.x == q.x && q.x == r.x) || (p.y == q.y && q.y == r.y) || (p.z == q.z && q.z == r.z)))
      return false;
    parents[root(parents, b)] = root(parents, a);
    parents[root(parents, c)] = root(parents, a);
  }
  std::vector<int> group(parents.size(), -1);
  std::vector<Bounds> bounds;
  std::vector<int> counts;
  for (uint32_t i = 0; i < parents.size(); ++i) {
    int &index = group[root(parents, i)];
    Point p = point(in.positions[i]);
    if (index < 0) {
      index = int(bounds.size());
      bounds.push_back({p, p});
      counts.push_back(0);
    }
    extend(bounds[index], p);
    ++counts[index];
  }
  if (bounds.size() != exact.size()) return false;
  for (size_t i = 0; i < bounds.size(); ++i) {
    if (cancel.cancelled() || counts[i] != 8) return false;
    for (size_t j = 0; j < i; ++j)
      if (overlaps(bounds[i], bounds[j])) return false;
  }
  return true;
}

FitDistanceBounds stair_distance_bounds(const FitInput &in, const std::vector<Part> &exact,
                                       const std::vector<Part> &candidate, const Cancellation &cancel) {
  if (exact.empty() || candidate.empty() || in.padding) return {Status::Unsupported};
  if (exact.size() + candidate.size() > in.byte_limit / (2 * sizeof(Strip)))
    return {Status::BudgetExceeded};
  std::vector<Strip> source, fitted;
  auto append = [&](const std::vector<Part> &parts, std::vector<Strip> &strips) {
    for (const auto &p : parts) {
      if (cancel.cancelled()) return false;
      if (p.trigger) continue;
      Strip s;
      if (!strip(p, s)) return false;
      strips.push_back(s);
    }
    return !strips.empty();
  };
  if (!append(exact, source) || !append(candidate, fitted))
    return {cancel.cancelled() ? Status::Cancelled : Status::Unsupported};

  FitDistanceBounds proof{Status::Ready};
  uint64_t work = in.work_limit;
  if (!directed(source, fitted, work, cancel, proof.missed) ||
      !directed(fitted, source, work, cancel, proof.excess))
    return {cancel.cancelled() ? Status::Cancelled : Status::BudgetExceeded};
  // The parser checks reconstruction of each original coordinate to within
  // kDistanceTolerance when storing centers, sizes and hull vertices.
  const double storage_error = std::sqrt(3.) * kDistanceTolerance;
  proof.missed += storage_error;
  proof.excess += storage_error;
  return proof;
}

}  // namespace bl::artist126::physics
