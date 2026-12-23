// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/dispatch.h"
#include "../../src/scene/vg124/events.h"

#include <utility>

namespace {

using namespace bl::vg124;

Group action_group(GroupId id, std::vector<std::string> profile_keys) {
  Group group;
  group.id = id;
  group.profile_keys = std::move(profile_keys);
  return group;
}

Profile action_profile(Id id, const char *purpose, const char *key, Fields fields = {}) {
  return {id, "Action profile", purpose, 1, key, std::move(fields)};
}

void check_action(const std::vector<ActionReport> &reports, const char *key, ActionStatus status) {
  const auto found = std::find_if(reports.begin(), reports.end(), [=](const ActionReport &report) {
    return report.profile_key == key && report.status == status;
  });
  CHECK(found != reports.end());
}

} // namespace

void run_vg124_1019_tests() {
  test("VG124 actions: project-local callback receives typed group overrides", [] {
    const Model model{{}, {action_group(1, {"10", "10"}), action_group(2, {"10"})}};
    const Fields authored{{"active", true}, {"count", std::int32_t{2}},
                          {"amount", 0.5}, {"message", std::string("original")}};
    const Fields overrides{{"active", false}, {"count", std::int32_t{0}},
                            {"amount", 0.0}, {"message", std::string("")}};
    const Profile profile = action_profile(10, "custom", "local.reward", authored);
    ProfileCatalog catalog{{profile}, {{1, {{"10", {10, true, overrides}}}}}};
    ActionDispatcher dispatcher;
    Profile identity = action_profile(99, "custom", "local.reward");
    std::vector<Fields> received;
    CHECK(dispatcher.bind(identity, {}, [&](const Event &, const Profile &effective) {
      CHECK(effective.id == profile.id);
      CHECK(effective.key == profile.key);
      received.push_back(effective.fields);
    }));

    OccupancyReducer reducer;
    const auto reports = dispatcher.dispatch(model, catalog,
        reducer.advance(0, {{1, 12, 20}, {2, 12, 21}}), 0.0);
    CHECK(reports.size() == 2);
    CHECK((received == std::vector<Fields>{overrides, authored}));
    CHECK(catalog.profiles.front().fields == authored);
    CHECK(catalog.bindings.at(1).at("10").overrides == overrides);
  });

  test("VG124 actions: unresolved or invalid bindings are reported without changing authored data", [] {
    const Model old_model;
    const ProfileCatalog old_catalog;
    const Profile local = action_profile(10, "custom", "local.reward", {{"count", std::int32_t{3}}});
    Profile future = local;
    future.id = 11;
    future.version = 2;
    const Model model{{}, {action_group(1, {"10", "11", "12", "13", "14", "15", "16", "17",
                                           "legacy.name"})}};
    ProfileCatalog catalog{{local, future, action_profile(12, "checkpoint", "local.reward"),
                            action_profile(13, "custom", "local.renamed"),
                            action_profile(14, "custom", ""),
                            action_profile(15, "custom", "local.reward"),
                            action_profile(16, "custom", "local.reward"),
                            action_profile(16, "custom", "local.reward")},
                           {{1, {{"10", {10, true, {{"count", 3.0}}}}, {"15", {15, false, {}}}}}}};
    ActionDispatcher dispatcher;
    int calls = 0;
    const auto handler = [&](const Event &, const Profile &) { ++calls; };
    CHECK(dispatcher.bind(local, {}, handler));
    CHECK(!dispatcher.bind(future, {}, handler));
    CHECK(!dispatcher.bind(action_profile(20, "custom", ""), {}, handler));
    CHECK(!dispatcher.bind(local, {}, {}));
    CHECK(dispatcher.dispatch(old_model, old_catalog, {}, 0.0).empty());
    check_action(dispatcher.dispatch(old_model, old_catalog, {{1, 2, EventKind::Enter, 0}}, 0.0),
                 "", ActionStatus::Missing);

    const auto reports = dispatcher.dispatch(model, catalog, {{1, 2, EventKind::Enter, 1}}, 1.0);
    check_action(reports, "10", ActionStatus::Invalid);
    check_action(reports, "11", ActionStatus::Unsupported);
    check_action(reports, "12", ActionStatus::Unbound);
    check_action(reports, "13", ActionStatus::Unbound);
    check_action(reports, "14", ActionStatus::Unbound);
    check_action(reports, "15", ActionStatus::Disabled);
    check_action(reports, "16", ActionStatus::Invalid);
    check_action(reports, "17", ActionStatus::Missing);
    check_action(reports, "legacy.name", ActionStatus::Missing);
    CHECK(calls == 0);
    CHECK(model.groups.front().profile_keys.back() == "legacy.name");
    CHECK(catalog.profiles.front().fields == local.fields);
    CHECK(catalog.bindings.at(1).at("10").overrides.at("count") == FieldValue{3.0});

    catalog.bindings.at(1).at("10").overrides.clear();
    dispatcher.dispatch(model, catalog, {{1, 2, EventKind::Exit, 2}}, 2.0);
    check_action(dispatcher.dispatch(model, catalog, {{1, 2, EventKind::Enter, 3}}, 3.0),
                 "10", ActionStatus::Invoked);
    CHECK(calls == 1);
  });

  test("VG124 actions: step-zero contacts and same-step teardown preserve other visits", [] {
    Model model{{}, {action_group(1, {"10", "11"}), action_group(2, {"10", "11"})}};
    const Profile enter = action_profile(10, "custom", "local.enter");
    const Profile exit = action_profile(11, "custom", "local.exit");
    const ProfileCatalog catalog{{enter, exit}, {}};
    ActionDispatcher dispatcher;
    std::vector<std::pair<GroupId, ActorId>> enter_calls;
    std::vector<std::pair<GroupId, ActorId>> exit_calls;
    CHECK(dispatcher.bind(enter, {}, [&](const Event &event, const Profile &) {
      enter_calls.emplace_back(event.group, event.actor);
    }));
    CHECK(dispatcher.bind(exit, {EventKind::Exit}, [&](const Event &event, const Profile &) {
      exit_calls.emplace_back(event.group, event.actor);
    }));

    OccupancyReducer reducer;
    const OccupancyContact actor{1, 20, 100};
    const OccupancyContact second_actor{1, 21, 100};
    const OccupancyContact other_group{2, 22, 101};
    const auto step_zero = reducer.advance(0, {actor, actor, {1, 20, 102}, other_group});
    CHECK(step_zero.size() == 2);
    dispatcher.dispatch(model, catalog, step_zero, 0.0);
    dispatcher.dispatch(model, catalog, step_zero, 0.0);
    CHECK((enter_calls == std::vector<std::pair<GroupId, ActorId>>{{1, 20}, {2, 22}}));

    const auto destroyed = reducer.cancel_actor(1, 20);
    CHECK(destroyed.size() == 1 && destroyed.front().kind == EventKind::Cancel);
    dispatcher.dispatch(model, catalog, destroyed, 1.0);
    CHECK(reducer.advance(0, {actor}).empty());
    dispatcher.dispatch(model, catalog, reducer.advance(1, {second_actor, other_group}), 1.0);
    CHECK((enter_calls == std::vector<std::pair<GroupId, ActorId>>{{1, 20}, {2, 22}, {1, 21}}));
    CHECK(exit_calls.empty());

    model.groups.front().enabled = false;
    const auto disabled = reducer.cancel_group(2, 1);
    CHECK(disabled.size() == 1 && disabled.front().kind == EventKind::Cancel);
    dispatcher.dispatch(model, catalog, disabled, 2.0);
    dispatcher.dispatch(model, catalog, reducer.advance(2, {}), 2.0);
    CHECK((exit_calls == std::vector<std::pair<GroupId, ActorId>>{{2, 22}}));
    dispatcher.dispatch(model, catalog, {{1, 21, EventKind::Enter, 3}}, 3.0);
    CHECK(enter_calls.size() == 3);
  });

  test("VG124 actions: trigger defaults and group overrides restrict local event policy", [] {
    const Model model{{}, {action_group(1, {"10"}), action_group(2, {"10"})}};
    const Profile profile = action_profile(10, "trigger", "local.sensor");
    const Fields override_fields{{"enter", false}, {"stay", true}, {"once_per_visit", true},
                                 {"cooldown", 4.0}};
    const ProfileCatalog catalog{{profile}, {{2, {{"10", {10, true, override_fields}}}}}};
    ActionDispatcher dispatcher;
    ActionPolicy policy;
    policy.include_stay = true;
    std::vector<std::pair<GroupId, EventKind>> calls;
    CHECK(dispatcher.bind(profile, policy, [&](const Event &event, const Profile &effective) {
      calls.emplace_back(event.group, event.kind);
      CHECK(effective.fields.at("stay") == FieldValue{event.group == 2});
    }));
    OccupancyReducer reducer;
    const OccupancyContact defaults{1, 21, 101};
    const OccupancyContact overridden{2, 21, 102};
    dispatcher.dispatch(model, catalog, reducer.advance(0, {defaults, overridden}), 0.0);
    dispatcher.dispatch(model, catalog, reducer.advance(1, {defaults, overridden}), 1.0);
    dispatcher.dispatch(model, catalog, reducer.advance(2, {defaults, overridden}), 5.0);
    CHECK((calls == std::vector<std::pair<GroupId, EventKind>>{{1, EventKind::Enter},
                                                             {2, EventKind::Stay}}));
    CHECK(dispatcher.unbind(profile));
    CHECK(dispatcher.bind(profile, {EventKind::Exit}, [&](const Event &event, const Profile &) {
      calls.emplace_back(event.group, event.kind);
    }));
    dispatcher.dispatch(model, catalog, reducer.advance(3, {}), 6.0);
    CHECK((calls == std::vector<std::pair<GroupId, EventKind>>{{1, EventKind::Enter},
        {2, EventKind::Stay}, {1, EventKind::Exit}}));
  });

  test("VG124 actions: cadence is per visit and cooldown survives cancellation", [] {
    const Model model{{}, {action_group(1, {"10"})}};
    const Profile profile = action_profile(10, "damage", "local.hazard");
    const ProfileCatalog catalog{{profile}, {}};
    ActionPolicy policy;
    policy.include_stay = true;
    policy.cadence_seconds = 5.0;
    policy.cooldown_seconds = 2.0;
    ActionDispatcher dispatcher;
    std::vector<Id> steps;
    CHECK(dispatcher.bind(profile, policy, [&](const Event &event, const Profile &) {
      steps.push_back(event.step);
    }));
    OccupancyReducer reducer;
    const OccupancyContact contact{1, 21, 100};
    dispatcher.dispatch(model, catalog, reducer.advance(0, {contact}), 0.0);
    dispatcher.dispatch(model, catalog, reducer.advance(1, {contact}), 4.0);
    dispatcher.dispatch(model, catalog, reducer.advance(2, {contact}), 5.0);
    dispatcher.dispatch(model, catalog, reducer.cancel_actor(3, 21), 6.0);
    dispatcher.dispatch(model, catalog, reducer.advance(3, {contact}), 6.0);
    dispatcher.dispatch(model, catalog, reducer.advance(4, {contact}), 7.0);
    CHECK((steps == std::vector<Id>{0, 2, 4}));
  });

  test("VG124 actions: authored checkpoint reward is independent per actor target and resets on stop", [] {
    const Model model{{}, {action_group(1, {"10", "11"}), action_group(2, {"10"})}};
    const Profile checkpoint = action_profile(10, "checkpoint", "local.checkpoint",
                                               {{"once_per_session", true}});
    Profile linked = checkpoint;
    linked.id = 11;
    const ProfileCatalog catalog{{checkpoint, linked}, {}};
    ActionDispatcher dispatcher;
    int calls = 0;
    CHECK(dispatcher.bind(checkpoint, {}, [&](const Event &, const Profile &) { ++calls; }));
    const OccupancyContact actor{1, 21, 100};
    const OccupancyContact camera{1, 21, 101, Target::Camera};
    const OccupancyContact second_actor{1, 22, 102};
    const OccupancyContact other_group{2, 21, 103};
    OccupancyReducer reducer;
    dispatcher.dispatch(model, catalog,
                        reducer.advance(0, {actor, camera, second_actor, other_group}), 0.0);
    CHECK(calls == 7);
    dispatcher.dispatch(model, catalog, reducer.advance(1, {}), 1.0);
    dispatcher.dispatch(model, catalog, reducer.advance(2, {actor}), 2.0);
    CHECK(calls == 7);
    dispatcher.dispatch(model, catalog, reducer.cancel_all(3), 3.0);
    dispatcher.stop();
    dispatcher.dispatch(model, catalog, reducer.advance(0, {actor}), 0.0);
    CHECK(calls == 9);
  });

  test("VG124 actions: restore and reconnect skip one-shot rewards until a fresh visit", [] {
    const Model model{{}, {action_group(1, {"10", "11", "12", "13", "14"})}};
    const Profile checkpoint = action_profile(10, "checkpoint", "local.checkpoint",
                                               {{"once_per_session", true}});
    const Profile once = action_profile(11, "custom", "local.once");
    const Profile ongoing = action_profile(12, "custom", "local.repeat");
    const Profile exit = action_profile(13, "custom", "local.exit");
    const Profile entry = action_profile(14, "custom", "local.entry");
    const ProfileCatalog catalog{{checkpoint, once, ongoing, exit, entry}, {}};
    ActionDispatcher dispatcher;
    std::vector<std::pair<Id, ActorId>> calls;
    const auto handler = [&](const Event &event, const Profile &profile) {
      calls.emplace_back(profile.id, event.actor);
    };
    CHECK(dispatcher.bind(checkpoint, {}, handler));
    CHECK(dispatcher.bind(once, {EventKind::Stay, 0.0, 0.0, true}, handler));
    CHECK(dispatcher.bind(ongoing, {EventKind::Stay, 1.0}, handler));
    CHECK(dispatcher.bind(exit, {EventKind::Exit}, handler));
    CHECK(dispatcher.bind(entry, {}, handler));

    OccupancyReducer reducer;
    const OccupancyContact earned{1, 21, 100};
    const OccupancyContact loaded{1, 22, 100};
    dispatcher.dispatch(model, catalog, reducer.advance(0, {earned}), 0.0);
    CHECK((calls == std::vector<std::pair<Id, ActorId>>{{10, 21}, {14, 21}}));
    calls.clear();
    const auto restored = reducer.advance(1, {loaded}, true);
    CHECK(restored.size() == 2 && restored.front().kind == EventKind::Cancel &&
          restored.back().kind == EventKind::Stay);
    check_action(dispatcher.dispatch(model, catalog, restored, 1.0, true),
                 "10", ActionStatus::Restoring);
    dispatcher.dispatch(model, catalog, reducer.advance(2, {loaded}, true), 2.0, true);
    CHECK(calls.empty());
    dispatcher.dispatch(model, catalog, reducer.advance(3, {loaded}), 3.0);
    dispatcher.dispatch(model, catalog, reducer.advance(4, {}), 4.0);
    CHECK((calls == std::vector<std::pair<Id, ActorId>>{{12, 22}}));
    calls.clear();
    dispatcher.dispatch(model, catalog, reducer.advance(5, {loaded, earned}), 5.0);
    CHECK((calls == std::vector<std::pair<Id, ActorId>>{{14, 21}, {10, 22}, {14, 22}}));
    calls.clear();
    dispatcher.dispatch(model, catalog, reducer.advance(6, {loaded, earned}), 6.0);
    CHECK((calls == std::vector<std::pair<Id, ActorId>>{{11, 21}, {12, 21}, {11, 22}, {12, 22}}));
  });

  test("VG124 actions: malformed clocks and stale events leave live rewards intact", [] {
    const Model model{{}, {action_group(1, {"10"})}};
    const Profile profile = action_profile(10, "custom", "local.reward");
    const ProfileCatalog catalog{{profile}, {}};
    ActionDispatcher dispatcher;
    std::vector<ActorId> calls;
    const auto handler = [&](const Event &event, const Profile &) {
      calls.push_back(event.actor);
    };
    CHECK(dispatcher.bind(profile, {}, handler));
    for (const double duration : {std::numeric_limits<double>::quiet_NaN(),
                                  std::numeric_limits<double>::infinity()}) {
      CHECK(!dispatcher.bind(profile, {EventKind::Enter, duration, 0.0}, handler));
      CHECK(!dispatcher.bind(profile, {EventKind::Enter, 0.0, duration}, handler));
    }
    dispatcher.dispatch(model, catalog, {{1, 21, EventKind::Enter, 4}}, 4.0);
    const std::vector<Event> valid{{1, 22, EventKind::Enter, 5}};
    for (const double time : {std::numeric_limits<double>::quiet_NaN(),
                              std::numeric_limits<double>::infinity(), -1.0, 3.0}) {
      check_action(dispatcher.dispatch(model, catalog, valid, time), "", ActionStatus::Invalid);
    }
    check_action(dispatcher.dispatch(model, catalog, {{1, 23, EventKind::Enter, 3}}, 5.0),
                 "", ActionStatus::Suppressed);
    check_action(dispatcher.dispatch(model, catalog, {{1, 0, EventKind::Enter, 8}}, 8.0),
                 "", ActionStatus::Invalid);
    dispatcher.dispatch(model, catalog, valid, 5.0);
    dispatcher.dispatch(model, catalog, {{1, 21, EventKind::Enter, 6}}, 6.0);
    CHECK((calls == std::vector<ActorId>{21, 22}));
  });

  test("VG124 actions: callbacks may replace bindings and cancel a nested visit", [] {
    Model model{{}, {action_group(1, {"10", "11"})}};
    const Profile first = action_profile(10, "custom", "local.first");
    const Profile second = action_profile(11, "custom", "local.second");
    const ProfileCatalog catalog{{first, second}, {}};
    ActionDispatcher dispatcher;
    OccupancyReducer reducer;
    const OccupancyContact contact{1, 21, 100};
    std::vector<int> calls;
    auto initial_events = reducer.advance(0, {contact});
    CHECK(dispatcher.bind(first, {}, [&dispatcher, &reducer, &model, &catalog, &first,
                                      &initial_events, &calls](const Event &event, const Profile &) {
      CHECK(dispatcher.unbind(first));
      CHECK(dispatcher.bind(first, {}, [&](const Event &, const Profile &) { calls.push_back(2); }));
      initial_events.clear();
      dispatcher.dispatch(model, catalog, reducer.cancel_actor(event.step, event.actor), 0.0);
      calls.push_back(1);
    }));
    CHECK(dispatcher.bind(second, {}, [&](const Event &, const Profile &) { calls.push_back(3); }));
    dispatcher.dispatch(model, catalog, initial_events, 0.0);
    CHECK((calls == std::vector<int>{1}));
    dispatcher.dispatch(model, catalog, reducer.advance(1, {contact}), 1.0);
    CHECK((calls == std::vector<int>{1, 2, 3}));
  });

  test("VG124 actions: callbacks may replace group storage and unlink a pending reward", [] {
    Model model{{}, {action_group(1, {"10", "11", "12"}), action_group(2, {"11"})}};
    const Profile editing = action_profile(10, "custom", "local.edit");
    const Profile unlinked = action_profile(11, "custom", "local.unlink");
    const Profile retained = action_profile(12, "custom", "local.keep");
    const ProfileCatalog catalog{{editing, unlinked, retained}, {}};
    ActionDispatcher dispatcher;
    std::vector<std::pair<GroupId, Id>> calls;
    const auto record = [&](const Event &event, const Profile &profile) {
      calls.emplace_back(event.group, profile.id);
    };
    CHECK(dispatcher.bind(editing, {}, [&](const Event &event, const Profile &profile) {
      record(event, profile);
      std::vector<Group> replacement{action_group(2, {"11"}), action_group(1, {"10", "12"})};
      model.groups.swap(replacement);
    }));
    CHECK(dispatcher.bind(unlinked, {}, record));
    CHECK(dispatcher.bind(retained, {}, record));

    OccupancyReducer reducer;
    dispatcher.dispatch(model, catalog, reducer.advance(0, {{1, 21, 100}, {2, 22, 101}}), 0.0);
    CHECK((calls == std::vector<std::pair<GroupId, Id>>{{1, 10}, {1, 12}, {2, 11}}));
  });

  test("VG124 actions: stopping from a callback retires remaining in-flight rewards", [] {
    const Model model{{}, {action_group(1, {"10", "11"})}};
    const Profile first = action_profile(10, "custom", "local.stop");
    const Profile second = action_profile(11, "custom", "local.second");
    const ProfileCatalog catalog{{first, second}, {}};
    ActionDispatcher dispatcher;
    OccupancyReducer reducer;
    std::vector<int> calls;
    CHECK(dispatcher.bind(first, {EventKind::Enter, 0.0, 0.0, false, true},
                          [&](const Event &event, const Profile &) {
      calls.push_back(1);
      reducer.cancel_all(event.step);
      dispatcher.stop();
    }));
    CHECK(dispatcher.bind(second, {}, [&](const Event &, const Profile &) { calls.push_back(2); }));
    dispatcher.dispatch(model, catalog, reducer.advance(0, {{1, 21, 100}, {1, 22, 101}}), 0.0);
    CHECK((calls == std::vector<int>{1}));
    dispatcher.dispatch(model, catalog, reducer.advance(0, {{1, 21, 100}}), 0.0);
    CHECK((calls == std::vector<int>{1, 1}));
  });

  test("VG124 actions: actor destruction retires a pending entry from the same snapshot", [] {
    const Model model{{}, {action_group(1, {"10"})}};
    const Profile profile = action_profile(10, "custom", "local.reward");
    const ProfileCatalog catalog{{profile}, {}};
    ActionDispatcher dispatcher;
    OccupancyReducer reducer;
    const OccupancyContact first{1, 21, 100};
    const OccupancyContact second{1, 22, 100};
    std::vector<ActorId> calls;
    CHECK(dispatcher.bind(profile, {EventKind::Enter, 0.0, 0.0, true},
                          [&](const Event &event, const Profile &) {
      calls.push_back(event.actor);
      if (event.actor != first.actor) return;
      const auto canceled = reducer.cancel_actor(event.step, second.actor);
      CHECK(canceled.size() == 1 && canceled.front().kind == EventKind::Cancel);
      dispatcher.dispatch(model, catalog, canceled, 0.0);
    }));

    dispatcher.dispatch(model, catalog, reducer.advance(0, {first, second}), 0.0);
    CHECK((calls == std::vector<ActorId>{21}));
    dispatcher.dispatch(model, catalog, reducer.advance(1, {first, second}), 1.0);
    CHECK((calls == std::vector<ActorId>{21, 22}));

    dispatcher.dispatch(model, catalog, reducer.cancel_actor(2, second.actor), 2.0);
    dispatcher.dispatch(model, catalog, reducer.advance(2, {first, second}), 2.0);
    CHECK((calls == std::vector<ActorId>{21, 22, 22}));
  });
}
