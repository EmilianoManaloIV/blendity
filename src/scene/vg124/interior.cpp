// SPDX-License-Identifier: GPL-2.0-or-later
#include "interior.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace bl::vg124 {
namespace {

constexpr size_t box_limit = 4096;
using Boxes = std::vector<AABB>;

InteriorFit failed(const char *why) {
  return {{}, true, 0, why};
}

bool stopped(const std::atomic<bool> *cancel) {
  return cancel && cancel->load(std::memory_order_relaxed);
}

bool usable(const AABB &b) {
  for (int i = 0; i < 3; ++i)
    if (!(b.min[i] < b.max[i]) || !finite_bits(b.min[i]) || !finite_bits(b.max[i])) return false;
  return true;
}

double volume(const AABB &b) {
  return (double(b.max.x) - b.min.x) * (double(b.max.y) - b.min.y) * (double(b.max.z) - b.min.z);
}

// Peel disjoint slabs off the shrinking remainder. Only the intersection is discarded.
void subtract(AABB b, const AABB &cut, Boxes &out) {
  for (int i = 0; i < 3; ++i) {
    if (cut.max[i] <= b.min[i] || cut.min[i] >= b.max[i]) {
      out.push_back(b);
      return;
    }
  }
  for (int i = 0; i < 3; ++i) {
    if (b.min[i] < cut.min[i]) {
      out.push_back(b);
      out.back().max[i] = b.min[i] = cut.min[i];
    }
    if (b.max[i] > cut.max[i]) {
      out.push_back(b);
      out.back().min[i] = b.max[i] = cut.max[i];
    }
  }
}

struct Plane {
  Vec3 n, origin;
};

// Only accept whole cells on the inside of every convex face. Choose the split
// that most reduces the interval on a straddling plane (ignore extrusion axes).
struct Cells {
  Boxes air, solids, uncertain;
  double omitted = 0;
  size_t work = 8000000;
  const std::atomic<bool> *cancel = nullptr;

  bool visit(const std::vector<Plane> &planes, AABB b, int depth) {
    if (stopped(cancel) || planes.size() > work || air.size() >= box_limit) return false;
    work -= planes.size();
    int axis = -1;
    double best = 0;
    for (const Plane &p : planes) {
      double lo = 0, hi = 0, span[3];
      for (int i = 0; i < 3; ++i) {
        double a = (double(b.min[i]) - p.origin[i]) * p.n[i];
        double c = (double(b.max[i]) - p.origin[i]) * p.n[i];
        lo += std::min(a, c);
        hi += std::max(a, c);
        span[i] = std::abs(a - c);
      }
      if (lo >= 0) return true;
      if (hi <= 0) continue;
      for (int i = 0; i < 3; ++i)
        if (span[i] > best) best = span[i], axis = i;
    }
    if (axis < 0) {
      air.push_back(b);
      return true;
    }
    const float mid = float((double(b.min[axis]) + b.max[axis]) * 0.5);
    if (!depth || mid <= b.min[axis] || mid >= b.max[axis]) {
      omitted += volume(b);
      return true;
    }
    AABB other = b;
    b.max[axis] = other.min[axis] = mid;
    return visit(planes, b, depth - 1) && visit(planes, other, depth - 1);
  }

  bool part(Mesh &mesh, const Mat4 &local, bool room, bool keep) {
    AABB b;
    for (Vec3 &v : mesh.positions) {
      v = local.point(v);
      if (!finite_bits(v.x) || !finite_bits(v.y) || !finite_bits(v.z)) return false;
      b.add(v);
    }
    if (!usable(b)) return false;
    std::vector<Plane> planes;
    bool exact = true;
    const bool mirror = dot(local.column(0), cross(local.column(1), local.column(2))) < 0;
    for (size_t f = 0; f < mesh.face_count(); ++f) {
      const auto j = mesh.face_offsets[f];
      if (mesh.face_offsets[f + 1] - j < 3) return false;
      const Vec3 a = mesh.positions[mesh.corner_verts[j]];
      Vec3 n = cross(mesh.positions[mesh.corner_verts[j + 1]] - a,
                     mesh.positions[mesh.corner_verts[j + 2]] - a);
      if (!(dot(n, n) > 0) || !finite_bits(dot(n, n))) return false;
      if (mirror) n = -n;
      planes.push_back({n, a});
      if ((n.x != 0) + (n.y != 0) + (n.z != 0) != 1) exact = false;
    }
    if (planes.size() < 4) return false;
    if (room) return visit(planes, b, 10);
    // The envelope of a curved obstruction can omit air but never cuts into it
    // with a sensor. Keep shells may contain another room's air.
    if (!exact || keep) uncertain.push_back(b);
    solids.push_back(b);
    return solids.size() <= box_limit;
  }
};

}  // namespace

InteriorFit fit_interior(const Boxes &air, const Boxes &solids, const std::atomic<bool> *cancel) {
  if (stopped(cancel)) return failed("Cancelled");
  if (air.empty() || air.size() > box_limit || solids.size() > box_limit ||
      !std::all_of(air.begin(), air.end(), usable) || !std::all_of(solids.begin(), solids.end(), usable))
    return failed("Missing, excessive or invalid interior bounds");
  InteriorFit result;
  Boxes pending, next;
  size_t work = 8000000;
  for (const auto &box : air) {
    pending.assign(1, box);
    // Remove previous output as well, so overlapping air never counts twice.
    for (const Boxes *cuts : {&solids, static_cast<const Boxes *>(&result.boxes)}) {
      for (const auto &cut : *cuts) {
        if (pending.empty()) break;
        if (stopped(cancel)) return failed("Cancelled");
        if (pending.size() > work) return failed("Interior work limit");
        work -= pending.size();
        next.clear();
        for (const auto &p : pending) subtract(p, cut, next);
        pending.swap(next);
        if (pending.size() > box_limit) return failed("Interior fragment limit");
      }
    }
    if (result.boxes.size() + pending.size() > box_limit) return failed("Interior fragment limit");
    result.boxes.insert(result.boxes.end(), pending.begin(), pending.end());
  }
  if (result.boxes.empty()) return failed("No clear room air");
  return result;
}

InteriorFit fit_room(const std::vector<SourcePiece> &pieces, Id source, const std::atomic<bool> *cancel) {
  using blockout::Shape;
  const auto target = std::find_if(pieces.begin(), pieces.end(), [source](const SourcePiece &p) {
    return p.source == source && p.piece.room;
  });
  if (!source || target == pieces.end() || !target->owner)
    return failed("Missing room source");
  Cells cells;
  cells.cancel = cancel;
  std::set<std::pair<Id, Id>> seen;
  for (const auto &record : pieces) {
    if (stopped(cancel)) return failed("Cancelled");
    if (record.owner != target->owner) continue;
    if (!record.source || !seen.emplace(record.source, record.piece.id).second) return failed("Invalid piece identity");
    const auto &p = record.piece;
    const bool room = &record == &*target;
    if (!room && record.source == source && p.room) return failed("Ambiguous room source");
    const bool keep = !room && p.room && p.keep_walls;
    if (!room && !keep && (p.room || p.op != blockout::Op::Add)) continue;
    if (p.room_stack || p.shape == Shape::Mesh || (!p.room && p.blend != 0))
      return failed("Review modified or blended geometry");
    for (float v : {p.size.x, p.size.y, p.size.z, p.radius, p.height, p.inner_radius, p.angle,
                    p.wall, p.floor, p.ceiling})
      if (!finite_bits(v)) return failed("Invalid piece dimensions");
    for (Vec2 q : p.outline)
      if (!finite_bits(q.x) || !finite_bits(q.y)) return failed("Invalid outline");
    for (Vec3 q : p.points)
      if (!finite_bits(q.x) || !finite_bits(q.y) || !finite_bits(q.z)) return failed("Invalid hull");
    for (float v : p.to_blockout.m)
      if (!finite_bits(v)) return failed("Invalid placement");
    const Mat4 &m = p.to_blockout;
    const float det = dot(m.column(0), cross(m.column(1), m.column(2)));
    if (!finite_bits(det) || det == 0 || m.m[3] || m.m[7] || m.m[11] || m.m[15] != 1)
      return failed("Invalid placement");
    // Ask the kernel for convex parts in piece space. Stairs, arches and
    // convex props have only body parts even when the room flag is supplied.
    blockout::Piece query = p;
    query.room = true;
    if (!keep) {
      query.to_blockout = Mat4::identity();
      query.wall = query.floor = query.ceiling = 0;
    }
    std::vector<Mesh> parts;
    std::vector<bool> air;
    bool bare = false;
    if (!blockout::room_stack_shapes(query, parts, air, bare)) return failed("Invalid Blockout shape");
    if (keep && bare) continue;
    // For aligned Keep boxes only their shell is solid. Preserve the air
    // inside even when the neighbouring room is entirely within this one.
    if (keep && p.shape == Shape::Box && parts.size() == 2 &&
        !m.m[1] && !m.m[2] && !m.m[4] && !m.m[6] && !m.m[8] && !m.m[9]) {
      AABB shell, inside;
      for (size_t i = 0; i < parts.size(); ++i)
        for (Vec3 v : parts[i].positions) (air[i] ? inside : shell).add(m.point(v));
      if (!usable(shell) || !usable(inside)) return failed("Invalid Keep shell");
      subtract(shell, inside, cells.solids);
      if (cells.solids.size() > box_limit) return failed("Interior fragment limit");
      continue;
    }
    const bool has_air = std::find(air.begin(), air.end(), true) != air.end();
    if (room && !has_air) return failed("Unsupported room shape");
    for (size_t i = 0; i < parts.size(); ++i) {
      if (has_air && air[i] == keep) continue;
      if (!cells.part(parts[i], p.to_blockout, room, keep))
        return failed(stopped(cancel) ? "Cancelled" : "Invalid geometry or interior subdivision limit");
    }
  }
  auto result = fit_interior(cells.air, cells.solids, cancel);
  if (result.boxes.empty()) return result;
  AABB bounds;
  for (const auto &box : cells.air) bounds.add(box);
  for (const auto &box : cells.uncertain) {
    const AABB overlap{vmax(bounds.min, box.min), vmin(bounds.max, box.max)};
    if (usable(overlap)) cells.omitted += volume(overlap);
  }
  if (cells.omitted > 0) {
    result.omitted_m3 = cells.omitted;
    result.review = true;
    result.diagnostic = "Review air omitted near complex boundaries";
  }
  return result;
}

}  // namespace bl::vg124
