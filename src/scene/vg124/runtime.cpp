// SPDX-License-Identifier: GPL-2.0-or-later
#include "runtime.h"
#include "contacts.h"
#include "../ac123/save.h"

#include <algorithm>
#include <cmath>

namespace bl::vg124 {

Runtime &volume_runtime(Scene &scene) {
  if (!scene.volume_runtime) scene.volume_runtime = std::make_shared<Runtime>();
  return *scene.volume_runtime;
}

const std::vector<Event> &volume_events(const Scene &scene) {
  static const std::vector<Event> empty;
  return scene.volume_runtime ? scene.volume_runtime->events : empty;
}

const PostFxFrame *volume_postfx(const Scene &scene, ActorId camera) {
  if (!scene.volume_runtime) return nullptr;
  const auto &frames = scene.volume_runtime->postfx;
  auto it = frames.find(camera);
  return it == frames.end() ? nullptr : &it->second;
}

void stop_volumes(Scene &scene) {
  auto session = std::move(scene.volume_runtime);
  if (!session) return;
  session->events = session->reducer.cancel_all(++session->step);
  session->actions.stop();
  session->gameplay.stop();
  session->world_changes = session->world.stop();
  session->environment.reset();
}

namespace {
using Visit = std::tuple<GroupId, ActorId, Target>;
using Depths = std::map<GroupId, double>;

GameObject *actor_root(GameObject *object) {
  for (GameObject *p = object; p; p = p->parent) {
    auto *player = p->get<PlayerController>();
    if (player && player->enabled) return p;
  }
  return object;
}

// Match installed_compound eligibility before reusing a decoded trigger set.
// Mesh deformation can change source geometry without changing the topology version.
const Runtime::CompoundState &compound_state(Runtime &runtime, GameObject &object) {
  static const Runtime::CompoundState empty;
  auto *component = object.get<CompoundColliderComponent>();
  if (!component || !component->enabled || object.get<ColliderComponent>()) return empty;
  for (const auto &entry : object.components)
    if (entry.get() != component && dynamic_cast<CompoundColliderComponent *>(entry.get())) return empty;
  const auto *mesh = object.evaluated_mesh();
  if (!mesh || object.evaluation_pending(0)) return empty;
  auto &state = runtime.compounds[object.id];
  if (state.mesh == mesh->uid.v && state.version == mesh->version && state.deform == mesh->deform_version &&
      state.solids == component->solids_enabled && state.triggers == component->triggers_enabled &&
      state.data == component->data) return state;

  state = {};
  state.mesh = mesh->uid.v;
  state.version = mesh->version;
  state.deform = mesh->deform_version;
  state.solids = component->solids_enabled;
  state.triggers = component->triggers_enabled;
  state.data = component->data;
  ac123::Compound set;
  if (ac123::installed_compound(object, set)) {
    state.source = set.source;
    bool first = true;
    for (const auto &part : set.parts) {
      if (part.trigger) state.parts.insert(part.id);
      else if (first) {
        state.layer = std::uint32_t(part.layer.value_or(0));
        first = false;
      }
    }
  }
  return state;
}

bool index_member(Runtime &r, const Member &member, const Mat4 &world) {
  auto it = r.indexed.find(member.id);
  if (it != r.indexed.end()) {
    const Member &old = it->second.first;
    if (old.shape == member.shape && old.half_extents == member.half_extents &&
        old.vertices == member.vertices && std::equal(old.local.m, old.local.m + 16, member.local.m) &&
        std::equal(world.m, world.m + 16, it->second.second.m)) return true;
  }
  if (!r.index.upsert(member, world)) return false;
  r.indexed[member.id] = {member, world};
  return true;
}

struct Regions {
  std::map<OwnerId, const Runtime::CompoundState *> installed;
  std::map<MemberId, std::vector<const Group *>> groups;
  std::map<OwnerId, std::vector<const Member *>> triggers;
  std::map<GroupId, std::vector<BlendBox>> boxes;
  std::set<MemberId> live, analytic;
  std::set<GroupId> non_axis;
  std::map<GroupId, const Group *> enabled;
};

Regions prepare(Scene &scene, Runtime &r) {
  Regions regions;
  const Model &model = scene.volume_groups;
  if (valid_model(model)) {
    for (const auto &group : model.groups)
      if (group.enabled) {
        regions.enabled.emplace(group.id, &group);
        for (auto id : group.members) regions.groups[id].push_back(&group);
      }

    for (const auto &m : model.members) {
      if (!m.enabled || !regions.groups.count(m.id)) continue;
      auto *owner = scene.find(m.owner);
      if (!owner || !owner->active_in_hierarchy()) continue;
      if (m.shape == Shape::TriggerPart || m.shape == Shape::AllTriggers) {
        if (!r.physics_available) continue;
        auto [it, first] = regions.installed.try_emplace(m.owner);
        if (first) it->second = &compound_state(r, *owner);
        const auto &set = *it->second;
        if (set.parts.empty() || (m.source_revision && m.source_revision != set.source) ||
            (m.shape == Shape::TriggerPart && !set.parts.count(m.part))) continue;
        regions.triggers[m.owner].push_back(&m);
      } else {
        if (!index_member(r, m, owner->world_matrix())) continue;
        regions.analytic.insert(m.id);
        BlendBox box;
        if (r.index.axis_box(m.id, box.min, box.max))
          for (auto *group : regions.groups.at(m.id)) regions.boxes[group->id].push_back(box);
        else
          for (auto *group : regions.groups.at(m.id)) regions.non_axis.insert(group->id);
      }
      regions.live.insert(m.id);
    }
  }
  for (auto it = r.indexed.begin(); it != r.indexed.end();) {
    if (!regions.analytic.count(it->first)) {
      r.index.erase(it->first);
      it = r.indexed.erase(it);
    } else ++it;
  }
  return regions;
}

double outside(Vec3 p, const BlendBox &b) {
  auto gap = [](double x, double lo, double hi) { return std::max({0., lo - x, x - hi}); };
  return std::hypot(gap(p.x, b.min.x, b.max.x), gap(p.y, b.min.y, b.max.y),
                    gap(p.z, b.min.z, b.max.z));
}

void evaluate(Scene &scene, const std::vector<Point> &points, double dt, bool play) {
  if (!finite_bits(dt) || dt < 0) return;
  Runtime &r = volume_runtime(scene);
  if (r.sampling) return;
  auto session = scene.volume_runtime; // Local handlers can stop Play.
  r.sampling = true;
  r.physics_available = play && scene.jolt_session && scene.physics != nullptr;
  const bool restoring = play && r.restoring;
  if (play) r.restoring = false;
  ++r.step;
  r.seconds += dt;
  r.weights.clear();
  r.reports.clear();
  r.listener = {};
  r.listener_depths.clear();
  const auto regions = prepare(scene, r);
  std::vector<OccupancyContact> contacts;
  std::map<Visit, double> depths;
  std::map<Visit, std::uint32_t> layers;
  std::map<std::pair<ActorId, Target>, Point> targets;
  Depths distances;
  // Only streaming can request an outside target. Other hooks use inside hits.
  std::set<std::string> streaming;
  if (play)
    for (const auto &profile : scene.volume_profiles.profiles)
      if (profile.purpose == "streaming") streaming.insert(std::to_string(profile.id));
  std::vector<const Group *> preload;
  if (!streaming.empty())
    for (const auto &[id, group] : regions.enabled)
      if (regions.boxes.count(id) && std::any_of(group->profile_keys.begin(), group->profile_keys.end(),
          [&](const std::string &key) { return streaming.count(key); })) preload.push_back(group);
  auto hit = [&](const Point &p, MemberId id, double depth) {
    for (const Group *group : regions.groups.at(id)) {
      if (!accepts_target(*group, p)) continue;
      layers[{group->id, p.actor, p.target}] |= 1u << p.layer;
      contacts.push_back({group->id, p.actor, id, p.target});
      auto &d = depths[{group->id, p.actor, p.target}];
      d = std::max(d, depth);
      distances[group->id] = 0;
    }
  };
  for (const Point &p : points) {
    if (!p.actor || p.layer >= 32 || !finite_bits(p.position.x) || !finite_bits(p.position.y) ||
        !finite_bits(p.position.z) || !targets.emplace(std::make_pair(p.actor, p.target), p).second) continue;
    if (p.target == Target::Listener) r.listener = p;
    for (const auto &h : r.index.sample(p)) hit(p, h.member, h.depth);
    for (auto *group : preload) {
      if (!accepts_target(*group, p)) continue;
      const auto id = group->id;
      for (const auto &box : regions.boxes.at(id)) {
        double distance = outside(p.position, box);
        auto it = distances.emplace(id, distance).first;
        it->second = std::min(it->second, distance);
      }
    }
  }
  if (r.physics_available) {
    for (const auto &pair : physics_trigger_pairs(*scene.physics)) {
      auto it = regions.triggers.find(pair.owner);
      auto *actor = scene.find(pair.actor);
      if (it == regions.triggers.end() || !actor || !actor->active_in_hierarchy()) continue;
      if (!regions.installed.at(pair.owner)->parts.count(pair.part)) continue;
      auto *root = actor_root(actor);
      Point p{root->id, root->world_position(), Target::Actor, pair.layer};
      targets.emplace(std::make_pair(p.actor, p.target), p);
      for (auto *m : it->second)
        if (m->shape == Shape::AllTriggers || m->part == pair.part) hit(p, m->id, 0);
    }
  }

  // Distinguish a vanished target or retired region from a real departure.
  std::set<Visit> eligible;
  for (const auto &old : r.previous) {
    auto it = regions.groups.find(old.member);
    auto target = targets.find({old.actor, old.target});
    // A physical hit may have used a different layer than its root point.
    // Recheck the layer of the previous contact when deciding Exit versus Cancel.
    if (target != targets.end() && regions.live.count(old.member) &&
        it != regions.groups.end() && std::any_of(it->second.begin(), it->second.end(),
          [&](const Group *g) {
            return g->id == old.group && (g->layer_mask & r.layers.at({old.group, old.actor, old.target})) &&
                   (old.target == Target::Actor ? g->actors : old.target == Target::Camera ? g->cameras : g->listeners);
          }))
      eligible.emplace(old.group, old.actor, old.target);
  }
  r.layers = std::move(layers);
  r.previous = std::move(contacts);
  r.events = r.reducer.advance(r.step, r.previous, restoring);
  for (auto &event : r.events)
    if (event.kind == EventKind::Exit && !eligible.count({event.group, event.actor, event.target}))
      event.kind = EventKind::Cancel;

  std::map<ActorId, std::vector<PostFxSample>> samples;
  for (auto &[key, depth] : depths) {
    auto [id, actor, target] = key;
    const Group *g = regions.enabled.at(id);
    const auto boxes = regions.boxes.find(id);
    if (g->members.size() > 1 && regions.non_axis.count(id)) {
      std::vector<const BlendSolid *> solids;
      for (auto member : g->members)
        if (auto *s = r.index.blend_solid(member)) solids.push_back(s);
      if (solids.size() > 1)
        depth = std::max(depth, solid_union_depth(targets.at({actor, target}).position, solids));
    } else if (boxes != regions.boxes.end() && boxes->second.size() > 1) {
      depth = std::max(depth, union_depth(targets.at({actor, target}).position, boxes->second));
    }
    r.weights.push_back({id, actor, target, depth, blend_weight(*g, depth)});
    if (target == Target::Camera) samples[actor].push_back({g, depth});
    if (target == Target::Listener && actor == r.listener.actor) r.listener_depths[id] = depth;
  }
  for (const auto &event : r.events)
    if (event.target == Target::Camera && event.kind == EventKind::Cancel)
      cancel_postfx(r.cameras[event.actor], event.group);
  r.postfx.clear();
  for (const auto &[key, p] : targets)
    if (p.target == Target::Camera) {
      auto &state = r.cameras[p.actor];
      // An ordinary exit can still be fading when a group is removed or disabled.
      for (auto it = state.layers.begin(); it != state.layers.end();) {
        const auto profile = std::to_string(it->second.source.id);
        const auto id = (it++)->first;
        const auto group = regions.enabled.find(id);
        if (group == regions.enabled.end() || !accepts_target(*group->second, p) ||
            std::find(group->second->profile_keys.begin(), group->second->profile_keys.end(), profile) ==
                group->second->profile_keys.end() ||
            std::none_of(group->second->members.begin(), group->second->members.end(),
                         [&](MemberId member) { return regions.live.count(member); }))
          cancel_postfx(state, id);
      }
      r.postfx[p.actor] = sample_postfx(state, scene.volume_profiles, samples[p.actor], dt);
    }
  for (auto it = r.cameras.begin(); it != r.cameras.end();)
    if (!r.postfx.count(it->first)) it = r.cameras.erase(it);
    else ++it;

  if (play) {
    Point body;
    for (const auto &p : points)
      if (p.target == Target::Actor && targets.count({p.actor, p.target})) {
        if (!body.actor) body = p;
        auto *player = scene.find(p.actor)->get<PlayerController>();
        if (player && player->enabled) {
          body = p;
          break;
        }
      }
    if (r.eye != r.listener.actor || r.body != body.actor) r.environment.reset();
    r.eye = r.listener.actor;
    r.body = body.actor;
    std::vector<EnvironmentSample> zones;
    for (const auto &group : scene.volume_groups.groups) {
      auto depth = [&](ActorId id, Target target) {
        auto it = depths.find({group.id, id, target});
        return it == depths.end() ? -1. : it->second;
      };
      zones.push_back({group.id, depth(r.eye, Target::Camera), depth(r.body, Target::Actor)});
    }
    r.world_changes = r.world.update(scene.volume_groups, scene.volume_profiles, distances, r.seconds);
    r.environment_frame = r.environment.step(scene.volume_groups, scene.volume_profiles, zones,
        r.listener.position.y, body.position.y, dt, scene.environment);
    if (scene.volume_runtime == session) {
      if (r.gameplay.active()) r.gameplay.advance(scene.volume_groups, scene.volume_profiles, r.events, dt, restoring);
      r.reports = r.actions.dispatch(scene.volume_groups, scene.volume_profiles, r.events, r.seconds, restoring);
    }
  }
  r.sampling = false;
}
} // namespace

void sample_volumes(Scene &scene, const std::vector<Point> &points, float dt) {
  evaluate(scene, points, dt, false);
}

void step_volumes(Scene &scene, float dt) {
  if (scene.volume_groups.groups.empty() && !scene.volume_runtime) return;
  auto &runtime = volume_runtime(scene);
  if (runtime.sampling) return;
  for (auto it = runtime.compounds.begin(); it != runtime.compounds.end();)
    if (!scene.find(it->first)) it = runtime.compounds.erase(it);
    else ++it;
  std::vector<Point> points;
  GameObject *listener = nullptr;
  scene.for_each_ordered([&](GameObject &g, int) {
    if (!g.active_in_hierarchy()) return;
    auto *player = g.get<PlayerController>();
    auto *body = g.get<Rigidbody>();
    if ((player && player->enabled) || (body && body->enabled && actor_root(&g) == &g))
      points.push_back({g.id, g.world_position(), Target::Actor, compound_state(runtime, g).layer});
    if (auto *camera = g.camera(); camera && camera->enabled) {
      points.push_back({g.id, g.world_position(), Target::Camera});
      if (!listener || g.id == scene.active_camera ||
          (listener->id != scene.active_camera && g.name == "Main Camera" && listener->name != g.name))
        listener = &g;
    }
  });
  if (listener) points.push_back({listener->id, listener->world_position(), Target::Listener});
  evaluate(scene, points, dt, true);
}

} // namespace bl::vg124
