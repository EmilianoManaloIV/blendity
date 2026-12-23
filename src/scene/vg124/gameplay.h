// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "dispatch.h"

namespace bl::vg124 {

struct GameplayActor {
  Id collisions = 0, custom = 0, checkpoints = 0;
  GroupId checkpoint = 0;
  std::map<GroupId, std::string> prompts;
  double damage = 0, healing = 0;
  Id damage_ticks = 0, healing_ticks = 0;
};

struct GameplaySamples {
  std::map<ActorId, GameplayActor> actors;
};

// One local sample adapter per Play session. Bind trusted identities explicitly.
// Feed complete actor batches from OccupancyReducer, including teardown events.
class GameplayActions {
 public:
  GameplayActions() = default;
  GameplayActions(const GameplayActions &) = delete;
  GameplayActions &operator=(const GameplayActions &) = delete;

  bool bind(const Profile &identity, ActionPolicy policy = {});
  bool active() const { return active_; }
  // Empty interaction keys are unrestricted. Nonempty keys need an exact local match.
  void set_actor_key(ActorId actor, std::string key);
  void set_object_key(GroupId group, std::string key);
  std::vector<ActionReport> advance(const Model &model, const ProfileCatalog &catalog,
                                    const std::vector<Event> &events, double dt,
                                    bool restoring = false);
  const GameplaySamples &samples() const { return samples_; }
  void stop();

 private:
  using Visit = std::pair<ActorId, GroupId>;
  struct Exposure {
    std::string key;
    double elapsed = 0, correction = 0;
  };
  void apply(const Event &event, const Profile &profile);
  bool eligible(const Event &event, const Profile &profile) const;

  ActionDispatcher dispatcher_;
  GameplaySamples samples_;
  std::map<ActorId, std::string> actors_;
  std::map<GroupId, std::string> objects_;
  std::map<Visit, std::map<Id, Exposure>> exposures_;
  std::map<Visit, Profile> prompts_;
  std::map<Visit, std::map<Id, double>> last_prompt_;
  double now_ = 0, dt_ = 0;
  bool active_ = false;
};

} // namespace bl::vg124
