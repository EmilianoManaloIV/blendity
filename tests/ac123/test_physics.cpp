// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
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
