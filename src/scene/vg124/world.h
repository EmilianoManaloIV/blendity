// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"
#include "profiles.h"
#include <set>
#include <tuple>
#include <utility>

namespace bl::vg124 {

enum class WorldOp { Load, Unload, Navigation, Visibility, ClearNavigation, ClearVisibility };

struct WorldChange {
  WorldOp op;
  GroupId group; // Zero for shared chunks. Match those by profile.key alone.
  Profile profile;
};

// Per scene. The host consumes changes locally. No automatic streaming, baking or culling.
class WorldHooks {
 public:
  bool bind(const Profile &identity); // Trusted local registration only, version 1.
  // Complete snapshot after filtering by membership and target. Supply minimum outside
  // distance in metres (zero inside), omit absent groups. Tick even with no occupants.
  std::vector<WorldChange> update(const Model &model, const ProfileCatalog &catalog,
                                  const std::map<GroupId, double> &distances, double now_seconds);
  std::vector<WorldChange> stop(); // Immediate cleanup. Local registrations survive.

 private:
  struct Request {
    Profile profile;
    double left = -1;
  };
  using Owner = std::tuple<GroupId, Id, std::string, std::string>;
  using Requests = std::map<Owner, Request>;
  std::vector<WorldChange> reconcile(Requests next);

  std::set<std::pair<std::string, std::string>> bindings_;
  Requests active_;
  std::map<std::string, Profile> loaded_;
  double last_ = -1;
};

} // namespace bl::vg124
