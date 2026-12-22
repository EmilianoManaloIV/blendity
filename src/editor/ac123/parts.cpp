// SPDX-License-Identifier: GPL-2.0-or-later
#include "parts.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <unordered_map>

namespace bl::ac123 {
namespace {
auto find_part(std::vector<Part> &parts, uint64_t id) {
  return std::find_if(parts.begin(), parts.end(), [id](const Part &p) { return p.id == id; });
}

bool finite_vector(Vec3 v) {
  return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z);
}

float snapped(float v, float step) {
  return step == 0 ? v : float(std::round(double(v) / step) * step);
}

Vec3 snapped(Vec3 v, float step) {
  return {snapped(v.x, step), snapped(v.y, step), snapped(v.z, step)};
}

bool resize_part(Part &p, Vec3 v) {
  switch (p.shape) {
    case Shape::Box:
      if (v == p.size) return false;
      p.size = v;
      return true;
    case Shape::Sphere:
      if (v.x == p.radius) return false;
      p.radius = v.x;
      return true;
    case Shape::Capsule:
      if (v.x == p.radius && v.y == p.height) return false;
      p.radius = v.x;
      p.height = v.y;
      return true;
    case Shape::Hull:
      if (v.x <= 0 || v.y <= 0 || v.z <= 0 || v == Vec3(1)) return false;
      for (Vec3 &vertex : p.hull.vertices) vertex = vertex * v;
      return true;
  }
  return false;
}

bool append_part(PartState &s, Part added) {
  auto &set = s.compound;
  if (int(set.parts.size()) >= set.limit) return false;
  auto id = allocate_id(set.high_water);
  if (!id) return false;
  added.id = *id;
  added.manual = true;
  set.parts.push_back(added);
  s.selected = *id;
  return true;
}

bool merge_boxes(PartState &s, Part &p, uint64_t other, int axis, Vec3 direction) {
  auto &set = s.compound;
  auto q = find_part(set.parts, other);
  if (q == set.parts.end() || q->locked || q->id == p.id ||
      p.shape != Shape::Box || q->shape != Shape::Box ||
      p.material != q->material || p.trigger != q->trigger ||
      p.layer != q->layer || p.mask != q->mask) return false;
  const Quat a = p.rotation, b = q->rotation;
  if (a.x != b.x || a.y != b.y || a.z != b.z || a.w != b.w) return false;
  for (int i = 0; i < 3; ++i)
    if (i != axis && p.size[i] != q->size[i]) return false;
  const Vec3 delta = q->center - p.center;
  if (dot(delta, direction) < 0) direction = -direction;
  const float total = p.size[axis] + q->size[axis];
  const Vec3 error = delta - direction * (total * .5f);
  if (!finite_vector(error) || length(error) > kDistanceTolerance) return false;
  // At large coordinates even an exact shared face can have an unrepresentable
  // midpoint. Compare the two outer endpoints relative to their old centers.
  const Vec3 center = p.center + direction * (.5f * q->size[axis]);
  double left_error = 0, right_error = 0;
  for (int i = 0; i < 3; ++i) {
    const double left = double(center[i]) - p.center[i] -
                        direction[i] * .5 * (double(total) - p.size[axis]);
    const double right = double(center[i]) - q->center[i] +
                         direction[i] * .5 * (double(total) - q->size[axis]);
    left_error += left * left;
    right_error += right * right;
  }
  if (std::max(left_error, right_error) > kDistanceTolerance * kDistanceTolerance) return false;
  const auto id = allocate_id(set.high_water);
  if (!id) return false;
  s.selected = p.id = *id;
  p.center = center;
  p.size[axis] = total;
  set.parts.erase(q);
  return true;
}

bool edit_selected(PartState &s, const PartEdit &e, Vec3 v) {
  auto &parts = s.compound.parts;
  auto it = find_part(parts, s.selected);
  if (it == parts.end()) return false;
  Part &p = *it;
  if (e.action == PartAction::Unlock || e.action == PartAction::Lock) {
    if (p.locked == (e.action == PartAction::Lock)) return false;
    p.locked = !p.locked;
    return true;
  }
  if (p.locked) return false;
  p.manual = true;
  Vec3 unit;
  unit[e.axis] = 1;
  const Vec3 direction = normalize(p.rotation).rotate(unit);
  switch (e.action) {
    case PartAction::Move:
      if (p.center + v == p.center) return false;
      p.center += v;
      return true;
    case PartAction::Rotate: {
      const float angle = snapped(e.radians, e.snap);
      if (!finite_bits(angle) || std::abs(std::remainder(angle, 6.283185307179586f)) <= kAngleTolerance)
        return false;
      p.rotation = normalize(Quat::axis_angle(unit, angle) * p.rotation);
      return true;
    }
    case PartAction::Resize: return resize_part(p, v);
    case PartAction::Delete:
      parts.erase(it);
      s.selected = 0;
      return true;
    case PartAction::Split: {
      if (p.shape != Shape::Box) return false;
      p.size[e.axis] *= .5f;
      const Vec3 offset = direction * (.5f * p.size[e.axis]);
      Part second = p;
      p.center -= offset;
      second.center += offset;
      // Float rounding at a distant origin can separate or collapse the two halves.
      if (second.center == p.center ||
          length((second.center - p.center) - offset * 2) > kDistanceTolerance) return false;
      // Neither half represents the original part. Reserve both IDs before publishing either.
      if (int(parts.size()) >= s.compound.limit) return false;
      auto floor = s.compound.high_water;
      const auto low = allocate_id(floor);
      const auto high = allocate_id(floor);
      if (!low || !high) return false;
      p.id = *low;
      second.id = *high;
      if (std::tie(second.center.x, second.center.y, second.center.z) <
          std::tie(p.center.x, p.center.y, p.center.z)) std::swap(p.id, second.id);
      s.compound.high_water = floor;
      s.selected = second.id;
      parts.push_back(second);
      return true;
    }
    case PartAction::Merge: return merge_boxes(s, p, e.other, e.axis, direction);
    default: return false;
  }
}

bool edit_state(PartState &s, const PartEdit &e, const std::vector<uint64_t> &faces) {
  if (e.axis < 0 || e.axis > 2 || !finite_bits(e.snap) || e.snap < 0) return false;
  const Vec3 v = snapped(e.value, e.snap);
  if (!finite_vector(v)) return false;
  if (e.action == PartAction::Add) {
    Part p = e.added;
    p.center = snapped(p.center, e.snap);
    return append_part(s, p);
  }
  if (e.action == PartAction::ToggleFace) {
    if (!e.other || std::count(faces.begin(), faces.end(), e.other) != 1) return false;
    auto &ids = s.excluded_faces;
    auto it = std::find(ids.begin(), ids.end(), e.other);
    if (it != ids.end()) ids.erase(std::remove(it, ids.end(), e.other), ids.end());
    else if (ids.size() < 65536) ids.push_back(e.other);
    else return false;
    return true;
  }
  if (e.action != PartAction::Protect) return edit_selected(s, e, v);
  if (s.protected_volumes.size() >= 64) return false;  // cc2 exclusion limit.
  const Vec3 end = snapped(e.corner, e.snap);
  Part box;
  box.center = (v + end) * .5f;
  double corner_error = 0;
  for (int i = 0; i < 3; ++i) {
    box.size[i] = std::abs(end[i] - v[i]);
    const double half = .5 * box.size[i];
    const double low = double(box.center[i]) - half - std::min(v[i], end[i]);
    const double high = double(box.center[i]) + half - std::max(v[i], end[i]);
    corner_error += std::max(low * low, high * high);
  }
  if (corner_error > kDistanceTolerance * kDistanceTolerance) return false;
  uint64_t floor = s.compound.high_water;
  for (const Part &p : s.protected_volumes) floor = std::max(floor, p.id);
  auto id = allocate_id(floor);
  if (!id) return false;
  box.id = *id;
  box.manual = true;
  if (!valid_part(box)) return false;
  s.compound.high_water = floor;
  s.protected_volumes.push_back(box);
  return true;
}

}  // namespace

PartTools::PartTools(const FitInput &input) : token_(input.token), faces_(input.face_ids) {
  if (!token_.owner || !token_.scene || !token_.request || !token_.incarnation || !token_.source) return;
  if (input.limit < 1 || input.limit > kMaxParts || !finite_bits(input.padding) ||
      input.padding < 0 || input.padding > 1) return;
  auto &set = start_.compound;
  if (input.previous) {
    set = *input.previous;
    if (set.owner != token_.owner || set.source != token_.source || !valid_compound(set) ||
        set.limit != input.limit || set.padding != input.padding || set.moving != input.moving ||
        set.dependencies != input.dependencies || set.options != input.options) return;
  } else {
    set.owner = token_.owner;
    set.source = token_.source;
    set.limit = input.limit;
    set.padding = input.padding;
    set.moving = input.moving;
    set.options = input.options;
    set.dependencies = input.dependencies;
  }
  start_.protected_volumes = input.protected_volumes;
  start_.excluded_faces = input.excluded_faces;
  limit_ = input.limit;
  allocation_floor_ = std::max(set.high_water, input.allocation_floor);
  for (const Part &p : start_.protected_volumes) {
    if (!valid_part(p)) return;
    allocation_floor_ = std::max(allocation_floor_, p.id);
  }
  active_ = true;
}

bool PartTools::select(uint64_t id) {
  ready_ = false;
  auto &parts = start_.compound.parts;
  if (!active_ || find_part(parts, id) == parts.end()) {
    start_.selected = 0;
    return false;
  }
  start_.selected = id;
  return true;
}

bool PartTools::preview(const PartEdit &edit) {
  ready_ = false;
  if (!active_) return false;
  next_ = start_;
  next_.compound.high_water = allocation_floor_;
  if (!edit_state(next_, edit, faces_)) return false;
  ready_ = next_.compound.parts.empty() ||
           (next_.compound.parts.size() <= size_t(limit_) && valid_compound(next_.compound));
  return ready_;
}

void PartTools::cancel() {
  ready_ = active_ = false;
}

bool PartTools::commit(const RequestToken &current, const std::function<bool(const PartState &)> &install) {
  const bool apply = ready_ && current == token_ && install;
  cancel();
  return apply && install(next_);
}

namespace {
bool draw_face(const FitInput &input, size_t f, uint64_t id, const ConstraintLine &line) {
  if (!id || input.face_offsets.size() != input.face_ids.size() + 1) return false;
  const size_t start = input.face_offsets[f], end = input.face_offsets[f + 1];
  if (end <= start || end - start < 3 || end > input.corner_verts.size()) return false;
  for (size_t i = start; i < end; ++i) {
    const auto index = input.corner_verts[i];
    if (index >= input.positions.size() || !finite_vector(input.positions[index])) return false;
  }
  Vec3 previous = input.positions[input.corner_verts[end - 1]];
  for (size_t i = start; i < end; ++i) {
    const Vec3 point = input.positions[input.corner_verts[i]];
    line(ConstraintKind::ExcludedFace, id, previous, point);
    previous = point;
  }
  return true;
}
}  // namespace

bool draw_part_constraints(const FitInput &input, const PartState &state, const ConstraintLine &line) {
  if (!line || input.token.owner != state.compound.owner || input.token.source != state.compound.source)
    return false;
  bool complete = true;
  for (const Part &p : state.protected_volumes) {
    if (p.shape != Shape::Box || !valid_part(p)) {
      complete = false;
      continue;
    }
    Vec3 corners[8];
    for (int i = 0; i < 8; ++i) {
      const Vec3 sign{i & 1 ? .5f : -.5f, i & 2 ? .5f : -.5f, i & 4 ? .5f : -.5f};
      corners[i] = p.center + normalize(p.rotation).rotate(sign * p.size);
      for (int bit : {1, 2, 4})
        if (i & bit) line(ConstraintKind::ProtectedBox, p.id, corners[i ^ bit], corners[i]);
    }
  }
  if (state.excluded_faces.empty()) return complete;
  // Index only requested IDs. Ambiguous provenance cannot identify a unique outline.
  const size_t missing = input.face_ids.size();
  std::unordered_map<uint64_t, size_t> indices;
  for (uint64_t id : state.excluded_faces) indices.emplace(id, missing);
  for (size_t i = 0; i < missing; ++i) {
    auto it = indices.find(input.face_ids[i]);
    if (it != indices.end()) it->second = it->second == missing ? i : missing + 1;
  }
  for (uint64_t id : state.excluded_faces) {
    const size_t f = indices.at(id);
    if (f >= missing || !draw_face(input, f, id, line)) complete = false;
  }
  return complete;
}
}  // namespace bl::ac123
