// SPDX-License-Identifier: GPL-2.0-or-later
// Play-mode physics on Jolt Physics, which Blender's libraries ship
// (blender/build_files/build_environment/cmake/jolt.cmake). Only enabled
// collision components create contacts. A Rigidbody can move freely without one.
// Without Jolt, Scene::update falls back to Blendity's sphere physics.
// Theory: GEA Vol. II ch. 14 "Collision and Rigid Body Dynamics".
#include "physics.h"
#include "vg124/contacts.h"
#include "ac123/physics.h"
#include "ac123/save.h"
#include "colliders.h"
#include "blockout_object.h"

#include "scene.h"

#include "../core/core.h"
#include "../core/jobs.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>

#ifdef BL_WITH_JOLT
#  include <Jolt/Jolt.h>
#  include "physics_jolt_layers.h"

#  include <Jolt/Core/Factory.h>
#  include <Jolt/Core/JobSystemThreadPool.h>
#  include <Jolt/Core/JobSystemSingleThreaded.h>
#  include <typeinfo>
#  include <Jolt/Core/TempAllocator.h>
#  include <Jolt/Physics/Body/BodyCreationSettings.h>
#  include <Jolt/Physics/Body/BodyFilter.h>
#  include <Jolt/Physics/Character/CharacterVirtual.h>
#  include <Jolt/Physics/Collision/ShapeFilter.h>
#  include <Jolt/Physics/Collision/CollideShape.h>
#  include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#  include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#  include <Jolt/Physics/Collision/Shape/BoxShape.h>
#  include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#  include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#  include <Jolt/Physics/Collision/Shape/SphereShape.h>
#  include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#  include <Jolt/Physics/Collision/Shape/MeshShape.h>
#  include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#  include <Jolt/Physics/Collision/ContactListener.h>
#  include <Jolt/Physics/PhysicsSettings.h>
#  include <Jolt/Physics/PhysicsSystem.h>
#  include <Jolt/RegisterTypes.h>
#endif

namespace bl {

#ifdef BL_WITH_JOLT
namespace {

/* A Collider's shape in the object's scaled frame (round 362): Box, Sphere and Capsule as themselves, offset by its
 * center; Convex and moving Mesh use the mesh's hull. Static Mesh uses triangles in the caller. The scale is the object's (a sphere and a
 * capsule take its largest and its sideways one). */
JPH::RefConst<JPH::Shape> collider_shape(const ColliderComponent &c, const Mesh *m, const Vec3 &s) {
  using namespace JPH;
  ShapeSettings::ShapeResult r;
  const float side = std::max(std::fabs(s.x), std::fabs(s.z)), most = std::max(side, std::fabs(s.y));
  if (c.shape == 0) r = BoxShapeSettings(JPH::Vec3(std::max(1e-3f, 0.5f * c.size.x * std::fabs(s.x)), std::max(1e-3f, 0.5f * c.size.y * std::fabs(s.y)), std::max(1e-3f, 0.5f * c.size.z * std::fabs(s.z)))).Create();
  else if (c.shape == 1) r = SphereShapeSettings(std::max(1e-3f, c.radius * most)).Create();
  else if (c.shape == 2) r = CapsuleShapeSettings(std::max(1e-3f, 0.5f * c.height * std::fabs(s.y) - c.radius * side), std::max(1e-3f, c.radius * side)).Create();
  else if ((c.shape == 3 || c.shape == 4) && m && m->vert_count() >= 4) {
    Array<JPH::Vec3> pts;
    const size_t stride = std::max<size_t>(1, m->vert_count() / 4096);
    for (size_t i = 0; i < m->vert_count(); i += stride) pts.push_back(JPH::Vec3(m->positions[i].x * s.x, m->positions[i].y * s.y, m->positions[i].z * s.z));
    r = ConvexHullShapeSettings(pts, cDefaultConvexRadius * 0.5f).Create();
    return r.IsValid() && !r.HasError() ? r.Get() : nullptr;
  }
  if (!r.IsValid() || r.HasError()) return nullptr;
  const JPH::Vec3 off(c.center.x * s.x, c.center.y * s.y, c.center.z * s.z);
  if (off.LengthSq() < 1e-12f) return r.Get();
  ShapeSettings::ShapeResult moved = RotatedTranslatedShapeSettings(off, JPH::Quat::sIdentity(), r.Get()).Create();
  return moved.IsValid() && !moved.HasError() ? moved.Get() : r.Get();
}

// One static body. Derive proper axes from transformed basis vectors, including mirrored parents.
JPH::RefConst<JPH::Shape> fitted_shape(const GameObject &g) {
  std::vector<ColliderPart> parts;
  if (!compound_parts(g, parts)) return nullptr;
  JPH::StaticCompoundShapeSettings compound;
  for (const auto &local : parts) {
    ColliderPart p;
    if (!collider_world_part(g.world_matrix(), local, p)) return nullptr;
    JPH::ShapeSettings::ShapeResult shape;
    if (!p.shape)
      shape = JPH::BoxShapeSettings(JPH::Vec3(p.size.x * 0.5f, p.size.y * 0.5f, p.size.z * 0.5f), 0.f).Create();
    else if (p.shape == 1)
      shape = JPH::SphereShapeSettings(p.radius).Create();
    else
      shape = JPH::CapsuleShapeSettings(0.5f * p.height - p.radius, p.radius).Create();
    if (!shape.IsValid() || shape.HasError()) return nullptr;
    auto v = p.center - g.world_position();
    auto q = p.rotation;
    compound.AddShape(JPH::Vec3(v.x, v.y, v.z), JPH::Quat(q.x, q.y, q.z, q.w), shape.Get().GetPtr());
  }
  auto result = compound.Create();
  if (!result.IsValid() || result.HasError()) return nullptr;
  return result.Get();
}

}  // namespace
#endif

#ifdef BL_WITH_JOLT
namespace {
/* An object's scale in the world (its parents' too - review 362: a scaled level's floor had collided at its local size). */
Vec3 world_scale_of(const GameObject &g) {
  const Mat4 &w = g.world_matrix();
  return {length(w.dir(Vec3(1, 0, 0))), length(w.dir(Vec3(0, 1, 0))), length(w.dir(Vec3(0, 0, 1)))};
}
}  // namespace
#endif

bool physics_jolt_available() {
#ifdef BL_WITH_JOLT
  return true;
#else
  return false;
#endif
}

#ifdef BL_WITH_JOLT
namespace {
using namespace JPH;

using namespace bl::jolt_layers;  // (the two layers and their filters: physics_jolt_layers.h)

void jolt_init() {
  static std::once_flag once;
  std::call_once(once, [] {
    RegisterDefaultAllocator();
    Factory::sInstance = new Factory();
    RegisterTypes();  // also checks our defines match the library's build
  });
}

inline JPH::Quat to_jolt(const bl::Quat &q) { return JPH::Quat(q.x, q.y, q.z, q.w); }
inline bl::Quat from_jolt(const JPH::Quat &q) {
  bl::Quat r;
  r.x = q.GetX();
  r.y = q.GetY();
  r.z = q.GetZ();
  r.w = q.GetW();
  return r;
}
}  // namespace

// Zero user data denotes legacy layer zero with all bits enabled.
static bool allowed_pair(uint64_t x, uint64_t y) {
  return ac123::physics_pair(int(x & 31), x ? uint32_t(x >> 32) : UINT32_MAX,
                             int(y & 31), y ? uint32_t(y >> 32) : UINT32_MAX);
}

struct CompoundContacts final : JPH::ContactListener {
  std::atomic<uint64_t> overlaps{0};
  JPH::ValidateResult OnContactValidate(const Body &a, const Body &b, RVec3Arg,
                                        const CollideShapeResult &) override {
    bool allow = allowed_pair(a.GetUserData(), b.GetUserData());
    return allow ? ValidateResult::AcceptAllContactsForThisBodyPair : ValidateResult::RejectAllContactsForThisBodyPair;
  }
  void OnContactAdded(const Body &a, const Body &b, const ContactManifold &, ContactSettings &) override {
    if (a.IsSensor() || b.IsSensor()) ++overlaps;
  }
};

struct PhysicsWorld {
  struct Binding {
    GameObject *go;
    Rigidbody *rb;
    const Component *collider;
    int shape = -1;
    bool solids = true, triggers = true;
    float dimensions[6]{};
    std::string parts{};
    uint64_t owner = 0;
    bool kinematic = false;
    uint64_t source = 0, generation = 0;
    Mat4 frame{};
  };
  std::vector<Binding> bindings, free_motion;
  ac123::PhysicsDefaults defaults;
  CompoundContacts contacts;
  std::map<uint32_t, uint64_t> sensors;
  std::vector<vg124::TriggerPair> pairs;
  BroadPhaseLayers bp_layers;
  ObjectVsBroadPhase object_vs_bp;
  ObjectPairs object_pairs;
  std::unique_ptr<TempAllocatorImpl> temp;
  std::unique_ptr<JPH::JobSystem> jobs;
  PhysicsSystem system;
  struct Link {
    GameObject *go;
    Rigidbody *rb;
    BodyID id;
    Ref<CharacterVirtual> player{};
  };
  std::vector<Link> links;
  std::vector<BodyID> statics;
  ~PhysicsWorld() {
    BodyInterface &bi = system.GetBodyInterface();
    for (const Link &l : links) {
      bi.RemoveBody(l.id);
      bi.DestroyBody(l.id);
    }
    for (BodyID id : statics) {
      bi.RemoveBody(id);
      bi.DestroyBody(id);
    }
  }
};

uint64_t ac123::physics_overlaps(const PhysicsWorld &w) { return w.contacts.overlaps.load(); }

bool ac123::physics_mass(const PhysicsWorld &world, uint64_t owner, float &mass, Vec3 &inertia) {
  for (const auto &link : world.links) {
    if (link.go->id != owner) continue;
    BodyLockRead lock(world.system.GetBodyLockInterface(), link.id);
    if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return false;
    auto *motion = lock.GetBody().GetMotionProperties();
    auto inv = motion->GetInverseInertiaDiagonal();
    mass = 1.f / motion->GetInverseMass();
    inertia = {1.f / inv.GetX(), 1.f / inv.GetY(), 1.f / inv.GetZ()};
    return true;
  }
  return false;
}

namespace {
RefConst<JPH::Shape> group_shape(const ac123::PhysicsGroup &group) {
  StaticCompoundShapeSettings compound;
  for (const auto &p : group.parts) {
    ShapeSettings::ShapeResult shape;
    switch (p.shape) {
      case ac123::Shape::Box:
        shape = BoxShapeSettings(JPH::Vec3(p.size.x, p.size.y, p.size.z) * 0.5f, 0.f).Create();
        break;
      case ac123::Shape::Sphere:
        shape = SphereShapeSettings(p.radius).Create();
        break;
      case ac123::Shape::Capsule:
        if (p.height == 2 * p.radius) shape = SphereShapeSettings(p.radius).Create();
        else shape = CapsuleShapeSettings(p.height * 0.5f - p.radius, p.radius).Create();
        break;
      case ac123::Shape::Hull: {
        Array<JPH::Vec3> points;
        for (auto v : p.hull.vertices) points.push_back(JPH::Vec3(v.x, v.y, v.z));
        shape = ConvexHullShapeSettings(points, 0.f).Create();
        break;
      }
    }
    if (!shape.IsValid() || shape.HasError()) return nullptr;
    if (group.trigger) shape.Get()->SetUserData(p.id);
    compound.AddShape(JPH::Vec3(p.center.x, p.center.y, p.center.z), to_jolt(p.rotation), shape.Get().GetPtr());
  }
  auto result = compound.Create();
  if (!result.IsValid() || result.HasError()) return nullptr;
  return result.Get();
}

const char *bind_compound(PhysicsWorld &w, GameObject &g, Rigidbody *rb, ac123::PhysicsDefaults defaults) {
  ac123::Compound set;
  bool inactive = false;
  if (!ac123::installed_compound(g, set, &inactive)) {
    if (!inactive) return "invalid, stale or pending source";
    if (rb) w.free_motion.push_back({&g, rb, nullptr});
    return nullptr;
  }

  // Keep the rigid pose on the body so kinematic updates and COM offsets round-trip.
  Vec3 pos = g.world_position();
  Quat rot = g.world_rotation();
  Mat4 linear = g.world_matrix();
  linear.m[12] = linear.m[13] = linear.m[14] = 0;
  if (!finite_bits(pos.x) || !finite_bits(pos.y) || !finite_bits(pos.z)) return "invalid body position";
  if (rb && (!finite_bits(rb->bounciness) || !finite_bits(rb->drag) || !finite_bits(rb->velocity.x) ||
             !finite_bits(rb->velocity.y) || !finite_bits(rb->velocity.z))) return "invalid rigid body settings";
  if (rb) defaults.surface.restitution = std::clamp(rb->bounciness, 0.f, 1.f);
  auto plan = ac123::physics_plan(set, Mat4::rotate(rot.conjugate()) * linear, rb != nullptr, defaults);
  if (plan.status != ac123::Status::Ready) return plan.reason;

  BodyInterface &bi = w.system.GetBodyInterface();
  std::vector<BodyID> pending;
  for (const auto &group : plan.groups) {
    auto shape = group_shape(group);
    if (!shape) break;
    auto motion = !rb ? EMotionType::Static : rb->is_kinematic ? EMotionType::Kinematic : EMotionType::Dynamic;
    BodyCreationSettings settings(shape, RVec3(pos.x, pos.y, pos.z), to_jolt(rot), motion,
                                  rb ? Layers::kMoving : Layers::kStatic);
    settings.mUserData = (uint64_t(group.mask) << 32) | 32u | unsigned(group.layer);
    settings.mIsSensor = group.trigger;
    settings.mFriction = group.surface.friction;
    settings.mRestitution = group.surface.restitution;
    if (rb) {
      auto mass = shape->GetMassProperties();
      if (!finite_bits(rb->mass) || rb->mass <= 0 || !finite_bits(mass.mMass) || mass.mMass <= 0) break;
      mass.ScaleToMass(rb->mass);
      JPH::Vec3 diagonal;
      JPH::Mat44 axes;
      if (!mass.DecomposePrincipalMomentsOfInertia(axes, diagonal) ||
          !finite_bits(diagonal.GetX()) || !finite_bits(diagonal.GetY()) || !finite_bits(diagonal.GetZ()) ||
          diagonal.GetX() <= 0 || diagonal.GetY() <= 0 || diagonal.GetZ() <= 0) break;
      settings.mOverrideMassProperties = EOverrideMassProperties::MassAndInertiaProvided;
      settings.mMassPropertiesOverride = mass;
      settings.mLinearDamping = std::clamp(rb->drag, 0.f, 1.f);
      settings.mGravityFactor = rb->use_gravity ? 1.f : 0.f;
      settings.mLinearVelocity = JPH::Vec3(rb->velocity.x, rb->velocity.y, rb->velocity.z);
    }
    Body *body = bi.CreateBody(settings);
    if (!body) break;
    pending.push_back(body->GetID());
  }
  if (pending.size() != plan.groups.size()) {
    for (auto id : pending) bi.DestroyBody(id);
    return "Jolt rejected shape, inertia or body allocation";
  }
  for (size_t i = 0; i < pending.size(); ++i) {
    auto id = pending[i];
    if (plan.groups[i].trigger) w.sensors.emplace(id.GetIndexAndSequenceNumber(), g.id);
    bi.AddBody(id, rb ? EActivation::Activate : EActivation::DontActivate);
    if (rb) w.links.push_back({&g, rb, id});
    else w.statics.push_back(id);
  }
  return nullptr;
}
}  // namespace

static PhysicsWorld::Binding binding(GameObject &g) {
  // Refresh even disabled components each tick, but visit the component
  // list just once. Match get<T>()'s first-instance priority for each role.
  Rigidbody *rb = nullptr;
  const ColliderComponent *single = nullptr;
  const CompoundColliderComponent *cc = nullptr;
  for (const auto &entry : g.components) {
    auto *component = entry.get();
    const auto &type = typeid(*component);
    if (!rb && type == typeid(Rigidbody)) rb = static_cast<Rigidbody *>(component);
    else if (!single && type == typeid(ColliderComponent)) single = static_cast<ColliderComponent *>(component);
    else if (!cc && type == typeid(CompoundColliderComponent)) cc = static_cast<CompoundColliderComponent *>(component);
  }
  PhysicsWorld::Binding result{&g, rb && rb->enabled ? rb : nullptr, nullptr};
  result.owner = g.id;
  result.kinematic = result.rb && result.rb->is_kinematic;
  if (single) {
    if (single->enabled) {
      result.collider = single;
      result.shape = single->shape;
      auto &d = result.dimensions;
      d[0] = single->center.x;
      d[1] = single->center.y;
      d[2] = single->center.z;
      if (single->shape == 0) {
        d[3] = single->size.x;
        d[4] = single->size.y;
        d[5] = single->size.z;
      }
      if (single->shape == 1 || single->shape == 2) d[3] = single->radius;
      if (single->shape == 2) d[4] = single->height;
    }
  } else if (cc && cc->enabled) {
    if (cc->data.compare(0, 4, "cc2 ") == 0) {
      result.solids = cc->solids_enabled;
      result.triggers = cc->triggers_enabled;
    }
    if (result.solids || result.triggers) result.collider = cc;
  }
  if (result.collider) {
    // Moving bodies own their rigid pose. Preserve inherited scale and shear.
    if (!result.rb) result.frame = g.world_matrix();
    else if (!g.parent) result.frame = Mat4::scale(g.local().scale);
    else {
      result.frame = g.world_matrix();
      result.frame.m[12] = result.frame.m[13] = result.frame.m[14] = 0;
      result.frame = Mat4::rotate(g.world_rotation().conjugate()) * result.frame;
    }
    if (result.shape >= 3 || result.collider == cc) {
      uint64_t keys[3];
      g.evaluated_keys(keys);
      result.source = keys[0];
      result.generation = g.eval_generation();
    }
  }
  return result;
}

static std::shared_ptr<PhysicsWorld> create_world(Scene &scene, const ac123::PhysicsDefaults &defaults) {
  bool any = false;
  scene.for_each([&](GameObject &g) { any = any || (g.active_in_hierarchy() && g.get<Rigidbody>() && g.get<Rigidbody>()->enabled); });
  if (!any) return nullptr;
  jolt_init();
  auto w = std::make_shared<PhysicsWorld>();
  w->defaults = defaults;
  w->temp = std::make_unique<TempAllocatorImpl>(16 * 1024 * 1024);
  w->system.Init(65536, 0, 65536, 16384, w->bp_layers, w->object_vs_bp, w->object_pairs);
  w->system.SetContactListener(&w->contacts);
  w->system.SetGravity(JPH::Vec3(0, -9.81f, 0));  // Unity: Physics.gravity
  BodyInterface &bi = w->system.GetBodyInterface();
  scene.for_each([&](GameObject &g) {
    const auto state = binding(g);
    if ((!state.rb && !state.collider) || !g.active_in_hierarchy() || blockout_uses_as_piece(g)) return;
    w->bindings.push_back(state);
    if (auto *compound = dynamic_cast<const CompoundColliderComponent *>(state.collider))
      w->bindings.back().parts = compound->data;
    auto *rb = state.rb;
    const auto free_motion = [&] { if (rb) w->free_motion.push_back(state); };
    if (!state.collider) return free_motion();
    const ColliderComponent *col = g.get<ColliderComponent>();
    const auto *cc = g.get<CompoundColliderComponent>();
    if (!col && cc && cc->data.compare(0, 3, "cc2") == 0) {
      if (auto reason = bind_compound(*w, g, rb, defaults)) {
        Log::warn("Auto Collider on %s skipped: %s", g.name.c_str(), reason);
        free_motion();
      }
      return;
    }
    if (!col && rb) return free_motion();  // cc1 is static only
    const Mesh *m = col && col->shape >= 3 ? g.evaluated_mesh() : nullptr;
    if (rb) {
      /* Convex hull of the mesh in the object's scaled local frame; the body
       * sits at the object's world position and rotation. */
      const Vec3 s = world_scale_of(g);
      RefConst<Shape> use = collider_shape(*col, m, s);
      if (!use) return free_motion();
      Vec3 p = g.world_position();
      BodyCreationSettings bcs(use, RVec3(p.x, p.y, p.z), to_jolt(g.world_rotation()),
                               rb->is_kinematic ? EMotionType::Kinematic : EMotionType::Dynamic, Layers::kMoving);
      bcs.mRestitution = std::clamp(rb->bounciness, 0.0f, 1.0f);
      bcs.mFriction = 0.5f;
      bcs.mLinearDamping = std::max(0.0f, rb->drag);
      bcs.mGravityFactor = rb->use_gravity ? 1.0f : 0.0f;
      bcs.mLinearVelocity = JPH::Vec3(rb->velocity.x, rb->velocity.y, rb->velocity.z);
      bcs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
      bcs.mMassPropertiesOverride.mMass = std::max(1e-3f, rb->mass);
      BodyID id = bi.CreateAndAddBody(bcs, EActivation::Activate);
      if (!id.IsInvalid()) w->links.push_back({&g, rb, id});
    }
    else if (col && col->shape != 4) {
      /* A still object's own Collider (round 362): its shape at the object's place - an empty's too (an invisible wall). */
      RefConst<Shape> own = collider_shape(*col, m, world_scale_of(g));
      if (!own) return;
      const Vec3 p = g.world_position();
      BodyCreationSettings bcs(own, RVec3(p.x, p.y, p.z), to_jolt(g.world_rotation()), EMotionType::Static, Layers::kStatic);
      bcs.mFriction = 0.5f;
      BodyID id = bi.CreateAndAddBody(bcs, EActivation::DontActivate);
      if (!id.IsInvalid()) w->statics.push_back(id);
    }
    else if (auto compound = fitted_shape(g)) {
      const Vec3 p = g.world_position();
      BodyCreationSettings bcs(compound, RVec3(p.x, p.y, p.z), JPH::Quat::sIdentity(), EMotionType::Static, Layers::kStatic);
      bcs.mFriction = 0.5f;
      BodyID id = bi.CreateAndAddBody(bcs, EActivation::DontActivate);
      if (!id.IsInvalid()) w->statics.push_back(id);
    }
    else if (col && col->shape == 4 && m && m->face_count() > 0) {
      /* Static triangle mesh in world space (Unity: MeshCollider; a Collider of shape Mesh too). */
      const Mat4 &xf = g.world_matrix();
      VertexList verts;
      verts.reserve(m->vert_count());
      for (const Vec3 &v : m->positions) {
        Vec3 q = xf.point(v);
        verts.push_back(Float3(q.x, q.y, q.z));
      }
      IndexedTriangleList tris;
      std::vector<uint32_t> local;
      for (size_t f = 0; f < m->face_count(); f++) {
        meshops::triangulate_face_local(*m, f, local);
        const uint32_t *c = m->face_verts(f);
        for (size_t k = 0; k + 2 < local.size(); k += 3) tris.push_back(IndexedTriangle(c[local[k]], c[local[k + 1]], c[local[k + 2]]));
      }
      ShapeSettings::ShapeResult shape = MeshShapeSettings(std::move(verts), std::move(tris)).Create();
      if (!shape.IsValid() || shape.HasError()) return;
      BodyCreationSettings bcs(shape.Get(), RVec3::sZero(), JPH::Quat::sIdentity(), EMotionType::Static, Layers::kStatic);
      bcs.mFriction = 0.5f;
      BodyID id = bi.CreateAndAddBody(bcs, EActivation::DontActivate);
      if (!id.IsInvalid()) w->statics.push_back(id);
    }
  });
  // With one moving body there are no independent islands to distribute.
  // Keep Update and contact events intact. A new body rebuilds the bindings.
  if (w->links.size() <= 1) {
    w->jobs = std::make_unique<JPH::JobSystemSingleThreaded>(cMaxPhysicsJobs);
  } else {
    const int threads = std::max(1, JobSystem::global().thread_count() / 2);
    w->jobs = std::make_unique<JobSystemThreadPool>(cMaxPhysicsJobs, cMaxPhysicsBarriers, threads);
  }
  w->system.OptimizeBroadPhase();
  Log::info("Jolt Physics: %zu rigid bodies, %zu static colliders", w->links.size(), w->statics.size());
  return w;
}

void physics_jolt_init() { jolt_init(); }

static bool same_frame(const PhysicsWorld::Binding &a, const PhysicsWorld::Binding &b) {
  if (!std::memcmp(a.frame.m, b.frame.m, sizeof(a.frame.m))) return true;
  if (!b.rb || !b.go->parent) return false;
  // Factoring out a changing rotation can leave floating-point noise.
  return std::equal(a.frame.m, a.frame.m + 16, b.frame.m, [](float x, float y) {
    if (!finite_bits(x) || !finite_bits(y)) return !std::memcmp(&x, &y, sizeof(x));
    return std::fabs(x - y) <= 1e-5f * std::max({1.f, std::fabs(x), std::fabs(y)});
  });
}

void physics_refresh_components(Scene &scene) {
  if (!scene.physics) return;
  // Compare identities without dereferencing a removed component. Rebuild for changed bindings or shapes.
  const auto &old = scene.physics->bindings;
  size_t i = 0;
  bool changed = false;
  scene.for_each([&](GameObject &g) {
    if (changed) return;
    const auto current = binding(g);
    if ((!current.rb && !current.collider) || !g.active_in_hierarchy() || blockout_uses_as_piece(g)) return;
    const auto *compound = dynamic_cast<const CompoundColliderComponent *>(current.collider);
    changed = i >= old.size() || old[i].owner != current.owner || old[i].kinematic != current.kinematic ||
              std::memcmp(old[i].dimensions, current.dimensions, sizeof(current.dimensions)) ||
              !same_frame(old[i], current) || old[i].source != current.source ||
              old[i].generation != current.generation || (compound && old[i].parts != compound->data) ||
              old[i].go != &g || old[i].rb != current.rb || old[i].collider != current.collider ||
              old[i].shape != current.shape || old[i].solids != current.solids || old[i].triggers != current.triggers;
    ++i;
  });
  if (changed || i != old.size()) scene.physics = create_world(scene, scene.physics->defaults);
}

bool physics_move_player(PhysicsWorld &w, GameObject &g, float forward_speed, float dt) {
  const auto *rb = g.get<Rigidbody>();
  const auto *col = g.get<ColliderComponent>();
  if (!rb || !rb->enabled || !rb->is_kinematic || !col || !col->enabled || col->shape != 2 ||
      length(col->center) > 1e-6f || g.world_rotation().rotate({0, 1, 0}).y < 0.99999f) return false;
  auto link = std::find_if(w.links.begin(), w.links.end(), [&](const PhysicsWorld::Link &l) {
    return l.go == &g && l.rb == rb;
  });
  if (link == w.links.end()) return false;
  if (dt <= 0) return true;

  // The existing kinematic body still participates in rigid body contacts and
  // trigger events. Only the motion query excludes it and non-blocking volumes.
  struct PlayerFilter final : IgnoreSingleBodyFilter {
    using IgnoreSingleBodyFilter::IgnoreSingleBodyFilter;
    bool ShouldCollideLocked(const Body &body) const override {
      const uint64_t data = body.GetUserData();
      return !body.IsSensor() && (!data || ac123::physics_pair(0, UINT32_MAX, int(data & 31), uint32_t(data >> 32)));
    }
  } filter(link->id);
  const auto broad = w.system.GetDefaultBroadPhaseLayerFilter(Layers::kMoving);
  const auto layers = w.system.GetDefaultLayerFilter(Layers::kMoving);
  auto &player = link->player;
  const Vec3 p = g.world_position();
  const RVec3 position(p.x, p.y, p.z);
  if (!player) {
    CharacterVirtualSettings settings;
    settings.mShape = w.system.GetBodyInterface().GetShape(link->id);
    if (settings.mShape->GetSubType() != EShapeSubType::Capsule) return false;
    const auto &capsule = static_cast<const CapsuleShape &>(*settings.mShape);
    settings.mSupportingVolume = Plane(JPH::Vec3::sAxisY(), capsule.GetHalfHeightOfCylinder());
    settings.mCharacterPadding = 0.005f;
    player = new CharacterVirtual(&settings, position, JPH::Quat::sIdentity(), &w.system);
    player->RefreshContacts(broad, layers, filter, {}, *w.temp);
  }
  else if ((position - player->GetPosition()).LengthSq() > 1e-10f) {
    player->SetPosition(position);
    player->SetLinearVelocity(JPH::Vec3::sZero());
    player->RefreshContacts(broad, layers, filter, {}, *w.temp);
  }
  CharacterVirtual::ExtendedUpdateSettings stairs;
  stairs.mWalkStairsStepUp = JPH::Vec3(0, 0.23f, 0);
  stairs.mStickToFloorStepDown = JPH::Vec3(0, -0.32f, 0);
  const Vec3 v = g.world_rotation().rotate({0, 0, forward_speed});
  const auto gravity = rb->use_gravity ? w.system.GetGravity() : JPH::Vec3::sZero();
  dt = std::min(dt, 0.1f);
  const int steps = std::max(1, int(std::ceil(dt * 60.f)));
  const float h = dt / steps;
  for (int i = 0; i < steps; ++i) {
    const float fall = rb->use_gravity && !player->IsSupported() ? std::min(0.f, player->GetLinearVelocity().GetY()) : 0.f;
    player->SetLinearVelocity(JPH::Vec3(v.x, fall, v.z) + gravity * h);
    player->ExtendedUpdate(h, gravity, stairs, broad, layers, filter, {}, *w.temp);
  }
  const auto result = player->GetPosition();
  g.set_world_position({float(result.GetX()), float(result.GetY()), float(result.GetZ())});
  return true;
}

const std::vector<vg124::TriggerPair> &vg124::physics_trigger_pairs(const PhysicsWorld &world) {
  return world.pairs;
}

// Contact callbacks can stop when bodies sleep. Query the final pose after all
// substeps instead, without waking actors or touching the solver's manifolds.
static void snapshot_triggers(PhysicsWorld &w) {
  w.pairs.clear();
  if (w.sensors.empty()) return;
  struct Sensors final : BodyFilter {
    uint64_t actor_bits = 0;
    bool ShouldCollideLocked(const Body &body) const override {
      return body.IsSensor() && allowed_pair(actor_bits, body.GetUserData());
    }
  } filter;
  auto &bi = w.system.GetBodyInterface();
  AllHitCollisionCollector<CollideShapeCollector> hits;
  for (const auto &link : w.links) {
    auto actor = bi.GetShape(link.id);
    if (!actor) continue;
    filter.actor_bits = bi.GetUserData(link.id);
    auto pose = bi.GetCenterOfMassTransform(link.id);
    hits.Reset();
    w.system.GetNarrowPhaseQuery().CollideShape(actor.GetPtr(), JPH::Vec3::sReplicate(1.f), pose,
                                               {}, pose.GetTranslation(), hits, {}, {}, filter);
    for (const auto &hit : hits.mHits) {
      auto owner = w.sensors.find(hit.mBodyID2.GetIndexAndSequenceNumber());
      if (owner == w.sensors.end()) continue;
      auto sensor = bi.GetShape(hit.mBodyID2);
      if (!sensor) continue;
      auto part = sensor->GetSubShapeUserData(hit.mSubShapeID2);
      w.pairs.push_back({link.go->id, owner->second, part, uint32_t(filter.actor_bits & 31)});
    }
  }
  vg124::normalize_trigger_pairs(w.pairs);
}

void physics_world_step(PhysicsWorld &w, float dt) {
  if (dt <= 0) return;
  dt = std::min(dt, 0.1f);  // a stalled frame must not explode the simulation
  for (const auto &body : w.free_motion) physics_free_step(*body.go, *body.rb, dt);
  BodyInterface &bi = w.system.GetBodyInterface();
  /* Kinematic bodies follow their GameObject (scripts animate them). */
  for (const auto &l : w.links)
    if (l.rb->is_kinematic) {
      Vec3 p = l.go->world_position();
      bi.MoveKinematic(l.id, RVec3(p.x, p.y, p.z), to_jolt(l.go->world_rotation()), dt);
    }
  const int steps = std::max(1, (int)std::ceil(dt * 60.0f));  // at least 60 Hz, like Unity's fixed step
  w.system.Update(dt, steps, w.temp.get(), w.jobs.get());
  snapshot_triggers(w);
  for (const auto &l : w.links) {
    if (l.rb->is_kinematic) continue;
    RVec3 p;
    JPH::Quat rotation;
    bi.GetPositionAndRotation(l.id, p, rotation);
    l.go->set_world_position({(float)p.GetX(), (float)p.GetY(), (float)p.GetZ()});
    l.go->set_world_rotation(from_jolt(rotation));
    JPH::Vec3 v = bi.GetLinearVelocity(l.id);
    l.rb->velocity = {v.GetX(), v.GetY(), v.GetZ()};
  }
}
#else
struct PhysicsWorld {};
const std::vector<vg124::TriggerPair> &vg124::physics_trigger_pairs(const PhysicsWorld &) {
  static const std::vector<TriggerPair> empty;
  return empty;
}
uint64_t ac123::physics_overlaps(const PhysicsWorld &) { return 0; }
bool ac123::physics_mass(const PhysicsWorld &, uint64_t, float &, Vec3 &) { return false; }
static std::shared_ptr<PhysicsWorld> create_world(Scene &scene, const ac123::PhysicsDefaults &) {
  scene.for_each([](GameObject &g) {
    auto *cc = g.get<CompoundColliderComponent>();
    if (cc && cc->enabled && g.active_in_hierarchy() && !g.get<ColliderComponent>() && cc->data.compare(0, 3, "cc2") == 0)
      Log::warn("Auto Collider on %s unsupported without Jolt. Sphere fallback ignores compound contacts, sensors, masks and materials.", g.name.c_str());
  });
  return nullptr;
}
void physics_world_step(PhysicsWorld &, float) {}
bool physics_move_player(PhysicsWorld &, GameObject &, float, float) { return false; }
void physics_refresh_components(Scene &) {}
void physics_jolt_init() {}
#endif

std::shared_ptr<PhysicsWorld> physics_create(Scene &scene) { return create_world(scene, {}); }

std::shared_ptr<PhysicsWorld> ac123::physics_create_with_defaults(Scene &scene, const PhysicsDefaults &defaults) {
  return create_world(scene, defaults);
}
}  // namespace bl
