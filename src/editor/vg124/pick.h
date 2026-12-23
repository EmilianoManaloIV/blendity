// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/model.h"

#include <optional>

namespace bl {
class Editor;
class Scene;
struct Recti;
namespace ui { class Context; }

namespace vg124 {
struct ProfileCatalog;

struct RoomPick {
  OwnerId owner = 0, source = 0;
  bool operator==(const RoomPick &other) const {
    return owner == other.owner && source == other.source;
  }
};

struct RoomPreview {
  RoomPick key;
  Member box;
};

struct PickState {
  std::vector<MemberId> members;
  std::vector<RoomPick> rooms;
  std::vector<RoomPreview> previews;
  GroupId destination = 0;
  std::string label, message;
  bool owner_only = false, dragging = false;
  int mode = 0, page = 0;
  std::size_t depth = 0;
  int start_x = 0, start_y = 0;
  const Scene *scene = nullptr;
  Id scene_serial = 0;
};

// Top-down X/Z footprint, optionally intersected with a world Y plane.
struct PickFootprint {
  std::vector<Vec2> polygon;
  float top = 0;
};

PickFootprint pick_footprint(const Member &, const Mat4 &owner_world, std::optional<float> floor);
bool pick_intersects(const PickFootprint &, Vec2 lo, Vec2 hi);

enum class PickEdit { Combine, Split, Reassign };
struct PickResult {
  GroupId group = 0;
  std::string error;
};

// Atomic group operation for existing resolved member IDs. The caller commits Undo.
PickResult apply_pick_edit(Model &, ProfileCatalog &, PickEdit, GroupId source,
                           GroupId destination, const std::vector<MemberId> &, const std::string &label);
void cancel_pick(PickState &);
void draw_pick(Editor &, ui::Context &, Recti, PickState &);
} // namespace vg124
} // namespace bl
