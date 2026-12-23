// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../core/math.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bl::vg124 {

using Id = std::uint64_t;
using GroupId = Id;
using MemberId = Id;
using OwnerId = Id;
using PartId = Id;
using ActorId = Id;

enum class Shape { Box, Convex, TriggerPart, AllTriggers };
enum class Target { Actor, Camera, Listener };

struct Member {
  MemberId id = 0;
  OwnerId owner = 0;
  PartId part = 0;
  Shape shape = Shape::Box;
  Mat4 local;
  Vec3 half_extents{0.5f, 0.5f, 0.5f};
  std::vector<Vec3> vertices;
  std::string label;
  bool enabled = true;
  Id source_revision = 0;
  std::string provenance;
};

struct Group {
  GroupId id = 0;
  std::string label;
  std::vector<MemberId> members;
  std::vector<std::string> profile_keys;
  bool enabled = true;
  bool locked = false;
  Vec4 color{0.2f, 0.6f, 1.0f, 1.0f};
  int priority = 0;
  float weight = 1.0f;
  float blend_distance = 0.0f;
  float transition_seconds = 0.0f;
  std::uint32_t layer_mask = ~0u;
  bool actors = true;
  bool cameras = true;
  bool listeners = true;
};

struct Model {
  std::vector<Member> members;
  std::vector<Group> groups;
  Id revision = 0;
};

struct Point {
  ActorId actor = 0;
  Vec3 position{};
  Target target = Target::Actor;
  std::uint32_t layer = 0;
};

enum class EventKind { Enter, Stay, Exit, Cancel };

struct Event {
  GroupId group = 0;
  ActorId actor = 0;
  EventKind kind = EventKind::Cancel;
  Id step = 0;
  Target target = Target::Actor;
};

const Member *find_member(const Model &model, MemberId id);
const Group *find_group(const Model &model, GroupId id);
// Structural checks only. Resolve owners, revisions and usable geometry before activation.
bool valid_model(const Model &model);
bool parse_id(std::string_view text, Id &id);

} // namespace bl::vg124
