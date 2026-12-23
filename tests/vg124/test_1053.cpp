// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/save.h"
#include "../../src/editor/vg124/commands.h"
#include "../../src/scene/vg124/runtime.h"
#include "../../src/scene/vg124/save.h"

namespace {
namespace vg = bl::vg124;

void lobby() {
  Editor ed;
  ed.init_headless(1280, 800);
  Scene &scene = ed.scene();
  CHECK(scene.volume_groups.groups.empty());
  auto *parent = scene.create("Lobby parent");
  auto *owner = scene.create("Lobby boxes", parent);
  auto *eye = scene.create("Lobby visitor");
  eye->add<Camera>();
  eye->set_world_position({-1, 2, 2});

  // Fixture owner 10 and actor 200 map to scene IDs. Parts are analytic member IDs.
  for (int i = 0; i < 2; ++i) {
    vg::Member m;
    m.id = i + 1;
    m.owner = owner->id;
    m.half_extents = {2, 2, 2};
    m.local = Mat4::translate({2.f + 4.f * i, 2, 2});
    scene.volume_groups.members.push_back(m);
  }
  ed.volume_commit("Lobby boxes");
  const auto before = vg::save_volumes(scene);
  vg::GroupCommand create;
  create.label = "Lobby";
  create.members = {1, 99};
  CHECK(!vg::apply_group_command(scene.volume_groups, scene.volume_profiles, create).changed);
  CHECK(vg::save_volumes(scene) == before);
  create.members = {1, 2};
  const auto result = vg::apply_group_command(scene.volume_groups, scene.volume_profiles, create);
  CHECK(result.changed && scene.volume_groups.groups.size() == 1);
  if (!result.changed || scene.volume_groups.groups.size() != 1) return;
  auto &group = scene.volume_groups.groups.front();
  group.actors = group.listeners = false;
  group.blend_distance = 1;
  group.profile_keys = {"42"};
  vg::Profile profile;
  profile.id = 42;
  profile.label = "Lobby light";
  profile.purpose = "post_processing";
  profile.fields["exposure"] = 2.0;
  scene.volume_profiles.profiles.push_back(profile);
  CHECK(vg::valid_model(scene.volume_groups) && vg::valid_catalog(scene.volume_profiles));
  ed.volume_commit("Group lobby and assign lighting");
  const auto authored = vg::save_volumes(scene);
  CHECK(!authored.empty() && authored != "invalid");
  const auto saved = save_scene_text(scene);
  ed.command("play");
  CHECK(ed.playing_for_test());
  if (!ed.playing_for_test()) return;

  // Reference 1009 lobby.json. The profile changes at the internal seam.
  constexpr float xs[] = {-1, .5f, 2, 3.75f, 4, 4.25f, 7.5f, 9};
  constexpr double weights[] = {0, .5, 1, 1, 1, 1, .5, 0};
  constexpr double exposure[] = {0, 1, 2, 2, 4, 4, 2, 0};
  auto step = [&](float x) {
    eye->set_world_position({x, 2, 2});
    PlayContext ctx;
    ctx.dt = 1.f / 60;
    scene.update(ctx);
  };
  for (int i = 0; i < 8; ++i) {
    if (i == 4) scene.volume_profiles.profiles.front().fields["exposure"] = 4.0;
    step(xs[i]);
    int events = 0, samples = 0;
    double weight = 0;
    for (const auto &e : vg::volume_events(scene)) {
      if (e.actor != eye->id) continue;
      ++events;
      CHECK(e.group == result.group && e.target == vg::Target::Camera);
      CHECK(e.kind == (i == 1 ? vg::EventKind::Enter : i == 7 ? vg::EventKind::Exit : vg::EventKind::Stay));
    }
    CHECK(events == (i == 0 ? 0 : 1));
    for (const auto &w : vg::volume_runtime(scene).weights) {
      if (w.actor != eye->id) continue;
      ++samples;
      weight = w.weight;
      CHECK(w.group == result.group && w.target == vg::Target::Camera);
      CHECK_NEAR(w.weight, weights[i], 1e-5);
    }
    CHECK(samples == (weights[i] > 0 ? 1 : 0));
    const auto *frame = vg::volume_postfx(scene, eye->id);
    CHECK_NEAR(frame ? frame->exposure : 0, exposure[i], 1e-5);
    std::printf("1053 lobby tick=%d events=%d weight=%g exposure=%g\n", i, events,
                weight, frame ? frame->exposure : 0.0);
  }
  step(2);
  parent->active = false;
  step(2);
  const auto *frame = vg::volume_postfx(scene, eye->id);
  CHECK_NEAR(frame ? frame->exposure : 0, 0, 1e-5);
  CHECK(vg::volume_runtime(scene).weights.empty());
  int cancelled = 0;
  for (const auto &e : vg::volume_events(scene))
    if (e.actor == eye->id && e.group == result.group && e.kind == vg::EventKind::Cancel) ++cancelled;
  CHECK(cancelled == 1);
  ed.command("stop");
  CHECK(!ed.playing_for_test());
  CHECK(vg::save_volumes(ed.scene()) == authored && !ed.scene().volume_runtime);
  ed.command("undo");
  CHECK(vg::save_volumes(ed.scene()) == before);

  Scene restored;
  std::string error;
  CHECK(load_scene_text(saved, restored, error));
  CHECK(vg::save_volumes(restored) == authored && !restored.volume_runtime);
  CHECK(!vg::load_volumes("vg1 truncated", restored, error));
  CHECK(vg::save_volumes(restored) == authored);
  CHECK(vg::load_volumes("", restored, error));
  CHECK(restored.volume_groups.groups.empty() && restored.volume_profiles.profiles.empty());
  CHECK(restored.find_by_name("Lobby boxes") != nullptr);
}

void physical_trigger() {
  const bool jolt = physics_jolt_available();
  std::printf("1053 Jolt=%d\n", int(jolt));
  Scene scene;
  auto *sensor = scene.create("Shared doorway");
  auto *actor = scene.create("Visitor");
  actor->set_local_position({-1, 2, 2});
  actor->add<Rigidbody>()->is_kinematic = true;
  for (auto *object : {sensor, actor}) {
    auto mesh = primitives::cube(1);
    object->add<MeshFilter>()->mesh = mesh;
    ac123::FitInput input;
    input.positions = mesh->positions;
    input.corner_verts = mesh->corner_verts;
    input.face_offsets = mesh->face_offsets;
    ac123::Compound set;
    set.owner = object->id;
    set.source = ac123::geometry_source(input);
    set.moving = object == actor;
    for (int i = 0; i < 2; ++i) {
      ac123::Part part;
      part.id = ++set.high_water;
      part.trigger = !set.moving;
      part.size = Vec3(set.moving ? .2f : 4.f);
      if (set.moving) part.center.z = i ? .25f : -.25f;
      else part.center = {2.f + 4.f * i, 2, 2};
      set.parts.push_back(part);
    }
    auto *compound = object->add<CompoundColliderComponent>();
    CHECK(ac123::encode_compound(set, compound->data));
  }
  vg::Member member;
  member.id = member.part = 1;
  member.owner = sensor->id;
  member.shape = vg::Shape::TriggerPart;
  member.local = Mat4::identity();
  scene.volume_groups.members.push_back(member);
  member.id = member.part = 2;
  scene.volume_groups.members.push_back(member);
  vg::Profile damage{43, "Lobby damage", "damage", 1, "local.lobby", {{"rate", 60.0}}};
  scene.volume_profiles.profiles.push_back(damage);
  for (int id : {101, 100}) {
    vg::Group g;
    g.id = id;
    g.members = {1, 2};
    if (id == 100) g.profile_keys = {"43"};
    scene.volume_groups.groups.push_back(g);
  }
  // Reload the registry before installing local handlers. A saved key cannot bind itself.
  const auto registry = vg::save_volumes(scene);
  std::string error;
  CHECK(vg::load_volumes(registry, scene, error));
  CHECK(vg::save_volumes(scene) == registry);
  PlayContext ctx;
  ctx.dt = 1.f / 60;
  scene.start(ctx);
  auto &actions = vg::volume_runtime(scene).gameplay;
  CHECK(!actions.active());
  CHECK(actions.bind(damage));
  scene.update(ctx);
  CHECK(vg::volume_events(scene).empty());
  CHECK(vg::volume_runtime(scene).physics_available == jolt);
  // At 60 points per second only group 100 contributes one point per occupied tick.
  int tick = 0;
  for (float x : {.5f, 2.f, 3.75f, 4.f, 4.25f, 7.5f, 9.f}) {
    ++tick;
    const auto phase = tick == 1 ? vg::EventKind::Enter : tick == 7 ? vg::EventKind::Exit : vg::EventKind::Stay;
    actor->set_local_position({x, 2, 2});
    scene.update(ctx);
    const auto &actors = actions.samples().actors;
    CHECK(actors.size() == (jolt ? 1u : 0u));
    if (jolt) {
      CHECK(actors.count(actor->id));
      if (actors.count(actor->id)) CHECK_NEAR(actors.at(actor->id).damage, std::min(tick, 6), 1e-5);
    }
    const auto &events = vg::volume_events(scene);
    std::printf("1053 visitor tick=%d events=%zu damage=%g\n", tick, events.size(),
                actors.count(actor->id) ? actors.at(actor->id).damage : 0.0);
    CHECK(events.size() == (jolt ? 2u : 0u));
    for (size_t i = 0; i < events.size(); ++i)
      CHECK(events[i].group == 100 + i && events[i].actor == actor->id && events[i].kind == phase);
  }
}

void shared_trigger() {
  // Two colliders of root 200 report the same trigger in both groups.
  vg::OccupancyReducer reducer;
  const vg::OccupancyContact a{100, 200, 1}, b{101, 200, 1};
  auto check = [&](vg::Id tick, std::vector<vg::OccupancyContact> contacts, vg::EventKind kind) {
    const auto events = reducer.advance(tick, contacts);
    CHECK(events.size() == 2);
    for (size_t i = 0; i < events.size(); ++i) {
      const auto &e = events[i];
      CHECK(e.actor == 200 && e.group == 100 + i && e.step == tick && e.kind == kind);
    }
  };
  check(1, {b, a, a, b}, vg::EventKind::Enter);
  check(2, {a, b}, vg::EventKind::Stay);
  check(3, {}, vg::EventKind::Exit);
  CHECK(reducer.advance(4, {}).empty());
}
} // namespace

void run_vg124_1053_tests() {
  test("Volume Groups: shared AC2 doorway with a compound visitor in Play", physical_trigger);
  test("Volume Groups: lobby exposure across a seam, Stop, Undo and reload", lobby);
  test("Volume Groups: two colliders on one visitor share a trigger across groups", shared_trigger);
}
