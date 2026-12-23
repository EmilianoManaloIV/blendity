// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/events.h"
#include "../../src/scene/vg124/gameplay.h"

namespace {
namespace vg = bl::vg124;

struct TriggerRoom {
  vg::Model model;
  vg::ProfileCatalog catalog;
  vg::OccupancyReducer reducer;
  vg::GameplayActions actions;
  vg::Id step = 0;

  TriggerRoom() {
    vg::Group group;
    group.id = 7;
    group.label = "Landing";
    for (vg::MemberId id : {11, 12}) {
      vg::Member member;
      member.id = id;
      member.owner = 21;
      model.members.push_back(member);
      group.members.push_back(id);
    }
    model.groups.push_back(group);
  }

  void add(vg::Id id, const std::string &purpose, vg::Fields fields = {},
           vg::ActionPolicy policy = {}, bool local = true) {
    vg::Profile profile{id, purpose, purpose, 1, "local." + purpose, fields};
    catalog.profiles.push_back(profile);
    model.groups.front().profile_keys.push_back(std::to_string(id));
    if (local) CHECK(actions.bind(profile, policy));
  }

  std::vector<vg::ActionReport> tick(const std::vector<vg::OccupancyContact> &contacts,
                                     double dt = 0.125, bool restoring = false) {
    auto events = reducer.advance(++step, contacts, restoring);
    return actions.advance(model, catalog, events, dt, restoring);
  }
};

bool reported(const std::vector<vg::ActionReport> &reports, const std::string &key,
              vg::ActionStatus status) {
  for (const auto &report : reports)
    if (report.profile_key == key && report.status == status) return true;
  return false;
}
} // namespace

void run_vg124_1039_tests() {
  test("Gameplay: one prompt and checkpoint per player across overlapping shapes", [] {
    TriggerRoom room;
    room.add(1, "interaction", {{"prompt", std::string("Use")}});
    room.add(2, "checkpoint");
    room.catalog.bindings[7]["1"] = {1, true, {{"prompt", std::string("Open gate")}}};
    room.tick({{7, 31, 11}, {7, 31, 11}, {7, 31, 12}, {7, 32, 12}});
    const auto &actors = room.actions.samples().actors;
    CHECK(actors.size() == 2);
    if (!actors.count(31) || !actors.count(32)) return;
    for (vg::ActorId id : {31, 32}) {
      const auto &player = actors.at(id);
      CHECK(player.prompts.size() == 1);
      CHECK(player.prompts.count(7) && player.prompts.at(7) == "Open gate");
      CHECK(player.checkpoint == 7 && player.checkpoints == 1);
    }
    room.tick({{7, 31, 12}, {7, 32, 11}});
    CHECK(actors.at(31).checkpoints == 1 && actors.at(31).prompts.size() == 1);
    room.tick({{7, 32, 11}}); // Player 31 teleports out.
    CHECK(actors.at(31).prompts.empty() && actors.at(31).checkpoint == 7);
    CHECK(actors.at(32).prompts.size() == 1);
    room.tick({{7, 31, 11}, {7, 32, 11}});
    CHECK(actors.at(31).checkpoints == 2 && actors.at(31).prompts.size() == 1);
    CHECK(actors.at(32).checkpoints == 1);
    auto cancelled = room.reducer.cancel_actor(++room.step, 31);
    room.actions.advance(room.model, room.catalog, cancelled, 0.125);
    CHECK(actors.at(31).prompts.empty() && actors.at(31).checkpoints == 2);
    CHECK(actors.at(32).prompts.size() == 1);
  });

  test("Gameplay: damage and healing use elapsed time and per-group overrides", [] {
    for (int steps : {2, 10, 16}) {
      TriggerRoom room;
      room.add(1, "damage", {{"rate", 8.0}, {"interval", 0.25}});
      room.add(2, "healing", {{"rate", 2.5}, {"interval", 0.5}});
      room.catalog.bindings[7]["1"] = {1, true, {{"rate", 6.0}}};
      for (int i = 0; i < steps; ++i)
        room.tick({{7, 31, 11}, {7, 31, 12}}, 1.0 / steps);
      room.tick({}, 1.0);
      const auto &actors = room.actions.samples().actors;
      CHECK(actors.count(31));
      if (!actors.count(31)) continue;
      const auto &player = actors.at(31);
      CHECK_NEAR(player.damage, 6.0, 1e-9);
      CHECK_NEAR(player.healing, 2.5, 1e-9);
      CHECK(player.damage_ticks == 4 && player.healing_ticks == 2);
      CHECK(std::get<double>(room.catalog.profiles.front().fields.at("rate")) == 8.0);
    }
  });

  test("Gameplay: fractional steps complete the full interval", [] {
    TriggerRoom room;
    room.add(1, "damage");
    for (int i = 0; i < 144; ++i) room.tick({{7, 31, 11}}, 1.0 / 144);
    const auto &actors = room.actions.samples().actors;
    CHECK(actors.count(31) && actors.at(31).damage_ticks == 1);
  });

  test("Gameplay: collision cooldown and session limits are independent per actor", [] {
    TriggerRoom room;
    vg::ActionPolicy collision;
    collision.cooldown_seconds = 1.0;
    room.add(1, "trigger", {}, collision);
    vg::ActionPolicy custom;
    custom.kind = vg::EventKind::Exit;
    room.add(2, "custom", {}, custom);
    room.add(3, "checkpoint", {{"once_per_session", true}});
    room.tick({{7, 31, 11}});
    const auto &actors = room.actions.samples().actors;
    CHECK(actors.count(31));
    if (!actors.count(31)) return;
    CHECK(actors.at(31).collisions == 1 && actors.at(31).custom == 0);
    room.tick({});
    CHECK(actors.at(31).custom == 1);
    room.tick({{7, 31, 11}, {7, 32, 12}});
    CHECK(actors.at(31).collisions == 1 && actors.at(31).checkpoints == 1);
    CHECK(actors.count(32) && actors.at(32).collisions == 1 && actors.at(32).checkpoints == 1);
    room.tick({}, 1.25);
    room.tick({{7, 31, 12}});
    CHECK(actors.at(31).collisions == 2 && actors.at(31).custom == 2);
    CHECK(actors.at(31).checkpoints == 1);
    room.actions.stop();
    CHECK(room.actions.samples().actors.empty());
    room.reducer.cancel_all(++room.step);
    room.tick({{7, 31, 11}});
    CHECK(actors.count(31) && actors.at(31).checkpoints == 1 && actors.at(31).collisions == 1);
  });

  test("Gameplay: restoring occupied rooms clears prompts without replaying actions", [] {
    TriggerRoom room;
    room.add(1, "checkpoint");
    room.add(2, "interaction", {{"prompt", std::string("Save")}});
    room.add(3, "damage", {{"rate", 8.0}});
    room.tick({{7, 31, 11}});
    // Save and reload the typed fields through the catalog codec before restoring occupancy.
    for (auto &profile : room.catalog.profiles) {
      std::vector<vg::FieldRecord> records;
      CHECK(vg::encode_fields(profile.fields, records));
      profile.fields.clear();
      CHECK(vg::decode_fields(records, profile.fields));
    }
    room.tick({{7, 31, 11}, {7, 32, 12}}, 1.0, true);
    const auto &actors = room.actions.samples().actors;
    CHECK(actors.count(31) && !actors.count(32));
    if (!actors.count(31)) return;
    CHECK(actors.at(31).prompts.empty() && actors.at(31).checkpoints == 1);
    CHECK_NEAR(actors.at(31).damage, 1.0, 1e-9);
    room.tick({{7, 31, 11}, {7, 32, 12}});
    CHECK(actors.at(31).checkpoints == 1);
    CHECK(!actors.count(32) || actors.at(32).checkpoints == 0);
    room.tick({});
    room.tick({{7, 32, 12}});
    CHECK(actors.count(32) && actors.at(32).checkpoints == 1);
  });

  test("Gameplay: missing, disabled and unregistered actions stay inactive", [] {
    TriggerRoom room;
    CHECK(room.actions.advance({}, {}, {}, 0.125).empty());
    room.add(1, "checkpoint");
    room.catalog.bindings[7]["1"] = {1, false, {}};
    room.add(2, "custom", {}, {}, false);
    room.model.groups.front().profile_keys.push_back("3");
    const auto reports = room.tick({{7, 31, 11}});
    CHECK(reported(reports, "1", vg::ActionStatus::Disabled));
    CHECK(reported(reports, "2", vg::ActionStatus::Unbound));
    CHECK(reported(reports, "3", vg::ActionStatus::Missing));
    CHECK(room.actions.samples().actors.empty());
    CHECK(room.catalog.profiles.size() == 2 && room.model.groups.front().profile_keys.size() == 3);
  });

  test("Gameplay: a prompt requires both local interaction targets", [] {
    TriggerRoom room;
    vg::ActionPolicy limits;
    limits.once_per_session = true;
    room.add(1, "interaction", {{"actor", std::string("player")},
                                {"object", std::string("lever")},
                                {"prompt", std::string("Pull")}}, limits);
    room.actions.set_actor_key(31, "player");
    room.actions.set_actor_key(32, "npc");
    room.tick({{7, 31, 11}});
    const auto &actors = room.actions.samples().actors;
    CHECK(!actors.count(31) || actors.at(31).prompts.empty());
    room.tick({});
    room.actions.set_object_key(7, "lever");
    room.tick({{7, 31, 11}, {7, 32, 11}});
    CHECK(actors.count(31) && actors.at(31).prompts.count(7) && actors.at(31).prompts.at(7) == "Pull");
    CHECK(!actors.count(32) || actors.at(32).prompts.empty());
    room.actions.set_object_key(7, "removed");
    room.tick({{7, 31, 11}});
    CHECK(actors.count(31) && actors.at(31).prompts.empty());
  });

  test("Gameplay: duplicate profile IDs do not select an arbitrary checkpoint", [] {
    TriggerRoom room;
    room.add(1, "checkpoint");
    room.catalog.profiles.push_back(room.catalog.profiles.front());
    auto reports = room.tick({{7, 31, 11}});
    CHECK(reported(reports, "1", vg::ActionStatus::Invalid));
    CHECK(room.actions.samples().actors.empty());
    CHECK(room.catalog.profiles.size() == 2);
  });

  test("Gameplay: invalid time and camera or listener visits cannot damage a player", [] {
    TriggerRoom room;
    room.add(1, "damage", {{"rate", 8.0}});
    room.tick({{7, 31, 11, vg::Target::Camera}, {7, 32, 12, vg::Target::Listener}});
    CHECK(room.actions.samples().actors.empty());
    for (double dt : {-1.0, std::numeric_limits<double>::quiet_NaN(),
                      std::numeric_limits<double>::infinity()})
      room.tick({{7, 31, 11}}, dt);
    CHECK(room.actions.samples().actors.empty());
    room.tick({});
    room.tick({{7, 31, 11}});
    const auto &actors = room.actions.samples().actors;
    CHECK(actors.count(31) && actors.at(31).damage == 1.0);
  });
}
