// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"
#include <atomic>
#include <utility>

namespace bl::vg124 {

struct SourceSnapshot;
enum class PortalMode { Room, Suite, Floor, Building };
enum class PortalKind { Door, Hall, Vertical, Window, Closed };

struct PortalRoom {
  Id id = 0, floor = 0, building = 0;
  AABB air;
  bool exterior = false;
};

struct RoomPortal {
  Id a = 0, b = 0;
  AABB clearance;  // Measured free space through both facing walls, in the rooms' frame.
  PortalKind kind = PortalKind::Door;
  bool blocked = false;
};

struct PortalEdits {
  std::vector<Id> exclude, split;
  std::vector<std::pair<Id, Id>> include;
};

struct PortalPlan {
  std::vector<std::vector<Id>> groups;
  std::vector<std::pair<Id, Id>> edges;  // Physical links, independent of manual joins and splits.
  std::string diagnostic;               // Nonempty on error or cancellation, with no partial result.
};

PortalPlan group_rooms(const std::vector<PortalRoom> &rooms, const std::vector<RoomPortal> &openings,
                       PortalMode mode, const PortalEdits &edits = {}, const std::atomic<bool> *cancel = nullptr);
PortalPlan group_source_rooms(const SourceSnapshot &snapshot, PortalMode mode, const PortalEdits &edits = {},
                              const std::atomic<bool> *cancel = nullptr);

}  // namespace bl::vg124
