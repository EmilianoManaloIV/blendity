// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/trace.h"
#include "../../src/scene/vg124/runtime.h"

void run_vg124_1025_tests() {
  using namespace bl::vg124;

  test("Trace probe crosses overlapping volumes in both directions without triggering actions", [] {
    Scene scene;
    const auto owner = scene.create("Probe region")->id;
    Member member;
    member.id = 1;
    member.owner = owner;
    scene.volume_groups.members = {member};

    Group first;
    first.id = 2;
    first.members = {1};
    first.priority = 7;
    first.profile_keys = {"42"};
    Group second = first;
    second.id = 3;
    second.priority = first.priority;
    scene.volume_groups.groups = {second, first};

    Profile profile;
    profile.id = 42;
    profile.purpose = "custom";
    profile.key = "trace_safety";
    scene.volume_profiles.profiles = {profile};
    auto &runtime = volume_runtime(scene);
    int calls = 0;
    CHECK(runtime.actions.bind(profile, {}, [&](const Event &, const Profile &) { ++calls; }));

    ProbeState probe;
    auto sample = [&](float cursor) {
      return scrub_probe(scene, probe, {-2, 0, 0}, {2, 0, 0}, cursor, Target::Actor);
    };
    auto outside = sample(0);
    CHECK(outside.valid);
    CHECK(outside.groups.empty());
    auto entered = sample(0.5f);
    CHECK(entered.groups.size() == 2);
    if (entered.groups.size() == 2) {
      CHECK(entered.groups.front().winner == 2);
      CHECK(entered.groups.front().winning_priority == 7);
      CHECK(entered.groups.front().weight == 1);
    }
    CHECK(entered.events.size() == 2 && entered.events.front().kind == EventKind::Enter);
    auto exited = sample(1);
    CHECK(exited.groups.empty());
    CHECK(exited.events.size() == 2 && exited.events.front().kind == EventKind::Exit);
    auto reverse = sample(0.5f);
    CHECK(reverse.events.size() == 2 && reverse.events.front().kind == EventKind::Enter);
    CHECK(calls == 0);
    CHECK(runtime.step == 0);
    CHECK(runtime.events.empty());

    const auto reports = runtime.actions.dispatch(scene.volume_groups, scene.volume_profiles,
                                                  reverse.events, 1);
    CHECK(reports.size() == 2);
    CHECK(calls == 2);
  });

  test("Trace probe accepts old empty scenes and ignores unresolved or disabled members", [] {
    Scene scene;
    ProbeState probe;
    auto sample = [&] { return scrub_probe(scene, probe, {}, {}, 0, Target::Listener); };
    CHECK(sample().valid);
    CHECK(sample().groups.empty());
    CHECK(!scene.volume_runtime);

    Member member;
    member.id = 1;
    member.owner = 9999;
    scene.volume_groups.members = {member};
    Group group;
    group.id = 5;
    group.members = {1, 2};
    scene.volume_groups.groups = {group};
    CHECK(sample().valid);
    CHECK(sample().groups.empty());
    CHECK(scene.volume_groups.groups.front().members.size() == 2);
    CHECK(scene.volume_groups.members.front().owner == 9999);

    auto &disabled = scene.volume_groups.members.front();
    disabled.owner = scene.create("Disabled analytic volume")->id;
    disabled.enabled = false;
    CHECK(sample().groups.empty());

    const auto invalid = scrub_probe(scene, probe, {}, {}, std::numeric_limits<float>::quiet_NaN(),
                                     Target::Listener);
    CHECK(!invalid.valid);
    CHECK(invalid.events.empty());
  });

  test("Trace preserves dispatch status and cancellation once and bounds history", [] {
    Scene scene;
    Group group;
    group.id = 11;
    group.priority = 3;
    scene.volume_groups.groups.push_back(group);
    auto &runtime = volume_runtime(scene);
    TraceState state;
    const Event enter{11, 23, EventKind::Enter, 1, Target::Actor};
    runtime.events = {enter};
    runtime.reports = {{enter, "42", ActionStatus::Suppressed}};
    runtime.weights = {{11, 23, Target::Actor, 0.5, 0.75}};
    capture_trace(scene, state);
    capture_trace(scene, state);
    CHECK(state.history.size() == 1);
    if (state.history.size() == 1) {
      const TraceEntry &entry = state.history.front();
      CHECK(entry.weight == 0.75);
      CHECK(entry.winner == 11);
      CHECK(entry.reports.size() == 1);
      CHECK(!entry.reports.empty() && entry.reports.front().status == ActionStatus::Suppressed);
    }

    runtime.weights.clear();
    runtime.reports.clear();
    runtime.events = {{11, 23, EventKind::Cancel, 1, Target::Actor}};
    capture_trace(scene, state);
    capture_trace(scene, state);
    CHECK(state.history.size() == 2 && state.history.back().event.kind == EventKind::Cancel);
    CHECK(state.history.size() == 2 && state.history.back().weight == 0);

    for (Id step = 2; step <= trace_history_limit + 2; ++step) {
      runtime.events = {{11, 23, EventKind::Stay, step, Target::Actor}};
      capture_trace(scene, state);
    }
    CHECK(state.history.size() == trace_history_limit);
    CHECK(!state.history.empty() && state.history.front().event.step == 3);
    CHECK(!state.history.empty() && state.history.back().event.step == trace_history_limit + 2);
  });

  test("Trace preserves genuine Play outcomes while scrubbing leaves gameplay untouched", [] {
    Scene scene;
    Member room;
    room.id = 1;
    room.owner = scene.create("Gameplay region")->id;
    scene.volume_groups.members = {room};
    Group group;
    group.id = 7;
    group.members = {room.id};
    group.profile_keys = {"41", "42", "43"};
    scene.volume_groups.groups = {group};

    Profile damage;
    damage.id = 41;
    damage.purpose = "damage";
    damage.key = "trace_damage";
    damage.fields = {{"rate", 8.0}, {"interval", 0.25}};
    Profile checkpoint;
    checkpoint.id = 42;
    checkpoint.purpose = "checkpoint";
    checkpoint.key = "trace_checkpoint";
    Profile custom;
    custom.id = 43;
    custom.purpose = "custom";
    custom.key = "trace_custom";
    scene.volume_profiles.profiles = {damage, checkpoint, custom};

    auto *actor = scene.create("Gameplay actor");
    actor->add<Rigidbody>()->is_kinematic = true;
    auto &runtime = volume_runtime(scene);
    int calls = 0;
    CHECK(runtime.gameplay.bind(damage));
    CHECK(runtime.gameplay.bind(checkpoint));
    CHECK(runtime.actions.bind(custom, {}, [&](const Event &, const Profile &) { ++calls; }));

    ProbeState probe;
    auto sample = [&](float cursor) {
      return scrub_probe(scene, probe, {-2, 0, 0}, {2, 0, 0}, cursor, Target::Actor);
    };
    CHECK(sample(0).groups.empty());
    const auto entered = sample(0.5f);
    CHECK(entered.events.size() == 1 && entered.events.front().kind == EventKind::Enter);
    CHECK(sample(1).groups.empty());
    CHECK(calls == 0);
    CHECK(runtime.gameplay.samples().actors.empty());
    CHECK(runtime.step == 0 && runtime.events.empty());

    TraceState trace;
    step_volumes(scene, 0.25f);
    capture_trace(scene, trace);
    step_volumes(scene, 0.25f);
    capture_trace(scene, trace);
    CHECK(calls == 1);
    const auto &actors = runtime.gameplay.samples().actors;
    CHECK(actors.count(actor->id) == 1);
    if (actors.count(actor->id)) {
      CHECK_NEAR(actors.at(actor->id).damage, 4.0, 1e-9);
      CHECK(actors.at(actor->id).checkpoint == group.id);
      CHECK(actors.at(actor->id).checkpoints == 1);
    }

    CHECK(trace.history.size() == 2);
    if (trace.history.size() != 2) return;
    const TraceEntry &first = trace.history.front();
    const TraceEntry &last = trace.history.back();
    CHECK(first.gameplay.has_value() && last.gameplay.has_value());
    if (first.gameplay && last.gameplay) {
      CHECK_NEAR(first.gameplay->damage, 2.0, 1e-9);
      CHECK_NEAR(last.gameplay->damage, 4.0, 1e-9);
      CHECK(first.gameplay->healing == 0 && last.gameplay->healing == 0);
      CHECK(first.gameplay->checkpoints == 1 && last.gameplay->checkpoints == 1);
      CHECK(first.gameplay->checkpoint == group.id && last.gameplay->checkpoint == group.id);
    }
    CHECK(first.event.actor == actor->id && first.event.group == group.id);
    CHECK(first.event.kind == EventKind::Enter);
    CHECK(std::any_of(first.reports.begin(), first.reports.end(), [](const ActionReport &report) {
      return report.profile_key == "43" && report.status == ActionStatus::Invoked;
    }));
    CHECK(last.event.kind == EventKind::Stay && last.event.target == Target::Actor);
    CHECK(std::any_of(last.reports.begin(), last.reports.end(), [](const ActionReport &report) {
      return report.profile_key == "43" && report.status == ActionStatus::Suppressed;
    }));
  });

  test("Trace probe applies target and layer filters before choosing a weighted winner", [] {
    Scene scene;
    Member room;
    room.id = 1;
    room.owner = scene.create("Filtered region")->id;
    scene.volume_groups.members = {room};
    Group camera;
    camera.id = 2;
    camera.members = {room.id};
    camera.actors = false;
    camera.listeners = false;
    camera.layer_mask = 1u << 31;
    camera.priority = -5;
    camera.weight = 0.5f;
    camera.blend_distance = 1.0f;
    Group silent = camera;
    silent.id = 3;
    silent.priority = 12;
    silent.weight = 0.0f;
    Group listener = camera;
    listener.id = 4;
    listener.cameras = false;
    listener.listeners = true;
    scene.volume_groups.groups = {camera, silent, listener};

    ProbeState probe;
    auto sample = [&](Target target, std::uint32_t layer) {
      return scrub_probe(scene, probe, {-2, 0, 0}, {2, 0, 0}, 0.5f, target, layer);
    };
    CHECK(sample(Target::Actor, 31).groups.empty());
    CHECK(sample(Target::Camera, 0).groups.empty());
    CHECK(!sample(Target::Camera, 32).valid);
    const auto cameras = sample(Target::Camera, 31);
    CHECK(cameras.valid && cameras.groups.size() == 2);
    for (const TraceEntry &entry : cameras.groups) {
      CHECK(entry.event.target == Target::Camera);
      CHECK(entry.winner == camera.id && entry.winning_priority == -5);
      CHECK_NEAR(entry.weight, entry.event.group == camera.id ? 0.25 : 0.0, 1e-9);
    }
    const auto listeners = sample(Target::Listener, 31);
    CHECK(listeners.valid && listeners.groups.size() == 1);
    CHECK(!listeners.groups.empty() && listeners.groups.front().event.group == listener.id);
    CHECK(!scene.volume_runtime);
  });

  test("Trace from another scene clears as soon as an empty scene is opened", [] {
    Scene previous;
    volume_runtime(previous).events = {{11, 23, EventKind::Enter, 5, Target::Actor}};
    TraceState state;
    capture_trace(previous, state);
    CHECK(state.history.size() == 1);

    Scene next;
    capture_trace(next, state);
    CHECK(state.history.empty());
    CHECK(!next.volume_runtime);

    volume_runtime(next).events = {{11, 23, EventKind::Enter, 1, Target::Actor}};
    capture_trace(next, state);
    CHECK(state.history.size() == 1 && state.history.front().event.step == 1);
  });
}
