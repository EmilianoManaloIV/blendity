// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"
#include "profiles.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <tuple>

namespace bl::vg124 {

enum class ActionStatus { Invoked, Disabled, Missing, Invalid, Unsupported, Unbound, Suppressed, Restoring };

struct ActionReport {
  Event event;
  std::string profile_key;
  ActionStatus status;
};

struct ActionPolicy {
  EventKind kind = EventKind::Enter;
  double cadence_seconds = 0.0;
  double cooldown_seconds = 0.0;
  bool once_per_visit = false;
  bool once_per_session = false;
  bool include_stay = false; // Also handle Stay when kind is Enter.
};

using ActionHandler = std::function<void(const Event &, const Profile &)>;

class ActionDispatcher {
 public:
  // Registrations are local and survive stop. ID, label and fields are taken from the
  // effective profile at dispatch time. Rebinding replaces the same local identity.
  bool bind(const Profile &identity, ActionPolicy policy, ActionHandler handler);
  bool unbind(const Profile &identity);

  // Consume filtered reducer events on the scene thread. Restoring updates visit state
  // without invoking handlers. now_seconds is monotonic simulation time within a session.
  std::vector<ActionReport> dispatch(const Model &model, const ProfileCatalog &catalog,
                                     const std::vector<Event> &events, double now_seconds,
                                     bool restoring = false);
  void stop();

 private:
  using Identity = std::tuple<std::string, std::string, std::uint32_t>;
  using Occupant = std::tuple<GroupId, ActorId, Target>;

  struct Registration {
    ActionPolicy policy;
    ActionHandler handler;
  };

  struct ActionState {
    std::optional<double> last_fired;
    Id fired_visit = 0;
  };

  struct Visit {
    Id step = 0;
    EventKind kind = EventKind::Cancel;
    Id change = 0;
    Id number = 0;
    bool active = false;
    bool restored = false;
    std::map<std::string, ActionState> actions;
  };

  ActionStatus invoke(const ProfileCatalog &catalog, const Event &event, Visit &visit,
                      const std::string &key, double now_seconds);
  static Identity identity_key(const Profile &profile);

  std::map<Identity, std::shared_ptr<const Registration>> registrations_;
  std::map<Occupant, Visit> visits_;
  std::set<Occupant> pending_cleanup_;
  std::optional<double> last_time_;
  Id last_step_ = 0;
  Id session_ = 0;
  Id change_ = 0;
};

} // namespace bl::vg124
