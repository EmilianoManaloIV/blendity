// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/dispatch.h"
#include "../../scene/vg124/events.h"
#include "../../scene/vg124/query.h"

#include <deque>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>

namespace bl {
class Editor;
class Scene;
struct Recti;
namespace ui { class Context; }

namespace vg124 {

inline constexpr std::size_t trace_history_limit = 256;

struct TraceGameplayTotals {
  double damage = 0, healing = 0;
  Id checkpoints = 0;
  GroupId checkpoint = 0;
};

struct TraceEntry {
  Event event;
  double weight = 0;
  GroupId winner = 0;
  int winning_priority = 0;
  std::vector<ActionReport> reports;
  bool reports_truncated = false;
  std::optional<TraceGameplayTotals> gameplay;
};

struct ProbeState {
  OccupancyReducer reducer;
  SpatialIndex index;
  std::map<MemberId, std::pair<Member, Mat4>> indexed;
  Id step = 0;
  Id scene_serial = 0;
};

struct ProbeResult {
  bool valid = false;
  Vec3 position;
  std::vector<TraceEntry> groups;
  std::vector<Event> events;
};

struct TraceNativeOwner {
  const char *problem = nullptr;
  Id mesh = 0, version = 0, deform = 0, source = 0;
  bool solids = false, triggers = false;
  std::string data;
  std::set<PartId> parts;
};

struct TraceState {
  std::deque<TraceEntry> history;
  Vec3 start{-5, 0, 0}, end{5, 0, 0};
  float cursor = 0;
  Target target = Target::Actor;
  int layer = 0;
  bool probe = false;
  ProbeState probe_state;
  ProbeResult probe_result;
  Id scene_serial = 0;
  Id latest_step = 0;
  Id native_scene_serial = 0;
  std::map<OwnerId, TraceNativeOwner> native_owners;
  std::set<std::tuple<GroupId, ActorId, Target, EventKind>> seen;
};

// Samples a world point along the segment using a private index and reducer.
// Probe transitions describe successive cursor positions.
ProbeResult scrub_probe(const Scene &, ProbeState &, Vec3 start, Vec3 end, float cursor,
                        Target target, std::uint32_t layer = 0);
void capture_trace(const Scene &, TraceState &);
void draw_trace(Editor &, ui::Context &, Recti, TraceState &, GroupId active);

} // namespace vg124
} // namespace bl
