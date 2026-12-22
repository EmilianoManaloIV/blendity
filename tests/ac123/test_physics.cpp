// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/platform/platform.h"
#include "../../src/scene/ac123/physics.h"
#include "../../src/scene/ac123/save.h"

namespace {
using namespace bl::ac123;

Compound unit_box() {
  Compound set;
  set.owner = set.source = set.high_water = 1;
  Part p;
  p.id = 1;
  p.size = Vec3(1);
  set.parts.push_back(p);
  return set;
}

GameObject *saved_box(Scene &scene, Compound set) {
  auto *g = scene.create("Physics fixture");
  auto mesh = primitives::cube(1);
  g->add<MeshFilter>()->mesh = mesh;
  FitInput input;
  input.positions = mesh->positions;
  input.corner_verts = mesh->corner_verts;
  input.face_offsets = mesh->face_offsets;
  set.owner = g->id;
  set.source = geometry_source(input);
  CHECK(encode_compound(set, g->add<CompoundColliderComponent>()->data));
  return g;
}

Compound floor_with_sensor() {
  auto set = unit_box();
  set.parts.front().manual = true;
  set.parts.front().locked = true;
  Part sensor;
  sensor.id = set.high_water = 2;
  sensor.center.y = 1.5f;
  sensor.size = {1, 0.5f, 1};
  sensor.trigger = true;
  set.parts.push_back(sensor);
  return set;
}

void drop(bool sensor, uint32_t mask, bool stale = false) {
  Scene scene;
  auto floor = unit_box();
  floor.parts.front().trigger = sensor;
  floor.parts.front().mask = mask;
  floor.parts.front().layer = 31;
  floor.parts.front().material = "floor";
  auto *ground = saved_box(scene, floor);
  ground->set_local_scale({6, 2, 6});
  if (stale) ground->get<MeshFilter>()->mesh = primitives::cube(2);
  auto moving = unit_box();
  moving.moving = true;
  auto *g = saved_box(scene, moving);
  g->set_local_position({0, 3, 0});
  auto *rb = g->add<Rigidbody>();
  rb->mass = 6;
  rb->bounciness = 0;
  PhysicsDefaults defaults;
  defaults.materials["floor"] = {0.7f, 0};
  auto world = physics_create_with_defaults(scene, defaults);
  if (!physics_jolt_available()) {
    CHECK(!world);
    return;
  }
  CHECK(world);
  if (!world) return;
  float mass = 0;
  Vec3 moments;
  CHECK(physics_mass(*world, g->id, mass, moments));
  CHECK_NEAR(mass, 6, 1e-4);
  for (int axis = 0; axis < 3; ++axis) CHECK_NEAR(moments[axis], 1, 1e-4);
  for (int i = 0; i < 100; ++i) physics_world_step(*world, 1.f / 60);
  if (!sensor && mask && !stale) CHECK_NEAR(g->world_position().y, 1.5f, 0.05f);
  else CHECK(g->world_position().y < -2);
  CHECK((physics_overlaps(*world) > 0) == (sensor && mask && !stale));
}
}  // namespace

void run_ac123_physics_tests() {
  test("1004: saved collision choices filter active parts without losing manual edits", [] {
    Scene scene, back;
    auto *g = saved_box(scene, floor_with_sensor());
    auto *cc = g->get<CompoundColliderComponent>();
    CHECK(cc->solids_enabled && cc->triggers_enabled && !cc->managed_trigger);
    const auto original = cc->data;
    cc->solids_enabled = false;
    auto sensor = unit_box();
    sensor.parts.front().trigger = true;
    auto *volume = saved_box(scene, sensor);
    auto *managed = volume->get<CompoundColliderComponent>();
    managed->managed_trigger = true;
    managed->triggers_enabled = false;
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene), back, error));
    auto *owner = back.find(g->id);
    auto *bounds = back.find(volume->id);
    cc = owner ? owner->get<CompoundColliderComponent>() : nullptr;
    managed = bounds ? bounds->get<CompoundColliderComponent>() : nullptr;
    CHECK(cc && managed);
    if (!cc || !managed) return;
    CHECK(!cc->solids_enabled && cc->triggers_enabled && !cc->managed_trigger);
    CHECK(managed->solids_enabled && !managed->triggers_enabled && managed->managed_trigger);
    Compound active;
    CHECK(!installed_compound(*bounds, active));
    managed->triggers_enabled = true;
    CHECK(installed_compound(*bounds, active) && active.parts.size() == 1 && active.parts[0].trigger);
    CHECK(installed_compound(*owner, active) && active.parts.size() == 1 && active.parts[0].id == 2);
    cc->triggers_enabled = false;
    CHECK(!installed_compound(*owner, active));
    cc->solids_enabled = true;
    CHECK(installed_compound(*owner, active) && active.parts.size() == 1 && active.parts[0].id == 1 &&
          active.parts[0].manual && active.parts[0].locked && active.high_water == 2);
    cc->triggers_enabled = true;
    CHECK(installed_compound(*owner, active) && active.parts.size() == 2);
    auto *single = owner->add<ColliderComponent>();
    single->shape = 4;
    CHECK(!installed_compound(*owner, active));
    single->enabled = false;
    CHECK(!installed_compound(*owner, active));
    owner->remove_component(single);
    CHECK(installed_compound(*owner, active) && active.parts.size() == 2);
    CHECK(cc->data == original);
    auto *mesh = owner->get<MeshFilter>();
    CHECK(mesh);
    if (!mesh) return;
    mesh->mesh = primitives::cube(2);
    cc->solids_enabled = false;
    CHECK(!installed_compound(*owner, active));
  });
  test("1004: Play refreshes contact and overlap independently when a role changes", [] {
    if (!physics_jolt_available()) return (void)std::printf("    skipped (Jolt required)\n");
    for (bool solid : {false, true}) for (bool trigger : {false, true}) {
      Scene scene;
      auto *ground = saved_box(scene, floor_with_sensor());
      auto *cc = ground->get<CompoundColliderComponent>();
      // Cycle through the four states, changing just one flag after starting Play.
      cc->solids_enabled = trigger;
      cc->triggers_enabled = !solid;
      auto *probe = scene.create("Falling probe");
      probe->set_local_position({0, 3, 0});
      auto *box = probe->add<ColliderComponent>();
      box->fit = false;
      box->size = Vec3(0.4f);
      probe->add<Rigidbody>()->bounciness = 0;
      PlayContext ctx;
      ctx.dt = 1.f / 60;
      scene.start(ctx);
      cc->solids_enabled = solid;
      cc->triggers_enabled = trigger;
      for (int i = 0; i < 100; ++i) scene.update(ctx);
      CHECK(scene.physics && (physics_overlaps(*scene.physics) > 0) == trigger);
      if (solid) CHECK_NEAR(probe->world_position().y, 0.7f, 0.05f);
      else CHECK(probe->world_position().y < -2);
    }
  });
  test("1003: Play capsule walks up and down box stairs, passes a trigger and stops at a wall", [] {
    if (!physics_jolt_available()) return (void)std::printf("    skipped (Jolt required)\n");
    Scene scene;
    auto box = [&](float begin, float end, float bottom, float top, bool trigger = false) {
      auto set = unit_box();
      set.parts.front().trigger = trigger;
      auto *g = saved_box(scene, set);
      g->set_local_scale({3, top - bottom, end - begin});
      g->set_local_position({0, (top + bottom) / 2, (begin + end) / 2});
    };
    box(-8, 0, -0.2f, 0);
    for (int i = 0; i < 4; ++i)
      box(i * 0.35f, (i + 1) * 0.35f, 0, (i + 1) * 0.175f);
    box(1.4f, 4, 0, 0.7f);
    box(1.7f, 1.9f, 0.7f, 4, true);
    box(3, 3.2f, 0.7f, 4);
    auto *player = scene.create("Walker");
    player->set_local_position({0, 0.905f, -1});
    player->add<PlayerController>()->move_speed = 2;
    auto *body = player->add<Rigidbody>();
    body->is_kinematic = true;
    body->use_gravity = true;
    auto *capsule = player->add<ColliderComponent>();
    capsule->fit = false;
    capsule->shape = 2;
    capsule->radius = 0.3f;
    capsule->height = 1.8f;
    PlayContext ctx;
    ctx.dt = 1.f / 60;
    scene.start(ctx);
    CHECK(scene.physics);
    for (int key : {platform::KEY_W, platform::KEY_S}) {
      ctx.key_down = [key](int k) { return key == k; };
      bool crossed_midflight = false;
      float largest_rise_or_drop = 0;
      for (int frame = 0; frame < 180; ++frame) {
        const float y = player->world_position().y;
        scene.update(ctx);
        const auto p = player->world_position();
        largest_rise_or_drop = std::max(largest_rise_or_drop, std::abs(p.y - y));
        if (p.z > 0.4f && p.z < 0.6f && p.y > 1.15f && p.y < 1.5f) crossed_midflight = true;
      }
      CHECK(crossed_midflight);
      CHECK(largest_rise_or_drop < 0.3f);
      const auto p = player->world_position();
      if (key == platform::KEY_W) {
        CHECK_NEAR(p.z, 2.7f, 0.08f);
        CHECK_NEAR(p.y, 1.6f, 0.05f);
      } else {
        CHECK(p.z < -0.5f);
        CHECK_NEAR(p.y, 0.9f, 0.05f);
      }
    }
    if (scene.physics) CHECK(physics_overlaps(*scene.physics) >= 2);
  });
  test("1003: a PlayerController without a capsule retains direct movement in Play", [] {
    Scene scene;
    saved_box(scene, unit_box())->set_local_position({0, 0, 1});
    auto *player = scene.create("Free movement");
    player->add<PlayerController>()->move_speed = 2;
    PlayContext ctx;
    ctx.dt = 1.f / 60;
    ctx.key_down = [](int k) { return k == platform::KEY_W; };
    scene.start(ctx);
    for (int i = 0; i < 60; ++i) scene.update(ctx);
    CHECK_NEAR(player->world_position().z, 2, 1e-4f);
    CHECK_NEAR(player->world_position().y, 0, 1e-4f);
  });
  test("0953: scale, material resolution and moving opt-in apply to the whole set", [] {
    auto set = unit_box();
    CHECK(physics_plan(set, {}, true).status == Status::Unsupported);
    set.parts.front().material = "ice";
    CHECK(physics_plan(set, {}, false).status == Status::Unsupported);
    PhysicsDefaults defaults;
    defaults.materials["ice"] = {0.01f, 0.6f};
    Part sensor = set.parts.front();
    sensor.id = set.high_water = 2;
    sensor.trigger = true;
    set.parts.push_back(sensor);
    auto plan = physics_plan(set, Mat4::scale({2, 3, 4}), false, defaults);
    CHECK(plan.groups.size() == 2);
    if (plan.groups.size() != 2) return;
    CHECK(plan.groups[1].trigger);
    CHECK_NEAR(plan.groups[0].parts.front().size.y, 3, 1e-6);
    CHECK_NEAR(plan.groups[0].surface.friction, 0.01, 1e-6);
    CHECK_NEAR(plan.groups[0].surface.restitution, 0.6, 1e-6);
    set.moving = true;
    CHECK(physics_plan(set, {}, true, defaults).status == Status::Unsupported);
    set.parts[1].id = 1;
    CHECK(physics_plan(set, {}, true, defaults).status == Status::Invalid);
  });
  test("0953: both collision masks must admit the opposing layer", [] {
    CHECK(physics_pair(31, 1, 0, 0x80000000u));
    CHECK(!physics_pair(31, 0, 0, UINT32_MAX));
    CHECK(!physics_pair(0, 1, 31, UINT32_MAX));
  });
  test("0977: a visible advanced sensor is never a solid fallback floor", [] {
    Scene s;
    auto sensor = unit_box();
    sensor.parts.front().trigger = true;
    auto *ground = saved_box(s, sensor);
    ground->add<MeshRenderer>();
    ground->set_local_scale({6, 2, 6});
    auto *probe = s.create("Ball");
    probe->set_local_position({0, 3, 0});
    probe->add<ColliderComponent>()->fit = false;
    probe->add<Rigidbody>()->bounciness = 0;
    for (int i = 0; i < 100; ++i) physics_step(s, 1.f / 60);
    CHECK(probe->world_position().y < -2);
  });
  test("0953: an explicit Collider takes precedence even when switched off", [] {
    if (!physics_jolt_available()) return;
    for (bool enabled : {true, false}) {
      Scene scene;
      auto *g = saved_box(scene, unit_box());  // Static-only set would refuse this body.
      g->add<Rigidbody>();
      auto *col = g->add<ColliderComponent>();
      col->enabled = enabled;
      col->fit = false;
      auto world = physics_create(scene);
      CHECK(world);
      float mass = 0;
      Vec3 inertia;
      if (world) CHECK(physics_mass(*world, g->id, mass, inertia) == enabled);
    }
  });
  test("0953: duplicate saved components cannot install a moving body", [] {
    if (!physics_jolt_available()) return;
    Scene scene;
    auto set = unit_box();
    set.moving = true;
    auto *g = saved_box(scene, set);
    g->add<Rigidbody>();
    g->components.push_back(std::make_unique<CompoundColliderComponent>());
    auto world = physics_create(scene);
    CHECK(world);
    float mass = 0;
    Vec3 inertia;
    if (world) CHECK(!physics_mass(*world, g->id, mass, inertia));
  });
  test("0953: offset moving parts contribute parallel-axis inertia about their common center", [] {
    if (!physics_jolt_available()) return;
    Scene scene;
    auto set = unit_box();
    set.moving = true;
    Part other = set.parts.front();
    other.id = set.high_water = 2;
    other.center.x = 2;
    set.parts.push_back(other);
    auto *g = saved_box(scene, set);
    g->add<Rigidbody>()->mass = 6;
    auto world = physics_create(scene);
    CHECK(world);
    if (!world) return;
    float mass = 0;
    Vec3 inertia;
    CHECK(physics_mass(*world, g->id, mass, inertia));
    CHECK_NEAR(mass, 6, 1e-4);
    CHECK_NEAR(std::min({inertia.x, inertia.y, inertia.z}), 1, 1e-4);
    CHECK_NEAR(inertia.x + inertia.y + inertia.z, 15, 1e-4);
  });
  test("0953: scaled floor supports a body with authored mass and box inertia", [] { drop(false, 1); });
  test("0953: sensor overlaps without stopping a falling body", [] { drop(true, 1); });
  test("0953: zero mask suppresses both contact and sensor events", [] { drop(true, 0); drop(false, 0); });
  test("0953: a stale floor cannot block a falling body", [] { drop(false, 1, true); });
}
