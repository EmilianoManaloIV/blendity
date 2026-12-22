// SPDX-License-Identifier: GPL-2.0-or-later
#include "merge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

#ifdef _MSC_VER
#pragma float_control(precise, on, push)
#endif

namespace bl::ac123 {
namespace {
bool fixed_part(const Part &p) { return p.manual || p.locked; }

// Release builds can flush subnormals to zero. Refuse ambiguous coordinates
// before any equality comparisons can mistake a tiny separation for contact.
bool subnormal_component(float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  bits &= 0x7fffffffu;
  return bits != 0 && bits < 0x00800000u;
}

bool ambiguous(Vec3 v) {
  return subnormal_component(v.x) || subnormal_component(v.y) || subnormal_component(v.z);
}

bool ambiguous_part(const Part &p) {
  const Quat q = p.rotation;
  return ambiguous(p.center) || ambiguous({q.x, q.y, q.z}) || subnormal_component(q.w) ||
         std::any_of(p.hull.vertices.begin(), p.hull.vertices.end(), ambiguous);
}

bool same_point(Vec3 a, Vec3 b) {
  return a.x == b.x && a.y == b.y && a.z == b.z;
}

bool same_geometry(const Part &a, const Part &b) {
  if (a.shape != b.shape || !same_point(a.center, b.center)) return false;
  if (a.shape == Shape::Sphere) return a.radius == b.radius;
  const Quat q = a.rotation, r = b.rotation;
  const bool same = q.x == r.x && q.y == r.y && q.z == r.z && q.w == r.w;
  const bool opposite = q.x == -r.x && q.y == -r.y && q.z == -r.z && q.w == -r.w;
  if (!same && !opposite) return false;
  if (a.shape == Shape::Box) return same_point(a.size, b.size);
  if (a.shape == Shape::Capsule) return a.radius == b.radius && a.height == b.height;
  return a.hull.triangles == b.hull.triangles &&
         std::equal(a.hull.vertices.begin(), a.hull.vertices.end(),
                    b.hull.vertices.begin(), b.hull.vertices.end(), same_point);
}

struct Bounds {
  double lo[3], hi[3];
};

// Even double can lose a float offset at extreme scale ratios. Check recovery
// of the smaller operand (FastTwoSum) before relying on an endpoint.
bool endpoint(double a, double b, double &out) {
  if (std::abs(a) < std::abs(b)) std::swap(a, b);
  volatile double rounded = a + b;
  out = rounded;
  return out - a == b;
}

bool bounds(const Part &p, Bounds &box) {
  const Quat q = p.rotation;
  if (p.shape == Shape::Hull) return false;
  if (p.shape != Shape::Sphere && (q.x != 0 || q.y != 0 || q.z != 0 || std::abs(q.w) != 1))
    return false;
  for (int i = 0; i < 3; ++i) {
    double half = p.radius;
    if (p.shape == Shape::Box) half = p.size[i] * 0.5;
    if (p.shape == Shape::Capsule && i == 1) half = p.height * 0.5;
    if (!endpoint(p.center[i], -half, box.lo[i]) ||
        !endpoint(p.center[i], half, box.hi[i])) return false;
  }
  return true;
}

bool encloses(const Bounds &a, const Bounds &b) {
  for (int i = 0; i < 3; ++i)
    if (a.lo[i] > b.lo[i] || a.hi[i] < b.hi[i]) return false;
  return true;
}

bool redundant(const Part &outer, const Part &inner) {
  if (same_geometry(outer, inner)) return true;
  if (outer.shape == Shape::Sphere && inner.shape == Shape::Sphere &&
      same_point(outer.center, inner.center)) return outer.radius >= inner.radius;
  Bounds a, b;
  return outer.shape == Shape::Box && bounds(outer, a) && bounds(inner, b) && encloses(a, b);
}

bool join_boxes(Part &first, const Part &second) {
  if (first.shape != Shape::Box || second.shape != Shape::Box) return false;
  Bounds a, b;
  if (!bounds(first, a) || !bounds(second, b)) return false;
  int axis = -1;
  for (int i = 0; i < 3; ++i) {
    if (a.lo[i] == b.lo[i] && a.hi[i] == b.hi[i]) continue;
    if (axis >= 0 || a.hi[i] < b.lo[i] || b.hi[i] < a.lo[i]) return false;
    axis = i;
  }
  if (axis < 0) return false;
  const double lo = std::min(a.lo[axis], b.lo[axis]);
  const double hi = std::max(a.hi[axis], b.hi[axis]);
  const double center = (lo + hi) * 0.5;
  constexpr double largest = std::numeric_limits<float>::max();
  if (hi - lo > largest || std::abs(center) > largest) return false;
  Part merged = first;
  merged.center[axis] = float(center);
  merged.size[axis] = float(hi - lo);
  Bounds check;
  if (ambiguous_part(merged) || !bounds(merged, check) || check.lo[axis] != lo ||
      check.hi[axis] != hi || !valid_part(merged)) return false;
  first = std::move(merged);
  return true;
}
}  // namespace

MergeResult simplify_parts(const std::vector<Part> &parts, int limit) {
  if (limit < 1) return {false, {}, "Choose a positive part limit."};
  if (parts.empty()) return {false, {}, "No collider parts to simplify."};
  for (const Part &p : parts)
    if (!valid_part(p) || ambiguous_part(p))
      return {false, {}, "Invalid collider part " + std::to_string(p.id)};
  auto out = parts;
  std::sort(out.begin(), out.end(), [](const Part &a, const Part &b) { return a.id < b.id; });
  for (size_t i = 1; i < out.size(); ++i)
    if (out[i - 1].id == out[i].id) return {false, {}, "Repeated collider part ID."};

  // Sweep in stable ID order. A new union can contain another survivor.
  size_t remaining = 20000000;
  bool changed;
  do {
    changed = false;
    for (bool merge : {false, true}) {
      for (size_t i = 0; i < out.size();) {
        bool removed = false;
        for (size_t j = i + 1; j < out.size();) {
          if (!remaining) {
            // Every accepted union is exact. Exhausting optimization work need
            // not discard an otherwise complete fit within the user's budget.
            if (out.size() <= size_t(limit)) return {true, std::move(out), {}};
            return {false, {}, "Simplification work limit reached. Split the fit."};
          }
          --remaining;
          Part &a = out[i], &b = out[j];
          if (a.trigger == b.trigger && a.material == b.material &&
              a.layer == b.layer && a.mask == b.mask) {
            if (!fixed_part(b) && (merge ? !fixed_part(a) && join_boxes(a, b) : redundant(a, b))) {
              remaining -= std::min(remaining, out.size() - j - 1);
              out.erase(out.begin() + j);
              changed = true;
              continue;
            }
            if (!merge && !fixed_part(a) && redundant(b, a)) {
              remaining -= std::min(remaining, out.size() - i - 1);
              out.erase(out.begin() + i);
              changed = true;
              removed = true;
              break;
            }
          }
          ++j;
        }
        if (!removed) ++i;
      }
    }
  } while (changed);
  if (out.size() > size_t(limit))
    return {false, {}, "Exact simplification retained " + std::to_string(out.size()) +
                       " parts for a limit of " + std::to_string(limit) +
                       ". No further supported union preserves occupancy and part settings."};
  return {true, std::move(out), {}};
}
}  // namespace bl::ac123

#ifdef _MSC_VER
#pragma float_control(pop)
#endif
