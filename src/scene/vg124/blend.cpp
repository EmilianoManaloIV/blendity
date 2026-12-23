// SPDX-License-Identifier: GPL-2.0-or-later
#include "blend.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <cstring>
#include <type_traits>

namespace bl::vg124 {
namespace {

// Clang with finite-math-only can fold even an inlined exponent test to true.
// Keep the integer observation separate from floating-point assumptions.
template<class T> bool finite_input(T value) {
#if defined(__clang__) && defined(__FAST_MATH__)
  using Bits = std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>;
  Bits bits;
  std::memcpy(&bits, &value, sizeof(bits));
  const volatile Bits observed = bits;
  constexpr Bits exponent = sizeof(T) == 4 ? 0x7f800000u : 0x7ff0000000000000ull;
  return (observed & exponent) != exponent;
#else
  return finite_bits(value);
#endif
}

bool valid_box(const BlendBox &box) {
  for (int i = 0; i < 3; ++i)
    if (!finite_input(box.min[i]) || !finite_input(box.max[i]) || box.min[i] >= box.max[i])
      return false;
  return true;
}

struct Rect {
  double left, right, bottom, top;
};

Rect project_box(const BlendBox &b, int u, int v) {
  return {b.min[u], b.max[u], b.min[v], b.max[v]};
}

// Split around the covered rectangle, retaining the closure of each exposed strip.
void subtract_rect(Rect r, Rect cover, std::vector<Rect> &out) {
  double l = std::max(r.left, cover.left), h = std::min(r.right, cover.right);
  double b = std::max(r.bottom, cover.bottom), t = std::min(r.top, cover.top);
  if (l >= h || b >= t) {
    out.push_back(r);
    return;
  }
  if (r.left < l) out.push_back({r.left, l, r.bottom, r.top});
  if (h < r.right) out.push_back({h, r.right, r.bottom, r.top});
  if (r.bottom < b) out.push_back({l, h, r.bottom, b});
  if (t < r.top) out.push_back({l, h, t, r.top});
}

double square(double x) { return x * x; }

double distance_squared(Rect r, double x, double y, double normal) {
  return square(normal) + square(x - std::clamp(x, r.left, r.right)) +
         square(y - std::clamp(y, r.bottom, r.top));
}

void check_face(Vec3 p, const BlendBox &box, int axis, bool upper,
                const std::vector<BlendBox> &boxes, double &best) {
  const int u = (axis + 1) % 3, v = (axis + 2) % 3;
  const double plane = upper ? box.max[axis] : box.min[axis];
  const double normal = plane - p[axis];
  Rect face = project_box(box, u, v);
  if (distance_squared(face, p[u], p[v], normal) >= best) return;

  std::vector<Rect> pieces{face}, next;
  for (const auto &other : boxes) {
    // The neighbour must occupy the outward side, even for exactly touching boxes.
    if (upper ? !(other.min[axis] <= plane && plane < other.max[axis])
              : !(other.min[axis] < plane && plane <= other.max[axis]))
      continue;
    if (!valid_box(other)) continue;
    next.clear();
    for (Rect piece : pieces)
      subtract_rect(piece, project_box(other, u, v), next);
    pieces.swap(next);
    if (pieces.empty()) return;
  }
  for (Rect piece : pieces)
    best = std::min(best, distance_squared(piece, p[u], p[v], normal));
}

using blockout::detail::V3;
using Polygon = std::vector<V3>;

double signed_distance(const BlendFace &face, V3 p) {
  V3 delta = p - face.corners.front();
  double d = dot(delta, face.normal);
  // Avoid splitting one planar face into slivers from dot-product roundoff.
  return std::abs(d) <= 32 * std::numeric_limits<double>::epsilon() * length(delta) ? 0 : d;
}

void split_polygon(const Polygon &poly, const BlendFace &plane, Polygon &in, Polygon &out) {
  V3 a = poly.back();
  double da = signed_distance(plane, a);
  for (V3 b : poly) {
    double db = signed_distance(plane, b);
    if ((da > 0 && db < 0) || (da < 0 && db > 0)) {
      V3 intersection = a + (b - a) * (da / (da - db));
      in.push_back(intersection);
      out.push_back(intersection);
    }
    if (db <= 0) in.push_back(b);
    if (db >= 0) out.push_back(b);
    a = b;
    da = db;
  }
}

// A point lies outside the covering solid as soon as it fails one half-space.
// Only the still-inside portion needs testing against the remaining planes.
void subtract_solid(Polygon poly, V3 normal, const BlendSolid &cover, std::vector<Polygon> &out) {
  // Reject separated faces before splitting. A remote room must not fragment this wall.
  for (const auto &plane : cover.faces) {
    if (std::all_of(poly.begin(), poly.end(), [&](V3 v) { return signed_distance(plane, v) > 0; })) {
      out.push_back(std::move(poly));
      return;
    }
  }
  for (const auto &plane : cover.faces) {
    bool positive = false, negative = false;
    for (V3 v : poly) {
      double d = signed_distance(plane, v);
      positive |= d > 0;
      negative |= d < 0;
    }
    if (!negative && (positive || dot(normal, plane.normal) >= 0)) {
      // Same-facing coplanar skins stay exposed. Opposite normals hide a seam.
      out.push_back(std::move(poly));
      return;
    }
    if (!positive) continue;
    Polygon inside, outside;
    split_polygon(poly, plane, inside, outside);
    if (outside.size() >= 3) out.push_back(std::move(outside));
    if (inside.size() < 3) return;
    poly = std::move(inside);
  }
}

double polygon_distance(const Polygon &poly, V3 normal, V3 p) {
  bool positive = false, negative = false;
  double closest = std::numeric_limits<double>::max();
  V3 a = poly.back();
  for (V3 b : poly) {
    V3 edge = b - a;
    double denominator = dot(edge, edge);
    if (denominator > 0) {
      double side = dot(cross(edge, p - a), normal);
      positive |= side > 0;
      negative |= side < 0;
      double t = std::clamp(dot(p - a, edge) / denominator, 0.0, 1.0);
      closest = std::min(closest, length((p - a) - edge * t));
    }
    a = b;
  }
  return positive && negative ? closest : std::abs(dot(p - poly.front(), normal));
}

double exposed_distance(const BlendFace &face, const BlendSolid *owner,
                        const std::vector<const BlendSolid *> &solids, V3 p, double best) {
  if (polygon_distance(face.corners, face.normal, p) >= best) return best;
  std::vector<Polygon> pieces{face.corners}, next;
  for (const auto *other : solids) {
    if (other == owner) continue;
    next.clear();
    for (auto &piece : pieces)
      subtract_solid(std::move(piece), face.normal, *other, next);
    pieces.swap(next);
    if (pieces.empty()) return best;
  }
  for (const auto &piece : pieces)
    best = std::min(best, polygon_distance(piece, face.normal, p));
  return best;
}

bool usable_solid(const BlendSolid *solid) {
  if (!solid || solid->faces.size() < 4) return false;
  for (const auto &face : solid->faces) {
    if (face.corners.size() < 3 || !finite_input(face.normal.x) || !finite_input(face.normal.y) ||
        !finite_input(face.normal.z) || std::abs(length(face.normal) - 1) >= 1e-6) return false;
    for (V3 v : face.corners)
      if (!finite_input(v.x) || !finite_input(v.y) || !finite_input(v.z)) return false;
  }
  return true;
}

double eased(double x, BlendEase ease) {
  x = std::clamp(x, 0.0, 1.0);
  return ease == BlendEase::Smooth ? x * x * (3 - 2 * x) : x;
}

bool usable(const Group &g, double depth) {
  return g.enabled && g.id && finite_input(depth) && depth >= 0 &&
         finite_input(g.weight) && finite_input(g.blend_distance) && g.blend_distance >= 0;
}

double advance(double progress, double dt, double duration, bool entering) {
  if (duration == 0) return entering ? 1 : 0;
  double result = progress + (entering ? dt : -dt) / duration;
  if (!entering && result <= 1e-12) return 0;
  return entering && result >= 1 - 1e-12 ? 1 : result;
}

bool enter_layer(BlendState &state, const BlendInput &input, double dt) {
  const Group &g = *input.group;
  if (!usable(g, input.depth) || !finite_input(input.value)) return false;
  double enter = input.enter_seconds == -1 ? g.transition_seconds : input.enter_seconds;
  double exit = input.exit_seconds == -1 ? g.transition_seconds : input.exit_seconds;
  if (!finite_input(enter) || !finite_input(exit) || enter < 0 || exit < 0) return false;
  auto &layer = state.layers[g.id];
  layer.priority = g.priority;
  layer.value = input.value;
  layer.ease = input.ease;
  layer.spatial = input.hard_cut ? std::clamp<double>(g.weight, 0, 1)
                                 : blend_weight(g, input.depth, input.ease);
  layer.exit_seconds = input.hard_cut ? 0 : exit;
  layer.progress = advance(layer.progress, dt, input.hard_cut ? 0 : enter, true);
  return true;
}

} // namespace

double solid_union_depth(Vec3 point, const std::vector<const BlendSolid *> &solids) {
  V3 p{point.x, point.y, point.z};
  if (!finite_input(point.x) || !finite_input(point.y) || !finite_input(point.z)) return -1;
  std::vector<const BlendSolid *> valid;
  bool inside = false;
  for (const auto *solid : solids) {
    if (!usable_solid(solid)) continue;
    valid.push_back(solid);
    inside |= std::all_of(solid->faces.begin(), solid->faces.end(),
                          [&](const BlendFace &f) { return signed_distance(f, p) <= 0; });
  }
  if (!inside) return -1;
  double best = std::numeric_limits<double>::max();
  for (const auto *solid : valid)
    for (const auto &face : solid->faces)
      best = exposed_distance(face, solid, valid, p, best);
  return best < std::numeric_limits<double>::max() ? best : -1;
}

double union_depth(Vec3 point, const std::vector<BlendBox> &boxes) {
  for (int i = 0; i < 3; ++i)
    if (!finite_input(point[i])) return -1;
  bool inside = false;
  for (const auto &box : boxes) {
    if (!valid_box(box)) continue;
    bool contains = true;
    for (int i = 0; i < 3; ++i)
      contains &= point[i] >= box.min[i] && point[i] <= box.max[i];
    if (contains) {
      inside = true;
      break;
    }
  }
  if (!inside) return -1;

  double best = std::numeric_limits<double>::max();
  for (const auto &box : boxes) {
    if (!valid_box(box)) continue;
    for (int axis = 0; axis < 3; ++axis) {
      check_face(point, box, axis, false, boxes, best);
      check_face(point, box, axis, true, boxes, best);
    }
  }
  return std::sqrt(best);
}

double blend_weight(const Group &group, double depth, BlendEase ease) {
  if (!usable(group, depth)) return 0;
  double spatial = group.blend_distance > 0 ? depth / group.blend_distance : 1;
  return std::clamp<double>(group.weight, 0, 1) * eased(spatial, ease);
}

double blend_channel(BlendState &state, double baseline, const std::vector<BlendInput> &inputs,
                     double dt) {
  if (!finite_input(dt) || dt < 0) dt = 0;
  std::map<GroupId, const BlendInput *> active;
  for (const auto &input : inputs) {
    if (!input.group) continue;
    auto result = active.emplace(input.group->id, &input);
    if (!result.second) result.first->second = nullptr;
  }
  for (auto &entry : active)
    if (entry.second && !enter_layer(state, *entry.second, dt)) entry.second = nullptr;

  using Entry = std::pair<const GroupId, BlendState::Layer>;
  std::vector<const Entry *> order;
  for (auto it = state.layers.begin(); it != state.layers.end();) {
    auto &layer = it->second;
    auto found = active.find(it->first);
    if (found == active.end() || !found->second) {
      layer.progress = advance(layer.progress, dt, layer.exit_seconds, false);
      if (layer.progress == 0) {
        it = state.layers.erase(it);
        continue;
      }
    }
    order.push_back(&*it++);
  }
  std::sort(order.begin(), order.end(), [](const Entry *a, const Entry *b) {
    if (a->second.priority != b->second.priority)
      return a->second.priority < b->second.priority;
    return a->first > b->first;
  });
  double value = baseline;
  for (const auto *entry : order) {
    const auto &layer = entry->second;
    double alpha = layer.spatial * eased(layer.progress, layer.ease);
    value = value * (1 - alpha) + layer.value * alpha;
  }
  return value;
}

} // namespace bl::vg124
