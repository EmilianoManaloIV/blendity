// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "dispatch.h"
#include "events.h"
#include "query.h"
#include "environment.h"
#include "postfx.h"
#include "gameplay.h"
#include "world.h"
#include <set>
#include <tuple>

namespace bl {
class Scene;

namespace vg124 {

struct VolumeWeight {
  GroupId group;
  ActorId actor;
  Target target;
  double depth;
  double weight;  // Spatial weight before channel-specific transitions.
};

struct Runtime {
  ActionDispatcher actions;
  std::vector<Event> events;
  std::vector<ActionReport> reports;
  std::vector<VolumeWeight> weights;
  bool physics_available = false;

  Point listener;
  std::map<GroupId, double> listener_depths;
  std::map<ActorId, PostFxState> cameras;
  std::map<ActorId, PostFxFrame> postfx;
  EnvironmentMixer environment;
  EnvironmentFrame environment_frame;
  ActorId eye = 0, body = 0;
  GameplayActions gameplay;
  WorldHooks world;
  std::vector<WorldChange> world_changes;

  struct CompoundState {
    Id mesh = 0, version = 0, deform = 0, source = 0;
    bool solids = false, triggers = false;
    std::string data;
    std::set<PartId> parts;
    std::uint32_t layer = 0;
  };
  std::map<OwnerId, CompoundState> compounds;
  OccupancyReducer reducer;
  SpatialIndex index;
  std::vector<OccupancyContact> previous;
  std::map<std::tuple<GroupId, ActorId, Target>, std::uint32_t> layers;
  std::map<MemberId, std::pair<Member, Mat4>> indexed;
  Id step = 0;
  double seconds = 0;
  bool sampling = false;
  bool restoring = false;  // Set before the next Play snapshot to suppress one-shot effects.
};

const PostFxFrame *volume_postfx(const Scene &scene, ActorId camera);
Runtime &volume_runtime(Scene &scene);
const std::vector<Event> &volume_events(const Scene &scene);
void step_volumes(Scene &scene, float dt);
void stop_volumes(Scene &scene);
// Explicit analytic preview on a scratch clone. No physics or action dispatch.
void sample_volumes(Scene &scene, const std::vector<Point> &points, float dt);

} // namespace vg124
} // namespace bl
