// SPDX-License-Identifier: GPL-2.0-or-later
#include "adaptive.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bl::ac123 {
namespace {
struct Cell {
  Vec3 lo, hi;
  void include(Vec3 p) {
    for (int i = 0; i < 3; ++i) {
      lo[i] = std::min(lo[i], p[i]);
      hi[i] = std::max(hi[i], p[i]);
    }
  }

  bool touches_interior(const Cell &other) const {
    for (int i = 0; i < 3; ++i)
      if (other.hi[i] <= lo[i] || other.lo[i] >= hi[i]) return false;
    return true;
  }
};

// Half-open crossing in the YZ projection. A fan also works for concave
// planar polygons because overlapping triangles cancel modulo two.
bool crosses(Vec3 a, Vec3 b, Vec3 c, const double p[3]) {
  auto edge = [&](Vec3 u, Vec3 v) {
    return (double(u.y) - p[1]) * (double(v.z) - p[2]) -
           (double(v.y) - p[1]) * (double(u.z) - p[2]);
  };
  double wa = edge(b, c), wb = edge(c, a), wc = edge(a, b);
  double area = wa + wb + wc;
  if (area == 0) return false;
  auto accepts = [area](double w, Vec3 u, Vec3 v) {
    if (w != 0) return (w > 0) == (area > 0);
    if (area < 0) std::swap(u, v);
    return u.z < v.z || (u.z == v.z && u.y < v.y);
  };
  if (!accepts(wa, b, c) || !accepts(wb, c, a) || !accepts(wc, a, b)) return false;
  return (wa * a.x + wb * b.x + wc * c.x) / area > p[0];
}

// A diagonal triangle can span the whole root box. Reject cells strictly
// to one side of its plane before asking for another subdivision.
bool separated(const Cell &cell, Vec3 a, Vec3 b, Vec3 c) {
  double low = 0, high = 0, scale = 0;
  for (int i = 0; i < 3; ++i) {
    int j = (i + 1) % 3, k = (i + 2) % 3;
    double u = (double(b[j]) - a[j]) * (double(c[k]) - a[k]);
    double v = (double(b[k]) - a[k]) * (double(c[j]) - a[j]);
    double l = double(cell.lo[i]) - a[i], h = double(cell.hi[i]) - a[i];
    low += std::min(l * (u - v), h * (u - v));
    high += std::max(l * (u - v), h * (u - v));
    scale += (std::abs(u) + std::abs(v)) * std::max(std::abs(l), std::abs(h));
  }
  double guard = scale * 32 * std::numeric_limits<double>::epsilon();
  return low > guard || high < -guard;
}

struct Fitter {
  const FitInput &in;
  const Cancellation &cancel;
  float resolution;
  FitResult &out;
  size_t capacity = 0;

  bool charge() {
    if (cancel.cancelled() || out.cost >= in.work_limit) return false;
    ++out.cost;
    return true;
  }

  Vec3 point(size_t i) const { return in.positions[in.corner_verts[i]]; }

  Status bounds(Cell &root) {
    if (in.face_offsets.size() < 2 || in.face_offsets.front() ||
        in.face_offsets.back() != in.corner_verts.size()) return Status::Invalid;
    for (size_t i = 1; i < in.face_offsets.size(); ++i) {
      if (!charge()) return Status::BudgetExceeded;
      if (size_t(in.face_offsets[i]) < size_t(in.face_offsets[i - 1]) + 3) return Status::Invalid;
    }
    for (size_t i = 0; i < in.corner_verts.size(); ++i) {
      if (!charge()) return Status::BudgetExceeded;
      if (in.corner_verts[i] >= in.positions.size()) return Status::Invalid;
      Vec3 v = point(i);
      if (!finite_bits(v.x) || !finite_bits(v.y) || !finite_bits(v.z)) return Status::Invalid;
      if (!i) root = {v, v};
      root.include(v);
    }
    for (int i = 0; i < 3; ++i)
      if (!(root.hi[i] > root.lo[i])) return Status::Unresolved;
    return Status::Ready;
  }

  // Prefer real surface coordinates. A sloping face only requests
  // bisection if its bounds enter the open cell.
  Status visit(const Cell &cell, int &axis, float &cut) {
    double p[3], longest = 0, distance = std::numeric_limits<double>::infinity();
    int major = 0;
    for (int i = 0; i < 3; ++i) {
      p[i] = (double(cell.lo[i]) + cell.hi[i]) * 0.5;
      double span = double(cell.hi[i]) - cell.lo[i];
      if (span > longest) {
        longest = span;
        major = i;
      }
    }
    bool inside = false, boundary = false;
    for (size_t f = 1; f < in.face_offsets.size(); ++f) {
      size_t start = in.face_offsets[f - 1], end = in.face_offsets[f];
      Vec3 a = point(start);
      Cell face{a, a};
      bool near_plane = false;
      for (size_t j = start; j < end; ++j) {
        if (!charge()) return Status::BudgetExceeded;
        face.include(point(j));
        if (j < start + 2) continue;
        inside ^= crosses(a, point(j - 1), point(j), p);
        // Skip a polygon only if every fan triangle misses the cell.
        near_plane = near_plane || !separated(cell, a, point(j - 1), point(j));
      }
      if (!near_plane || !cell.touches_interior(face)) continue;
      boundary = true;
      for (int i = 0; i < 3; ++i) {
        double d = std::abs(face.lo[i] - p[i]);
        if (face.lo[i] == face.hi[i] && d < distance) {
          axis = i;
          cut = face.lo[i];
          distance = d;
        }
      }
    }
    if (axis >= 0) return Status::Ready;
    if (boundary && longest > resolution) {
      axis = major;
      cut = float(p[major]);
      return cut > cell.lo[major] && cut < cell.hi[major] ? Status::Ready : Status::Unresolved;
    }
    if (boundary) {
      out.compound.sampled = true;
      out.uncertainty = std::max(out.uncertainty, longest * std::sqrt(3.0));
    }
    if (!inside) return Status::Ready;
    auto &set = out.compound;
    if (set.parts.size() >= capacity) return Status::BudgetExceeded;
    if (set.parts.size() == set.parts.capacity())
      set.parts.reserve(std::min(capacity, std::max<size_t>(1, 2 * set.parts.size())));
    Part box;
    box.id = ++set.high_water;
    box.center = {float(p[0]), float(p[1]), float(p[2])};
    box.size = cell.hi - cell.lo + Vec3{1, 1, 1} * (2 * in.padding);
    // Do not claim an exact architectural cut when float centre/size
    // storage would displace either wall beyond the predicate tolerance.
    for (int i = 0; i < 3; ++i) {
      double shift = std::abs(double(box.center[i]) - p[i]);
      double half = (double(cell.hi[i]) - cell.lo[i]) * 0.5 + in.padding;
      if (shift + std::abs(half - box.size[i] * 0.5) > kDistanceTolerance) return Status::Unresolved;
    }
    if (!valid_part(box)) return Status::Unresolved;
    set.parts.push_back(box);
    return Status::Ready;
  }

  Status run() {
    if (in.limit < 1 || !(resolution > 0) || !finite_bits(resolution) ||
        !finite_bits(in.padding) || !(in.padding >= 0 && in.padding <= 1)) return Status::Invalid;
    // Fixed DFS storage plus live output payload. No per-face scratch.
    std::array<Cell, 64> stack;
    uint64_t bytes = in.byte_limit;
    for (size_t payload : {sizeof(stack), in.options.size(), in.dependencies.size()}) {
      if (bytes < payload) return Status::BudgetExceeded;
      bytes -= payload;
    }
    Status status = bounds(stack[0]);
    if (status != Status::Ready) return status;
    auto &set = out.compound;
    // Automatic limits describe allowable output, never an allocation request.
    capacity = std::min<uint64_t>(in.limit, bytes / sizeof(Part));
    if (!capacity) return Status::BudgetExceeded;
    set.owner = in.token.owner;
    set.source = in.token.source;
    set.limit = in.limit;
    set.padding = in.padding;
    set.moving = in.moving;
    set.options = in.options;
    set.dependencies = in.dependencies;
    size_t count = 1;
    while (count) {
      Cell cell = stack[--count];
      int axis = -1;
      float cut = 0;
      status = visit(cell, axis, cut);
      if (status != Status::Ready) return status;
      if (axis < 0) continue;
      if (count + 2 > stack.size()) return Status::BudgetExceeded;
      stack[count] = stack[count + 1] = cell;
      stack[count].lo[axis] = cut;
      stack[count + 1].hi[axis] = cut;
      count += 2;
    }
    return set.parts.empty() ? Status::Unresolved : Status::Ready;
  }
};
}  // namespace

FitResult adaptive_fit(const FitInput &input, const Cancellation &cancel, float resolution) {
  FitResult out;
  out.token = input.token;
  out.status = Fitter{input, cancel, resolution, out}.run();
  if (cancel.cancelled()) out.status = Status::Cancelled;
  if (out.status != Status::Ready) out.compound = {};
  if (out.status == Status::Unresolved || out.compound.sampled || out.status == Status::BudgetExceeded) {
    Diagnostic d;
    d.owner = input.token.owner;
    d.stage = "adaptive";
    d.code = out.status == Status::BudgetExceeded ? "adaptive.budget" : "adaptive.insufficient_resolution";
    d.repair = out.status == Status::BudgetExceeded ? "Split the mesh or raise the fitting budget."
                                                   : "Reduce cell size and check thin features.";
    if (out.compound.sampled) {
      d.severity = Severity::Warning;
      d.units = "m";
      d.uncertainty = out.uncertainty;
    }
    out.diagnostics.push_back(d);
  }
  return out;
}
}  // namespace bl::ac123
