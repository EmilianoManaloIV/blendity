// SPDX-License-Identifier: GPL-2.0-or-later
#include "portals.h"
#include "sources.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace bl::vg124 {
namespace {

PortalPlan portal_error(const char *message) {
  return {{}, {}, message};
}

bool portal_box_valid(const AABB &box) {
  for (int i = 0; i < 3; ++i)
    if (!finite_bits(box.min[i]) || !finite_bits(box.max[i]) || box.min[i] >= box.max[i]) return false;
  return true;
}

// Across the separating axis the cut must reach both air faces. On the other
// axes the three boxes must share a positive cross section, even for stairs.
bool portal_crosses(const AABB &a, const AABB &b, const AABB &cut, bool vertical) {
  constexpr float sill = 0.001f;
  if (!vertical && (std::abs(a.min.y - b.min.y) > sill || cut.min.y > std::min(a.min.y, b.min.y) + sill))
    return false;
  for (int axis = 0; axis < 3; ++axis) {
    if ((axis == 1) != vertical) continue;
    const float near_face = std::min(a.max[axis], b.max[axis]);
    const float far_face = std::max(a.min[axis], b.min[axis]);
    if (near_face > far_face || cut.min[axis] > near_face || cut.max[axis] < far_face) continue;
    // A cut ending on a shared face from one side alone is a recess.
    if (near_face == far_face && (cut.min[axis] == near_face || cut.max[axis] == far_face)) continue;
    auto overlaps = [&](int i) {
      return std::max({a.min[i], b.min[i], cut.min[i]}) < std::min({a.max[i], b.max[i], cut.max[i]});
    };
    if (overlaps((axis + 1) % 3) && overlaps((axis + 2) % 3)) return true;
  }
  return false;
}

}  // namespace

PortalPlan group_rooms(const std::vector<PortalRoom> &rooms, const std::vector<RoomPortal> &openings,
                       PortalMode mode, const PortalEdits &edits, const std::atomic<bool> *cancel) {
  auto cancelled = [&] { return cancel && cancel->load(std::memory_order_relaxed); };
  if (mode != PortalMode::Room && mode != PortalMode::Suite && mode != PortalMode::Floor && mode != PortalMode::Building)
    return portal_error("Unknown grouping mode");
  std::map<Id, const PortalRoom *> index;
  std::map<Id, std::vector<Id>> graph;
  for (const auto &room : rooms) {
    if (cancelled()) return portal_error("Cancelled");
    if (!room.id || !portal_box_valid(room.air) || !index.emplace(room.id, &room).second)
      return portal_error("Invalid or duplicate room");
    if (!room.exterior) graph.emplace(room.id, std::vector<Id>{});
  }
  for (Id id : edits.exclude) {
    if (cancelled()) return portal_error("Cancelled");
    if (!graph.erase(id)) return portal_error("Invalid room exclusion");
  }
  std::set<Id> split;
  for (Id id : edits.split) {
    if (cancelled()) return portal_error("Cancelled");
    if (!graph.count(id)) return portal_error("Invalid room split");
    split.insert(id);
  }
  auto connect = [&](Id a, Id b) {
    graph.at(a).push_back(b);
    graph.at(b).push_back(a);
  };
  std::set<std::pair<Id, Id>> edges;
  for (const auto &link : openings) {
    if (cancelled()) return portal_error("Cancelled");
    const Id a = link.a, b = link.b;
    if (a == b || !index.count(a) || !index.count(b)) return portal_error("Invalid opening endpoints");
    if (link.blocked || link.kind == PortalKind::Window || link.kind == PortalKind::Closed ||
        !graph.count(a) || !graph.count(b)) continue;
    const bool vertical = link.kind == PortalKind::Vertical;
    if ((!vertical && link.kind != PortalKind::Door && link.kind != PortalKind::Hall) ||
        !portal_box_valid(link.clearance)) return portal_error("Invalid opening");
    if (!portal_crosses(index.at(a)->air, index.at(b)->air, link.clearance, vertical)) continue;
    if (edges.insert(std::minmax(a, b)).second && mode == PortalMode::Suite && !split.count(a) && !split.count(b))
      connect(a, b);
  }

  // A single anchor per key keeps even building-wide grouping linear in links.
  if (mode == PortalMode::Floor || mode == PortalMode::Building) {
    std::map<std::pair<Id, Id>, Id> anchors;
    for (const auto &[id, neighbors] : graph) {
      if (cancelled()) return portal_error("Cancelled");
      const auto &room = *index.at(id);
      if (split.count(id) || !room.building || (mode == PortalMode::Floor && !room.floor)) continue;
      Id &anchor = anchors[{room.building, mode == PortalMode::Floor ? room.floor : 0}];
      if (anchor) connect(anchor, id);
      else anchor = id;
    }
  }
  for (const auto &[a, b] : edits.include) {
    if (cancelled()) return portal_error("Cancelled");
    if (a == b || !graph.count(a) || !graph.count(b)) return portal_error("Invalid manual room link");
    connect(a, b);
  }

  PortalPlan result;
  result.edges.assign(edges.begin(), edges.end());
  std::set<Id> seen;
  for (const auto &[id, neighbors] : graph) {
    if (cancelled()) return portal_error("Cancelled");
    if (!seen.insert(id).second) continue;
    auto &group = result.groups.emplace_back();
    group.push_back(id);
    for (std::size_t i = 0; i < group.size(); ++i) {
      if (cancelled()) return portal_error("Cancelled");
      for (Id next : graph.at(group[i]))
        if (seen.insert(next).second) group.push_back(next);
    }
    std::sort(group.begin(), group.end());
  }
  if (cancelled()) return portal_error("Cancelled");
  return result;
}


// Only axis-aligned boxes give exact air and cut bounds. A rotated enclosing
// box could reach across a partition even when the opening itself does not.
static bool portal_bounds(const blockout::Piece &piece, AABB &bounds) {
  if (piece.shape != blockout::Shape::Box || piece.blend != 0 || piece.room_stack) return false;
  Mat4 m = piece.to_blockout;
  for (float v : m.m) if (!finite_bits(v)) return false;
  if (m.m[3] || m.m[7] || m.m[11] || m.m[15] != 1) return false;
  int axes = 0;
  for (int col = 0; col < 3; ++col) {
    if (!finite_bits(piece.size[col]) || piece.size[col] <= 0) return false;
    int axis = 0;
    for (int row = 1; row < 3; ++row)
      if (std::abs(m.at(row, col)) > std::abs(m.at(axis, col))) axis = row;
    const float scale = std::abs(m.at(axis, col));
    if (scale == 0 || (axes & (1 << axis))) return false;
    // Quaternion quarter turns leave small off-axis terms. Snap only
    // roundoff, with a second bound on displacement in Blockout space.
    for (int row = 0; row < 3; ++row) {
      if (row == axis) continue;
      const float drift = std::abs(m.at(row, col));
      if (drift > scale * 1e-6f || drift * piece.size[col] > 1e-5f) return false;
      m.at(row, col) = 0;
    }
    axes |= 1 << axis;
  }
  const Vec3 half = piece.size * 0.5f;
  bounds = AABB{-half, half}.transformed(m);
  return portal_box_valid(bounds);
}

static bool portal_touches(const AABB &a, const AABB &b) {
  for (int i = 0; i < 3; ++i)
    if (a.max[i] < b.min[i] || b.max[i] < a.min[i]) return false;
  return true;
}

PortalPlan group_source_rooms(const SourceSnapshot &snapshot, PortalMode mode, const PortalEdits &edits,
                              const std::atomic<bool> *cancel) {
  if (!snapshot) return portal_error("Invalid room snapshot");
  std::vector<PortalRoom> rooms;
  std::vector<RoomPortal> openings;
  std::map<float, Id> levels;
  std::set<Id> seen;
  struct Cut { Id owner; AABB bounds; PortalKind kind; };
  std::vector<Cut> cuts;
  std::map<Id, std::vector<AABB>> blockers;
  for (const auto &s : snapshot.pieces) {
    if (cancel && cancel->load()) return portal_error("Cancelled");
    if (!s.owner || !s.source || !seen.insert(s.source).second) return portal_error("Invalid piece ID");
    const auto &p = s.piece;
    if (!p.room && p.op == blockout::Op::Subtract && s.opening == 2) continue;
    AABB bounds;
    if (!portal_bounds(p, bounds)) return portal_error("Room grouping needs axis-aligned boxes");
    if (p.room) {
      const Id floor = levels.emplace(bounds.min.y, s.source).first->second;
      rooms.push_back({s.source, floor, s.owner, bounds});
    } else if (p.op == blockout::Op::Subtract) {
      if (s.opening == 0) cuts.push_back({s.owner, bounds, PortalKind::Hall});
      else if (s.opening == 1 && (s.style == 0 || (s.style >= 1 && s.style <= 3 && s.door_open == 1)))
        cuts.push_back({s.owner, bounds, PortalKind::Door});
    } else if (p.op == blockout::Op::Add) {
      blockers[s.owner].push_back(bounds);
    } else return portal_error("Review intersected rooms");
  }

  for (const auto &cut : cuts) {
    RoomPortal link{0, 0, cut.bounds, cut.kind};
    for (const auto &room : rooms) {
      if (cancel && cancel->load()) return portal_error("Cancelled");
      if (room.building != cut.owner || !portal_touches(room.air, cut.bounds)) continue;
      if (!link.a) link.a = room.id;
      else if (!link.b) link.b = room.id;
      else return portal_error("Opening touches more than two rooms");
    }
    if (!link.b) continue;
    for (const auto &solid : blockers[cut.owner]) {
      if (cancel && cancel->load()) return portal_error("Cancelled");
      const AABB overlap{vmax(solid.min, cut.bounds.min), vmin(solid.max, cut.bounds.max)};
      if (portal_box_valid(overlap)) {
        link.blocked = true;
        break;
      }
    }
    openings.push_back(link);
  }
  return group_rooms(rooms, openings, mode, edits, cancel);
}

}  // namespace bl::vg124
