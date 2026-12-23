// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/runtime.h"
#include "../../src/scene/vg124/save.h"
#include "../../src/scene/ac123/api.h"
#include "../../src/scene/ac123/save.h"
#include <set>

namespace {
namespace vg = bl::vg124;

void two_rooms(Scene &scene) {
  vg::Member left, right;
  left.id = 10;
  left.owner = scene.create("West")->id;
  auto *east = scene.create("East");
  east->set_local_position({0.8f, 0, 0});
  right.id = 11;
  right.owner = east->id;
  vg::Group group;
  group.id = 42;
  group.members = {left.id, right.id};
  group.listeners = false;
  scene.volume_groups.members = {left, right};
  scene.volume_groups.groups = {group};
}

void one_event(const Scene &scene, vg::ActorId actor, vg::Target target, vg::EventKind kind) {
  const auto &events = vg::volume_events(scene);
  CHECK(events.size() == 1);
  if (events.empty()) return;
  CHECK(events.front().group == 42);
  CHECK(events.front().actor == actor);
  CHECK(events.front().target == target);
  CHECK(events.front().kind == kind);
}
} // namespace

void run_vg124_1020_tests() {
  test("Leaving a live room while another overlapping room unloads is a real exit", [] {
    Scene scene;
    two_rooms(scene);
    auto sample = [&](float x) { vg::sample_volumes(scene, {{123, {x, 0, 0}, vg::Target::Camera}}, .1f); };
    sample(.4f);
    one_event(scene, 123, vg::Target::Camera, vg::EventKind::Enter);
    scene.volume_groups.members.front().enabled = false;
    sample(3);
    one_event(scene, 123, vg::Target::Camera, vg::EventKind::Exit);
    sample(.8f);
    scene.volume_groups.members.back().enabled = false;
    sample(3);
    one_event(scene, 123, vg::Target::Camera, vg::EventKind::Cancel);
  });

  test("Rotated adjacent rooms retain full weight across the shared wall", [] {
    Scene scene;
    two_rooms(scene);
    const Quat q = Quat::euler({0, 45, 0});
    auto &model = scene.volume_groups;
    model.groups.front().blend_distance = .4f;
    scene.find(model.members[1].owner)->set_local_position(q.rotate({1, 0, 0}));
    for (auto &member : model.members) member.local = Mat4::rotate(q);
    vg::sample_volumes(scene, {{123, q.rotate({.5f, 0, 0}), vg::Target::Camera}}, .1f);
    const auto &weights = vg::volume_runtime(scene).weights;
    CHECK(weights.size() == 1);
    if (!weights.empty()) CHECK_NEAR(weights.front().weight, 1.0, 1e-5);
  });
  test("Disabling a group after camera exit cancels a pending exposure fade", [] {
    Scene scene;
    two_rooms(scene);
    auto &group = scene.volume_groups.groups.front();
    group.transition_seconds = 1;
    group.profile_keys = {"21"};
    vg::Profile profile;
    profile.id = 21;
    profile.purpose = "post_processing";
    profile.fields["exposure"] = 2.0;
    scene.volume_profiles.profiles.push_back(profile);
    auto sample = [&](float x, float dt) {
      vg::sample_volumes(scene, {{123, {x, 0, 0}, vg::Target::Camera}}, dt);
      const auto *frame = vg::volume_postfx(scene, 123);
      CHECK(frame);
      return frame ? frame->exposure : -1.;
    };
    CHECK(sample(0, 1) > 0);
    CHECK(sample(3, .1f) > 0);
    group.enabled = false;
    CHECK(sample(3, .1f) == 0);
    group.enabled = true;
    CHECK(sample(0, 1) > 0);
    CHECK(sample(3, .1f) > 0);
    group.profile_keys.clear();
    CHECK(sample(3, .1f) == 0);
  });
  test("Play camera crosses two boxes with one entry and restarts inside cleanly", [] {
    Scene edit;
    two_rooms(edit);
    auto *eye = edit.create("Main Camera");
    eye->add<Camera>();
    auto play = edit.clone();
    auto *camera = play->find(eye->id);
    CHECK(camera && camera->camera());
    if (!camera) return;
    PlayContext ctx;
    ctx.dt = 1.f / 60;
    play->start(ctx);
    auto visit = [&](float x, vg::EventKind kind) {
      camera->set_local_position({x, 0, 0});
      play->update(ctx);
      one_event(*play, eye->id, vg::Target::Camera, kind);
    };
    visit(0, vg::EventKind::Enter);
    CHECK(vg::volume_postfx(*play, eye->id));
    CHECK(play->volume_runtime && play->volume_runtime->listener.actor == eye->id);
    if (!physics_jolt_available()) CHECK(play->volume_runtime && !play->volume_runtime->physics_available);
    visit(0.4f, vg::EventKind::Stay);
    CHECK(play->volume_runtime && play->volume_runtime->weights.size() == 1);
    visit(0.8f, vg::EventKind::Stay);
    visit(2, vg::EventKind::Exit);
    visit(0.8f, vg::EventKind::Enter);
    vg::stop_volumes(*play);
    CHECK(!play->volume_runtime && vg::volume_events(*play).empty());
    CHECK(!vg::volume_postfx(*play, eye->id));
    play->start(ctx);
    visit(0.8f, vg::EventKind::Enter);
    CHECK(!edit.volume_runtime && eye->world_position().x == 0);
  });

  test("Analytic actor preview leaves saved data and cloned sessions untouched", [] {
    Scene scene;
    two_rooms(scene);
    const auto saved = vg::save_volumes(scene);
    CHECK(!saved.empty() && saved != "invalid");
    vg::sample_volumes(scene, {{77, {0, 0, 0}}}, 0.01f);
    one_event(scene, 77, vg::Target::Actor, vg::EventKind::Enter);
    CHECK(scene.volume_runtime && !scene.volume_runtime->physics_available);
    CHECK(scene.volume_runtime && scene.volume_runtime->reports.empty());
    CHECK(vg::save_volumes(scene) == saved);
    auto clone = scene.clone();
    CHECK(!clone->volume_runtime && vg::save_volumes(*clone) == saved);
    if (clone->volume_groups.groups.empty()) return;
    clone->volume_groups.groups.front().enabled = false;
    CHECK(vg::save_volumes(scene) == saved);
    vg::sample_volumes(*clone, {{77, {0, 0, 0}}}, 0.01f);
    CHECK(vg::volume_events(*clone).empty());
  });

  test("Restored actor occupancy stays quiet until departure and re-entry", [] {
    Scene scene;
    two_rooms(scene);
    auto *actor = scene.create("Visitor");
    actor->add<Rigidbody>()->is_kinematic = true;
    auto &runtime = vg::volume_runtime(scene);
    int entries = 0;
    vg::Profile reward{10, "Reward", "custom", 1, "local.reward", {}};
    scene.volume_profiles.profiles.push_back(reward);
    scene.volume_groups.groups.front().profile_keys = {"10"};
    CHECK(runtime.actions.bind(reward, {}, [&](const vg::Event &, const vg::Profile &) { ++entries; }));
    runtime.restoring = true;
    vg::step_volumes(scene, 0.01f);
    one_event(scene, actor->id, vg::Target::Actor, vg::EventKind::Stay);
    CHECK(!runtime.restoring && entries == 0);
    actor->set_local_position({3, 0, 0});
    vg::step_volumes(scene, 0.01f);
    one_event(scene, actor->id, vg::Target::Actor, vg::EventKind::Exit);
    actor->set_local_position({0, 0, 0});
    vg::step_volumes(scene, 0.01f);
    one_event(scene, actor->id, vg::Target::Actor, vg::EventKind::Enter);
    CHECK(entries == 1);
    actor->active = false;
    vg::step_volumes(scene, 0.01f);
    one_event(scene, actor->id, vg::Target::Actor, vg::EventKind::Cancel);
  });

  test("Environment chooses the enabled player over a disabled controller on a rigidbody", [] {
    Scene scene;
    two_rooms(scene);
    auto *other = scene.create("Other");
    other->add<Rigidbody>();
    other->add<PlayerController>()->enabled = false;
    auto *player = scene.create("Player");
    player->add<PlayerController>();
    vg::step_volumes(scene, 0.01f);
    CHECK(scene.volume_runtime && scene.volume_runtime->body == player->id);
    player->active = false;
    vg::step_volumes(scene, 0.01f);
    CHECK(scene.volume_runtime && scene.volume_runtime->body == other->id);
  });

  test("Missing room owner cancels occupancy and invalid duplicate IDs stay inert", [] {
    Scene scene;
    two_rooms(scene);
    auto preview = [&] { vg::sample_volumes(scene, {{77, {0, 0, 0}}}, 0.01f); };
    preview();
    one_event(scene, 77, vg::Target::Actor, vg::EventKind::Enter);
    auto &members = scene.volume_groups.members;
    const auto owner = members.front().owner;
    members.front().owner = scene.next_id();
    auto missing = members.front().owner;
    CHECK(scene.create("Unrelated")->id != missing);
    preview();
    one_event(scene, 77, vg::Target::Actor, vg::EventKind::Cancel);
    CHECK(members.front().owner == missing);
    members.front().owner = owner;
    members.back().id = members.front().id;
    preview();
    CHECK(vg::volume_events(scene).empty());
    CHECK(members.size() == 2 && members.front().id == members.back().id);
  });

  test("Layer three trigger departure exits but stale parts and geometry cancel", [] {
    Scene scene;
    auto *sensor = scene.create("Door");
    auto *actor = scene.create("Visitor");
    actor->add<Rigidbody>()->is_kinematic = true;
    for (auto *object : {sensor, actor}) {
      auto mesh = primitives::cube(1);
      object->add<MeshFilter>()->mesh = mesh;
      ac123::FitInput input;
      input.positions = mesh->positions;
      input.face_offsets = mesh->face_offsets;
      input.corner_verts = mesh->corner_verts;
      ac123::Compound set;
      set.owner = object->id;
      set.source = ac123::geometry_source(input);
      set.moving = object == actor;
      ac123::Part part;
      part.id = set.high_water = 1;
      part.trigger = object == sensor;
      part.size = Vec3(part.trigger ? 4.f : .5f);
      if (set.moving) part.layer = 3;
      set.parts.push_back(part);
      auto *component = object->add<CompoundColliderComponent>();
      CHECK(ac123::encode_compound(set, component->data));
    }
    vg::Member m;
    m.id = m.part = 1;
    m.shape = vg::Shape::TriggerPart;
    m.owner = sensor->id;
    vg::Group group;
    group.id = 42;
    group.layer_mask = 1u << 3;
    group.members = {1};
    scene.volume_groups.members = {m};
    scene.volume_groups.groups = {group};
    PlayContext ctx;
    ctx.dt = 1.f / 60;
    scene.start(ctx);
    auto visit = [&](float x, vg::EventKind kind) {
      actor->set_local_position({x, 0, 0});
      scene.update(ctx);
      if (physics_jolt_available()) one_event(scene, actor->id, vg::Target::Actor, kind);
      else CHECK(vg::volume_events(scene).empty());
    };
    visit(0, vg::EventKind::Enter);
    visit(5, vg::EventKind::Exit);
    visit(0, vg::EventKind::Enter);
    scene.volume_groups.members.front().part = 2;
    visit(0, vg::EventKind::Cancel);
    scene.volume_groups.members.front().part = 1;
    visit(0, vg::EventKind::Enter);
    scene.volume_groups.members.front().source_revision = 1;
    visit(0, vg::EventKind::Cancel);
  });

  test("Duplicating both owners creates one independent group and clear restores an empty scene", [] {
    Scene scene;
    PlayContext ctx;
    ctx.dt = 0.01f;
    scene.update(ctx);
    CHECK(vg::volume_events(scene).empty() && vg::save_volumes(scene).empty());
    two_rooms(scene);
    auto &model = scene.volume_groups;
    auto copies = scene.duplicate_many({scene.find(model.members[0].owner), scene.find(model.members[1].owner)});
    CHECK(copies.size() == 2);
    CHECK(vg::valid_model(model) && model.groups.size() == 2 && model.members.size() == 4);
    if (copies.size() != 2 || model.groups.size() != 2) return;
    CHECK(model.groups.back().id != 42 && model.groups.back().members.size() == 2);
    std::set<vg::OwnerId> owners;
    for (auto id : model.groups.back().members) {
      const auto *m = vg::find_member(model, id);
      CHECK(m && id != 10 && id != 11);
      if (m) owners.insert(m->owner);
    }
    CHECK(owners.size() == 2 && owners.count(copies[0]->id) && owners.count(copies[1]->id));
    vg::sample_volumes(scene, {{77, {0, 0, 0}}}, 0.01f);
    scene.clear();
    CHECK(!scene.volume_runtime && scene.volume_groups.groups.empty() && scene.volume_groups.members.empty());
    CHECK(vg::save_volumes(scene).empty());
  });
}
