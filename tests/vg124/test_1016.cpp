// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/api.h"
#include "../../src/scene/ac123/save.h"
#include "../../src/scene/vg124/contacts.h"

#include <initializer_list>
#include <tuple>

namespace {
using ac123::Part;
using vg124::TriggerPair;
using vg124::physics_trigger_pairs;

constexpr float kStep = 1.f / 60.f;

Part box_part(uint64_t id, Vec3 center, Vec3 size, bool trigger = false) {
  Part part;
  part.id = id;
  part.center = center;
  part.size = size;
  part.trigger = trigger;
  return part;
}

CompoundColliderComponent &write_parts(GameObject &object, std::vector<Part> parts, bool moving = false) {
  auto *mesh_filter = object.get<MeshFilter>();
  if (!mesh_filter) {
    mesh_filter = object.add<MeshFilter>();
    mesh_filter->mesh = primitives::cube(1);
  }
  const auto &mesh = *mesh_filter->mesh;
  ac123::FitInput input;
  input.positions = mesh.positions;
  input.corner_verts = mesh.corner_verts;
  input.face_offsets = mesh.face_offsets;
  ac123::Compound set;
  set.owner = object.id;
  set.source = ac123::geometry_source(input);
  set.moving = moving;
  set.parts = std::move(parts);
  for (const auto &part : set.parts) set.high_water = std::max(set.high_water, part.id);

  auto *component = object.get<CompoundColliderComponent>();
  if (!component) component = object.add<CompoundColliderComponent>();
  CHECK(ac123::encode_compound(set, component->data));
  return *component;
}

GameObject &probe(Scene &scene, Vec3 position, bool kinematic, float size = 0.5f) {
  auto &object = *scene.create("Trigger probe");
  object.set_local_position(position);
  auto *collider = object.add<ColliderComponent>();
  collider->fit = false;
  collider->size = Vec3(size);
  auto *body = object.add<Rigidbody>();
  body->is_kinematic = kinematic;
  body->use_gravity = !kinematic;
  body->bounciness = 0;
  return object;
}

auto pair_key(const TriggerPair &pair) {
  return std::tie(pair.actor, pair.owner, pair.part, pair.layer);
}

void expect_pairs(const std::vector<TriggerPair> &actual, std::initializer_list<TriggerPair> expected) {
  const bool matches = std::equal(actual.begin(), actual.end(), expected.begin(), expected.end(),
                                  [](const TriggerPair &a, const TriggerPair &b) {
                                    return pair_key(a) == pair_key(b);
                                  });
  CHECK(matches);
  if (!matches) {
    for (const auto &p : actual)
      std::printf("      got (%llu, %llu, %llu, %u)\n", static_cast<unsigned long long>(p.actor),
                  static_cast<unsigned long long>(p.owner), static_cast<unsigned long long>(p.part), p.layer);
    for (const auto &p : expected)
      std::printf("      expected (%llu, %llu, %llu, %u)\n", static_cast<unsigned long long>(p.actor),
                  static_cast<unsigned long long>(p.owner), static_cast<unsigned long long>(p.part), p.layer);
  }
}

bool jolt_required() {
  if (physics_jolt_available()) return true;
  std::printf("    skipped (Jolt required)\n");
  return false;
}
}  // namespace

void run_vg124_1016_tests() {
  test("1016: trigger snapshots have stable actor, owner, part and layer order", [] {
    const uint64_t high_part = 0x100000001ULL;
    std::vector<TriggerPair> pairs{
      {20, 10, 1, 0}, {10, 11, 1, 0}, {10, 10, high_part, 31}, {10, 10, 1, 0},
      {10, 10, 1, 2}, {10, 10, 1, 0}, {0, 10, 1, 0}, {10, 0, 1, 0}, {10, 10, 0, 0},
      {10, 10, 1, 32},
    };
    vg124::normalize_trigger_pairs(pairs);
    expect_pairs(pairs, {{10, 10, 1, 0}, {10, 10, 1, 2}, {10, 10, high_part, 31}, {10, 11, 1, 0},
                         {20, 10, 1, 0}});
  });

  test("1016: a compound actor crosses the lobby seam with one contact per trigger part", [] {
    if (!jolt_required()) return;
    Scene scene;
    auto &owner = *scene.create("Lobby");
    // Round 1009 lobby.json has adjacent [0,4] and [4,8] metre boxes along X.
    write_parts(owner, {box_part(2, {6, 2, 2}, Vec3(4), true), box_part(1, {2, 2, 2}, Vec3(4), true)});
    auto &actor = *scene.create("Lobby walker");
    actor.set_local_position({-1, 2, 2});
    actor.add<Rigidbody>()->is_kinematic = true;
    // Both leaves hit each occupied trigger. The snapshot counts the actor once per part.
    write_parts(actor, {box_part(1, {0, 0, -0.2f}, Vec3(0.2f)), box_part(2, {0, 0, 0.2f}, Vec3(0.2f))}, true);
    auto world = physics_create(scene);
    CHECK(world);
    if (!world) return;
    expect_pairs(physics_trigger_pairs(*world), {});

    const TriggerPair west{actor.id, owner.id, 1, 0};
    const TriggerPair east{actor.id, owner.id, 2, 0};
    const auto walk = [&](float x, std::initializer_list<TriggerPair> expected) {
      actor.set_local_position({x, 2, 2});
      physics_world_step(*world, kStep);
      expect_pairs(physics_trigger_pairs(*world), expected);
    };
    walk(-1, {});
    walk(0.5f, {west});
    walk(2, {west});
    walk(3.75f, {west});
    walk(4, {west, east});
    expect_pairs(physics_trigger_pairs(*world), {west, east});
    walk(4.25f, {east});
    walk(7.5f, {east});
    walk(9, {});
  });

  test("1016: resting bodies keep their trigger overlaps and legacy solids still support both bodies", [] {
    if (!jolt_required()) return;
    Scene scene;
    auto &floor = *scene.create("Legacy explicit floor");
    floor.set_local_position({0, -0.5f, 0});
    auto *solid = floor.add<ColliderComponent>();
    solid->fit = false;
    solid->size = {8, 1, 4};
    auto &owner = *scene.create("One-sided trigger");
    write_parts(owner, {box_part(6, {-2, 0.5f, 0}, Vec3(1), true)});
    auto &inside = probe(scene, {-2, 3, 0}, false);
    auto &outside = probe(scene, {2, 3, 0}, false);
    scene.physics = physics_create(scene);
    CHECK(scene.physics);
    if (!scene.physics) return;

    for (int i = 0; i < 90; ++i) physics_world_step(*scene.physics, kStep);
    bool kept_overlap = true;
    for (int i = 0; i < 180; ++i) {
      physics_world_step(*scene.physics, kStep);
      const auto &pairs = physics_trigger_pairs(*scene.physics);
      kept_overlap &= pairs.size() == 1 && pairs.front().actor == inside.id &&
                      pairs.front().owner == owner.id && pairs.front().part == 6;
    }
    CHECK(kept_overlap);
    expect_pairs(physics_trigger_pairs(*scene.physics), {{inside.id, owner.id, 6, 0}});
    CHECK_NEAR(inside.world_position().y, 0.25f, 0.05f);
    CHECK_NEAR(outside.world_position().y, 0.25f, 0.05f);
    CHECK_NEAR(length(inside.get<Rigidbody>()->velocity), 0, 1e-3f);
    const auto authored = owner.get<CompoundColliderComponent>()->data;
    owner.get<CompoundColliderComponent>()->triggers_enabled = false;
    physics_refresh_components(scene);
    physics_world_step(*scene.physics, kStep);
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
    CHECK(owner.get<CompoundColliderComponent>()->data == authored);
  });

  test("1016: edited shapes and rebuilt worlds report current owner and full-width part IDs", [] {
    if (!jolt_required()) return;
    Scene scene;
    auto &actor = probe(scene, {0, 0, 0}, true);
    auto *owner = scene.create("First trigger owner");
    auto part = box_part(7, {0, 0, 0}, Vec3(1), true);
    write_parts(*owner, {part});
    scene.physics = physics_create(scene);
    CHECK(scene.physics);
    if (!scene.physics) return;
    const auto step = [&] { physics_world_step(*scene.physics, kStep); };
    step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, owner->id, 7, 0}});

    part.id = 0x1234567800000007ULL;
    write_parts(*owner, {part});
    physics_refresh_components(scene);
    step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, owner->id, part.id, 0}});
    part.center.x = 1.5f;
    write_parts(*owner, {part});
    physics_refresh_components(scene);
    step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {});

    actor.get<ColliderComponent>()->size.x = 3;
    physics_refresh_components(scene);
    step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, owner->id, part.id, 0}});

    auto previous_world = scene.physics;
    const uint64_t previous_owner = owner->id;
    scene.destroy(owner);
    auto &replacement = *scene.create("Replacement trigger owner");
    part.id = 0xabcdef0100000007ULL;
    write_parts(replacement, {part});
    physics_refresh_components(scene);
    CHECK(scene.physics != previous_world && replacement.id != previous_owner);
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
    step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, replacement.id, part.id, 0}});
  });

  test("1016: both authored masks gate overlaps and stale or invalid parts leave their saved data intact", [] {
    if (!jolt_required()) return;
    Scene scene;
    auto &owner = *scene.create("Masked trigger");
    auto trigger = box_part(1, {}, Vec3(1), true);
    trigger.layer = 31;
    trigger.mask = uint32_t(1) << 30;
    auto &component = write_parts(owner, {trigger});
    auto &actor = *scene.create("Masked actor");
    actor.add<Rigidbody>()->is_kinematic = true;
    auto shape = box_part(1, {}, Vec3(0.5f));
    shape.layer = 30;
    shape.mask = uint32_t(1) << 31;
    write_parts(actor, {shape}, true);
    scene.physics = physics_create(scene);
    CHECK(scene.physics);
    if (!scene.physics) return;
    const auto refresh_step = [&] {
      physics_refresh_components(scene);
      physics_world_step(*scene.physics, kStep);
    };
    refresh_step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, owner.id, 1, 30}});

    shape.mask = 1;
    write_parts(actor, {shape}, true);
    refresh_step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
    shape.mask = uint32_t(1) << 31;
    write_parts(actor, {shape}, true);
    trigger.mask = uint32_t(1) << 31;
    write_parts(owner, {trigger});
    refresh_step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
    trigger.mask = uint32_t(1) << 30;
    write_parts(owner, {trigger});
    refresh_step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, owner.id, 1, 30}});

    const auto saved = component.data;
    owner.get<MeshFilter>()->mesh = primitives::cube(2);
    refresh_step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
    CHECK(component.data == saved);
    component.data = "cc2 invalid";
    refresh_step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
    CHECK(component.data == "cc2 invalid");
    owner.remove_component(&component);
    refresh_step();
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
  });

  test("1016: inherited scale refreshes a kinematic collider without rebuilding for an unused radius", [] {
    if (!jolt_required()) return;
    Scene scene;
    auto &parent = *scene.create("Probe parent");
    auto &actor = probe(scene, {}, true);
    scene.set_parent(&actor, &parent, -1, false);
    actor.get<ColliderComponent>()->radius = kNaN;
    auto &owner = *scene.create("Trigger beyond the unscaled probe");
    write_parts(owner, {box_part(1, {1, 0, 0}, Vec3(0.4f), true)});
    scene.physics = physics_create(scene);
    CHECK(scene.physics);
    if (!scene.physics) return;

    const auto unscaled_world = scene.physics;
    physics_world_step(*scene.physics, kStep);
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
    physics_refresh_components(scene);
    CHECK(scene.physics == unscaled_world);
    parent.set_local_scale({4, 1, 1});
    physics_refresh_components(scene);
    physics_world_step(*scene.physics, kStep);
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, owner.id, 1, 0}});
    parent.set_local_scale(Vec3(1));
    physics_refresh_components(scene);
    physics_world_step(*scene.physics, kStep);
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
  });

  test("1016: changing a shape weight withdraws stale contacts without changing the saved trigger", [] {
    if (!jolt_required()) return;
    Scene scene;
    auto &owner = *scene.create("Trigger with shaped source");
    auto &component = write_parts(owner, {box_part(1, {}, Vec3(1), true)});
    auto &base = mesh_make_mutable(owner.get<MeshFilter>()->mesh);
    ShapeKey widen{"Widen", std::vector<Vec3>(base->vert_count())};
    for (size_t i = 0; i < base->vert_count(); ++i)
      if (base->positions[i].x > 0) widen.delta[i] = {0.5f, 0, 0};
    base->shape_keys.push_back(std::move(widen));
    auto *renderer = owner.add<MeshRenderer>();
    auto &actor = probe(scene, {}, true);
    scene.physics = physics_create(scene);
    CHECK(scene.physics);
    if (!scene.physics) return;
    const auto authored = component.data;
    physics_world_step(*scene.physics, kStep);
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, owner.id, 1, 0}});

    renderer->shape_weights = {{"Widen", 1.f}};
    physics_refresh_components(scene);
    physics_world_step(*scene.physics, kStep);
    expect_pairs(physics_trigger_pairs(*scene.physics), {});
    CHECK(component.data == authored);

    renderer->shape_weights.front().second = 0;
    physics_refresh_components(scene);
    physics_world_step(*scene.physics, kStep);
    expect_pairs(physics_trigger_pairs(*scene.physics), {{actor.id, owner.id, 1, 0}});
    CHECK(component.data == authored);
  });

  test("1016: a sensor stays non-solid with or without native physics", [] {
    Scene scene;
    auto &owner = *scene.create("Visible trigger only");
    write_parts(owner, {box_part(1, {0, 0, 0}, {6, 2, 6}, true)});
    owner.add<MeshRenderer>();
    auto &actor = probe(scene, {0, 3, 0}, false);
    auto world = physics_create(scene);
    CHECK(bool(world) == physics_jolt_available());
    if (!world) {
      for (int i = 0; i < 100; ++i) physics_step(scene, kStep);
      CHECK(actor.world_position().y < -2);
      return;
    }
    bool overlapped = false;
    for (int i = 0; i < 100; ++i) {
      physics_world_step(*world, kStep);
      overlapped |= !physics_trigger_pairs(*world).empty();
    }
    CHECK(overlapped);
    CHECK(actor.world_position().y < -2);
    expect_pairs(physics_trigger_pairs(*world), {});
  });
}
