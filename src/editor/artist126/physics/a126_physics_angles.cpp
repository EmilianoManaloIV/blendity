// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_physics_angles.h"

#include <algorithm>
#include <cmath>

#include "../../../scene/ac123/oriented.h"
#include "../../../scene/ac123/voids.h"

namespace bl::artist126::physics {
namespace {

ac123::FitResult outcome(const ac123::FitInput &input, ac123::Status status) {
  ac123::FitResult result;
  result.token = input.token;
  result.status = status;
  return result;
}

using ShellCorners = std::array<uint32_t, 8>;

bool shell_corners(const ac123::FitInput &input, const ac123::InputShell &shell, ShellCorners &indices) {
  if (!shell.watertight || shell.depth || shell.holes || shell.faces.size() < 6 || shell.faces.size() > 12)
    return false;
  auto next = indices.begin();
  for (auto face : shell.faces) {
    const uint32_t first = input.face_offsets[face], end = input.face_offsets[face + 1];
    if (end - first > 4) return false;
    for (uint32_t corner = first; corner < end; ++corner) {
      const auto index = input.corner_verts[corner];
      if (std::find(indices.begin(), next, index) != next) continue;
      if (next == indices.end()) return false;
      *next++ = index;
    }
  }
  return next == indices.end();
}

using Point = std::array<double, 3>;

Point box_coordinates(Vec3 vertex, const ac123::Part &box) {
  const Point p{double(vertex.x) - box.center.x, double(vertex.y) - box.center.y, double(vertex.z) - box.center.z};
  const Quat q = box.rotation.conjugate();
  const Point u{q.x, q.y, q.z};
  auto cross = [](Point a, Point b) -> Point {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  };
  const Point t = cross(u, p), r = cross(u, t);
  const double scale = 2.0 / (u[0] * u[0] + u[1] * u[1] + u[2] * u[2] + double(q.w) * q.w);
  return {p[0] + scale * (q.w * t[0] + r[0]), p[1] + scale * (q.w * t[1] + r[1]),
          p[2] + scale * (q.w * t[2] + r[2])};
}

struct SideCoverage {
  unsigned corners = 0, diagonal = 0;
  bool complete = false;

  bool add(const std::array<unsigned, 4> &face, unsigned count, unsigned varying) {
    if (complete) return false;
    if (count == 4) {
      if (corners) return false;
      for (unsigned i = 0; i < 4; ++i) {
        if ((face[i] ^ face[(i + 1) % 4]) == varying) return false;
      }
      complete = true;
      return true;
    }

    unsigned mask = 0, edge = 0;
    for (unsigned i = 0; i < 3; ++i) {
      mask |= 1u << face[i];
      const unsigned next = face[(i + 1) % 3];
      if ((face[i] ^ next) == varying) edge = (1u << face[i]) | (1u << next);
    }
    if (corners && (diagonal != edge || (corners & mask) != edge)) return false;
    complete = corners != 0;
    corners |= mask;
    diagonal = edge;
    return true;
  }
};

bool covers_box(const ac123::FitInput &input, const ac123::InputShell &shell,
                const ShellCorners &indices, const std::array<unsigned, 8> &sides) {
  std::array<SideCoverage, 6> coverage{};
  for (auto face : shell.faces) {
    unsigned low = 7, high = 0, count = 0, seen = 0;
    std::array<unsigned, 4> mapped{};
    for (uint32_t corner = input.face_offsets[face]; corner < input.face_offsets[face + 1]; ++corner) {
      auto it = std::find(indices.begin(), indices.end(), input.corner_verts[corner]);
      const unsigned side = sides[size_t(it - indices.begin())];
      if (seen & (1u << side)) return false;
      seen |= 1u << side;
      mapped[count++] = side;
      low &= side;
      high |= side;
    }
    const unsigned varying = low ^ high, fixed = 7 ^ varying;
    if (fixed != 1 && fixed != 2 && fixed != 4) return false;
    const unsigned axis = fixed == 4 ? 2 : fixed - 1;
    if (!coverage[2 * axis + unsigned((fixed & low) != 0)].add(mapped, count, varying)) return false;
  }
  return std::all_of(coverage.begin(), coverage.end(), [](const SideCoverage &side) { return side.complete; });
}

// Map each source corner to the corresponding corner of the final padded box.
// This extends linearly over the paired boundary triangles. The maximum corner
// displacement bounds that boundary homotopy. A point farther than that bound
// from the other solid cannot change its winding during the homotopy.
bool match_shell(const ac123::FitInput &input, const ac123::InputShell &shell, const ShellCorners &indices,
                 const ac123::Part &box, float padding, ac123::FitDistanceBounds &bounds) {
  if (box.shape != ac123::Shape::Box || box.trigger) return false;
  std::array<unsigned, 8> sides{};
  unsigned occupied = 0;
  double missed = 0, excess = 0;
  for (size_t i = 0; i < indices.size(); ++i) {
    const Point point = box_coordinates(input.positions[indices[i]], box);
    unsigned corner = 0;
    double outside2 = 0, displacement2 = 0;
    for (int axis = 0; axis < 3; ++axis) {
      const double half = 0.5 * box.size[axis];
      const double delta = std::abs(point[axis]) - half;
      if (half <= padding || std::abs(delta + padding) > 2 * ac123::kDistanceTolerance) return false;
      corner |= unsigned(point[axis] > 0) << axis;
      const double outside = std::max(0.0, delta);
      outside2 += outside * outside;
      displacement2 += delta * delta;
    }
    if (occupied & (1u << corner)) return false;
    occupied |= 1u << corner;
    sides[i] = corner;
    missed = std::max(missed, std::sqrt(outside2));
    excess = std::max(excess, std::sqrt(displacement2));
  }
  if (!covers_box(input, shell, indices, sides)) return false;

  // Distance to a convex box is convex, so the source vertices also bound
  // missed volume. Allow for double arithmetic when projecting the corners.
  const double roundoff = 64 * std::numeric_limits<double>::epsilon() *
                          (1.0 + box.size.x + box.size.y + box.size.z);
  bounds.missed = std::max(bounds.missed, missed + roundoff);
  bounds.excess = std::max(bounds.excess, excess + roundoff);
  return true;
}

bool rectangular_shell(const ac123::FitInput &input, const ac123::InputShell &shell,
                       uint64_t id, ac123::Part &box) {
  ShellCorners indices;
  if (!shell_corners(input, shell, indices)) return false;
  std::vector<Vec3> points;
  points.reserve(indices.size());
  for (auto index : indices) points.push_back(input.positions[index]);
  ac123::FitDistanceBounds bounds;
  return ac123::fit_oriented(points, ac123::Shape::Box, 0, id, box) &&
         match_shell(input, shell, indices, box, 0, bounds);
}

void apply_padding(ac123::Part &box, float padding) {
  for (int axis = 0; axis < 3; ++axis) {
    const double width = double(box.size[axis]) + 2.0 * padding;
    float stored = float(width);
    if (stored < width) stored = std::nextafter(stored, std::numeric_limits<float>::infinity());
    box.size[axis] = stored;
  }
}

}  // namespace

ac123::FitResult fit_angled_validated(const ac123::FitInput &input, const ac123::InputAnalysis &analysis,
                                     const ac123::Cancellation &cancel) {
  using ac123::Status;
  if (cancel.cancelled()) return outcome(input, Status::Cancelled);
  if (analysis.issue == ac123::InputIssue::Budget) return outcome(input, Status::BudgetExceeded);
  if (!analysis.solid() || !input.selected_faces.empty() || !input.excluded_faces.empty())
    return outcome(input, Status::Unsupported);
  const size_t count = analysis.shells.size();
  if (count > size_t(input.limit) || count > input.byte_limit / sizeof(ac123::Part) ||
      count > input.work_limit / (1024 + input.protected_volumes.size()))
    return outcome(input, Status::BudgetExceeded);

  auto result = outcome(input, Status::Ready);
  auto &set = result.compound;
  set.owner = input.token.owner;
  set.source = input.token.source;
  set.limit = input.limit;
  set.padding = input.padding;
  set.moving = input.moving;
  set.dependencies = input.dependencies;
  set.options = input.options;
  set.parts.reserve(count);
  const ac123::VoidMap protected_space{true, {}, input.protected_volumes};
  for (const auto &shell : analysis.shells) {
    if (cancel.cancelled()) return outcome(input, Status::Cancelled);
    ac123::Part box, world_box;
    if (!rectangular_shell(input, shell, ++set.high_water, box))
      return outcome(input, Status::Unsupported);
    apply_padding(box, input.padding);
    if (!ac123::world_part(input.world, box, world_box))
      return outcome(input, Status::Unsupported);
    if (!ac123::preserves_openings(protected_space, box))
      return outcome(input, Status::Unresolved);
    set.parts.push_back(std::move(box));
  }
  if (cancel.cancelled()) return outcome(input, Status::Cancelled);
  return result;
}

ac123::FitDistanceBounds angled_distance_bounds(const ac123::FitInput &input,
                                                const ac123::InputAnalysis &analysis,
                                                const std::vector<ac123::Part> &parts,
                                                const ac123::Cancellation &cancel) {
  using ac123::Status;
  if (cancel.cancelled()) return {Status::Cancelled};
  const size_t count = parts.size();
  if (!analysis.solid() || count != analysis.shells.size() ||
      !input.selected_faces.empty() || !input.excluded_faces.empty())
    return {Status::Unsupported};
  constexpr uint64_t work_per_match = 256;
  if (count > input.byte_limit || count > input.work_limit / work_per_match / count)
    return {Status::Unsupported};
  std::vector<uint8_t> matched(count);
  ac123::FitDistanceBounds bounds{Status::Ready};
  for (const auto &shell : analysis.shells) {
    ShellCorners indices;
    if (!shell_corners(input, shell, indices)) return {Status::Unsupported};
    size_t index = 0;
    for (; index < count; ++index) {
      if (cancel.cancelled()) return {Status::Cancelled};
      if (!matched[index] && match_shell(input, shell, indices, parts[index], input.padding, bounds)) break;
    }
    if (index == count) return {Status::Unsupported};
    matched[index] = 1;
  }
  return cancel.cancelled() ? ac123::FitDistanceBounds{Status::Cancelled} : bounds;
}

ac123::FitResult fit_angled(const ac123::FitInput &input, const ac123::Cancellation &cancel) {
  const auto status = ac123::validate_input(input, cancel);
  if (status != ac123::Status::Ready) return outcome(input, status);
  return fit_angled_validated(input, ac123::analyze_input(input, cancel), cancel);
}
}  // namespace bl::artist126::physics
