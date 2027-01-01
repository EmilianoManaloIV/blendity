// SPDX-License-Identifier: GPL-2.0-or-later
// Live Link (task 0172, ADR 0055): see livelink.h, and docs/LIVELINK.md for the protocol.
#include "livelink.h"
#include "../scene/decal_state.h"
#include <charconv>
#include "editor.h"
#include "../render/raster.h"
#include "history_session.h"
#include "../core/net.h"
#include <chrono>
#include "reference_session.h"
#include "saved_link.h"
#include <random>
#include "export_session.h"
#include "export_results.h"
#include "../image/export_presets.h"
#include "materialwire.h"
#include "artist126/syncsender/a126_syncsender.h"
#include "artist126/recoverywire/a126_recoverywire_remote.h"
#include "artist126/syncsender/a126_syncsender_snapshot.h"
#include "artist126/syncsender/a126_syncsender_surfaces.h"
#include "artist126/material/a126_material_transfer.h"
#include "artist126/material/a126_material_slots.h"
#include "artist126/material/a126_material_surfaces.h"
#include "artist126/recoverywire/a126_recoverywire_jobs.h"
#include "artist126/revisionwire/a126_revisionwire_provider.h"
#include "artist126/probes/a126_probes_1201.h"
#include "artist126/mesh/a126_mesh_channels.h"
#include "ll125/ll125_session.h"
#include "ll125/ll125_asset_adapter.h"
#include "../render/display.h"
#include "../core/edit_epoch.h"
#include "ac123/sender.h"
#include "vg124/sender.h"
#include "../scene/ac123/save.h"
#include "../scene/link_update.h"
#include <locale>
#include <sstream>

#include "../core/core.h"
#include "../core/json.h"
#include "history_delivery.h"
#include <chrono>
#include <future>
#include <utility>
#include "../image/image.h"
#include "artist126/imagewire/a126_imagewire.h"
#include "../render/canvas.h"
#include "../render/lightmapper.h"
#include "../render/light_volume_bake.h"
#include "../render/shading.h"
#include "../scene/animation.h"
#include "../scene/blockout_object.h"
#include "../scene/export.h"
#include "../scene/colliders.h"
#include "../scene/lod.h"
#include "../scene/humanoid.h"
#include "../scene/spring_bones.h"
#include "../scene/unity_package.h"
#include "../scene/visemes.h"
#include "../scene/scene.h"
#include "../scene/reference_exclusion.h"
#include "../texture/procedural_texture.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <vector>

#include <set>
namespace bl::livelink {
namespace sync126 = artist126::syncsender;
namespace mesh126 = artist126::mesh;
using link_update::placement;
namespace rw126 = artist126::revisionwire;
namespace id126 = artist126::identity;
namespace tr126 = artist126::transport;

namespace {

// Reference ownership is local even when an editable Blockout partner supplies
// the visible mesh. Never publish either half through the other's identity.
uint64_t exported_id(const GameObject &member) {
  // A UV projector contributes to its host. Never create an empty destination object.
  if (member.get<SurfaceDecal>()) {
    auto *filter = member.mesh_filter();
    if (!filter || !filter->mesh) return 0;
  }
  if (reference_exclusion::excluded(member)) return 0;
  const uint64_t id = placement(member);
  if (!id || id == member.id) return id;
  const auto *owner = member.scene ? member.scene->find(id) : nullptr;
  return owner && !reference_exclusion::excluded(*owner) ? id : 0;
}

// A mode selection alone does not prove the projection succeeded.
void collect_uv_decals(Scene &scene, GameObject &host, std::set<uint64_t> &out) {
  auto *base = host.get<DecalBase>();
  if (!base || base->layers.empty()) return;
  const char *p = base->layers.data(), *end = p + base->layers.size();
  while (p != end) {
    if (*p == ' ') { ++p; continue; }
    uint64_t id = 0;
    auto parsed = std::from_chars(p, end, id);
    if (parsed.ec != std::errc{} || (parsed.ptr != end && *parsed.ptr != ' ')) return;
    p = parsed.ptr;
    if (!id || id > 9007199254740991ULL) continue;
    auto *g = scene.find(id);
    auto *d = g ? g->get<SurfaceDecal>() : nullptr;
    if (!d || !d->enabled || !d->visible || d->needs_approval || !g->active_in_hierarchy()) continue;
    if (!d->output && d->channels[0] && !d->maps[0].empty()) continue;
    if (g->mesh_filter() && g->mesh_filter()->mesh) continue;
    if (!reference_exclusion::excluded(*g)) out.insert(id);
  }
}

GameObject *exported_member(const Scene &scene, uint64_t id) {
  auto *member = link_update::visible(scene, id);
  return member && exported_id(*member) == id ? member : nullptr;
}

bool local_reference(const Scene &scene, uint64_t id) {
  const auto *owner = scene.find(id);
  const auto *member = link_update::visible(scene, id);
  return (owner && reference_exclusion::excluded(*owner)) ||
         (member && member != owner && reference_exclusion::excluded(*member));
}

// A reference may share its MeshPtr with an authored placement. If it was the
// lowest ID, elect an eligible follower independently for each compatible level.
void exclude_reference_routes(const Scene &scene, link_update::Routes &routes) {
  for (auto it = routes.begin(); it != routes.end();) {
    if (exported_member(scene, it->first)) ++it;
    else it = routes.erase(it);
  }
  std::map<std::pair<size_t, uint64_t>, uint64_t> replacements;
  for (const auto &[id, route] : routes) {
    if (route.mode != link_instances::Mode::Follow) continue;
    for (size_t level = 0; level < route.owners.size(); ++level) {
      const uint64_t owner = route.owners[level];
      if (routes.count(owner)) continue;
      auto &replacement = replacements[{level, owner}];
      if (!replacement || id < replacement) replacement = id;
    }
  }
  for (auto &[id, route] : routes) {
    for (size_t level = 0; level < route.owners.size(); ++level) {
      auto &owner = route.owners[level];
      if (routes.count(owner)) continue;
      const auto replacement = replacements.find({level, owner});
      owner = replacement == replacements.end() ? id : replacement->second;
    }
  }
}

/* Coalescing keys: a newer message of the same kind about the same thing replaces one still queued. The scene's
 * own (the world, the render's look) are keyed on id 0, which no object has. */
enum Kind : uint64_t { kMesh = 1, kDeform, kTransform, kPose, kLight, kCamera, kMaterial, kWorld, kRender, kFilters, kTexture, kWeights, kClip, kCollider, kLod, kLightVolume,
                       kLightVolumeBake, kReflectionProbe, kAvatarComponents };  // (round 402: the avatar's VRChat components, one message kind)
uint64_t ckey(uint64_t id, Kind k) { return id << 5 | (uint64_t)k; }  // (review 397: 5 bits - kLightVolume is 16, past 4 bits it took the id's low bit)
static_assert(kAvatarComponents < 32, "a message kind fits ckey's 5 bits");

/* Round 376: the world as Live Link's `world` message - its mode, colours (linear), sky, HDRI (a path on this
 * computer), fog - and every field by its Inspector name. */
std::string world_message(EnvironmentSettings &e) {
  static const char *modes[] = {"gradient", "sky", "hdri", "color"};
  JsonWriter w;
  w.obj().key("t").str("world").key("mode").str(modes[std::clamp(e.mode, 0, 3)]);
  w.key("sky").nums(&e.sky.x, 3).key("equator").nums(&e.equator.x, 3).key("ground").nums(&e.ground.x, 3).key("color").nums(&e.color.x, 3);
  w.key("hdri").str(e.hdri.empty() ? std::string() : resolve_asset_path(e.hdri.path)).key("strength").num(e.strength).key("rotation").num(e.rotation);
  w.key("turbidity").num(e.turbidity).key("reflection_intensity").num(e.reflection_intensity);
  static const char *fog_modes[] = {"linear", "exponential", "exponential_squared"};
  w.key("fog").obj().key("enabled").boolean(e.fog).key("mode").str(fog_modes[std::clamp(e.fog_mode, 0, 2)]).key("density").num(e.fog_density);
  w.key("start").num(e.fog_start).key("end").num(e.fog_end);
  w.key("color").nums(&e.fog_color.x, 3).key("color_far").nums(&e.fog_color_far.x, 3).end();
  w.key("fields").raw(reflect_to_json([&](Reflector &r) { e.reflect(r); }));
  w.end();
  return w.out;
}

/* Round 376: the scene's render camera as the editor finds it (ADR 0016): the Active Camera, else "Main Camera", else
 * the first enabled camera. */
GameObject *render_camera(Scene &scene) {
  GameObject *chosen = scene.active_camera ? scene.find(scene.active_camera) : nullptr;
  if (chosen && !reference_exclusion::excluded(*chosen) && chosen->camera() && chosen->camera()->enabled && chosen->active_in_hierarchy()) return chosen;
  GameObject *first = nullptr, *main = nullptr;
  scene.for_each_ordered([&](GameObject &g, int) {
    if (!g.camera() || !g.camera()->enabled || !g.active_in_hierarchy() || reference_exclusion::excluded(g)) return;
    first = first ? first : &g;
    main = main ? main : g.name == "Main Camera" ? &g : nullptr;
  });
  return main ? main : first;
}

/* Round 376: the render camera's filter stack - each effect by type, on or off, with its fields - as Live Link's
 * `filters` message; id 0 and no effects when there is no camera. */
std::string filters_message(Scene &scene) {
  GameObject *cam = render_camera(scene);
  JsonWriter w;
  w.obj().key("t").str("filters").key("id").integer(cam ? (int64_t)cam->id : 0).key("effects").arr();
  if (CameraFilters *f = cam ? cam->get<CameraFilters>() : nullptr)
    for (const auto &e : f->effects)
      w.obj().key("type").str(e->type_name()).key("enabled").boolean(e->enabled).key("fields").raw(reflect_to_json([&](Reflector &r) { e->reflect(r); })).end();
  w.end().end();
  return w.out;
}

/* Round 376: the render's look - exposure in stops and the view transform by name ("Standard", "Filmic", "ACES", or
 * an OpenColorIO view's). */
std::string render_message(const RenderSettings &rs) {
  static const char *builtin[] = {"Standard", "Filmic", "ACES"};
  const std::vector<std::string> &names = view_transform_names();
  std::string view = rs.view_transform >= 0 && rs.view_transform < 3 ? builtin[rs.view_transform]
                     : rs.view_transform < (int)names.size() ? names[(size_t)rs.view_transform] : std::string("Standard");
  const size_t ocio = view.find(" (OpenColorIO)");
  if (ocio != std::string::npos) view.resize(ocio);
  if (view.rfind("ACES (full", 0) == 0) view = "ACES";  // (round 405: the engines' ACES - Blender's view names know no "full fit")
  JsonWriter w;
  w.obj().key("t").str("render").key("exposure").num(rs.exposure).key("view_transform").str(view).end();
  return w.out;
}

/* A local transform in glTF's axes: Blendity's left-handed Y up mirrored in X, as the exporter writes meshes. */
struct Trs {
  float v[10];
  bool operator==(const Trs &o) const { return std::memcmp(v, o.v, sizeof(v)) == 0; }
  bool operator!=(const Trs &o) const { return !(*this == o); }
};
Trs trs_from(const Transform &t) {
  return {{-t.position.x, t.position.y, t.position.z, t.rotation.x, -t.rotation.y, -t.rotation.z, t.rotation.w, t.scale.x, t.scale.y, t.scale.z}};
}
Trs trs_of(const GameObject &g) { return trs_from(g.local()); }
void mix_key(uint64_t &h, const void *p, size_t n) {
  const unsigned char *b = static_cast<const unsigned char *>(p);
  for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
}
void write_trs(JsonWriter &w, const Trs &t) {
  w.key("position").nums(t.v, 3);
  w.key("rotation").nums(t.v + 3, 4);
  w.key("scale").nums(t.v + 7, 3);
}

const char *kind_of(const GameObject &g) {
  if (g.mesh_filter() && g.mesh_filter()->mesh) return "mesh";
  if (g.light()) return "light";
  if (g.camera()) return "camera";
  if (g.get<Armature>()) return "armature";
  return "empty";
}
uint64_t armature_id(const GameObject &bone) {
  const Armature *a = is_bone(&bone) ? bone_armature(bone) : nullptr;
  return a && a->owner ? a->owner->id : 0;
}

/* What a mesh looked like when it was last sent: a change of `stamp` with the same topology is a deform. */
struct MeshStamp {
  uint64_t uid = 0;  // (the mesh's own id: a copy, or a mesh made again at the same address, gets a new one)
  uint64_t version = 0, deform_version = 0, topology = 0;
  size_t verts = 0;
  bool operator==(const MeshStamp &o) const {
    return uid == o.uid && version == o.version && deform_version == o.deform_version && topology == o.topology && verts == o.verts;
  }
};
MeshStamp stamp_of(const Mesh *m) {
  if (!m) return {};
  return {m->uid.v, m->version, m->deform_version, m->topology_serial(), m->positions.size()};
}

// Avoid decoding installed sets and copying evaluated geometry on idle comparisons.
struct CompoundStamp {
  MeshStamp mesh;
  Mat4 world;
  std::string data;
  bool pending = false, moving = false;
  bool solids = true, triggers = true;
};

bool same_compound(const GameObject &g, std::shared_ptr<CompoundStamp> &last) {
  const auto *group = g.get<CompoundColliderComponent>();
  if (!group || !group->enabled || g.get<ColliderComponent>() || group->data.compare(0, 4, "cc2 ") != 0) {
    last.reset();
    return false;
  }
  for (const auto &entry : g.components) {
    const auto *other = dynamic_cast<const CompoundColliderComponent *>(entry.get());
    if (other && other != group) {
      last.reset();
      return false;
    }
  }
  const MeshStamp mesh = stamp_of(g.evaluated_mesh());
  const Mat4 world = g.world_matrix();
  const auto *body = g.get<Rigidbody>();
  const bool moving = body && body->enabled;
  const bool pending = g.evaluation_pending(0);
  if (last && last->mesh == mesh && last->moving == moving && last->pending == pending &&
      last->solids == group->solids_enabled && last->triggers == group->triggers_enabled &&
      !std::memcmp(last->world.m, world.m, sizeof(world.m)) && last->data == group->data) return true;
  last = std::make_shared<CompoundStamp>(CompoundStamp{mesh, world, group->data, pending, moving,
                                                       group->solids_enabled, group->triggers_enabled});
  return false;
}

/* What every client was last told about one object. */
struct Sent {
  std::string name, kind;
  uint64_t parent = 0, armature = 0;
  bool active = true, seen = false;
  bool is_static = false;     // (round 381: Contribute GI - Unity's static flags)
  Trs trs{};
  std::vector<int> materials;
  uint64_t light = 0, camera = 0;
  MeshStamp mesh;
  mesh126::State geometry;
  bool preview_dirty = false;
  bool retry_rig_final = false;
  bool rig = false;           // (round 378: sent at rest with its skin / keys)
  MeshStamp base;             // (...the rest mesh it was built from)
  uint64_t rig_key = 0;       // (...its armature, skeleton and Skin settings)
  Mat4 rig_rel;               // (...where the rig sits from the mesh)
  std::shared_ptr<CompoundStamp> compound_stamp;
  bool recreate_collider = false;
  bool collider = false;  // Per-client payloads live in ColliderSender.
  uint64_t light_volume = 0;  // (round 397: its VRC Light Volume message's hash; 0 none sent)
  uint64_t light_volume_bake = 0;  // (round 398: the bakes' generation it sent its bake at; 0 none)
  uint64_t reflection_probe = 0;  // (round 401: its Reflection Probe message's hash; 0 none sent)
  uint64_t avatar_components = 0;  // (round 402: its VRChat components' message's hash; 0 none sent)
  uint64_t lod = 0;           // (...its LOD Group's; 0 none sent)
  uint64_t lod_levels = 0;    // (...what its levels are made from: their count and ratios - review 380)
  MeshStamp lod_base, lod_seen;  // (...the mesh its levels were made from; the mesh last seen, and since when)
  double lod_since = 0.0;
  uint64_t weights = 0;       // (...its shape weights' hash)
  bool wrapped_decal = false;
  bool has_light = false, render_mesh = false, hidden_parent = false, world_active = false;
  Trs world_trs{};
  bool hidden_decal = false;  // Omission retains the old renderer on protected receivers.
  bool structure_equal(const Sent &o) const {
    return name == o.name && kind == o.kind && parent == o.parent && armature == o.armature && active == o.active && materials == o.materials &&
           wrapped_decal == o.wrapped_decal && is_static == o.is_static && has_light == o.has_light && render_mesh == o.render_mesh &&
           hidden_decal == o.hidden_decal && hidden_parent == o.hidden_parent &&
           (!hidden_parent || (world_active == o.world_active && world_trs == o.world_trs && trs == o.trs));
  }
};

/* Round 380: the world kit. A collider as its message - its shape, centre (X mirrored) and sizes; "none" with no
 * Collider on (Convex and Mesh name the object's own mesh, which the client has). */
constexpr const char *kColliderShapes[] = {"box", "sphere", "capsule", "convex", "mesh"};
constexpr double kLodSettle = 0.5;  // (seconds a mesh stands still before its levels are made again: a stroke doesn't decimate each tick)
const ColliderComponent *live_collider(const GameObject &g) {
  const ColliderComponent *c = g.get<ColliderComponent>();
  return c && c->enabled && c->shape >= 0 && c->shape <= int(ColliderShape::Mesh) ? c : nullptr;
}
bool collider_present(const GameObject &g, bool verify_parts = false) {
  // Match Play's component priority even when the single is disabled.
  if (g.get<ColliderComponent>())
    return live_collider(g) && g.active_in_hierarchy() && !blockout_uses_as_piece(g);
  const auto *group = g.get<CompoundColliderComponent>();
  if (!group || !group->enabled || !g.active_in_hierarchy() || blockout_uses_as_piece(g)) return false;
  if (group->data.compare(0, 4, "cc2 ") != 0) return true;
  if (!group->solids_enabled && !group->triggers_enabled) return false;
  // Reconnected receivers use hasCollider to clear saved shapes. Avoid a
  // decode on idle frames; a changed set is filtered in collider_snapshot.
  if (verify_parts && !(group->solids_enabled && group->triggers_enabled)) {
    ac123::Compound set;
    bool inactive = false;
    ac123::installed_compound(g, set, &inactive);
    if (inactive) return false;
  }
  return true;
}
std::string collider_message(const GameObject &g, const std::vector<ColliderPart> &parts) {
  const ColliderComponent *c = live_collider(g);
  JsonWriter w;
  w.obj().key("t").str("collider").key("id").integer((int64_t)placement(g)).key("shape").str(c ? kColliderShapes[c->shape] : "none");
  if (c) {
    const float center[3] = {-c->center.x, c->center.y, c->center.z}, size[3] = {c->size.x, c->size.y, c->size.z};
    w.key("center").nums(center, 3).key("size").nums(size, 3).key("radius").num(c->radius).key("height").num(c->height);
  } else {
    // A legacy receiver clears its previous single collider via "none".
    if (!parts.empty()) {
      w.key("parts").arr();
      for (const auto &p : parts) {
        const auto &q = p.rotation;
        const float center[] = {-p.center.x, p.center.y, p.center.z}, size[] = {p.size.x, p.size.y, p.size.z};
        const float rotation[] = {q.x, -q.y, -q.z, q.w};
        w.obj().key("part").str(std::to_string(p.id)).key("shape").str(kColliderShapes[p.shape])
            .key("center").nums(center, 3).key("size").nums(size, 3).key("rotation").nums(rotation, 4)
            .key("radius").num(p.radius).key("height").num(p.height).end();
      }
      w.end();
    }
  }
  w.end();
  return w.out;
}
ac123::SenderSnapshot removed_collider(uint64_t id) {
  ac123::SenderSnapshot removed;
  removed.event.owner = id;
  removed.event.op = ac123::WireOp::Remove;
  removed.legacy = "{\"t\":\"collider\",\"id\":" + std::to_string(id) + ",\"shape\":\"none\"}";
  return removed;
}

ac123::SenderSnapshot collider_snapshot(const GameObject &g) {
  ac123::SenderSnapshot snapshot;
  auto &event = snapshot.event;
  event.owner = placement(g);
  event.op = ac123::WireOp::Remove;
  snapshot.single = live_collider(g) != nullptr;
  snapshot.legacy = collider_message(g, {});
  const auto *group = g.get<CompoundColliderComponent>();
  snapshot.conflict = snapshot.single && group && group->enabled;
  if (g.get<ColliderComponent>() || !group || !group->enabled) return snapshot;

  event.op = ac123::WireOp::Unavailable;
  event.reason = "stale";
  if (group->data.compare(0, 4, "cc2 ") == 0) {
    ac123::Compound set;
    bool inactive = false;
    if (!ac123::installed_compound(g, set, &inactive)) {
      if (inactive) {
        event.op = ac123::WireOp::Remove;
        event.reason.clear();
      }
      return snapshot;
    }
    // Current editor fits use geometry_source with no extra dependencies.
    if (!set.dependencies.empty()) {
      event.reason = "dependencies";
      return snapshot;
    }
    const auto *body = g.get<Rigidbody>();
    // The scene stream has no installed mass/inertia evidence or peer body binding.
    if (set.moving || (body && body->enabled)) {
      event.reason = "motion";
      return snapshot;
    }
    ac123::Part world;
    for (const auto &p : set.parts) {
      if (!ac123::world_part(g.world_matrix(), p, world)) {
        event.reason = "transform";
        return snapshot;
      }
    }
    event.source = set.source;
    event.moving = set.moving;
    event.parts = std::move(set.parts);
  } else {
    std::vector<ColliderPart> parts;
    if (!compound_parts(g, parts)) return snapshot;
    // compound_parts has already validated the cc1 source against the evaluated mesh.
    std::istringstream in(group->data);
    in.imbue(std::locale::classic());
    std::string tag;
    if (!(in >> tag >> event.source)) return snapshot;
    if (parts.size() <= ac123::kWireParts) {
      auto message = collider_message(g, parts);
      if (message.size() <= ac123::kWireBytes) {
        snapshot.legacy = std::move(message);
        snapshot.legacy_parts = true;
      }
    }
    for (const auto &p : parts) {
      ac123::Part part;
      part.id = p.id;
      part.shape = static_cast<ac123::Shape>(p.shape);
      part.center = p.center;
      part.rotation = p.rotation;
      part.size = p.size;
      part.radius = p.radius;
      part.height = p.height;
      event.parts.push_back(std::move(part));
    }
  }
  event.op = ac123::WireOp::Set;
  event.reason.clear();
  return snapshot;
}

/* Round 401: a Reflection Probe as its message - Unity's fields, the box offset X-mirrored as a collider's centre. */
const ReflectionProbeComponent *live_probe(const GameObject &g) {
  const ReflectionProbeComponent *p = g.get<ReflectionProbeComponent>();
  return p && p->enabled ? p : nullptr;
}
std::string reflection_probe_message(const GameObject &g) {
  const ReflectionProbeComponent *p = live_probe(g);
  JsonWriter w;
  w.obj().key("t").str("reflectionprobe").key("id").integer((int64_t)g.id);
  if (!p) return w.key("none").boolean(true).end(), w.out;
  static const char *modes[] = {"baked", "realtime", "custom"};
  const float size[3] = {p->box_size.x, p->box_size.y, p->box_size.z}, offset[3] = {-p->box_offset.x, p->box_offset.y, p->box_offset.z};
  w.key("mode").str(modes[std::max(0, std::min(2, p->mode))]).key("size").nums(size, 3).key("offset").nums(offset, 3).key("projection").boolean(p->box_projection);
  w.key("intensity").num(p->intensity).key("blend").num(p->blend_distance).key("importance").integer(p->importance).key("resolution").integer(p->resolution);
  w.key("hdr").boolean(p->hdr).key("near").num(p->near_clip).key("far").num(p->far_clip);
  w.end();
  return w.out;
}

/* Round 402 (ADR 0100): the avatar's VRChat components on an object as one message - the descriptor, each PhysBone,
 * PhysBone Collider, Contact and VRC Constraint with Unity's fields (object references by Blendity's ids; enums by the
 * SDK's names); "none" with none on. The bridge sets them on the real SDK's components by reflection. */
bool has_avatar_components(const GameObject &g) {
  for (const auto &c : g.components) {
    const char *t = c->type_name();
    if (!std::strcmp(t, AvatarDescriptorComponent::kName) || !std::strcmp(t, PhysBoneComponent::kName) || !std::strcmp(t, PhysBoneColliderComponent::kName) ||
        !std::strcmp(t, ContactComponent::kName) || !std::strcmp(t, VRCConstraintComponent::kName) || !std::strcmp(t, SceneDescriptorComponent::kName) ||
        !std::strcmp(t, PipelineManagerComponent::kName))
      return true;
  }
  return false;
}
int64_t id_by_name(const Scene &scene, const std::string &name) {
  const GameObject *g = name.empty() ? nullptr : scene.find_by_name(name);
  return g ? (int64_t)exported_id(*g) : 0;
}
void ids_by_names(JsonWriter &w, const char *key, const Scene &scene, const std::string &names) {
  w.key(key).arr();
  size_t at = 0;
  while (at <= names.size()) {
    const size_t semi = names.find(';', at);
    const std::string n = names.substr(at, semi == std::string::npos ? std::string::npos : semi - at);
    if (!n.empty()) w.integer(id_by_name(scene, n));
    if (semi == std::string::npos) break;
    at = semi + 1;
  }
  w.end();
}
void quat_x(JsonWriter &w, const char *key, Quat q) {  // (Unity's axes as Blendity keeps them - the bridge sets them as they are; review 402)
  const float v[4] = {q.x, q.y, q.z, q.w};
  w.key(key).nums(v, 4);
}
void vec3_x(JsonWriter &w, const char *key, Vec3 v) {
  const float a[3] = {v.x, v.y, v.z};
  w.key(key).nums(a, 3);
}
std::string avatar_components_message(const Scene &scene, const GameObject &g) {
  JsonWriter w;
  w.obj().key("t").str("vrccomponents").key("id").integer((int64_t)g.id);
  if (!has_avatar_components(g)) return w.key("none").boolean(true).end(), w.out;
  static const char *advanced[] = {"False", "True", "Other"};
  static const char *integrations[] = {"Simplified", "Advanced"}, *children[] = {"Ignore", "First", "Average"}, *immobiles[] = {"AllMotion", "World"};
  static const char *limits[] = {"None", "Angle", "Hinge", "Polar"}, *shapes[] = {"Sphere", "Capsule", "Plane"}, *receivers[] = {"Constant", "OnEnter", "Proximity"};
  static const char *lips[] = {"Default", "JawFlapBone", "JawFlapBlendShape", "VisemeBlendShape", "VisemeParameterOnly"}, *lids[] = {"None", "Bones", "Blendshapes"};
  static const char *kinds[] = {"Parent", "Position", "Rotation", "Scale", "LookAt", "Aim"};
  auto pick = [](const char *const *names, int n, int v) { return names[std::max(0, std::min(n - 1, v))]; };
  w.key("components").arr();
  for (const auto &comp : g.components) {
    if (const auto *a = dynamic_cast<const AvatarDescriptorComponent *>(comp.get())) {
      w.obj().key("kind").str("descriptor").key("enabled").boolean(a->enabled);
      vec3_x(w, "view", a->view_position);
      w.key("lipSync").str(pick(lips, 5, a->lip_sync)).key("jaw").integer(id_by_name(scene, a->jaw_bone));
      quat_x(w, "jawClosed", a->jaw_closed), quat_x(w, "jawOpen", a->jaw_open);
      w.key("visemeMesh").integer(id_by_name(scene, a->viseme_mesh)).key("mouthOpen").str(a->mouth_open_shape).key("jawFlapShape").str(a->jaw_flap_shape);
      w.key("visemes").arr();
      for (const std::string &v : a->visemes) w.str(v);
      w.end();
      w.key("eyeLook").boolean(a->eye_look).key("confidence").num(a->eye_confidence).key("excitement").num(a->eye_excitement);
      w.key("leftEye").integer(id_by_name(scene, a->left_eye)).key("rightEye").integer(id_by_name(scene, a->right_eye));
      static const char *looks[5] = {"straight", "up", "down", "left", "right"};
      for (int k = 0; k < 5; k++) {
        w.key(looks[k]).obj().key("linked").boolean(a->look_linked[k]);
        quat_x(w, "left", a->look_left[k]), quat_x(w, "right", a->look_right[k]);
        w.end();
      }
      w.key("eyelidType").str(pick(lids, 3, a->eyelid_type)).key("eyelidsMesh").integer(id_by_name(scene, a->eyelids_mesh));
      w.key("eyelidBones").arr();
      for (const std::string &b : a->eyelid_bones) w.integer(id_by_name(scene, b));
      w.end();
      w.key("eyelidShapes").arr();
      for (int s : a->eyelid_shapes) w.integer(s);
      w.end();
      w.key("customizeLayers").boolean(a->customize_layers).key("layers").arr();
      for (int k = 0; k < 8; k++) {
        const AvatarDescriptorComponent::Layer &l = k < 5 ? a->base_layers[k] : a->special_layers[k - 5];
        w.obj().key("enabled").boolean(l.enabled).key("type").integer(l.type).key("controller").str(l.controller).key("mask").str(l.mask).key("default").boolean(l.is_default).end();
      }
      w.end();
      w.key("customExpressions").boolean(a->custom_expressions).key("menu").str(a->expressions_menu).key("parameters").str(a->expression_parameters);
      w.end();
    }
    else if (const auto *p = dynamic_cast<const PhysBoneComponent *>(comp.get())) {
      w.obj().key("kind").str("physbone").key("enabled").boolean(p->enabled).key("unityId").str(p->unity_id);
      w.key("integrationType").str(pick(integrations, 2, p->integration_type)).key("root").integer(id_by_name(scene, p->root_transform));
      ids_by_names(w, "ignore", scene, p->ignore_transforms);
      const float ep[3] = {p->endpoint_position.x, p->endpoint_position.y, p->endpoint_position.z};
      w.key("endpoint").nums(ep, 3).key("multiChildType").str(pick(children, 3, p->multi_child_type));
      w.key("pull").num(p->pull).key("spring").num(p->spring).key("stiffness").num(p->stiffness).key("gravity").num(p->gravity).key("gravityFalloff").num(p->gravity_falloff);
      w.key("immobileType").str(pick(immobiles, 2, p->immobile_type)).key("immobile").num(p->immobile).key("allowCollision").str(pick(advanced, 3, p->allow_collision));
      w.key("radius").num(p->radius);
      ids_by_names(w, "colliders", scene, p->colliders);
      const float lr[3] = {p->limit_rotation.x, p->limit_rotation.y, p->limit_rotation.z};
      w.key("limitType").str(pick(limits, 4, p->limit_type)).key("maxAngleX").num(p->max_angle_x).key("maxAngleZ").num(p->max_angle_z).key("limitRotation").nums(lr, 3);
      w.key("allowGrabbing").str(pick(advanced, 3, p->allow_grabbing)).key("allowPosing").str(pick(advanced, 3, p->allow_posing)).key("grabMovement").num(p->grab_movement);
      w.key("maxStretch").num(p->max_stretch).key("maxSquish").num(p->max_squish).key("stretchMotion").num(p->stretch_motion).key("snapToHand").boolean(p->snap_to_hand);
      w.key("isAnimated").boolean(p->is_animated).key("resetWhenDisabled").boolean(p->reset_when_disabled).key("parameter").str(p->parameter).key("showGizmos").boolean(p->show_gizmos);
      w.end();
    }
    else if (const auto *pc = dynamic_cast<const PhysBoneColliderComponent *>(comp.get())) {
      w.obj().key("kind").str("collider").key("enabled").boolean(pc->enabled).key("unityId").str(pc->unity_id).key("root").integer(id_by_name(scene, pc->root_transform));
      w.key("shapeType").str(pick(shapes, 3, pc->shape_type)).key("insideBounds").boolean(pc->inside_bounds).key("radius").num(pc->radius).key("height").num(pc->height);
      vec3_x(w, "position", pc->position), quat_x(w, "rotation", pc->rotation);
      w.key("bonesAsSpheres").boolean(pc->bones_as_spheres).end();
    }
    else if (const auto *ct = dynamic_cast<const ContactComponent *>(comp.get())) {
      w.obj().key("kind").str(ct->receiver ? "receiver" : "sender").key("enabled").boolean(ct->enabled).key("unityId").str(ct->unity_id).key("root").integer(id_by_name(scene, ct->root_transform));
      w.key("shapeType").str(pick(shapes, 2, ct->shape_type)).key("radius").num(ct->radius).key("height").num(ct->height);
      vec3_x(w, "position", ct->position), quat_x(w, "rotation", ct->rotation);
      w.key("tags").arr();
      size_t at = 0;
      while (at <= ct->tags.size()) {
        const size_t semi = ct->tags.find(';', at);
        const std::string t = ct->tags.substr(at, semi == std::string::npos ? std::string::npos : semi - at);
        if (!t.empty()) w.str(t);
        if (semi == std::string::npos) break;
        at = semi + 1;
      }
      w.end();
      w.key("allowSelf").boolean(ct->allow_self).key("allowOthers").boolean(ct->allow_others).key("localOnly").boolean(ct->local_only);
      w.key("receiverType").str(pick(receivers, 3, ct->receiver_type)).key("parameter").str(ct->parameter).key("value").num(ct->value).key("minVelocity").num(ct->min_velocity).end();
    }
    else if (const auto *sd = dynamic_cast<const SceneDescriptorComponent *>(comp.get())) {  // (round 403)
      static const char *orders[] = {"First", "Sequential", "Random", "Demo"}, *orients[] = {"Default", "AlignPlayerWithSpawnPoint", "AlignRoomWithSpawnPoint"};
      static const char *behaviours[] = {"Respawn", "Destroy"};
      w.obj().key("kind").str("scenedescriptor").key("enabled").boolean(sd->enabled).key("unityId").str(sd->unity_id);
      ids_by_names(w, "spawns", scene, sd->spawns);
      w.key("spawnOrder").str(pick(orders, 4, sd->spawn_order)).key("spawnOrientation").str(pick(orients, 3, sd->spawn_orientation));
      w.key("referenceCamera").integer(id_by_name(scene, sd->reference_camera)).key("respawnHeight").num(sd->respawn_height);
      w.key("respawnBehaviour").str(pick(behaviours, 2, sd->respawn_behaviour)).key("forbidUserPortals").boolean(sd->forbid_user_portals);
      w.key("interactThruLayers").integer(sd->interact_thru_layers).key("autoSpatialize").boolean(sd->auto_spatialize);
      const float gr[3] = {sd->gravity.x, sd->gravity.y, sd->gravity.z};
      w.key("gravity").nums(gr, 3).key("capacity").integer(sd->capacity).key("drawDistance").num(sd->draw_distance).end();
    }
    else if (const auto *pm = dynamic_cast<const PipelineManagerComponent *>(comp.get())) {
      w.obj().key("kind").str("pipeline").key("blueprintId").str(pm->blueprint_id).key("contentType").str(pm->content_type == 1 ? "world" : "avatar").end();
    }
    else if (const auto *vc = dynamic_cast<const VRCConstraintComponent *>(comp.get())) {
      w.obj().key("kind").str("constraint").key("enabled").boolean(vc->enabled).key("unityId").str(vc->unity_id).key("constraint").str(pick(kinds, 6, vc->kind));
      w.key("isActive").boolean(vc->is_active).key("globalWeight").num(vc->global_weight).key("target").integer(id_by_name(scene, vc->target_transform));
      w.key("solveInLocalSpace").boolean(vc->solve_in_local_space).key("freezeToWorld").boolean(vc->freeze_to_world).key("locked").boolean(vc->locked);
      w.key("sources").arr();
      for (const auto &s : vc->sources) {
        w.obj().key("transform").integer(id_by_name(scene, s.transform)).key("weight").num(s.weight);
        vec3_x(w, "positionOffset", s.position_offset);
        const float ro[3] = {s.rotation_offset.x, s.rotation_offset.y, s.rotation_offset.z};
        w.key("rotationOffset").nums(ro, 3).end();
      }
      w.end();
      vec3_x(w, "positionOffset", vc->position_offset), vec3_x(w, "positionAtRest", vc->position_at_rest);
      const float ro[3] = {vc->rotation_offset.x, vc->rotation_offset.y, vc->rotation_offset.z}, rr[3] = {vc->rotation_at_rest.x, vc->rotation_at_rest.y, vc->rotation_at_rest.z};
      const float so[3] = {vc->scale_offset.x, vc->scale_offset.y, vc->scale_offset.z}, sr[3] = {vc->scale_at_rest.x, vc->scale_at_rest.y, vc->scale_at_rest.z};
      w.key("rotationOffset").nums(ro, 3).key("rotationAtRest").nums(rr, 3).key("scaleOffset").nums(so, 3).key("scaleAtRest").nums(sr, 3);
      w.key("affects").arr();
      for (bool b : vc->affects) w.boolean(b);
      w.end();
      w.key("affectsRotation").arr();
      for (bool b : vc->affects_rotation) w.boolean(b);
      w.end().end();
    }
  }
  w.end().end();
  return w.out;
}

}  // namespace
std::string avatar_components_message_for_test(const Scene &scene, const GameObject &g) { return avatar_components_message(scene, g); }
namespace {

/* Round 397: a VRC Light Volume as its message - the package's fields (the box is the object's transform, sent as any
 * object's); Unity's Bake off when Blendity bakes it; "none" with none on. */
const LightVolumeComponent *live_volume(const GameObject &g) {
  const LightVolumeComponent *v = g.get<LightVolumeComponent>();
  return v && v->enabled ? v : nullptr;
}
std::string light_volume_message(const GameObject &g, bool local) {
  const LightVolumeComponent *v = live_volume(g);
  JsonWriter w;
  w.obj().key("t").str("lightvolume").key("id").integer((int64_t)g.id);
  if (!v) return w.key("none").boolean(true).end(), w.out;
  const float res[3] = {(float)v->resolution[0], (float)v->resolution[1], (float)v->resolution[2]};
  w.key("dynamic").boolean(v->dynamic).key("additive").boolean(v->additive).key("color").nums(&v->color.x, 3).key("intensity").num(v->intensity);
  w.key("smooth_blending").num(v->smooth_blending).key("exposure").num(v->exposure).key("shadows").num(v->shadows).key("highlights").num(v->highlights);
  w.key("bake").boolean(local || (v->bake && !v->bake_in_blendity)).key("bake_in_blendity").boolean(!local && v->bake_in_blendity);
  w.key("adaptive").boolean(v->adaptive_resolution).key("voxels_per_unit").num(v->voxels_per_unit).key("resolution").nums(res, 3);
  w.end();
  return w.out;
}
/* An LOD Group as its message: each level's screen size and triangle ratio, whether it culls; "screen":[] with none on.
 * A mesh that deforms every frame has none (its levels would be decimated a frame each, as the Game view says). */
const LODGroupComponent *live_lod(const GameObject &g) {
  const LODGroupComponent *l = g.get<LODGroupComponent>();
  return l && l->enabled && !lod_deforms(g) ? l : nullptr;
}
int lod_levels(const LODGroupComponent &l) { return std::max(1, std::min(LODGroupComponent::kMax, l.levels)); }
/* What the levels are made from: their count and ratios (a screen size or Cull changed sends no levels - review 380). */
uint64_t lod_levels_key(const GameObject &g) {
  const LODGroupComponent *l = live_lod(g);
  if (!l) return 0;
  uint64_t h = 1469598103934665603ull;
  const int n = lod_levels(*l);
  mix_key(h, &n, sizeof(n));
  mix_key(h, l->ratio, sizeof(float) * (size_t)n);
  return h | 1;
}
std::string lod_message(const GameObject &g) {
  const LODGroupComponent *l = live_lod(g);
  const int n = l ? lod_levels(*l) : 0;
  JsonWriter w;
  w.obj().key("t").str("lod").key("id").integer((int64_t)placement(g)).key("screen").nums(l ? l->screen : nullptr, n).key("ratio").nums(l ? l->ratio : nullptr, n);
  w.key("cull").boolean(l && l->cull).end();
  return w.out;
}

/* Round 381: VRChat's setup. An armature is an avatar's when it has eyes (the Avatar window's LeftEye / RightEye), a
 * mesh skinned to it with vrc.v_* keys, or a humanoid Head. Its avatar root is the nearest object above both it and
 * every mesh skinned to it (VRChat's descriptor sits there, the meshes in its hierarchy); the view - between the eyes
 * at rest, else a little above the Head - in that root's space and glTF's axes. "" when it is none of these. */
constexpr const char *kBlinkNames[] = {"vrc.blink_left", "vrc.blink_right", "vrc.lowerlid_left", "vrc.lowerlid_right"};
constexpr double kAvatarEvery = 1.0;       // (seconds between looks at an armature's avatar setup)
constexpr int kAvatarLooksPerTick = 4;     // (armatures looked at in one tick: many rigs spread over frames - review 381)
const Vec3 kViewAboveHead{0, 0.1f, 0.05f};  // (the view without eyes: this far above and in front of the Head, metres)
const Vec3 kViewNoHead{0, 1.6f, 0.05f};     // (...without a Head either: a standing person's eyes)

/* The meshes each armature's Skin names, by the armature's name: filled as the objects are met. */
using SkinIndex = std::unordered_map<std::string, std::vector<GameObject *>>;
void index_skin(SkinIndex &ix, GameObject &g) {
  const SkinModifier *sk = g.get<SkinModifier>();
  if (sk && sk->enabled && !sk->object.empty() && g.mesh_filter() && g.mesh_filter()->mesh) ix[sk->object].push_back(&g);
}
GameObject *named_below(GameObject &root, const std::string &name) {
  for (GameObject *c : root.children) {
    if (c->name == name) return c;
    if (GameObject *d = named_below(*c, name)) return d;
  }
  return nullptr;
}
/* The armature's bones' names, ids and parents: what its humanoid analysis reads (cached by it). */
void mix_structure(uint64_t &h, const GameObject &g) {
  mix_key(h, &g.id, sizeof(g.id));
  mix_key(h, g.name.data(), g.name.size());
  const size_t n = g.children.size();
  mix_key(h, &n, sizeof(n));
  for (const GameObject *c : g.children) mix_structure(h, *c);
}
/* The mesh among `meshes` with the most of `names` among its keys (nullptr: none). */
GameObject *keyed_mesh(const std::vector<GameObject *> &meshes, const std::vector<std::string> &names) {
  std::pair<GameObject *, int> best{nullptr, 0};
  for (GameObject *g : meshes) {
    int n = 0;
    for (const ShapeKey &k : g->mesh_filter()->mesh->shape_keys) n += std::find(names.begin(), names.end(), k.name) != names.end();
    if (n > best.second) best = {g, n};
  }
  return best.first;
}
/* Something drawn under `root` (a mesh, skinned or not): an avatar's body. */
bool drawn_under(const GameObject &root) {
  std::vector<const GameObject *> under{&root};
  for (size_t n = 0; !under.empty() && n < 100000; n++) {
    const GameObject *g = under.back();
    under.pop_back();
    if (g->get<MeshRenderer>() && g->get<MeshFilter>()) return true;
    for (const GameObject *k : g->children) under.push_back(k);
  }
  return false;
}
/* The nearest object above (or at) the armature that every mesh sits under; nullptr when there is none. */
GameObject *avatar_root(GameObject &arm, const std::vector<GameObject *> &meshes) {
  std::vector<GameObject *> up;
  for (GameObject *g = &arm; g; g = g->parent) up.push_back(g);
  size_t at = 0;
  for (GameObject *m : meshes) {
    GameObject *g = m;
    while (g && std::find(up.begin(), up.end(), g) == up.end()) g = g->parent;
    if (!g) return nullptr;
    at = std::max(at, (size_t)(std::find(up.begin(), up.end(), g) - up.begin()));
  }
  return up[at];
}
/* Where `bone` rests in `root`'s space (a bone's rest - relative to the armature's parent - or where any other object
 * stands now). */
Vec3 rest_in(const GameObject &root, const GameObject &arm, const std::vector<ArmatureBone> &bones, const GameObject &bone) {
  const Mat4 to_root = root.world_matrix().inverse();
  for (const ArmatureBone &b : bones)
    if (b.object == &bone) return (to_root * armature_base(arm) * b.rest).point(Vec3());
  return (to_root * bone.world_matrix()).point(Vec3());
}
void write_keys(JsonWriter &w, const char *key, GameObject *mesh, const std::vector<std::string> &names) {
  w.key(key).obj().key("mesh").integer(mesh ? (int64_t)mesh->id : 0).key("shapes").arr();
  for (const std::string &n : names) w.str(n);
  w.end().end();
}
/* The armature's spring chains (SpringBone on each chain's first bone) - not those of an armature inside it (a hair
 * rig has its own message: review 381). */
void spring_chains(GameObject &g, JsonWriter &w, int &n) {
  for (GameObject *c : g.children) {
    if (c->get<Armature>()) continue;
    if (const SpringBone *s = c->get<SpringBone>(); s && s->enabled) {
      w.obj().key("root").integer((int64_t)c->id).key("label").integer(s->label).key("stiffness").num(s->stiffness).key("damping").num(s->damping);
      w.key("gravity").num(s->gravity).key("radius").num(s->radius).key("bend").num(s->bend).end();
      n++;
    }
    spring_chains(*c, w, n);
  }
}
std::string springs_message(GameObject &arm) {
  JsonWriter w;
  int n = 0;
  w.obj().key("t").str("springs").key("id").integer((int64_t)arm.id).key("chains").arr();
  spring_chains(arm, w, n);
  w.end().end();
  return n ? w.out : std::string();
}
/* What an armature last sent of its VRChat setup, and its humanoid Head found for a skeleton (looked for again only
 * when the skeleton changes: the analysis is the costly part - review 381). */
struct AvatarSent {
  uint64_t avatar = 0, springs = 0;  // (the messages' hashes; 0 none sent)
  uint64_t skeleton = 0, head = 0;   // (the skeleton's key and its Head's id)
  double last = -1e9;
  bool seen = false, warned = false;
};
GameObject *avatar_head(Scene &scene, GameObject &arm, AvatarSent &as) {
  if (GameObject *h = named_below(arm, "Head")) return h;
  uint64_t key = 1469598103934665603ull;
  mix_structure(key, arm);
  if (key != as.skeleton) {
    as.skeleton = key;
    GameObject *h = humanoid::map(scene, arm).part[humanoid::Head];
    as.head = h ? h->id : 0;
  }
  return as.head ? scene.find(as.head) : nullptr;
}
std::string avatar_message(Scene &scene, GameObject &arm, const std::vector<GameObject *> &meshes, AvatarSent &as) {
  GameObject *left = named_below(arm, "LeftEye"), *right = named_below(arm, "RightEye");
  const bool eyes = left && right;
  GameObject *visemes = keyed_mesh(meshes, vrchat_viseme_names());
  const std::vector<std::string> blinks(std::begin(kBlinkNames), std::end(kBlinkNames));
  GameObject *blink = keyed_mesh(meshes, blinks);
  GameObject *head = eyes ? nullptr : avatar_head(scene, arm, as);
  if (!eyes && !visemes && !head) return "";
  GameObject *root = avatar_root(arm, meshes);
  const bool body = root && drawn_under(*root);  // (re-check 396: a rig with eyes and no mesh under its root is no body either)
  if (!root && !as.warned)
    Log::warn("Live Link: %s's meshes aren't under one object with it - VRChat's avatar is what its root holds, so none is set up until they are "
              "(parent them under one)", arm.name.c_str());
  if (root && !body && !as.warned) Log::warn("Live Link: %s has no mesh under %s - VRChat's avatar is what its root holds, so none is set up yet",
                                             arm.name.c_str(), root->name.c_str());
  as.warned = !body;
  if (!body) return "";  // (round 396: the descriptor on the armature alone was an avatar with no body - the real SDK counted 0 polygons)
  std::vector<ArmatureBone> bones;
  armature_bones(arm, bones);
  const Vec3 view = eyes ? (rest_in(*root, arm, bones, *left) + rest_in(*root, arm, bones, *right)) * 0.5f
                    : head ? rest_in(*root, arm, bones, *head) + kViewAboveHead : kViewNoHead;
  const float v[3] = {-view.x, view.y, view.z};
  JsonWriter w;
  w.obj().key("t").str("avatar").key("id").integer((int64_t)arm.id).key("root").integer((int64_t)root->id).key("view").nums(v, 3);
  write_keys(w, "visemes", visemes, vrchat_viseme_names());
  write_keys(w, "blink", blink, blinks);
  w.key("eyes").obj().key("left").integer(left ? (int64_t)left->id : 0).key("right").integer(right ? (int64_t)right->id : 0).end();
  w.end();
  return w.out;
}

/* Round 379: clips. What a bake needs, taken on the main thread - each keyed object's id, its local transform now (an
 * axis the clip doesn't key keeps it) and copies of its Position, Rotation and Scale tracks - baked and sent on the clip
 * worker (review 379: a minute of mocap had cost 60 ms a send on the main thread). */
constexpr double kClipMinGap = 0.25;          // (seconds between a clip's sends while it keeps changing: at most 4 a second)
constexpr int kClipFloats = 10;               // (a sample: position 3, rotation 4, scale 3)
constexpr size_t kMaxClipBytes = 32u << 20;   // (a bigger bake isn't sent: Log::warn says so)

struct ClipTarget {
  uint64_t id = 0;
  Transform base;
  std::vector<AnimTrack> tracks;
  bool turns = false;  // (a Rotation track: the rotation made from the Euler angles)
};
struct ClipJob {
  uint64_t root = 0;
  std::string name, asset;
  float fps = 60.0f;
  bool loop = true;
  int frames = 0;
  std::vector<ClipTarget> targets;
  std::vector<int> clients;  // besides every ready client when `broadcast`
  bool broadcast = false;
};
/* A clip as it went: its asset and object, its version, and a stamp of what else the bake reads - the objects its
 * tracks name, their axes the clip doesn't key, the root's kind (review 379) - compared again each tick, sent once
 * kClipMinGap has passed. */
struct ClipSent {
  std::weak_ptr<AnimationClip> clip;
  std::string asset;
  uint64_t version = 0, stamp = 0;
  double last = -1e9;
  bool seen = false;
};

/* The objects a clip's transform tracks name below `root`, each with its tracks. */
struct ClipUse {
  GameObject *g = nullptr;
  std::vector<const AnimTrack *> tracks;
};
std::vector<ClipUse> clip_uses(const AnimationClip &c, GameObject &root) {
  std::vector<ClipUse> uses;
  std::unordered_map<GameObject *, size_t> at;
  for (const AnimTrack &t : c.tracks) {
    if (t.keys.empty() || !is_transform_property(t.property)) continue;
    GameObject *g = anim_target(root, t.path);
    if (!g) continue;
    auto [it, fresh] = at.emplace(g, uses.size());
    if (fresh) uses.push_back({g, {}});
    uses[it->second].tracks.push_back(&t);
  }
  return uses;
}

/* What of an object a bake reads besides its tracks: the axes they don't key. */
void mix_unkeyed(uint64_t &h, const ClipUse &u) {
  bool keyed[9] = {};  // (position, euler, scale: x y z)
  for (const AnimTrack *k : u.tracks) keyed[(k->property == "Position" ? 0 : k->property == "Rotation" ? 3 : 6) + std::max(0, std::min(2, k->axis))] = true;
  const Transform &t = u.g->local();
  const float v[9] = {t.position.x, t.position.y, t.position.z, t.euler_hint.x, t.euler_hint.y, t.euler_hint.z, t.scale.x, t.scale.y, t.scale.z};
  for (int i = 0; i < 9; i++)
    if (!keyed[i]) mix_key(h, &v[i], sizeof(float));
  if (!keyed[3] && !keyed[4] && !keyed[5]) mix_key(h, &t.rotation, sizeof(Quat));
}
uint64_t clip_stamp(const std::vector<ClipUse> &uses, const std::string &root_kind) {
  uint64_t h = 1469598103934665603ull;
  mix_key(h, root_kind.data(), root_kind.size());
  for (const ClipUse &u : uses) {
    mix_key(h, &u.g->id, sizeof(u.g->id));
    mix_unkeyed(h, u);
  }
  return h;
}

void set_axis(Transform &t, const AnimTrack &k, float v) {
  const int a = std::max(0, std::min(2, k.axis));
  if (k.property == "Position") t.position[a] = v;
  else if (k.property == "Scale") t.scale[a] = v;
  else t.euler_hint[a] = v;
}
/* One object's frames: its local transform at each, kClipFloats floats in Live Link's axes. */
void bake_target(const ClipTarget &t, int frames, float *out) {
  for (int f = 0; f < frames; f++, out += kClipFloats) {
    Transform x = t.base;
    for (const AnimTrack &k : t.tracks) set_axis(x, k, k.sample((float)f));
    if (t.turns) x.rotation = Quat::euler(x.euler_hint);
    const Trs trs = trs_from(x);
    std::memcpy(out, trs.v, sizeof(trs.v));
  }
}

struct MaterialSent {
  std::weak_ptr<Material> ptr;
  std::string identity;
  artist126::material::Transfer fallback;
  std::set<int> baked_clients;
  uint64_t hash = 0;
};

/* Round 378: a mesh posed only by its Skin (and normal-only modifiers), or carrying shape keys: it goes at rest, its
 * skin and blend shapes with it, and moves by its bones' poses and its shape weights - not its vertices every frame. */
struct Rig {
  const Mesh *base = nullptr;          // (the mesh before the Skin: its keys unapplied)
  GameObject *armature = nullptr;
  const SkinModifier *skin = nullptr;
  bool on() const { return base != nullptr; }
};
bool normals_only_modifier(const Component &c) {
  return std::strcmp(c.type_name(), NormalTransferModifier::kName) == 0 || std::strcmp(c.type_name(), SmoothNormalsModifier::kName) == 0;
}
/* What the engines' skins do as Blendity's Skin does: linear blending (not Dual Quaternion - Preserve Volume), posed
 * (not shown at Rest Position), at most four bones a vertex. Anything else streams its vertices (review 378). */
bool engines_skin_like(const Armature &a, const SkinModifier &s) { return a.deform == 0 && !a.rest_position && s.max_influences <= 4; }
Rig rig_of(GameObject &g) {
  Rig r;
  const MeshFilter *mf = g.mesh_filter();
  const Mesh *base = mf && mf->mesh ? mf->mesh.get() : nullptr;
  if (!base || !base->face_count()) return r;
  const SkinModifier *skin = nullptr;
  for (const auto &c : g.components) {
    if (!c->enabled || !c->is_modifier() || normals_only_modifier(*c)) continue;
    if (std::strcmp(c->type_name(), SkinModifier::kName) != 0 || skin) return r;  // (another modifier changes the mesh: its vertices go)
    skin = static_cast<const SkinModifier *>(c.get());
  }
  GameObject *arm = skin && g.scene && !skin->object.empty() ? skin_armature_of(g, skin->object) : nullptr;
  if (arm && !arm->get<Armature>()) arm = nullptr;
  if (arm && !engines_skin_like(*arm->get<Armature>(), *skin)) return r;  // (review 378: its vertices go)
  const bool keyed = !base->shape_keys.empty() && meshops::shape_keys_fit(*base);
  if (!arm && !keyed) return r;
  r.base = base, r.armature = arm, r.skin = arm ? skin : nullptr;
  return r;
}
std::vector<float> shape_weights_of(const GameObject &g, const Mesh &base) {
  std::vector<float> w;
  const MeshRenderer *mr = g.mesh_renderer();
  for (const ShapeKey &k : base.shape_keys) w.push_back(mr ? mr->shape_weight(k.name) : 0.0f);
  return w;
}

/* Round 378: what a rig's skin is built from besides its rest mesh - the armature, each joint (its object, name,
 * parent, rest, whether it deforms) and the Skin's settings: a change sends the skin again (review 378). Where the rig
 * sits from the mesh is compared apart, with a tolerance (rig_rel_of). */
void mix_joint(uint64_t &h, const GameObject &g, int parent) {
  mix_key(h, &g.id, sizeof(g.id));
  mix_key(h, &parent, sizeof(parent));
  mix_key(h, g.name.data(), g.name.size());
  const Bone *b = g.get<Bone>();
  const Transform &l = g.local();
  const float rest[10] = {b ? b->rest_position.x : l.position.x, b ? b->rest_position.y : l.position.y, b ? b->rest_position.z : l.position.z,
                          b ? b->rest_rotation.x : l.rotation.x, b ? b->rest_rotation.y : l.rotation.y, b ? b->rest_rotation.z : l.rotation.z,
                          b ? b->rest_rotation.w : l.rotation.w, b ? b->rest_scale.x : l.scale.x,       b ? b->rest_scale.y : l.scale.y,
                          b ? b->rest_scale.z : l.scale.z};
  mix_key(h, rest, sizeof(rest));
  const uint8_t d = b && b->deform ? 1 : 0;
  mix_key(h, &d, 1);
}
uint64_t rig_key_of(const Rig &r) {
  uint64_t h = 1469598103934665603ull;
  if (!r.armature) return h;
  const int skin[2] = {r.skin->max_influences, r.skin->invert_group ? 1 : 0};
  mix_key(h, skin, sizeof(skin));
  mix_key(h, r.skin->vertex_group.data(), r.skin->vertex_group.size());
  std::vector<std::pair<const GameObject *, int>> stack{{r.armature, -1}};  // (skin_joints' order)
  for (int n = 0; !stack.empty() && n < 4096; n++) {
    auto [g, parent] = stack.back();
    stack.pop_back();
    mix_joint(h, *g, parent);
    for (size_t c = g->children.size(); c-- > 0;) stack.push_back({g->children[c], n});
  }
  return h;
}
Mat4 rig_rel_of(GameObject &g, const Rig &r) { return r.armature ? g.world_matrix().inverse() * armature_base(*r.armature) : Mat4::identity(); }
bool rel_close(const Mat4 &a, const Mat4 &b) {
  for (int i = 0; i < 16; i++)
    if (!(std::fabs(a.m[i] - b.m[i]) <= 1e-4f * (1.0f + std::fabs(a.m[i])))) return false;
  return true;
}

namespace iw = artist126::imagewire;
namespace im = artist126::image;
namespace codec = artist126::codec;

// One atomic frame per GLB or PNG. Chunking a legacy attachment breaks framing.
struct Lane126 {
  ll125::Binding binding;
  std::mutex mutex;
  tr126::Queue queue{{256u << 20, 64, 256u << 20}};
  struct Metadata {
    Link::Stamp stamp;
    std::string preview, final;
    std::string description;
    im::Estimate sizes{};
    std::shared_ptr<const sync126::SurfaceSlots> slots;
    history_session::Pending ticket;
  };
  std::map<tr126::Key, Metadata> lines;
  struct Evidence {
    export_results::Delivery delivery;
    std::function<bool()> current;
  };
  std::map<tr126::Key, Evidence> results;
  std::set<tr126::Key> retry;
  tr126::Adaptive pace;
  bool configure = true;
  Lane126() { queue.reset(1, true); }
};
struct Delivery126 {
  Link::Stamp stamp;
  history_session::Pending ticket;
  tr126::Key key;
  tr126::Budget budget;
  std::vector<std::shared_ptr<Lane126>> lanes;
  std::vector<int> legacy;
  bool refused = false;
  void publish(tr126::Bytes exact, std::string line, tr126::Bytes preview, std::string small,
               im::Estimate sizes = {}, std::shared_ptr<const sync126::SurfaceSlots> slots = {},
               const std::string &description = {}) const {
    for (auto &lane : lanes) {
      std::lock_guard<std::mutex> lock(lane->mutex);
      tr126::Transfer p{key, stamp.revision, tr126::Stage::Preview, preview};
      tr126::Transfer f{key, stamp.revision, tr126::Stage::Final, exact};
      if (preview && preview->size() > budget.preview_bytes) p.bytes.reset();
      if (!exact && !p.bytes) continue;
      bool ok = !exact ? lane->queue.enqueue(p) :
                p.bytes ? lane->queue.enqueue_pair(p, f) : lane->queue.enqueue(f);
      if (ok) {
        lane->retry.erase(key);
        lane->lines[key] = {stamp, small, line, description, sizes, slots, ticket};
      }
      else if (exact && exact->size() <= (256u << 20) && lane->queue.size()) lane->retry.insert(key);
      else if (exact) Log::info("Live Link transfer refused. Re-sync the affected asset.");
    }
  }
};
/* The worker owns its mesh copy so the scene can keep changing. */
struct MeshJob {
  std::shared_ptr<history_session::Session> history;
  std::string history_key;
  uint64_t history_revision = 0;
  bool prepared = false;
  link_update::Route instance;
  Delivery126 delivery;
  bool proxy = false, transient = false;
  uint64_t id = 0;
  std::shared_ptr<Mesh> mesh;
  std::vector<Vec2> baked_uv;
  std::string page, binding;
  std::string name;
  MeshStamp stamp;
  std::shared_ptr<SkinJoints> joints;      // (round 378: a rig's skeleton, read on the main thread; its weights made on the worker)
  std::shared_ptr<const ExportSkin> skin;  // (...the skin then: its joints' objects in skin->joint_ids)
  std::vector<float> shape_weights;        // (round 378: a keyed mesh's, its keys written as morph targets)
  uint64_t armature = 0;
  bool rig = false;
  std::vector<int> clients;  // besides every ready client when `broadcast`
  bool broadcast = false;
  int level = 0;         // (round 380: an LOD level past 0 - the mesh decimated to `ratio` on the worker, sent as `lodmesh`)
  float ratio = 1.0f;
  uint64_t base_owner() const {
    return instance.member && instance.mode == link_instances::Mode::Follow ? instance.owners[0] : id;
  }
  static uint64_t baked_key(uint64_t id) { return id | (1ull << 62); }
  uint64_t queue_key() const { return !binding.empty() ? baked_key(id) : level ? (id << 3 | (uint64_t)level) | (1ull << 63) : id; }
};

/* Round 380: a copy of `m` at `ratio` of its triangles (the copy itself where this build can't decimate). */
std::shared_ptr<Mesh> decimated(const Mesh &m, float ratio) {
  auto out = std::make_shared<Mesh>(m);
  if (meshops::decimate_available()) meshops::decimate(*out, std::isfinite(ratio) ? std::clamp(ratio, 0.01f, 1.0f) : 1.0f);
  return out;
}

/* A reflector that takes nothing: the collectors below override what they want. */
struct NoOpReflector : Reflector {
  bool all_fields() const override { return true; }
  void field(const char *, float &, float, float, float) override {}
  void field(const char *, int &, int, int) override {}
  void field(const char *, bool &) override {}
  void field(const char *, Vec3 &) override {}
  void color(const char *, Vec3 &) override {}
  void enumeration(const char *, int &, const char *const *, int) override {}
  void text(const char *, std::string &) override {}
  void mesh(const char *, MeshPtr &) override {}
};

/* The texture slots of a material by their Inspector names, as paths a client on this computer can open, and since
 * round 377 the key of the `texture` message carrying their pixels. */
struct MapCollector : NoOpReflector {
  JsonWriter &w;
  std::function<int(const TextureRef &, const char *)> key_of;
  bool local_paths = true;
  MapCollector(JsonWriter &w_, std::function<int(const TextureRef &, const char *)> k) : w(w_), key_of(std::move(k)) {}
  void texture(const char *n, TextureRef &t) override {
    if (t.empty()) return;
    w.key(n).obj();
    if (local_paths) w.key("path").str(resolve_asset_path(t.path));
    w.key("non_color").boolean(t.non_color).key("texture").integer(key_of(t, n)).end();
  }
};

/* A material's texture slots, collected (round 377: their pixels are looked at each comparison). */
struct RefCollector : NoOpReflector {
  std::vector<std::pair<TextureRef, std::string>> refs;
  void texture(const char *n, TextureRef &t) override {
    if (!t.empty()) refs.emplace_back(t, n);
  }
};

constexpr uint64_t kFnvOffset = 1469598103934665603ull, kFnvPrime = 1099511628211ull;
constexpr double kTextureMinGap = 0.25;  // (seconds between a texture's sends while it keeps changing: at most 4 a second)
constexpr size_t kStampSamples = 1024;   // (texels a stamp looks at)
constexpr int kMaxTextureSide = 2048;    // (a bigger texture goes at most this size: a connect's copies stay small)

/* Round 377: a texture's look now, cheaply - which image, its size and date, and 1,024 texels spread over it (an image
 * changed in place changes them; the worker's full hash then says whether the pixels really changed). Not the
 * textures' global generation: one texture's change would send every texture again (review 377). */
uint64_t texture_stamp(const Texture *t) {
  if (!t || t->levels.empty()) return 0;
  const Texture::Level &l = t->levels[0];
  uint64_t h = kFnvOffset ^ (uint64_t)(uintptr_t)t ^ ((uint64_t)l.w << 32) ^ (uint64_t)l.h ^ (uint64_t)t->mtime * 31;
  h = (h ^ t->pixel_revision) * kFnvPrime;
  const size_t n = l.px8.empty() ? l.pxf.size() : l.px8.size();
  const size_t step = std::max<size_t>(1, n / kStampSamples);
  for (size_t i = 0; i < n; i += step) {
    const uint64_t v = l.px8.empty() ? (uint64_t)std::hash<float>()(l.pxf[i].x + 2 * l.pxf[i].y + 3 * l.pxf[i].z + 4 * l.pxf[i].w) : l.px8[i];
    h = (h ^ v) * kFnvPrime;
  }
  return h;
}

// The sampled legacy stamp cannot see every edit. A production refresh or
// a procedural replacement also retires negotiated pixels at dispatch.
static auto texture_generation126() {
  return std::make_pair(material_textures_generation(), texture_assets_generation());
}

/* What every client was last told of one texture slot (a path in a colour space). */
struct TexSent {
  sync126::PendingClients missing;
  std::vector<rw126::Alias> queued_owners;
  decltype(texture_generation126()) generation{};
  int key = 0;
  TextureRef ref;
  im::Role role = im::Role::Color, queued_role = im::Role::Color;
  std::string procedural_asset;
  uint64_t stamp = 0;
  double last = -1e30;  // (when it was last sent: at most 4 a second while it keeps changing)
  bool live = false;    // (named by a material now: only those are looked at and sent - review 377)
  bool recheck = false;  // a late snapshot can see pixels the other clients have yet to receive
};

struct TexturePeer {
  Delivery126 delivery;
  export_session::Target output;
  int client;
  std::string destination;
};

struct TexJob {
  std::shared_ptr<const Bitmap> snapshot;
  image_export::Loss accepted;
  std::function<void()> bake_work;
  std::vector<TexturePeer> peers;
  codec::Request options;
  uint64_t settings_revision = 0;
  std::vector<int> legacy;
  int key = 0;
  std::string name;
  bool non_color = false;
  bool seed_hash = false;  // (there were no other clients when this snapshot was queued)
  int w = 0, h = 0;
  std::vector<uint32_t> px8;  // (R | G<<8 | B<<16 | A<<24) - or, for a float image:
  std::vector<Vec4> pxf;      // (linear)
  std::vector<int> clients;
  bool broadcast = false;
};

struct TextureReview {
  Link::TexturePrompt prompt;
  TexJob retry;  // One peer only. No legacy recipients or broadcast.
  bool approved = false;
};

enum class TextureDelivery { Skip, ExplicitClients, Broadcast };

constexpr TextureDelivery texture_delivery(bool broadcast, bool has_explicit_clients, std::optional<uint64_t> common_hash, uint64_t hash) {
  if (broadcast && (!common_hash || *common_hash != hash)) return TextureDelivery::Broadcast;
  return has_explicit_clients ? TextureDelivery::ExplicitClients : TextureDelivery::Skip;
}

// An unchanged broadcast can merge with a snapshot while the worker is busy. Only the newcomer still needs the PNG.
static_assert(texture_delivery(true, true, uint64_t{7}, 7) == TextureDelivery::ExplicitClients);
static_assert(texture_delivery(true, false, uint64_t{7}, 7) == TextureDelivery::Skip);
static_assert(texture_delivery(true, true, uint64_t{7}, 8) == TextureDelivery::Broadcast);
static_assert(texture_delivery(true, true, std::nullopt, 7) == TextureDelivery::Broadcast);
static_assert(texture_delivery(false, true, uint64_t{7}, 8) == TextureDelivery::ExplicitClients);

/* The PNG's pixels (0xAARRGGBB) on the worker: 8-bit as they are, a float image's colour made sRGB unless the slot is
 * non-colour data (review 377: an EXR colour map went linear, too dark), clamped, a NaN black. */
std::vector<uint32_t> png_pixels(const TexJob &j) {
  std::vector<uint32_t> out((size_t)j.w * j.h);
  auto byte = [&](float v, bool colour) {
    const float c = std::isfinite(v) ? std::clamp(colour ? linear_to_srgb(v) : v, 0.0f, 1.0f) : 0.0f;
    return (uint32_t)std::lround(c * 255.0f);
  };
  for (size_t i = 0; i < out.size(); i++) {
    if (!j.px8.empty()) {
      const uint32_t p = j.px8[i];
      out[i] = (p & 0xFF00FF00u) | ((p & 0xFFu) << 16) | ((p >> 16) & 0xFFu);
      continue;
    }
    const Vec4 &f = j.pxf[i];
    out[i] = byte(f.x, !j.non_color) << 16 | byte(f.y, !j.non_color) << 8 | byte(f.z, !j.non_color) | byte(f.w, false) << 24;
  }
  return out;
}

/* A level's texels into the job, every `step`-th along each side (1: a plain copy). */
template <class T>
void copy_texels(const std::vector<T> &src, int w, int step, int ow, int oh, std::vector<T> &out) {
  if (step == 1) return void(out = src);
  out.resize((size_t)ow * oh);
  for (int y = 0; y < oh; y++)
    for (int x = 0; x < ow; x++) out[(size_t)y * ow + x] = src[(size_t)y * step * w + (size_t)x * step];
}

}  // namespace

namespace {
struct MeshTransfer {
  int client = 0;
  ll125::Binding binding;
  uint64_t owner = 0, revision = 0;
  MeshStamp before, published_stamp;
  MeshPtr previous;
  const Scene *original_scene = nullptr;
  std::string saved_digest;
  std::future<bool> saved_check;
  bool rejected = false;
  link_update::Route route;
  std::vector<uint64_t> members;
  std::future<std::shared_ptr<history_session::Delivery>> work;
  std::shared_ptr<history_session::Delivery> delivery;
  LinkHistoryEntry selection;
  std::string recovery;
  bool waiting = false, confirmed = false, conflict = false, published = false;
  double sent_at = 0;

  bool holds(uint64_t id) const {
    return delivery && !delivery->policy.allows_geometry(0) &&
           std::find(members.begin(), members.end(), id) != members.end();
  }
};

std::vector<uint64_t> followers(const link_update::Routes &routes, uint64_t owner) {
  std::vector<uint64_t> result;
  for (const auto &[id, route] : routes)
    if (route.owners[0] == owner && route.mode == link_instances::Mode::Follow) result.push_back(id);
  std::sort(result.begin(), result.end());
  return result;
}

bool editable_source(const GameObject &g, const Mesh &m) {
  return g.mesh_filter() && g.mesh_filter()->mesh.get() == &m && !g.get<LODGroupComponent>() &&
         !m.skin_pose && m.vertex_groups.empty() && m.shape_keys.empty() && m.edit_basis.empty() &&
         m.edit_shape.empty() && m.sculpt_mask.empty() && m.color_attributes.empty() &&
         m.loose_edges.empty() && m.seams.empty() && m.sharp_edges.empty() && m.face_group.empty();
}
}  // namespace

struct Link::Impl {
  std::unique_ptr<MeshTransfer> transfer;
  std::string restore_notice;
  bool restored_source = false;
  bool rollback_refusal(Scene &scene, const MeshTransfer &t);
  bool pump_restore(Scene &scene, bool playing, double now);
  net::Server server;
  mutable Stats stats;
  Reserve reserve;
  artist126::settings::Store texture_options;
  export_session::Session export_settings;
  bool profiles_ready = true;
  bool texture_readable = true;
  std::atomic<uint64_t> texture_revision{0};
  rw126::Context context;
  std::string engine_history_root;
  std::shared_ptr<history_session::Session> history;
  std::map<uint64_t, double> history_retry;  // guarded by wm
  rw126::Provider provider;
  std::map<int, sync126::Peer> paired;
  reference_session::Session references;
  using Maps = std::map<std::pair<std::string,bool>,TexturePtr>;
  Maps staged_maps;
  const Scene *staged_source = nullptr;
  bool test_transport = false;
  struct Publication {
    std::unique_ptr<Scene> scene;
    std::unique_ptr<LightingData> lighting;
    std::map<uint64_t,LightVolumeSH> volumes;
    std::map<int,bool> policies;
    std::set<int> atlas_due;
    Maps images;
    std::string root, epoch, path;
    uint64_t identity=0, volume_revision=0;
    bool enabled=false, automatic=false, pending=false, capture=false, retry_due=false;
    double settle=0, identity_check=0;
  } saved;
  bool references_allowed = false, references_changed = false;
  std::map<int, std::string> introductions;
  std::string destination;
  std::map<int, artist126::recoverywire::Remote> catalogs;
  std::set<uint64_t> dirty_roots;
  uint64_t change = 0;
  int days = 7;
  bool membership_changed = false;
  std::vector<uint64_t> members, previous_members;
  std::set<uint64_t> uv_decals;
  std::vector<int> waiting_pairs;
  sync126::PendingClients pending_snapshot;
  sync126::SnapshotRetry snapshot_retry;

  bool recovery_peer(int client, const sync126::Peer &peer) const {
    const auto *b = sessions.binding(client);
    return b && peer.accepts(*b) && sessions.allows(client, *b, "recovery126", 1);
  }
  void replay(Scene &scene, int client, bool all) {
    auto &peer = paired.at(client);
    if (playing || !sessions.unpaused(client)) return;
    peer.replay_due = false;
    if (!recovery_peer(client, peer)) return;
    for (const auto &[owner, op] : provider.roots()) {
      if (!all && !dirty_roots.count(owner)) continue;
      // A saved scene may have been reopened without saving the last edit.
      if (local_reference(scene, owner) || bool(link_update::visible(scene, owner)) != op.restore) continue;
      auto line = peer.root(destination, op.revision, owner, op.restore, true);
      if (!line.empty()) server.send_to(client, line);
    }
  }

  void inventory(Scene &scene) {
    std::set<uint64_t> ids, projected;
    std::optional<uint64_t> revision;
    for (auto &[client, peer] : paired) {
      if (!recovery_peer(client, peer) || (!membership_changed && !peer.inventory_due)) continue;
      peer.inventory_due = true;
      catalogs[client].manifest.inventory.complete = false;
      if (playing || editing || days < 0 || !sessions.unpaused(client)) continue;
      if (!revision) {
        std::set<uint64_t> physical;
        if (!reference_exclusion::inventory(scene, physical)) return;
        for (uint64_t raw : physical) {
          const auto *member = scene.find(raw);
          const auto id = member ? exported_id(*member) : 0;
          if (id && !ids.insert(id).second) return;
        }
        for (auto id : uv_decals)
          if (physical.count(id) && !ids.count(id)) projected.insert(id);
        revision = provider.reserve({provider.scope(), "inventory", "root", {}});
        if (!revision) return;
      }
      const auto line = peer.inventory(destination, *revision, ids, days, projected);
      if (line.empty()) continue;
      server.send_to(client, line);
      catalogs[client].begin(client, peer, *revision, ids);
      peer.inventory_due = false;
    }
    membership_changed = false;
  }
  bool reference_channel = false;
  bool attempted = false, geometry = false, maps = false;
  Scene *source = nullptr;  // Only accessed during this editor tick.
  std::map<tr126::Key, rw126::Outstanding> outstanding;
  std::map<int, std::vector<rw126::Alias>> aliases;
  bool indexed = false;

  const std::vector<rw126::Alias> &map_owners(int key);
  rw126::Alias resolve(tr126::Key key);
  Stamp stamp(tr126::Key key) {
    const auto alias = resolve(key);
    if (key.stream == tr126::Stream::Map && !alias.owner) {
      const auto &owners = map_owners(int(key.id));
      if (owners.size() < 2) return {};
      for (const auto &owner : owners)
        if (!id126::valid_target(owner.target(provider.scope(), key))) return {};
      // The exact image belongs to a session texture key shared by several
      // live bindings. Never assign all its pixels to an arbitrary owner.
      auto ticket = provider.reserve({provider.scope(), "inventory", "root", {}});
      if (!ticket) return {};
      outstanding[key].issue(*ticket, false);
      return {*ticket, {}, {}, [this, key, owners, n = *ticket] {
        auto it = outstanding.find(key);
        return it != outstanding.end() && it->second.current(n, false) && map_owners(int(key.id)) == owners;
      }, true};
    }
    const auto target = alias.target(provider.scope(), key);
    auto revision = provider.reserve(target);
    if (!revision) return {};
    const bool transient = key.stream == tr126::Stream::Mesh && editing == key.id &&
                           mesh_event == mesh126::Event::Edit;
    outstanding[key].issue(*revision, transient);
    return {*revision, id126::encode({target, *revision, id126::Op::Preview}),
            id126::encode({target, *revision, id126::Op::Final}),
            [this, key, alias, transient, n = *revision] {
              const auto it = outstanding.find(key);
              return it != outstanding.end() && it->second.current(n, transient) &&
                     resolve(key) == alias;
            }};
  }
  void negotiate_revisions(const std::vector<int> &ready) {
    if (context.scene.empty() || context.scene != session_scope || context.generation != session_scene) return;
    geometry = maps = false;
    for (int client : ready) {
      const auto *b = sessions.binding(client);
      if (!b || b->scene != context.scene) continue;
      geometry |= sessions.allows(client, *b, "geometry126", 1);
      maps |= sessions.allows(client, *b, "texture126", 1);
    }
  }
  std::map<int, std::shared_ptr<Lane126>> lanes;
  tr126::Adaptive adaptive;
  tr126::Profile profile = tr126::Profile::Balanced;
  tr126::MeshMode mode = tr126::MeshMode::Simplified;
  tr126::Budget custom;
  uint64_t active = 0, editing = 0, released = 0;
  double previous_frame = 0;
  Delivery126 route(tr126::Key key) {
    Delivery126 result;
    if ((!reserve && !attempted) || !key.id) return result;
    const char *feature = key.stream == tr126::Stream::Mesh ? "geometry126" : "texture126";
    for (int id : server.ready_clients()) {
      auto b = sessions.binding(id);
      if (!b || !sessions.allows(id, *b, feature, 1)) {
        result.legacy.push_back(id);
        continue;
      }
      auto &lane = lanes[id];
      if (!lane || !ll125::matches(lane->binding, *b)) {
        lane = std::make_shared<Lane126>();
        lane->binding = *b;
      }
      result.lanes.push_back(lane);
    }
    if (result.lanes.empty()) return {};
    result.key = key;
    result.budget = adaptive.budget();
    if (reserve) result.stamp = reserve(key);
    if (!result.stamp.revision || !result.stamp.current || result.stamp.preview.empty() ||
        result.stamp.final.empty()) {
      // A missing reservation is never permission for an unversioned
      // broadcast to a revision-aware peer.
      result.lanes.clear();
      result.refused = true;
      outstanding.erase(key);
    }
    return result;
  }
  void pump_transport(double frame_ms, size_t headroom) {
    if (history_paused) return;
    std::optional<bool> verified;
    for (const auto &peer : sessions.status()) {
      auto it = lanes.find(peer.client);
      if (peer.paused || it == lanes.end()) continue;
      auto &lane = *it->second;
      std::unique_lock<std::mutex> lock(lane.mutex);
      // Placement transitions and canonical sources precede their followers.
      lane.queue.set_active_mesh(managed_clients.count(peer.client) ? 0 : active);
      if (lane.configure) {
        lane.pace.configure(profile, custom);
        lane.configure = false;
      }
      auto adj = lane.pace.update({frame_ms, lane.queue.queued_bytes(), headroom});
      lane.queue.set_byte_budget(adj.budget.queue_bytes);
      if (!lane.queue.size() && !lane.retry.empty()) {
        const auto retry = *lane.retry.begin();
        lane.retry.erase(lane.retry.begin());
        // Retry against the saved snapshot even after its settle timer has elapsed.
        if (saved.enabled) saved.retry_due = true;
        if (retry.stream == tr126::Stream::Mesh) {
          auto obj = sent.find(retry.id);
          if (obj != sent.end()) mesh126::invalidate(obj->second.geometry);
        } else {
          std::lock_guard<std::mutex> jobs(tm);
          tex_hash_sent.erase(int(retry.id));
          for (auto &entry : textures)
            if (entry.second.key == int(retry.id)) entry.second.recheck = true;
        }
      }
      auto chunk = lane.queue.peek();
      if (!chunk) continue;
      const auto &t = chunk->transfer;
      auto meta = lane.lines.find(t.key);
      if (meta == lane.lines.end()) { lane.queue.finish(*chunk, tr126::Result::Failed); continue; }
      // The worker may replace a frame while storage or source aliases are
      // checked. Never hold a lane mutex during file access or reflection.
      const auto stamp = meta->second.stamp;
      lock.unlock();
      if (!verified) verified = !attempted || provider.current();
      const bool valid = *verified && stamp.current();
      lock.lock();
      meta = lane.lines.find(t.key);
      if (meta == lane.lines.end() || meta->second.stamp.revision != t.revision) continue;
      auto &m = meta->second;
      const bool preview = t.stage == tr126::Stage::Preview;
      std::string line = preview ? m.preview : m.final;
      const char *feature = t.key.stream == tr126::Stream::Mesh ? "geometry126" : "texture126";
      if ((m.ticket && m.ticket->cancelled) || !sessions.allows(peer.client, lane.binding, feature, 1) || !valid ||
          line.empty() || line.back() != '}') {
        lane.queue.finish(*chunk, tr126::Result::Failed);
        lane.lines.erase(meta);
        continue;
      }
      if (t.key.stream == tr126::Stream::Mesh && managed_clients.count(peer.client)) {
        auto route = instances.find(t.key.id);
        if (route == instances.end()) {
          lane.queue.finish(*chunk, tr126::Result::Failed);
          lane.lines.erase(meta);
          continue;
        }
        line = link_update::frame(line, route->second, 0);
      }
      if (!m.stamp.exact_only)
        sync126::stamp(line, lane.binding, preview ? m.stamp.preview : m.stamp.final);
      bool accepted;
      if (!preview && m.slots) {
        std::lock_guard<std::mutex> guard(surface_mutex);
        accepted = server.try_send_idle(peer.client, line, *t.bytes);
        if (accepted) {
          surfaces.delivered(peer.client, t.key.id, m.slots);
          pending_surfaces = true;
        }
      }
      else accepted = server.try_send_idle(peer.client, line, *t.bytes);
      if (accepted && !preview && t.key.stream == tr126::Stream::Mesh) {
        if (m.ticket) m.ticket->accepted = true;
        // A queued regular final can land after the separate UV1 GLB. Revalidate
        // the placement and replay the bound mesh after the last exact edit.
        auto it = baked.find(t.key.id);
        if (it != baked.end() && it->second.bound) it->second.stamp = {};
      }
      if (accepted && t.key.stream == tr126::Stream::Map) {
        // net::frame inserts ,"bin":N and a newline. Blocked attempts queue no bytes.
        m.sizes.transfer_bytes += line.size() + 8 + std::to_string(t.bytes->size()).size() + t.bytes->size();
        if (!preview) {
          tex_sent++;
          auto result = lane.results.find(t.key);
          if (result != lane.results.end()) result->second.delivery.sent(t.revision);
          stats.texture_description = m.description;
          stats.texture_file = m.sizes.file_bytes;
          stats.texture_frames = m.sizes.transfer_bytes;
          stats.texture_gpu = m.sizes.gpu_bytes;
        }
      }
      lane.queue.finish(*chunk, accepted ? tr126::Result::Sent : tr126::Result::Blocked);
      if (accepted && (!preview || m.final.empty())) lane.lines.erase(meta);
    }
  }
  double interval = 1.0 / 60.0, last_compare = -1e30;
  bool playing = false;
  std::unordered_map<uint64_t, Sent> sent;
  std::unordered_map<int, MaterialSent> materials;  // by key
  std::unordered_map<const Material *, int> material_key;
  int next_material = 1;
  std::unordered_map<int, uint64_t> material_hash_now;  // this tick's hashes (a material shared by many objects hashed once)
  uint64_t world_hash = 0, render_hash = 0, filters_hash = 0;  // (round 376: what every client was last told of the scene's look)

  /* Round 377: the textures by slot, and their worker (PNG encoding off the main thread; the newest job per texture). */
  std::unordered_map<std::string, TexSent> textures;
  struct PaintBurst {
    double until = 0.0;
    int maps = 0;
  };
  std::unordered_map<std::string, PaintBurst> paint_bursts;
  int next_texture = 1;
  std::thread tex_worker;
  std::mutex tm;
  std::condition_variable tcv;
  std::deque<int> tex_order;
  std::unordered_map<int, TexJob> tex_pending;
  std::deque<TextureReview> reviews;  // under tm
  uint64_t next_review = 0;
  void hold_copy(const TexJob &job, const TexturePeer &peer, const image_export::TextureCopy &copy);
  void resume_copy();
  std::unordered_map<int, uint64_t> tex_hash_sent;  // by key: pixels known common to all clients, maintained by the worker
  bool tex_quit = false;
  int tex_busy = 0;
  std::set<int> negotiated_textures;  // under tm, excludes late offers from pending legacy frames
  bool tex_cancelled = false;  // under tm, for the current worker job
  TexturePtr published_map(const TextureRef &ref) const {
    if (!saved.enabled) return resolve_texture_ref(ref);
    const auto it = saved.images.find({ref.path,ref.non_color});
    return it==saved.images.end() ? nullptr : it->second;
  }
  int texture_key(const TextureRef &t, const char *slot);
  void queue_texture(TexSent &ts, const std::vector<int> &to, bool all, double now, bool seed_hash = false);
  void compare_textures(double now);
  void tex_loop();

  /* The mesh worker. */
  std::thread worker;
  std::mutex wm;
  uint64_t active_mesh = 0;  // under wm
  bool active_bake = false;
  std::condition_variable wcv;
  std::deque<uint64_t> order;                    // ids waiting, oldest first
  std::unordered_map<uint64_t, MeshJob> pending;  // the newest job per id
  std::vector<std::pair<uint64_t, MeshStamp>> done;  // built and sent: (id, the mesh it was built from)
  int busy = 0;
  bool quit = false;
  struct Base {
    MeshStamp stamp;
    history_session::Pending ticket;
  };
  std::map<uint64_t, Base> bases;
  // Hold dependents with their exact targets until their canonical base is accepted.
  std::map<uint64_t, MeshJob> held_levels;
  bool submitting = false, history_dirty = false;
  std::atomic<bool> history_paused{false}, history_resumed{false};
  HistoryLimits limits;
  history_session::Placements history_placements;
  void preflight(std::unique_lock<std::mutex> &lock);
  bool mesh_paused = false;  // tests, protected by wm
  bool cancelled_meshes = false;  // main thread, during compare()
  std::atomic<uint64_t> built{0}, encode_us{0};  // (the worker's counts, copied into `stats` on the main thread)
  std::atomic<uint64_t> tex_sent{0}, tex_same{0};  // (round 377: the texture worker's)
  void sync_stats() {
    stats.meshes = built.load();
    stats.mesh_encode_ms = encode_us.load() / 1000.0;
    stats.textures = tex_sent.load(), stats.textures_same = tex_same.load();
    stats.clips = clips_sent.load();
  }

  void start_worker();
  void stop_worker();
  void worker_loop();
  void queue_mesh(MeshJob job);

  /* Messages. During a comparison the broadcasts collect in `outbox` and go out together (one lock per client). */
  std::vector<net::Server::Out> outbox;
  bool batching = false;
  void send(const std::vector<int> &to, bool all, JsonWriter &w, uint64_t key = 0, const std::string &bin = {}) {
    if (batching && all && to.empty()) {
      outbox.push_back({std::move(w.out), bin, key});
      return;
    }
    server.send_to(to, all, w.out, bin, key);
  }
  std::vector<MeshJob> deferred;  // (meshes asked for during a comparison: queued after its batch, never before their object)
  void submit_meshes() {
    if (!instances.empty()) {
      auto priority = [&](const MeshJob &job) {
        const auto it = instances.find(job.id);
        if (it == instances.end()) return 1;
        if (it->second.mode != link_instances::Mode::Follow) return 0;
        return it->second.owners[job.level] == job.id ? 1 : 2;
      };
      std::stable_sort(deferred.begin(), deferred.end(), [&](const MeshJob &a, const MeshJob &b) {
        return priority(a) < priority(b);
      });
    }
    if (deferred.empty()) return;
    {
      std::lock_guard<std::mutex> lock(wm);
      submitting = true;
    }
    for (MeshJob &job : deferred) queue_mesh(std::move(job));
    {
      std::lock_guard<std::mutex> lock(wm);
      submitting = false;
    }
    wcv.notify_all();
    deferred.clear();
  }
  void flush() {
    server.send_batch({}, true, outbox);
    outbox.clear();
    // Compact once per comparison, before a re-added level can reuse an obsolete queue slot.
    if (cancelled_meshes) {
      std::lock_guard<std::mutex> lk(wm);
      order.erase(std::remove_if(order.begin(), order.end(), [&](uint64_t key) {
        return !pending.count(key);
      }), order.end());
      cancelled_meshes = false;
      wcv.notify_all();
    }
    submit_meshes();
    for (ClipJob &j : clip_deferred) queue_clip(std::move(j));
    clip_deferred.clear();
  }
  int material_key_of(const MaterialPtr &m);
  uint64_t material_hash(int key, const MaterialPtr &m);
  void send_material(const std::vector<int> &to, bool all, int key, const MaterialPtr &m);
  Sent capture(GameObject &g);
  void send_object(const std::vector<int> &to, bool all, GameObject &g, const Sent &s);
  void send_light(const std::vector<int> &to, bool all, GameObject &g);
  void send_camera(const std::vector<int> &to, bool all, GameObject &g);
  void send_look(Scene &scene, const std::vector<int> &to, bool all);
  void send_deform(GameObject &g, const Mesh &m, const std::vector<int> *only = nullptr);
  /* Round 378: skins. */
  struct Baked {
    MeshStamp stamp;
    uint64_t mesh_hash = 0, page_key = 0, uv_key = 0;
    std::string binding;
    bool bound = false;
  };
  std::unordered_map<uint64_t, Baked> baked;
  std::unordered_map<int, bool> bake_caps;
  std::vector<int> bake_clients;
  struct BakePage {
    std::vector<int> holders;
    bool referenced = false;
  };
  std::unordered_map<uint64_t, BakePage> bake_pages;
  void forget_bake_recipient(int client) {
    auto forget = [client](std::vector<int> &ids) {
      ids.erase(std::remove(ids.begin(), ids.end(), client), ids.end());
    };
    forget(bake_clients);
    for (auto &page : bake_pages) forget(page.second.holders);
  }
  uint64_t binding_serial = 0;
  void lightmaps(Scene &scene, const LightingData *data, const std::function<bool(uint64_t)> &allow);
  std::unordered_map<int, int> skin_caps;  // (a client's hello said "skins": it takes a rig's skin and needs no deforms of it)
  bool skins(int client);
  std::vector<int> deform_clients();
  void send_mesh(const std::vector<int> &to, bool all, GameObject &g, Sent &s, const Mesh *m);
  void send_weights(GameObject &g, const Rig &r, Sent &s, const std::vector<int> &to, bool all);
  void send_pose(const GameObject &armature, const std::vector<GameObject *> &bones);
  void send_transform(const GameObject &g, const Trs &trs);
  void request_mesh(const std::vector<int> &to, bool all, GameObject &g, const Mesh *m);
  void materials_of(GameObject &g, const std::vector<int> &to, bool all, std::vector<int> &keys, bool only_changed, bool record);

  /* Round 381: VRChat's setup, by armature id. */
  std::unordered_map<uint64_t, AvatarSent> avatars;
  void send_avatar(Scene &scene, GameObject &arm, const std::vector<GameObject *> &meshes, const std::vector<int> &to, bool all);
  void forget_avatar(Scene &scene, uint64_t id, const AvatarSent &as);
  void send_text(const std::vector<int> &to, bool all, const std::string &line, bool count = true) {  // (no coalescing key: rare, and never one replacing another)
    JsonWriter w;
    w.out = line;
    send(to, all, w);
    if (count) stats.avatars++;
  }
  static std::string avatar_none(uint64_t id) { return strprintf("{\"t\":\"avatar\",\"id\":%lld,\"none\":true}", (long long)id); }
  static std::string springs_none(uint64_t id) { return strprintf("{\"t\":\"springs\",\"id\":%lld,\"chains\":[]}", (long long)id); }
  /* Round 380: colliders and LOD Groups. */
  struct Peer {
    ac123::ColliderSender collision;
    vg124::VolumeSender volumes;
    uint64_t pending = 0;
    bool offer(const std::string &hello) {
      volumes.offer(hello);
      return collision.offer(hello);
    }
  };
  std::unordered_map<int, Peer> senders;
  ll125::Sessions sessions;
  bool delay_next_hello_for_test = false;
  bool collect_lighting = false;
  uint64_t lighting_epoch = 0;
  bool lighting_dirty = false;
  std::vector<GameObject *> lighting_owners;
  uint64_t session_scene = 0;
  std::string session_scope;
  std::function<std::string(const std::string &)> policy;
  std::string material_peers;
  // Serialize direct worker sends and negotiated finals in socket order.
  // Never acquire a lane or worker lock while holding this mutex.
  std::mutex surface_mutex;
  // Main thread writes under surface_mutex. The mesh worker only reads under it.
  std::set<int> managed_clients;
  link_update::Routes instances;
  bool snapshot_meshes = false;
  void refresh_instances(Scene &scene) {
    if (managed_clients.empty() && instances.empty()) return;
    link_update::Routes next;
    if (!managed_clients.empty() && texture_readable)
      next = link_update::routes(scene, texture_options, provider.scope(), instances);
    exclude_reference_routes(scene, next);
    // Retire both worker jobs and already encoded revisions before relabelling
    // a placement. Keep the old object and renderer until a valid mesh arrives.
    for (const auto &[id, old] : instances) {
      auto found = next.find(id);
      if (found == next.end() || !(found->second == old)) cancel_meshes(id, 0);
    }
    for (const auto &[id, current] : next) {
      const auto old = instances.find(id);
      auto last = sent.find(id);
      if (last == sent.end() || (old != instances.end() && old->second == current)) continue;
      mesh126::invalidate(last->second.geometry);
      // A disabled group still needs its removal message on this tick.
      const auto *member = exported_member(scene, id);
      if (member && live_lod(*member)) last->second.lod = last->second.lod_levels = 0;
      last->second.rig = false;
    }
    if (history) {
      std::lock_guard<std::mutex> lock(wm);
      limits.counts.clear();
      history_placements.clear();
      for (const auto &[id, route] : next) {
        const auto owner = route.owners[0];
        const auto key = history_session::stream(provider.scope(), owner);
        const auto placement_key = history_session::stream(provider.scope(), id);
        if (!placement_key.empty())
          history_placements[placement_key] = route.mode == link_instances::Mode::Frozen ? key : std::string{};
        if (id != owner || key.empty()) continue;
        const auto count = texture_options.get(artist126::settings::Scope::Object, key, "history_count");
        if (count != "auto" && !count.empty()) limits.counts[key] = std::stoul(count);
      }
    }
    instances.swap(next);
  }
  sync126::SurfaceRoutes surfaces;
  bool pending_surfaces = false;
  uint64_t surface_change = 0;
  uint64_t surface_revision() const { return stats.materials + stats.objects + built.load() + tex_sent.load(); }
  bool surfaces_due() const {
    return (pending_surfaces || surface_change != surface_revision()) && sessions.wants_materials();
  }
  void send_surfaces();
  vg124::VolumeInputs volume_inputs;
  void send_groups(Scene &scene, const std::vector<int> &to);
  void send_collider(const std::vector<int> &to, const ac123::SenderSnapshot &snapshot, bool recreate = false);
  void send_light_volume(const std::vector<int> &to, bool all, GameObject &g, Sent &s);
  void send_reflection_probe(const std::vector<int> &to, bool all, GameObject &g, Sent &s);  // (round 401)
  void send_avatar_components(const std::vector<int> &to, bool all, GameObject &g, Sent &s);  // (round 402)
  void send_light_volume_bake(const std::vector<int> &to, bool all, GameObject &g, Sent &s);
  const LightVolumeSH *baked_volume(const GameObject &g) const;
  std::function<bool(uint64_t)> transfer_lighting;
  const std::map<uint64_t, LightVolumeSH> *lv_bakes = nullptr;  // (round 398: the editor's; not owned)
  // Snapshot once per client. A hello arriving during sync takes effect on the next comparison.
  using VolumeRoute = artist126::probes::VolumeRoute;
  struct VolumePeer {
    VolumeRoute route;
    std::string session;  // Empty until the exact offer is bound and its announcement is queued.
  };
  std::map<int, VolumePeer> volume_routes;
  std::optional<uint64_t> volume_scene_key;  // One scene walk across all verified transfers this tick.
  std::vector<int> late_volumes;
  bool destination_volume(const GameObject &g) const {
    const auto *volume = live_volume(g);
    if (!volume || !volume->bake_in_blendity) return false;
    return artist126::probes::prefer_local_volume(
        sessions.allow_probe_data && !sessions.allow_probe_data(g.id),
        sessions.hybrid_probe && sessions.hybrid_probe(g.id), !lv_bakes || !lv_bakes->count(g.id));
  }
  uint64_t volume_signature(const GameObject &g) const {
    if (!live_volume(g)) return 0;
    uint64_t h = std::hash<std::string>()(light_volume_message(g, false));
    const bool local = destination_volume(g);
    mix_key(h, &local, sizeof(local));
    mix_key(h, g.world_matrix().m, sizeof(g.world_matrix().m));
    return h | 1;
  }
  uint64_t lv_generation = 0;
  void send_lod(const std::vector<int> &to, bool all, GameObject &g, Sent &s);
  void send_lod_levels(const std::vector<int> &to, bool all, GameObject &g, Sent &s);
  void compare_kit(GameObject &g, Sent &s);
  void cancel_meshes(uint64_t id, int first_level);
  /* Round 379: clips, by the animated root's id; baked and sent on the clip worker. */
  std::unordered_map<uint64_t, ClipSent> clips;
  void send_clip(GameObject &root, const std::vector<int> &to, bool all);
  void compare_clip(GameObject &g, double now);
  std::thread clip_worker;
  std::mutex cm;
  const ClipJob *active_clip = nullptr;  // under cm
  std::condition_variable ccv;
  std::deque<uint64_t> clip_order;
  std::unordered_map<uint64_t, ClipJob> clip_pending;  // (the newest job per root)
  std::vector<ClipJob> clip_deferred;                  // (asked for during a comparison: queued after its batch, never before the objects they name)
  bool clip_quit = false;
  int clip_busy = 0;
  std::atomic<uint64_t> clips_sent{0};
  void queue_clip(ClipJob job);
  void clip_loop();

  void sync(Scene &scene, const std::vector<int> &fresh, const std::vector<GameObject *> &owners);
  mesh126::Event mesh_event = mesh126::Event::Edit;
  void compare(Scene &scene, double now);
  bool compare_object(GameObject &g);
  void compare_mesh(GameObject &g, Sent &s);
  void finished_meshes(Scene &scene);
  void publish_atlas(Scene &scene, const LightingData *data);
};

rw126::Alias Link::Impl::resolve(tr126::Key key) {
  if (!source) return {};
  if (key.stream == tr126::Stream::Mesh) {
    auto *g = exported_member(*source, key.id);
    return g && g->evaluated_mesh(0) ? rw126::Alias{key.id, {}, {}} : rw126::Alias{};
  }
  const auto &owners = map_owners(int(key.id));
  return owners.size() == 1 ? owners.front() : rw126::Alias{};
}

const std::vector<rw126::Alias> &Link::Impl::map_owners(int key) {
  // Index the live scene lazily, once per tick with map traffic. Stale
  // material cache entries cannot establish ownership after deletion or Undo.
  if (!indexed) {
    indexed = true;
    aliases.clear();
    struct Collector : NoOpReflector {
      Impl *link = nullptr;
      rw126::Alias alias;
      void texture(const char *label, TextureRef &ref) override {
        if (ref.empty()) return;
        auto found = link->textures.find(ref.path + (ref.non_color ? "|data" : "|color"));
        if (found == link->textures.end()) return;
        alias.channel = label;
        std::replace(alias.channel.begin(), alias.channel.end(), ' ', '_');
        auto &owners = link->aliases[found->second.key];
        if (owners.empty() || !(owners.back() == alias)) owners.push_back(alias);
      }
    } visitor;
    visitor.link = this;
    source->for_each_ordered([&](GameObject &g, int) {
      if (!exported_id(g)) return;
      auto *renderer = g.mesh_renderer();
      if (!renderer) return;
      for (auto &material : renderer->materials) {
        if (!material) continue;
        visitor.alias = {placement(g), std::string(material->live_link_token()), {}};
        material->reflect(visitor);
      }
    });
  }
  return aliases[key];
}

/* ------------------------------------------------------------ The worker */

void Link::Impl::start_worker() {
  mesh_paused = false;
  quit = false, tex_quit = false;
  worker = std::thread([this] { worker_loop(); });
  tex_worker = std::thread([this] { tex_loop(); });
  clip_quit = false;
  clip_worker = std::thread([this] { clip_loop(); });
}

/* ------------------------------------------------------------ Textures (round 377) */

/* A texture slot's key: the same path in the same colour space is one texture, whatever material uses it. */
int Link::Impl::texture_key(const TextureRef &t, const char *slot) {
  TexSent &ts = textures[artist126::material::map_key(t.path, t.non_color)];
  if (!ts.key) {
    ts.key = next_texture++, ts.ref = t;
    int output;
    split_texture_ref(t.path, ts.procedural_asset, output);
  }
  auto role = iw::role(slot, t.non_color);
  // A shared key must preserve every channel when bindings disagree.
  if (ts.live && role != ts.role) role = im::Role::Packed;
  ts.role = role;
  ts.live = true;
  return ts.key;
}

/* Its texels copied for the worker (to everyone, or to `to` only when a client is new). */
void Link::Impl::queue_texture(TexSent &ts, const std::vector<int> &to, bool all, double now, bool seed_hash) {
  TexturePtr tex = published_map(ts.ref);
  const auto *level = tex && !tex->levels.empty() ? &tex->levels.front() : nullptr;
  if (!texture_readable || !level || !sync126::complete_pixels(level->w, level->h,
          level->px8.empty() ? level->pxf.size() : level->px8.size())) {
    ts.missing.remember(to);
    ts.recheck = true;
    ts.last = now;
    return;
  }
  const Texture::Level &l = *level;
  TexJob job;
  // Check before reserving. A new revision would invalidate the pending pixels.
  if (!all) {
    std::lock_guard<std::mutex> lock(tm);
    auto it = tex_pending.find(ts.key);
    if (it != tex_pending.end() && !it->second.peers.empty()) {
      auto &clients = it->second.clients;
      for (int c : to)
        if (!negotiated_textures.count(c) && std::find(clients.begin(), clients.end(), c) == clients.end())
          clients.push_back(c);
      ts.recheck = true;
      return;
    }
  }
  const auto platform = export_settings.project.get("target_platform");
  const auto asset = export_session::asset_settings(texture_options, ts.ref.path, platform);
  const auto asset_mode = export_session::asset_import_mode(texture_options, ts.ref.path, platform);
  job.options = iw::preferences(texture_options, ts.ref.path, ts.role);
  job.settings_revision = texture_revision;
  job.legacy = server.ready_clients();
  job.clients = to;
  ts.missing.resume(job.clients, [&](int id) {
    return std::find(job.legacy.begin(), job.legacy.end(), id) != job.legacy.end();
  });
  const tr126::Key key{uint64_t(ts.key), tr126::Stream::Map};
  Link::Stamp stamp;
  bool reserved = false;
  for (const auto &peer : sessions.status()) {
    if (!sessions.allows(peer.client, peer.binding, "texture126", 1)) continue;
    const int id = peer.client;
    auto remove = [id](auto &ids) { ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end()); };
    {
      std::lock_guard<std::mutex> lock(tm);
      negotiated_textures.insert(id);
    }
    remove(job.legacy);
    remove(job.clients);
    if (!profiles_ready) continue;
    const auto pairing = paired.find(id);
    const bool png_only = pairing != paired.end() && pairing->second.png_only;
    const auto rows = link127::report([&](const char *feature, int version) {
      return sessions.allows(id, peer.binding, feature, version);
    }, png_only);
    auto output = export_session::target(export_settings, peer.app, asset, rows, asset_mode, ts.role);
    // Float storage alone does not select EXR. The worker resolves Auto and
    // checks the selected encoder against these same negotiated capabilities.
    auto request = job.options;
    const bool destination = iw::receiver(request, peer.offer, peer.app);
    if (destination && reserve && !reserved) {
      stamp = reserve(key);
      reserved = true;
    }
    export_results::Result outcome;
    if (!destination) outcome.reason = "Connect a supported texture receiver.";
    else if (!stamp.revision || !stamp.current || !stamp.current())
      outcome.reason = "Verify the scene identity and revision storage before sending.";
    else if (stamp.exact_only && (!png_only || !output.receiver.alpha || !l.pxf.empty()))
      outcome.reason = "Shared maps require an 8-bit PNG source and alpha support. Use separate map sources.";
    else if (!stamp.exact_only && (stamp.preview.empty() || stamp.final.empty()))
      outcome.reason = "Verify the texture revision or use separate map sources.";
    auto &lane = lanes[id];
    if (!lane || !ll125::matches(lane->binding, peer.binding)) {
      lane = std::make_shared<Lane126>();
      lane->binding = peer.binding;
    }
    // Inspector and pump_transport both recheck the complete negotiated report.
    auto current_source = [this, id, binding = peer.binding,
                            revision = job.settings_revision, role = job.options.role, rows, png_only, ref = ts.ref,
                            slot = ts.ref.path + (ts.ref.non_color ? "|data" : "|color"),
                            generation = texture_generation126(), key, source_stamp = texture_stamp(tex.get())] {
      const auto live = textures.find(slot);
      if (live == textures.end() || !live->second.live || uint64_t(live->second.key) != key.id ||
          live->second.role != role) return false;
      const auto pair = paired.find(id);
      if (png_only != (pair != paired.end() && pair->second.png_only)) return false;
      const auto now_rows = link127::report([&](const char *feature, int version) {
        return sessions.allows(id, binding, feature, version);
      }, png_only);
      for (const auto &row : rows)
        if ((row.group == link127::Group::Image || row.group == link127::Group::Import) &&
            row.supported != link127::supports(now_rows, row.key)) return false;
      return revision == texture_revision && texture_generation126() == generation &&
             texture_stamp(published_map(ref).get()) == source_stamp &&
             sessions.allows(id, binding, "texture126", 1);
    };
    {
      std::lock_guard<std::mutex> lock(lane->mutex);
      // Inspector runs outside tick, where resolving the scene owner is unavailable.
      lane->results[key] = {{stamp.revision, outcome, false}, current_source};
    }
    if (!outcome.reason.empty()) {
      Log::warn("Live Link texture held. %s", outcome.reason.c_str());
      continue;
    }
    Delivery126 target{stamp, {}, key, adaptive.budget(), {lane}, {}, false};
    target.stamp.current = [current = stamp.current, current_source] {
      return current() && current_source();
    };
    job.peers.push_back({std::move(target), std::move(output), id, peer.app + " (" + peer.binding.peer + ")"});
  }
  const bool custom = job.options.preset != im::Preset::Auto || job.options.requested != im::Format::Auto;
  const int step = job.peers.empty() && !custom ?
      1 + (std::max(l.w, l.h) - 1) / kMaxTextureSide : 1;
  job.key = ts.key, job.name = texture_ref_label(ts.ref), job.non_color = ts.ref.non_color;
  job.seed_hash = seed_hash;
  job.w = (l.w + step - 1) / step, job.h = (l.h + step - 1) / step, job.broadcast = all;
  if (!l.px8.empty()) copy_texels(l.px8, l.w, step, job.w, job.h, job.px8);
  else copy_texels(l.pxf, l.w, step, job.w, job.h, job.pxf);
  if (maps) ts.queued_owners = map_owners(ts.key);
  ts.queued_role = ts.role;
  if (all) ts.last = now;
  ts.recheck = !all && !seed_hash;
  {
    std::lock_guard<std::mutex> lk(tm);
    reviews.erase(std::remove_if(reviews.begin(), reviews.end(), [&](const TextureReview &review) {
      return review.retry.key == job.key;
    }), reviews.end());
    auto it = tex_pending.find(job.key);
    if (it == tex_pending.end()) tex_order.push_back(job.key);
    else {
      for (int c : it->second.clients)
        if (std::find(job.clients.begin(), job.clients.end(), c) == job.clients.end()) job.clients.push_back(c);
      job.broadcast = job.broadcast || it->second.broadcast;
      job.seed_hash = job.seed_hash || it->second.seed_hash;
    }
    tex_pending[job.key] = std::move(job);
  }
  tcv.notify_all();
}

/* Each comparison: the textures the live materials name now, each one whose stamp changed queued - at most 4 times a
 * second while it keeps changing (its last state goes after). A texture no material names any more isn't looked at. */
void Link::Impl::compare_textures(double now) {
  for (auto &[name, ts] : textures) ts.live = false;
  RefCollector rc;
  for (auto &[key, ms] : materials)
    if (MaterialPtr m = ms.ptr.lock(); m && m->live_link_token() == ms.identity) m->reflect(rc);
  for (const auto &r : rc.refs) texture_key(r.first, r.second.c_str());
  for (auto it = paint_bursts.begin(); it != paint_bursts.end();) {
    if (now >= it->second.until) it = paint_bursts.erase(it);
    else it->second.maps = 0, ++it;
  }
  // A stroke can change several outputs of one surface. Share its live send budget across those outputs so each
  // can still update during a long burst. Once painting pauses, each map can send its final state at its normal rate.
  if (!paint_bursts.empty()) {
    for (const auto &[name, ts] : textures) {
      if (!ts.live || ts.procedural_asset.empty()) continue;
      auto burst = paint_bursts.find(ts.procedural_asset);
      if (burst != paint_bursts.end()) burst->second.maps++;
    }
  }
  for (auto &[name, ts] : textures) {
    if (!ts.live) continue;
    double gap = kTextureMinGap;
    if (!paint_bursts.empty() && !ts.procedural_asset.empty()) {
      const auto burst = paint_bursts.find(ts.procedural_asset);
      if (burst != paint_bursts.end()) gap *= burst->second.maps;
    }
    if (now - ts.last < gap) continue;
    const uint64_t stamp = texture_stamp(published_map(ts.ref).get());
    const auto generation = maps ? texture_generation126() : decltype(ts.generation){};
    if (stamp == ts.stamp && generation == ts.generation && ts.queued_role == ts.role && !ts.recheck &&
        (!maps || ts.queued_owners == map_owners(ts.key))) continue;
    ts.generation = generation;
    ts.stamp = stamp;
    queue_texture(ts, {}, true, now);
  }
}

void Link::Impl::hold_copy(const TexJob &job, const TexturePeer &peer, const image_export::TextureCopy &copy) {
  TexJob retry;
  retry.snapshot = job.snapshot;
  retry.accepted = copy.decision.loss;
  retry.key = job.key;
  retry.name = job.name;
  retry.non_color = job.non_color;
  retry.options = job.options;
  retry.settings_revision = job.settings_revision;
  retry.peers.push_back(peer);
  const auto format = copy.options.format == im::Format::JPEG ? "JPEG quality " + std::to_string(copy.options.jpeg_quality)
                      : copy.options.format == im::Format::EXR ? "EXR" : "PNG";
  const auto warning = job.name + " to " + peer.destination + " (" + format + ", " +
                       std::to_string(copy.size.width) + " x " + std::to_string(copy.size.height) + "). " +
                       copy.decision.message;
  std::lock_guard<std::mutex> lock(tm);
  if (tex_quit || tex_cancelled || !negotiated_textures.count(peer.client) ||
      tex_pending.count(job.key) || texture_revision != job.settings_revision) return;
  // Bound retained snapshots even when the panel stays closed. Peers of one job share pixels.
  size_t bytes = 0;
  std::set<const Bitmap *> seen;
  auto charge = [&](const Bitmap *b) {
    if (seen.insert(b).second) bytes += b->rgba8.size() + b->rgbaf.size() * sizeof(float);
  };
  charge(job.snapshot.get());
  for (const auto &review : reviews) charge(review.retry.snapshot.get());
  if (reviews.size() >= 64 || bytes > (512u << 20)) {
    Log::warn("Live Link texture held. Review pending copies and resync this texture.");
    return;
  }
  reviews.push_back({{++next_review, warning}, std::move(retry)});
}

// Only a tick has a live scene for resolving map owners. Never invoke current() under tm.
void Link::Impl::resume_copy() {
  TexJob retry;
  {
    std::lock_guard<std::mutex> lock(tm);
    if (reviews.empty() || !reviews.front().approved || tex_pending.count(0)) return;
    retry = std::move(reviews.front().retry);
    reviews.pop_front();
  }
  const auto &stamp = retry.peers.front().delivery.stamp;
  if (!stamp.current() || (attempted && !provider.current())) {
    Log::warn("Live Link texture changed. Kept the previous copy.");
    return;
  }
  // Texture keys start at one and bake tasks use negative keys. Keep approvals
  // separate from coalescing so they cannot leak into another peer or revision.
  std::lock_guard<std::mutex> lock(tm);
  tex_pending.emplace(0, std::move(retry));
  tex_order.push_back(0);
  tcv.notify_all();
}

static std::shared_ptr<const Bitmap> texture_pixels(const TexJob &job, bool custom) {
  auto pixels = std::make_shared<Bitmap>();
  if (job.peers.empty() && !custom) return pixels;
  auto &source = *pixels;
  source.width = job.w;
  source.height = job.h;
  source.is_float = !job.pxf.empty();
  source.rgba8.reserve(job.px8.size() * 4);
  for (uint32_t p : job.px8)
    for (unsigned shift : {0, 8, 16, 24}) source.rgba8.push_back(uint8_t(p >> shift));
  source.rgbaf.reserve(job.pxf.size() * 4);
  for (const auto &p : job.pxf) source.rgbaf.insert(source.rgbaf.end(), {p.x, p.y, p.z, p.w});
  return pixels;
}

/* The worker hashes the PNG pixels, then sends unchanged maps only to explicit recipients. A changed broadcast
 * includes both ready and explicit clients. */
void Link::Impl::tex_loop() {
  for (;;) {
    TexJob job;
    {
      std::unique_lock<std::mutex> lk(tm);
      tcv.wait(lk, [&] { return tex_quit || !tex_order.empty(); });
      if (tex_quit) return;
      const int key = tex_order.front();
      tex_order.pop_front();
      auto it = tex_pending.find(key);
      if (it == tex_pending.end()) continue;
      job = std::move(it->second);
      tex_pending.erase(it);
      tex_cancelled = false;
      tex_busy++;
    }
    if (job.bake_work) {
      job.bake_work();
      std::lock_guard<std::mutex> lock(tm);
      --tex_busy;
      tcv.notify_all();
      continue;
    }
    const bool custom = job.options.preset != im::Preset::Auto || job.options.requested != im::Format::Auto;
    if (!job.snapshot) job.snapshot = texture_pixels(job, custom);
    const auto &source = *job.snapshot;
    auto report = [&](const std::string &reason) {
      Log::warn("Live Link texture %s held. %s", job.name.c_str(), reason.c_str());
    };
    for (const auto &target : job.peers) {
      if (job.settings_revision != texture_revision) break;
      auto copy = export_session::encode(source, job.options.role, target.output, 0, job.accepted);
      const auto actual = export_results::texture(copy);
      for (const auto &lane : target.delivery.lanes) {
        std::lock_guard<std::mutex> lock(lane->mutex);
        auto result = lane->results.find(target.delivery.key);
        if (result != lane->results.end()) result->second.delivery.record(target.delivery.stamp.revision, actual);
      }
      if (copy.payload.bytes.empty()) {
        if (copy.decision.supported && copy.decision.loss.any() && !job.accepted.any())
          hold_copy(job, target, copy);
        else report(actual.reason);
        continue;
      }
      auto header = [&](const image_export::TextureCopy &c, bool final) {
        JsonWriter w;
        const auto format = c.options.format;
        uint64_t hash = kFnvOffset;
        for (unsigned char b : c.payload.bytes) hash = (hash ^ b) * kFnvPrime;
        w.obj().key("t").str("texture").key("key").integer(job.key).key("name").str(job.name)
            .key("width").integer(c.size.width).key("height").integer(c.size.height)
            .key("format").str(format == im::Format::JPEG ? "jpeg" : format == im::Format::EXR ? "exr" : "png")
            .key("non_color").boolean(job.non_color).key("hash").str(strprintf("%016llx", (unsigned long long)hash));
        if (final && !target.output.import_mode.empty()) w.key("import_mode").str(target.output.import_mode);
        w.end();
        return w.out;
      };
      tr126::Bytes preview;
      std::string small;
      const int edge = int(target.delivery.budget.texture_edge);
      if (target.output.import_mode != "export_only" && !job.accepted.any() &&
          !target.delivery.stamp.exact_only && edge > 0 &&
          std::max(copy.size.width, copy.size.height) > edge) {
        auto thumb = export_session::encode(source, job.options.role, target.output, edge);
        if (!thumb.payload.bytes.empty() && thumb.payload.bytes.size() < copy.payload.bytes.size()) {
          small = header(thumb, false);
          preview = std::make_shared<const std::string>(std::move(thumb.payload.bytes));
        }
      }
      auto line = header(copy, true);
      const auto sizes = im::estimate(copy.size, copy.payload.bytes.size(), 0, copy.options.format == im::Format::EXR ? 16 : 4);
      const auto &fields = actual.fields;
      const auto description = job.name + " " + fields.resolution + " " + fields.format + " " + fields.compression;
      target.delivery.publish(std::make_shared<const std::string>(std::move(copy.payload.bytes)), line, preview, small, sizes, {}, description);
    }

    auto finish = [&] {
      std::lock_guard<std::mutex> lk{this->tm};
      tex_busy--;
      tcv.notify_all();
    };
    if (job.clients.empty() && (!job.broadcast || job.legacy.empty())) {
      finish();
      continue;
    }
    // Legacy recipients always get the existing RGBA PNG framing. A selected
    // non-PNG format or out-of-range size must never fall back silently.
    if (custom) {
      if (job.options.requested == im::Format::JPEG || job.options.requested == im::Format::EXR || source.is_float) {
        report(source.is_float ? "Preserving float precision needs an EXR receiver." :
                                 "Legacy transfers require PNG. Choose PNG to send.");
        finish();
        continue;
      }
      job.options.receiver.max_edge = kMaxTextureSide;
      const auto chosen = im::choose(source, job.options.role, job.options.receiver, job.options.requested,
                                     job.options.preset, job.options.custom_edge);
      if (!chosen.ready) {
        report(chosen.reason);
        finish();
        continue;
      }
      if (chosen.size.width != job.w || chosen.size.height != job.h) {
        Bitmap resized;
        if (!im::resize(source, job.options.role, chosen.size, resized)) {
          report("Unable to resize the selected copy.");
          finish();
          continue;
        }
        job.w = chosen.size.width;
        job.h = chosen.size.height;
        job.px8.resize(size_t(job.w) * job.h);
        for (size_t i = 0; i < job.px8.size(); ++i) {
          const auto *p = resized.rgba8.data() + i * 4;
          job.px8[i] = p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
        }
      }
    } else if (std::max(job.w, job.h) > kMaxTextureSide) {
      const int step = 1 + (std::max(job.w, job.h) - 1) / kMaxTextureSide;
      const int width = job.w;
      job.w = 1 + (width - 1) / step;
      job.h = 1 + (job.h - 1) / step;
      auto bytes = std::move(job.px8);
      auto floats = std::move(job.pxf);
      if (!bytes.empty()) copy_texels(bytes, width, step, job.w, job.h, job.px8);
      else copy_texels(floats, width, step, job.w, job.h, job.pxf);
    }
    const std::vector<uint32_t> px = png_pixels(job);
    uint64_t h = kFnvOffset ^ ((uint64_t)job.w << 32 | (uint32_t)job.h);
    for (uint32_t p : px) h = (h ^ p) * kFnvPrime;
    TextureDelivery delivery;
    {
      std::lock_guard<std::mutex> lk(tm);
      if (tex_cancelled) {
        tex_busy--;
        tcv.notify_all();
        continue;
      }
      const auto previous = tex_hash_sent.find(job.key);
      const std::optional<uint64_t> common = previous == tex_hash_sent.end() ? std::nullopt : std::optional<uint64_t>{previous->second};
      delivery = texture_delivery(job.broadcast, !job.clients.empty(), common, h);
    }
    if (delivery != TextureDelivery::Skip) {
      // The legacy wire still expects an sRGB-tagged RGBA PNG, including for non_color.
      codec::Settings settings;
      settings.png_level = codec::png_level(job.options.compression);
      const auto copy = codec::convert_canvas(px, job.w, job.h, true, settings);
      if (copy.bytes.empty()) {
        Log::warn("Live Link texture: %s", copy.error.c_str());
        std::lock_guard<std::mutex> lk(tm);
        tex_busy--;
        tcv.notify_all();
        continue;
      }
      const std::string &png = copy.bytes;
      JsonWriter w;
      w.obj().key("t").str("texture").key("key").integer(job.key).key("name").str(job.name).key("width").integer(job.w).key("height").integer(job.h);
      w.key("non_color").boolean(job.non_color).key("hash").str(strprintf("%016llx", (unsigned long long)h)).end();
      std::lock_guard<std::mutex> lk(tm);
      if (!tex_cancelled) {
        if (delivery == TextureDelivery::Broadcast)
          job.clients.insert(job.clients.end(), job.legacy.begin(), job.legacy.end());
        job.clients.erase(std::remove_if(job.clients.begin(), job.clients.end(),
                                         [&](int id) { return negotiated_textures.count(id); }), job.clients.end());
        if (!job.clients.empty()) {
          server.send_to(job.clients, false, w.out, png, ckey((uint64_t)job.key, kTexture));
          if (delivery == TextureDelivery::Broadcast || job.seed_hash) tex_hash_sent[job.key] = h;
          else {
            // A late client may see pixels that differ from the last common snapshot.
            auto previous = tex_hash_sent.find(job.key);
            if (previous != tex_hash_sent.end() && previous->second != h) tex_hash_sent.erase(previous);
          }
          tex_sent++;
        }
      }
    }
    else tex_same++;
    std::lock_guard<std::mutex> lk(tm);
    tex_busy--;
    tcv.notify_all();
  }
}

void Link::Impl::stop_worker() {
  {
    std::lock_guard<std::mutex> lk(wm);
    quit = true;
    order.clear();
    pending.clear();
  }
  wcv.notify_all();
  if (worker.joinable()) worker.join();
  {
    std::lock_guard<std::mutex> lk(tm);
    tex_quit = true;
    reviews.clear();
    tex_order.clear();
    tex_pending.clear();
  }
  tcv.notify_all();
  if (tex_worker.joinable()) tex_worker.join();
  {
    std::lock_guard<std::mutex> lk(cm);
    clip_quit = true;
    clip_order.clear();
    clip_pending.clear();
  }
  ccv.notify_all();
  if (clip_worker.joinable()) clip_worker.join();
}

static std::string encode_glb(const MeshJob &job) {
  ExportOptions o = export_defaults((int)ExportFormat::GLB);
  o.materials = false;  // (the materials go as their own messages; each primitive names its slot)
  o.vertex_ids = true;
  o.shape_keys = job.rig;  // (round 378: a rig's keys as morph targets; otherwise the evaluated mesh has its weights applied)
  o.skins = job.rig && job.skin;
  o.triangulate = false;
  ExportItem item;
  item.name = job.name, item.mesh = job.mesh.get(), item.world = Mat4::identity(), item.skin = job.skin, item.shape_weights = job.shape_weights;
  item.link_tangents = mesh126::triangle_tangents;
  if (!job.binding.empty()) item.baked_uv = &job.baked_uv;
  // LOD and preview generation can change the checked source on this worker.
  return link_update::valid_geometry(*job.mesh)
      ? export_gltf({item}, o, true, "", nullptr) : std::string{};
}

static std::shared_ptr<const std::string> encode_source(const MeshJob &job) {
  return std::make_shared<const std::string>(encode_glb(job));
}

// Keep jobs in pending while doing disk work. Removal and supersession revoke
// their tickets under wm. No comparison can publish its first mesh early.
void Link::Impl::preflight(std::unique_lock<std::mutex> &lock) {
  history_dirty = false;
  std::vector<MeshJob> jobs;
  for (auto &[key, job] : pending)
    if (job.history && !job.prepared) jobs.push_back(job);
  if (jobs.empty()) {
    history_paused = false;
    return;
  }
  auto session = jobs.front().history;
  auto protection = limits;
  auto placements = history_placements;
  ++busy;
  lock.unlock();
  std::vector<history_session::Pending> batch;
  for (auto &job : jobs) {
    auto ticket = job.delivery.ticket;
    if (ticket->cancelled || job.history != session) continue;
    if (!ticket->bytes) {
      ticket->bytes = encode_source(job);
      ticket->change.content_id = net::sha256(*ticket->bytes);
    }
    batch.push_back(ticket);
  }
  const bool ready = session->prepare(batch, std::move(protection), placements);
  lock.lock();
  --busy;
  // A quiet peer will not provide a socket event after a local backup repair.
  if (history_paused.exchange(!ready) && ready) history_resumed = true;
  wcv.notify_all();
  if (!ready) {
    history_dirty = true;
    wcv.wait_for(lock, std::chrono::seconds(1), [&] { return quit; });
    return;
  }
  for (const auto &job : jobs) {
    auto it = pending.find(job.queue_key());
    if (it != pending.end() && it->second.delivery.ticket == job.delivery.ticket)
      it->second.prepared = true;
  }
}

void Link::Impl::worker_loop() {
  for (;;) {
    MeshJob job;
    {
      std::unique_lock<std::mutex> lk(wm);
      wcv.wait(lk, [&] { return quit || (!mesh_paused && !submitting && !order.empty()); });
      if (quit) return;
      if (history_dirty) {
        preflight(lk);
        continue;
      }
      const uint64_t id = order.front();
      order.pop_front();
      auto it = pending.find(id);
      if (it == pending.end()) continue;
      job = std::move(it->second);
      pending.erase(it);
      active_mesh = job.id;
      active_bake = !job.binding.empty();
      busy++;
    }
    ScopedTimer t;
    if (job.proxy && job.clients.empty()) {
      if (auto display = tr126::simplify_mesh(*job.mesh, job.delivery.budget.geometry_faces))
        job.mesh = std::move(display);
    }
    if (job.joints) skin_weights(*job.joints, *job.mesh, *job.joints->skin), job.skin = job.joints->skin;  // (review 378: off the main thread)
    if (job.level) job.mesh = decimated(*job.mesh, job.ratio);  // (round 380: an LOD level)
    const auto encoded = job.delivery.ticket && job.delivery.ticket->bytes
        ? job.delivery.ticket->bytes : encode_source(job);
    const auto &glb = *encoded;
    const auto slots = job.level || job.transient ? nullptr :
        std::make_shared<const sync126::SurfaceSlots>(sync126::surface_slots(glb));
    JsonWriter w;
    w.obj().key("t").str(job.level ? "lodmesh" : "mesh").key("id").integer((int64_t)job.id).key("topology").integer((int64_t)job.stamp.topology);
    if (!job.binding.empty()) w.key("lightmap").str(job.page).key("binding").str(job.binding);
    if (job.level) w.key("level").integer(job.level);
    w.key("verts").integer((int64_t)job.mesh->positions.size());
    if (job.rig && job.skin) {  // (round 378: the joints are these objects - the bones Live Link already sends)
      w.key("skin").obj().key("armature").integer((int64_t)job.armature).key("joints").arr();
      for (uint64_t j : job.skin->joint_ids) w.integer((int64_t)j);
      w.end().end();
    }
    if (job.rig && !job.mesh->shape_keys.empty()) {
      w.key("shapes").arr();
      for (const ShapeKey &k : job.mesh->shape_keys) w.str(k.name);
      w.end();
    }
    w.end();
    std::unique_lock<std::mutex> lk(wm);
    const auto &ticket = job.delivery.ticket;
    if (ticket && (ticket->cancelled || ticket->decision != history_session::Decision::Send)) {
      if (!ticket->cancelled && ticket->decision == history_session::Decision::Retry)
        history_retry[job.id] = now_seconds() + 1.0;
      active_mesh = 0;
    }
    if (active_mesh == job.id && !job.transient && (job.level || job.base_owner() != job.id || !job.binding.empty())) {
      auto base = bases.find(job.base_owner());
      if (base != bases.end() && (!(base->second.stamp == job.stamp) ||
          base->second.ticket->cancelled || !base->second.ticket->accepted)) {
        if (base->second.stamp == job.stamp && !base->second.ticket->cancelled &&
            base->second.ticket->decision != history_session::Decision::Skip)
          held_levels[job.queue_key()] = std::move(job);
        active_mesh = 0;
      }
    }
    if (active_mesh != job.id || glb.empty()) {
      if (active_mesh == job.id) {
        active_mesh = 0;
        Log::warn("Live Link kept the previous mesh. Check geometry and re-sync.");
      }
      busy--;
      wcv.notify_all();
      continue;
    }
    active_mesh = 0;
    if (ticket) history_retry.erase(job.id);
    const bool scheduled = !job.delivery.lanes.empty();
    // Freeze broadcast targets so the layout follows exactly the same
    // barrier as the base GLB, including late snapshots merged into a job.
    auto direct = [&](std::vector<int> clients, bool broadcast) {
      if (broadcast)
        for (int client : server.ready_clients()) clients.push_back(client);
      if (clients.empty()) return;
      std::lock_guard<std::mutex> guard(surface_mutex);
      std::vector<int> managed, legacy;
      for (int client : clients)
        (managed_clients.count(client) ? managed : legacy).push_back(client);
      bool accepted = !legacy.empty() && server.send_to(legacy, false, w.out, glb);
      if (!managed.empty() && job.instance.member)
        accepted |= server.send_to(managed, false, link_update::frame(w.out, job.instance, job.level), glb);
      if (!job.instance.member) clients = std::move(legacy);
      if (ticket && !scheduled && accepted) ticket->accepted = true;
      if (slots)
        for (int client : clients) surfaces.delivered(client, job.id, slots);
    };
    if (scheduled) {
      if (!job.transient) direct(job.delivery.legacy, false);
      direct(job.clients, false);
      auto bytes = encoded;
      if (job.transient) job.delivery.publish({}, {}, bytes, w.out);
      else job.delivery.publish(bytes, w.out, {}, {}, {}, slots);
    }
    else direct(job.clients, job.broadcast);
    encode_us += (uint64_t)(t.ms() * 1000.0);
    built++;
    if (!scheduled && !job.level) done.push_back({job.id, job.rig ? MeshStamp() : job.stamp});  // (a rig went at rest: its posed vertices always follow, to who needs them)
    busy--;
    wcv.notify_all();
  }
}

/* `job` also goes to whoever `older` was for. */
static void merge_targets(MeshJob &job, const MeshJob &older) {
  for (int c : older.clients)
    if (std::find(job.clients.begin(), job.clients.end(), c) == job.clients.end()) job.clients.push_back(c);
  job.broadcast = job.broadcast || older.broadcast;
}

/* The newest job per object wins; one for new clients and one for everyone merge (each client gets it once). */
void Link::Impl::queue_mesh(MeshJob job) {
  if (transfer && transfer->holds(job.id)) return;
  auto instance = instances.find(job.id);
  if (instance != instances.end()) job.instance = instance->second;
  // Source GLBs only. A fresh snapshot seeds the previous completed source.
  if (history && !paired.empty() && !job.transient && !job.proxy && !job.level &&
      !job.rig && job.binding.empty() && !job.delivery.refused && editing != job.id &&
      (!job.instance.member || (job.instance.mode == link_instances::Mode::Follow &&
                                job.instance.owners[0] == job.id))) {
    job.history_key = history_session::stream(provider.scope(), job.id);
    job.history_revision = job.delivery.stamp.revision;
    if (!job.history_revision)
      job.history_revision = provider.reserve({provider.scope(), std::to_string(job.id), "mesh", {}}).value_or(0);
    job.history = history;
    job.delivery.ticket = history_session::stage(job.history_key, job.history_revision, {});
  }
  {
    std::lock_guard<std::mutex> lk(wm);
    const uint64_t key = job.queue_key();
    auto it = pending.find(key);
    if (it == pending.end()) {
      order.push_back(key);
      pending.emplace(key, std::move(job));
    }
    else {
      // Reposition a replacement bake behind any ordinary mesh already queued for this object.
      if (!job.binding.empty()) {
        // A late snapshot must not displace earlier recipients of this binding.
        if (job.binding == it->second.binding) merge_targets(job, it->second);
        order.erase(std::remove(order.begin(), order.end(), key), order.end());
        order.push_back(key);
      }
      else {
        // A new drag must not replace a queued exact release or a full snapshot.
        if (job.transient && !it->second.transient) return;
        if (!job.broadcast && !job.delivery.refused && !it->second.delivery.lanes.empty() && !it->second.transient) {
          // A fresh snapshot can arrive during the next drag. Never stamp
          // its uncommitted vertices with the previous release's revision.
          merge_targets(it->second, job);
          return;
        }
        if (!it->second.transient || job.broadcast) merge_targets(job, it->second);
        if (job.delivery.refused) job.broadcast = false;
      }
      it->second = std::move(job);
    }
    held_levels.erase(key);
    auto &queued = pending.at(key);
    if (queued.history) {
      auto &base = bases[queued.id];
      if (base.ticket) base.ticket->cancelled = true;
      base = {queued.stamp, queued.delivery.ticket};
      history_dirty = true;
    }
  }
  wcv.notify_all();
}

void Link::Impl::request_mesh(const std::vector<int> &to, bool all, GameObject &g, const Mesh *m) {
  if (!m || !m->face_count()) return;  // (glTF has no mesh without triangles)
  MeshJob job;
  job.id = placement(g);
  if (all && to.empty()) {
    const bool preview = editing == placement(g) && mesh_event == mesh126::Event::Edit;
    const auto ms = uint64_t(std::max(0.0, previous_frame) * 1000);
    if (geometry && preview &&
        (mode == tr126::MeshMode::LastAccurate || !adaptive.allow_preview(tr126::Stream::Mesh, ms, 0))) return;
    job.delivery = route({placement(g), tr126::Stream::Mesh});
    if (job.delivery.refused && (preview || job.delivery.legacy.empty())) return;
    if (!job.delivery.lanes.empty()) {
      auto action = tr126::mesh_delivery(mode, editing == placement(g) && mesh_event == mesh126::Event::Edit, true);
      if (action == tr126::MeshDelivery::Skip) return;
      job.transient = action != tr126::MeshDelivery::Exact;
      job.proxy = action == tr126::MeshDelivery::Proxy;
      auto current = job.delivery.stamp.current;
      auto dependency = mesh126::revision_of(placement(g), *m, g.world_matrix());
      job.delivery.stamp.current = [this, current, dependency, preview] {
        if (!current()) return false;
        // A newer drag may run while the last committed release is in flight.
        // A newer release invalidates it via the outstanding ticket.
        if (!preview && editing == dependency.object) return true;
        auto *object = exported_member(*source, dependency.object);
        auto *mesh = object ? object->evaluated_mesh(0) : nullptr;
        return mesh && mesh126::same_revision(dependency,
            mesh126::revision_of(dependency.object, *mesh, object->world_matrix()));
      };
      if (job.transient) adaptive.note_preview(tr126::Stream::Mesh, ms);
    }
  }
  job.mesh = std::make_shared<Mesh>(*m);
  job.name = g.name;
  job.stamp = stamp_of(m);
  job.clients = job.delivery.refused ? job.delivery.legacy : to;
  job.broadcast = all && !job.delivery.refused;
  if (batching || snapshot_meshes) deferred.push_back(std::move(job));
  else queue_mesh(std::move(job));
}

/* ------------------------------------------------------------ Messages */

int Link::Impl::material_key_of(const MaterialPtr &m) {
  const auto token = m->live_link_token();
  auto cached = material_key.find(m.get());
  if (cached != material_key.end() && materials.at(cached->second).identity != token)
    material_key.erase(cached);
  return artist126::material::bind_material_key(materials, material_key, next_material, m, token);
}

uint64_t Link::Impl::material_hash(int key, const MaterialPtr &m) {
  auto it = material_hash_now.find(key);
  if (it != material_hash_now.end()) return it->second;
  const uint64_t h = hash_reflect([&](Reflector &r) { m->reflect(r); }) ^ std::hash<std::string>()(m->name);
  material_hash_now[key] = h;
  return h;
}

// Map keys reference the existing PNG stream. Never forward local paths in extension records.
void Link::set_material_policy(std::function<std::string(const std::string &)> lookup) {
  d_->policy = std::move(lookup);
}

bool Link::material_prompt(const std::string &id, artist126::material::EffectRevision &shown, int answer) {
  if (id.empty() || !running() || !clients()) return false;
  for (auto &[key, state] : d_->materials) {
    if (state.identity != id || !state.fallback.asking) continue;
    auto source = state.ptr.lock();
    if (!source || source->live_link_token() != id || !d_->policy || d_->policy(id) != "ask") continue;
    if (answer) {
      if (!state.fallback.answer(shown, answer > 0)) return false;
      d_->pending_surfaces = true;
    } else shown = state.fallback.ticket;
    return true;
  }
  return false;
}

void Link::material_policy_changed() { d_->pending_surfaces = true; }

void Link::Impl::send_surfaces() {
  const auto change = surface_revision();
  std::string destinations, alpha_destinations;
  for (const auto &peer : sessions.status()) {
    if (!sessions.policy_material(peer.client, true)) continue;
    const auto binding = std::to_string(peer.client) + "/" + peer.binding.scene + "/" +
                         peer.binding.peer + "/" + peer.binding.session + ";";
    destinations += binding;
    if (sessions.policy_material(peer.client, true, true)) alpha_destinations += binding;
  }
  if (material_peers != destinations) {
    material_peers = destinations;
    pending_surfaces = true;
    for (auto &[key, state] : materials) {
      if (!state.fallback.ticket.source_revision) continue;
      if (auto source = state.ptr.lock())
        state.fallback.refresh(*source, state.identity, state.hash, {}, {});
    }
  }
  if ((!pending_surfaces && change == surface_change) || !sessions.wants_materials()) return;
  // Order descriptors after the matching legacy geometry and texture messages. Never wait on either worker.
  {
    std::lock_guard<std::mutex> lock(wm);
    if (busy || !order.empty()) return;
  }
  {
    std::lock_guard<std::mutex> lock(tm);
    if (tex_busy || !tex_order.empty()) return;
  }
  pending_surfaces = true;
  bool waiting = false;
  int budget = 32;
  for (const auto &[id, object] : sent) {
    if (object.kind != "mesh") continue;
    for (size_t slot = 0; slot < object.materials.size(); ++slot) {
      const int key = object.materials[slot];
      auto &state = materials.at(key);
      auto m = state.ptr.lock();
      if (!m || m->live_link_token() != state.identity) continue;
      const auto source_material = m;
      const bool needs_alpha = !m->opaque() || m->alpha != 1;
      int baked_key = 0;
      uint64_t variant = 0;
      using namespace artist126::material;
      if (state.fallback.ticket.source_revision && (!unsupported_effects(*m) || destinations.empty()))
        state.fallback.refresh(*m, state.identity, state.hash, {}, {});
      if (policy && unsupported_effects(*m)) {
        if (destinations.empty()) continue;
        auto &fallback = state.fallback;
        const auto preference = policy(state.identity);
        // Checker and noise use the material colors. Grid modes supply their own image.
        const auto &audience = needs_alpha && m->procedural && preference != "editable"
                                   ? alpha_destinations : destinations;
        auto choice = fallback.refresh(*m, state.identity, state.hash, preference, audience);
        if ((choice.action == EffectAction::Ask || choice.action == EffectAction::Bake) &&
            !can_bake_uv(*m)) {
          fallback.asking = false;
          continue;
        }
        variant = fallback.ticket.source_revision;
        if (choice.action == EffectAction::Ask || choice.action == EffectAction::KeepPrevious) continue;
        if (choice.action == EffectAction::Bake) {
          if (!fallback.texture && fallback.finish()) {
            fallback.texture = next_texture++;
            state.baked_clients.clear();
          }
          if (!fallback.texture) {
            if (fallback.pending.valid()) {
              waiting = true;
              continue;
            }
            auto enqueue = [&](std::function<void()> work) {
              std::lock_guard<std::mutex> lock(tm);
              const int job_key = -key;
              if (!tex_pending.count(job_key)) tex_order.push_back(job_key);
              tex_pending[job_key].bake_work = std::move(work);
              tcv.notify_all();
            };
            const bool started = fallback.start(*m, enqueue, [](const ll125::BakedTexture &texture) {
              TexJob temp;
              temp.w = temp.h = texture.size;
              temp.pxf.reserve(texture.pixels.size());
              for (int y = temp.h; y-- > 0;) {
                auto begin = texture.pixels.begin() + y * temp.w;
                temp.pxf.insert(temp.pxf.end(), begin, begin + temp.w);
              }
              const auto pixels = png_pixels(temp);
              return encode_png(pixels.data(), temp.w, temp.h, temp.w, true);
            });
            if (started) {
              waiting = true;
              if (!--budget) return;
            }
            continue;
          }
          baked_key = fallback.texture;
        }
        if (choice.action == EffectAction::ClosestNative || baked_key) {
          auto native = closest_native_surface(*m);
          if (!native) continue;
          m = std::make_shared<Material>(std::move(*native));
          if (baked_key) {
            m->base_color = Vec3(1);
            m->alpha = 1;
            m->tiling = Vec3(1);
            m->offset = Vec3(0);
          }
        }
      } else if (!valid_surface_source(*m) || m->mapping || m->procedural || m->axis_mode) continue;
      m = glass_for_link(source_material, m);
      struct Map {
        const TextureRef &ref;
        const char *label, *name, *channel;
        int texture = 0;
      };
      Map maps[] = {
          {m->base_map, "Base Map", "BaseColor", "base_color"},
          {m->metallic_map, "Metallic Map", "Metallic", "metallic"},
          {m->roughness_map, "Roughness Map", "Roughness", "roughness"},
          {m->normal_map, "Normal Map", "Normal", "normal"},
          {m->emission_map, "Emission Map", "Emission", "emission"}};
      maps[0].texture = baked_key;
      uint64_t hash = state.hash ^ (variant * 1099511628211ull) ^ object.mesh.topology ^ (object.mesh.uid * 1099511628211ull);
      bool available = true;
      for (auto &map : maps) {
        if (map.ref.empty()) continue;
        auto found = textures.find(artist126::material::map_key(map.ref.path, map.ref.non_color));
        if (found == textures.end() || !found->second.stamp) {
          available = false;
          break;
        }
        map.texture = found->second.key;
        hash = (hash ^ found->second.stamp) * 1099511628211ull;
      }
      if (!available) continue;
      std::function<void(int)> before;
      if (variant) before = [&](int client) {
        if (!baked_key || !state.baked_clients.insert(client).second) return;
        JsonWriter image;
        image.obj().key("t").str("texture").key("key").integer(baked_key)
            .key("name").str("Baked Base Color").key("width").integer(256).key("height").integer(256)
            .key("non_color").boolean(false).key("hash").str(strprintf("%016llx", (unsigned long long)state.fallback.hash)).end();
        server.send_to(client, image.out, *state.fallback.images.saved(), ckey(uint64_t(baked_key), kTexture));
      };
      const bool queued = sessions.material(server, id, int(slot), key, hash, [&](bool godot) {
        JsonWriter w;
        auto uv = [&] {
          w.key("scale").arr().num(m->tiling.x).num(m->tiling.y).end()
              .key("offset").arr().num(m->offset.x).num(m->offset.y).end();
        };
        w.obj().key("key").integer(key).key("gltf").raw(gltf_material_json(*m)).key("maps").obj();
        for (const auto &map : maps)
          if (map.texture) w.key(map.label).obj().key("texture").integer(map.texture).end();
        w.end().key("surface");
        if (godot) w.integer(int64_t(slot));
        else {
          w.obj().key("version").integer(1);
          uv();
          w.end();
        }
        if (!ll125::asset_surface(*m, w)) return std::string{};
        auto common = [&] {
          w.obj().key("version").integer(1).key("double_sided").boolean(m->double_sided)
              .key("opacity").num(m->alpha).key("cutoff").num(m->alpha_clip)
              .key("emission_strength").num(m->emission_strength);
        };
        w.key("slot");
        common();
        w.key("alpha").integer(m->surface).key("metallic").num(m->metallic).key("roughness").num(m->roughness)
            .key("base_color").arr().num(m->base_color.x).num(m->base_color.y).num(m->base_color.z).end()
            .key("emission").arr().num(m->emission.x).num(m->emission.y).num(m->emission.z).end().key("maps").obj();
        for (const auto &map : maps) if (map.texture) {
          w.key(map.channel).obj().key("texture").integer(map.texture);
          uv();
          w.end();
        }
        w.end().end().key("body").obj().key("key").integer(key).key("textures").obj();
        for (const auto &map : maps) if (map.texture) w.key(map.name).integer(map.texture);
        w.end().key("surface");
        common();
        const char *alpha[] = {"Opaque", "Mask", "Blend"};
        w.key("alpha").str(alpha[m->surface]).key("model").str(m->unlit ? "unlit" : m->shading_model == 1 ? "toon" : "principled")
            .key("maps").obj();
        for (const auto &map : maps) if (map.texture) {
          w.key(map.name).obj();
          uv();
          w.end();
        }
        w.end().key("constants").obj();
        auto color = [&](const char *name, Vec3 c) {
          w.key(name).arr().integer(display::linear_to_srgb8(c.x)).integer(display::linear_to_srgb8(c.y))
              .integer(display::linear_to_srgb8(c.z)).integer(255).end();
        };
        auto scalar = [&](const char *name, float f) {
          w.key(name).arr().integer(int(std::clamp(f, 0.f, 1.f) * 255.f + 0.5f)).integer(0).integer(0).integer(255).end();
        };
        if (!maps[0].texture) color("BaseColor", m->base_color);
        if (!maps[1].texture) scalar("Metallic", m->metallic);
        if (!maps[2].texture) scalar("Roughness", m->roughness);
        if (!maps[4].texture) color("Emission", m->emission);
        return w.end().end().end().end().out;
      }, before, baked_key && needs_alpha, [this, owner = id, slot](int client) {
        // Only the editor thread can queue new work after the idle check above.
        // A negotiated final may still be waiting behind socket backpressure.
        auto peer = lanes.find(client);
        if (peer != lanes.end()) {
          std::lock_guard<std::mutex> guard(peer->second->mutex);
          const auto &lines = peer->second->lines;
          auto pending = lines.find({owner, tr126::Stream::Mesh});
          if (pending != lines.end() && pending->second.slots) return uint64_t(0);
        }
        return surfaces.generation(client, owner, int(slot));
      });
      if (queued && !--budget) return;
    }
  }
  pending_surfaces = waiting;
  surface_change = change;
}

void Link::Impl::send_material(const std::vector<int> &to, bool all, int key, const MaterialPtr &m) {
  auto recipients = to;
  const bool unsupported = policy && artist126::material::unsupported_effects(*m);
  if (all && (unsupported || !paired.empty())) {
    for (int client : server.ready_clients())
      if (std::find(recipients.begin(), recipients.end(), client) == recipients.end()) recipients.push_back(client);
  }
  if (unsupported) {
    recipients.erase(std::remove_if(recipients.begin(), recipients.end(), [&](int client) {
      const bool alpha = m->procedural && (!m->opaque() || m->alpha != 1) &&
                         policy(std::string(m->live_link_token())) != "editable";
      return sessions.policy_material(client, false, alpha);
    }), recipients.end());
  }
  const auto coalesce = ckey((uint64_t)key, kMaterial);
  auto emit = [&](const std::vector<int> &targets, bool broadcast, bool scoped) {
    JsonWriter w;
    w.obj().key("t").str("material").key("key").integer(key).key("name").str(m->name);
    if (scoped && id126::valid_token(m->live_link_token()))
      w.key("material126").str(std::string(m->live_link_token()));
    w.key("gltf").raw(gltf_material_json(*artist126::material::glass_for_link(m, m)));
    w.key("scale").arr().num(m->tiling.x).num(m->tiling.y).end()
        .key("offset").arr().num(m->offset.x).num(m->offset.y).end();
    w.key("maps").obj();
    MapCollector collector(w, [&](const TextureRef &t, const char *slot) { return texture_key(t, slot); });
    collector.local_paths = !scoped;
    m->reflect(collector);
    w.end().end();
    if (broadcast || !targets.empty()) send(targets, broadcast, w, coalesce);
  };
  std::vector<int> scoped;
  recipients.erase(std::remove_if(recipients.begin(), recipients.end(), [&](int id) {
    if (!paired.count(id)) return false;
    scoped.push_back(id);
    return true;
  }), recipients.end());
  if (!scoped.empty()) emit(scoped, false, true);
  if (scoped.empty() || !recipients.empty()) emit(recipients, all && paired.empty() && !unsupported, false);
  stats.materials++;
}

/* The keys of the object's material slots, each slot's material as the renderer draws it (an empty or missing slot
 * is the default material); a material new to the clients, or changed, is sent first. */
void Link::Impl::materials_of(GameObject &g, const std::vector<int> &to, bool all, std::vector<int> &keys, bool only_changed, bool record) {
  const MeshRenderer *mr = g.mesh_renderer();
  if (!mr) return;
  const MeshFilter *mf = g.mesh_filter();
  const size_t slots = std::max<size_t>({1, mr->materials.size(), mf && mf->mesh ? (size_t)mf->mesh->material_count() : 0});
  for (size_t slot = 0; slot < slots; slot++) {
    const MaterialPtr &m = mr->material((int)slot);
    const int key = material_key_of(m);
    keys.push_back(key);
    const uint64_t h = material_hash(key, m);
    MaterialSent &ms = materials[key];
    if (only_changed && ms.hash == h) continue;
    if (record) ms.hash = h;  // (a sync while others are connected leaves it: compare() must still send them the change)
    send_material(to, all, key, m);
  }
}

Sent Link::Impl::capture(GameObject &g) {
  if (collect_lighting && (g.light() || g.probe_group() || g.get<ReflectionProbeComponent>() || g.get<ProbeVolume>()))
    lighting_owners.push_back(&g);
  const MeshRenderer *mr = g.mesh_renderer();
  Sent s;
  s.name = g.name;
  s.kind = kind_of(g);
  if (s.kind == "mesh") {
    const Mesh *evaluated = g.evaluated_mesh(0);
    // A GLB cannot replace the old renderer with zero faces. Retire it by changing kind.
    if (!evaluated || evaluated->face_offsets.size() <= 1) s.kind = "empty";
  }
  // Authored children of omitted parents retain their world transform.
  s.parent = g.parent ? exported_id(*g.parent) : 0;
  const bool detached = g.parent && !s.parent;
  // Object-only receivers need children outside a hidden graphic, as for an omitted parent.
  auto *parent_decal = s.parent ? g.parent->get<SurfaceDecal>() : nullptr;
  if (parent_decal && (!parent_decal->visible || !parent_decal->enabled)) {
    s.hidden_parent = true;
    s.world_active = g.active_in_hierarchy();
    s.world_trs = trs_from(transform_from_matrix(g.world_matrix()));
  }
  s.armature = armature_id(g);
  if (auto *d = g.get<SurfaceDecal>()) s.hidden_decal = !d->visible || !d->enabled;
  s.active = detached ? g.active_in_hierarchy() : g.active;
  s.trs = detached ? trs_from(transform_from_matrix(g.world_matrix())) : trs_of(g);
  if (Light *l = g.light()) {
    s.light = hash_component(*l) ^ uint64_t(l->enabled);
    // Pose rows are in world space, including transforms inherited from parents.
    if (const auto stack = light_stack_key(g, true)) {
      s.light ^= stack;
      for (float value : g.world_matrix().m)
        s.light = (s.light ^ std::hash<float>{}(value)) * 1099511628211ULL;
    }
  }
  if (Camera *c = g.camera()) s.camera = hash_component(*c);
  s.wrapped_decal = g.get<SurfaceDecal>() != nullptr;
  s.has_light = g.light() != nullptr;
  s.render_mesh = mr && mr->enabled && !s.hidden_decal;
  s.is_static = mr && mr->contribute_gi;
  return s;
}

void Link::Impl::send_object(const std::vector<int> &to, bool all, GameObject &g, const Sent &s) {
  auto emit = [&](const std::vector<int> &recipients, bool broadcast, bool object_only) {
    const bool detach = object_only && s.hidden_parent;
    const bool active = (detach ? s.world_active : s.active) && !(object_only && s.hidden_decal);
    JsonWriter w;
    w.obj().key("t").str("object").key("id").integer((int64_t)placement(g)).key("name").str(s.name).key("parent").integer(detach ? 0 : (int64_t)s.parent);
    w.key("kind").str(s.kind).key("active").boolean(active).key("hasCollider").boolean(s.collider);
    // A managed trigger keeps its fitting mesh even after the collider is removed.
    if (s.kind == "mesh") {
      w.key("wrappedDecal").boolean(s.wrapped_decal);
      w.key("renderMesh").boolean(s.render_mesh).key("hasLight").boolean(s.has_light);
      if (!s.render_mesh && g.mesh_renderer()) w.key("hasRenderer").boolean(true);
    }
    if (s.armature) w.key("bone_of").integer((int64_t)s.armature);
    if (s.is_static) w.key("static").boolean(true);  // (round 381)
    write_trs(w, detach ? s.world_trs : s.trs);
    if (g.mesh_renderer()) {
      w.key("materials").arr();
      for (int k : s.materials) w.integer(k);
      w.end();
    }
    w.end();
    send(recipients, broadcast, w);
  };
  if (s.hidden_parent || (s.hidden_decal && s.active)) {
    // Only Unity supports renderer-only visibility. Flush parent rows before targeted sends.
    if (batching && !outbox.empty()) {
      server.send_batch({}, true, outbox);
      outbox.clear();
    }
    std::vector<int> unity, others;
    for (int client : all ? server.ready_clients() : to)
      (sessions.app(client).rfind("Unity", 0) == 0 ? unity : others).push_back(client);
    if (!unity.empty()) emit(unity, false, false);
    if (!others.empty()) emit(others, false, true);
  }
  else emit(to, all, false);
  stats.objects++;
}

void Link::Impl::send_light(const std::vector<int> &to, bool all, GameObject &g) {
  Light &l = *g.light();
  static const char *types[] = {"directional", "point", "spot", "area"};
  const Vec3 c = l.final_color();
  JsonWriter w;
  w.obj().key("t").str("light").key("id").integer((int64_t)g.id).key("type").str(types[std::max(0, std::min(3, l.type))]);
  w.key("color").nums(&c.x, 3).key("intensity").num(l.intensity).key("range").num(l.range);
  w.key("spot_angle").num(l.spot_angle).key("inner_spot_angle").num(l.inner_spot_angle);
  w.key("area").arr().num(l.area_width).num(l.area_height).end().key("disc").boolean(l.area_shape == 1);
  w.key("shadows").integer(std::max(0, std::min(2, l.shadows))).key("shadow_strength").num(l.shadow_strength).key("bounce_intensity").num(l.bounce_intensity);  // (round 401)
  w.key("sourceEnabled").boolean(l.enabled);
  if (light_stack_key(g, true)) {
    std::vector<RenderLight> emitters;
    append_render_lights(emitters, g, to_render_light(g, l), true);
    w.key("placements").arr();
    for (const auto &pose : emitters) {
      w.arr();
      for (const Vec3 &v : {pose.position, pose.direction, pose.right}) w.num(v.x).num(v.y).num(v.z);
      w.end();
    }
    w.end();
  }
  w.key("fields").raw(reflect_to_json([&](Reflector &r) { l.reflect(r); }));
  w.end();
  send(to, all, w, ckey(g.id, kLight));
  stats.lights++;
}

void Link::Impl::send_camera(const std::vector<int> &to, bool all, GameObject &g) {
  Camera &c = *g.camera();
  JsonWriter w;
  w.obj().key("t").str("camera").key("id").integer((int64_t)g.id).key("fov").num(c.fov).key("near").num(c.near_clip).key("far").num(c.far_clip);
  w.key("orthographic").boolean(c.orthographic).key("ortho_size").num(c.ortho_size);
  w.key("physical").boolean(c.physical).key("focal_length").num(c.focal_length);
  w.key("sensor").arr().num(c.sensor_width).num(c.sensor_height).end();
  w.key("fields").raw(reflect_to_json([&](Reflector &r) { c.reflect(r); }));
  w.end();
  send(to, all, w, ckey(g.id, kCamera));
  stats.cameras++;
}

/* Round 376: the world and the render's look, to `to` (a sync) or to everyone when they changed (a comparison). The
 * filters are the render camera's - the one the Game view and F12 use - since each engine has one post-processing
 * of its own: another camera made the render camera, its stack changed, or the camera gone (an empty stack, id 0)
 * each send them (review 376: a deleted camera's Bloom stayed in every engine). */
void Link::Impl::send_look(Scene &scene, const std::vector<int> &to, bool all) {
  const std::string world = world_message(scene.environment), render = render_message(scene.render), filters = filters_message(scene);
  const uint64_t wh = std::hash<std::string>()(world), rh = std::hash<std::string>()(render), fh = std::hash<std::string>()(filters);
  const bool fresh = !all;
  const std::pair<const std::string *, Kind> parts[] = {{&world, kWorld}, {&render, kRender}, {&filters, kFilters}};
  const uint64_t was[] = {world_hash, render_hash, filters_hash}, now[] = {wh, rh, fh};
  for (int i = 0; i < 3; i++) {
    if (!fresh && now[i] == was[i]) continue;
    JsonWriter w;
    w.out = *parts[i].first;
    send(to, all, w, ckey(0, parts[i].second));
    (i == 0 ? stats.worlds : i == 1 ? stats.renders : stats.filters)++;
  }
  if (all || server.ready_clients().empty()) world_hash = wh, render_hash = rh, filters_hash = fh;
}

/* Vertices that moved, the faces the same: the positions in the object's space and glTF's axes (float32 x, y, z per
 * vertex of the mesh; the binary's _VERT attribute says which of its vertices each one is). */
/* Round 378: the ready clients that move a rig's vertices themselves from deforms - all but those whose hello says
 * {"caps":["skins"]} (a hello read late: deforms until then, which a skinning bridge ignores). */
bool Link::Impl::skins(int client) {
  int &known = skin_caps[client];  // (0 not yet said, 1 plain, 2 skins: each hello read once - review 378)
  if (known) return known == 2;
  const std::string h = server.client_hello(client);
  if (h.empty()) return false;
  JsonParser p{h.data(), h.data() + h.size()};
  const Json j = p.value();
  known = 1;
  for (const Json &cap : j["caps"].arr) known = cap.str == "skins" ? 2 : known;
  return known == 2;
}
std::vector<int> Link::Impl::deform_clients() {
  std::vector<int> out;
  for (int c : server.ready_clients())
    if (!skins(c)) out.push_back(c);
  return out;
}

/* A mesh to `to` (or everyone): a rig at rest with its skin and keys (round 378), any other mesh as it is evaluated. */
void Link::Impl::send_mesh(const std::vector<int> &to, bool all, GameObject &g, Sent &s, const Mesh *m) {
  const Rig r = rig_of(g);
  s.rig = r.on() && m && r.base->positions.size() == m->positions.size();
  if (!s.rig) return request_mesh(to, all, g, m);
  MeshJob job;
  job.id = placement(g), job.name = g.name, job.clients = to, job.broadcast = all, job.rig = true;
  job.mesh = std::make_shared<Mesh>(*r.base);
  job.stamp = stamp_of(m);  // (its topology: the evaluated mesh's, which the deforms carry)
  job.shape_weights = shape_weights_of(g, *r.base);
  if (r.armature) {
    job.joints = std::make_shared<SkinJoints>(skin_joints(*r.armature, g, *r.skin));
    job.joints->skin->base = g.world_matrix().inverse() * job.joints->skin->base;  // (the joints from the mesh: its vertices are in its own space)
    job.armature = r.armature->id;
  }
  s.base = stamp_of(r.base), s.rig_key = rig_key_of(r), s.rig_rel = rig_rel_of(g, r);
  stats.rigs++;
  if (batching || snapshot_meshes) deferred.push_back(std::move(job));
  else queue_mesh(std::move(job));
}

/* Round 378: a keyed mesh's shape weights, in its keys' order (the mesh message's "shapes"). */
void Link::Impl::send_weights(GameObject &g, const Rig &r, Sent &s, const std::vector<int> &to, bool all) {
  if (r.base->shape_keys.empty()) return;  // (a skin without keys: nothing to weigh - review 378)
  const std::vector<float> w = shape_weights_of(g, *r.base);
  uint64_t h = 1469598103934665603ull;
  for (float f : w) h = (h ^ std::hash<float>()(f)) * 1099511628211ull;
  if (all && h == s.weights) return;
  if (all || server.ready_clients().empty()) s.weights = h;  // (a sync with no one else: what everyone holds)
  JsonWriter m;
  m.obj().key("t").str("weights").key("id").integer((int64_t)placement(g)).key("weights").nums(w.data(), w.size()).end();
  send(to, all, m, ckey(placement(g), kWeights));
  stats.weights++;
}

void Link::Impl::send_deform(GameObject &g, const Mesh &m, const std::vector<int> *only) {
  if (transfer && transfer->holds(placement(g))) return;
  std::string bin(m.positions.size() * 12, '\0');
  float *f = reinterpret_cast<float *>(&bin[0]);
  for (size_t i = 0; i < m.positions.size(); i++) {
    f[i * 3] = -m.positions[i].x;
    f[i * 3 + 1] = m.positions[i].y;
    f[i * 3 + 2] = m.positions[i].z;
  }
  JsonWriter w;
  w.obj().key("t").str("deform").key("id").integer((int64_t)placement(g)).key("topology").integer((int64_t)m.topology_serial());
  w.key("verts").integer((int64_t)m.positions.size()).end();
  if (!managed_clients.empty()) {
    // Preserve earlier object and material messages before splitting a mixed audience.
    if (!outbox.empty()) {
      server.send_batch({}, true, outbox);
      outbox.clear();
    }
    std::vector<int> managed, legacy;
    for (int client : only ? *only : server.ready_clients())
      (managed_clients.count(client) ? managed : legacy).push_back(client);
    auto instance = instances.find(placement(g));
    if (!managed.empty() && instance != instances.end() &&
        instance->second.mode == link_instances::Mode::Follow && instance->second.owners[0] == placement(g))
      server.send_to(managed, false, link_update::frame(w.out, instance->second, 0), bin, ckey(placement(g), kDeform));
    if (!legacy.empty()) send(legacy, false, w, ckey(placement(g), kDeform), bin);
  }
  else if (only) send(*only, false, w, ckey(placement(g), kDeform), bin);
  else send({}, true, w, ckey(placement(g), kDeform), bin);
  stats.deforms++;
}

/* Every bone of the rig, so that a newer pose can replace a queued one whole. */
void Link::Impl::send_pose(const GameObject &armature, const std::vector<GameObject *> &bones) {
  JsonWriter w;
  w.obj().key("t").str("pose").key("id").integer((int64_t)armature.id).key("bones").arr();
  for (const GameObject *b : bones) {
    const Trs t = trs_of(*b);
    w.arr().integer((int64_t)b->id);
    for (float v : t.v) w.num(v);
    w.end();
  }
  w.end().end();
  send({}, true, w, ckey(armature.id, kPose));
  stats.poses++;
}

/* ------------------------------------------------------------ The whole scene, then the differences */

/* New clients get the scene: materials before the objects using them, parents before children, the meshes from the
 * worker. Those already connected are not sent anything here (compare() keeps them up to date). */
void Link::Impl::sync(Scene &scene, const std::vector<int> &fresh, const std::vector<GameObject *> &owners) {
  material_hash_now.clear();  // (this moment's hashes: what the new clients get is what is recorded)
  JsonWriter hello;
  hello.obj().key("t").str("hello").key("protocol").str(kProtocol).key("app").str("Blendity").key("axes").str("gltf").key("units").str("m").end();
  for (int client : fresh) {
    auto peer = paired.find(client);
    if (peer != paired.end() && peer->second.restore_owner) peer->second.restore_owner = 0;
    else server.send_to(client, hello.out);
  }
  for (int client : fresh) {
    auto intro = introductions.find(client);
    if (intro == introductions.end()) continue;
    server.send_to(client, intro->second);
    server.send_to(client, paired.at(client).announcement(destination));
    replay(scene, client, true);
    // The receiver discards everything before sync126, even on a ready socket.
    // Preserve the VG1 sequence and each other recipient's page receipts.
    auto sender = senders.find(client);
    if (sender != senders.end()) {
      sender->second.volumes.replay_groups();
      forget_bake_recipient(client);
    }
    introductions.erase(intro);
  }
  // Sync can follow a comparison in the same tick. Keep just one set of owners.
  lighting_owners.clear();
  JsonWriter head;
  head.obj().key("t").str("sync").key("scene").str(scene.name).key("objects").integer((int64_t)owners.size()).key("playing").boolean(playing).end();
  send(fresh, false, head);
  send_look(scene, fresh, false);  // (round 376: the world and the look before the objects)
  const auto ready = server.ready_clients();
  const bool others = !ready.empty();
  // A socket can negotiate managed meshes after its initial legacy sync.
  // If everyone already connected is receiving this replay, its base mesh
  // replaces the cache invalidated by refresh_instances. Keep the queues
  // intact and never advance a baseline that an older recipient still needs.
  const bool replay_all = others && std::all_of(ready.begin(), ready.end(), [&](int client) {
    return std::find(fresh.begin(), fresh.end(), client) != fresh.end();
  });
  if (!others) {  // (what nobody holds: no deletes for objects that went while no one listened)
    // No previous recipient remains. The full sync below supplies the current meshes.
    {
      std::lock_guard<std::mutex> lk(wm);
      active_mesh = 0;
      for (auto &entry : bases) entry.second.ticket->cancelled = true;
      bases.clear();
      held_levels.clear();
      pending.clear();
      order.clear();
      done.clear();
      wcv.notify_all();
    }
    {
      std::lock_guard<std::mutex> lk(cm);
      active_clip = nullptr;
      clip_pending.clear();
      clip_order.clear();
      ccv.notify_all();
    }
    {
      std::lock_guard<std::mutex> lk(tm);
      tex_cancelled = true;
      reviews.clear();
      tex_hash_sent.clear();
      tex_pending.clear();
      tex_order.clear();
      tcv.notify_all();
    }
    sent.clear();
    clips.clear();
  }
  std::vector<GameObject *> animated;  // (round 379: their clips after every object - a clip names its root's children)
  std::vector<GameObject *> armatures;  // (round 381)
  SkinIndex skinned;
  if (!others) avatars.clear();
  {
    std::lock_guard<std::mutex> guard(surface_mutex);
    for (int client : fresh) surfaces.reset(client);
  }
  for (int client : fresh) senders[client].offer(server.client_hello(client));
  refresh_instances(scene);
  int64_t base_meshes = 0;
  snapshot_meshes = !managed_clients.empty() || !paired.empty();
  for (GameObject *owner : owners) {
    GameObject &g = *owner;
    if (g.get<Armature>()) armatures.push_back(&g);
    index_skin(skinned, g);
    Sent s = capture(g);
    s.collider = collider_present(g, true);
    const Mesh *m = s.kind == "mesh" ? g.evaluated_mesh(0) : nullptr;
    materials_of(g, fresh, false, s.materials, false, !others);
    send_object(fresh, false, g, s);
    if (g.light()) send_light(fresh, false, g);
    if (g.camera()) send_camera(fresh, false, g);
    s.mesh = stamp_of(m);
    if (m) mesh126::update(s.geometry, placement(g), *m, g.world_matrix(), mesh126::Event::Reconnect);
    send_mesh(fresh, false, g, s, m);
    // Count placements, including shared resources, but never LODs or empty geometry.
    // History restoration holds every follower out of queue_mesh until commit.
    if ((s.rig || (m && m->face_count())) && !(transfer && transfer->holds(placement(g)))) ++base_meshes;
    if (s.rig) send_weights(g, rig_of(g), s, fresh, false);
    if (s.collider) {
      same_compound(g, s.compound_stamp);
      // A paired snapshot can follow a discarded pre-pair snapshot on the same socket.
      // Restate each live shape for these recipients only. Deltas still deduplicate.
      send_collider(fresh, collider_snapshot(g), true);
    }
    if (live_volume(g)) send_light_volume(fresh, false, g, s);  // (round 397)
    if (live_probe(g)) send_reflection_probe(fresh, false, g, s);  // (round 401)
    if (has_avatar_components(g)) send_avatar_components(fresh, false, g, s);  // (round 402)
    if (live_volume(g)) send_light_volume_bake(fresh, false, g, s);  // (round 398: after it - the bridge needs the volume)
    if (live_lod(g)) send_lod(fresh, false, g, s);
    if (const Animation *a = g.get<Animation>(); a && !a->clip.empty()) animated.push_back(&g);
    s.seen = true;
    if (!others) sent[placement(g)] = std::move(s);
    else if (replay_all && m && !s.rig && !(transfer && transfer->holds(placement(g)))) {
      auto previous = sent.find(placement(g));
      if (previous != sent.end() && !previous->second.rig && previous->second.structure_equal(s)) {
        previous->second.geometry = std::move(s.geometry);
        previous->second.mesh = s.mesh;
      }
    }
  }
  snapshot_meshes = false;
  submit_meshes();
  for (GameObject *g : animated) send_clip(*g, fresh, false);
  for (GameObject *a : armatures) send_avatar(scene, *a, skinned[a->name], fresh, false);  // (round 381: after the objects they name)
  send_groups(scene, fresh);
  JsonWriter end;
  end.obj().key("t").str("sync_end").key("baseMeshes").integer(base_meshes).end();
  send(fresh, false, end);
  for (int c : fresh) server.ready(c);
  stats.syncs++;
}

void Link::Impl::compare_mesh(GameObject &g, Sent &s) {
  if (transfer && transfer->holds(placement(g))) return;
  const Mesh *m = s.kind == "mesh" ? g.evaluated_mesh(0) : nullptr;
  const Rig r = s.kind == "mesh" ? rig_of(g) : Rig{};
  if (r.on() && m && r.base->positions.size() == m->positions.size()) {
    const auto world = g.world_matrix();
    const bool rest_changed = !s.rig || !(stamp_of(r.base) == s.base) ||
                              rig_key_of(r) != s.rig_key || !rel_close(rig_rel_of(g, r), s.rig_rel);
    const bool final_rig = saved.enabled || s.retry_rig_final || released == placement(g) || mesh_event != mesh126::Event::Edit;
    const bool changed = rest_changed || !mesh126::matches_revision(s.geometry, placement(g), *m, world);
    if (changed || s.retry_rig_final || (final_rig && s.preview_dirty)) {
      s.retry_rig_final = final_rig;  // Keep pending through either validation failure.
      if ((rest_changed || final_rig) &&
          (!mesh126::valid_geometry(*r.base) || !mesh126::valid_corner_uv(*r.base, nullptr))) return;
      const auto next = mesh126::update(s.geometry, placement(g), *m, world, final_rig ? mesh126::Event::Release : mesh_event);
      if (next == mesh126::Update::Invalid) {
        if (final_rig) mesh126::invalidate(s.geometry);
        return;
      }
      s.mesh = stamp_of(m);
      s.preview_dirty = !final_rig;
      if (rest_changed || final_rig) {
        s.retry_rig_final = false;
        send_mesh({}, true, g, s, m);  // Rest pose and current shape weights. Legacy posed vertices follow completion.
        send_weights(g, r, s, {}, true);
        return;
      }
      const auto need = deform_clients();
      if (!need.empty()) send_deform(g, *m, &need);
    }
    const auto previous_weights = s.weights;
    send_weights(g, r, s, {}, true);
    if (s.weights != previous_weights && !final_rig) s.preview_dirty = true;
    return;
  }
  s.retry_rig_final = false;
  if (!m || !m->face_count()) {
    // No base GLB will be queued. Retire its former slots and force a full
    // resend even if Undo restores the same mesh identity and topology.
    if (s.kind == "mesh" && s.mesh.uid) cancel_meshes(placement(g), 0);
    s.mesh = {};
    s.rig = s.preview_dirty = false;
    mesh126::invalidate(s.geometry);
    return;
  }
  const Mat4 world = g.world_matrix();
  // Saved snapshots, including late pair admission, never emit a drag preview.
  const bool finish = saved.enabled || released == placement(g) || mesh_event != mesh126::Event::Edit;
  if (!s.rig && !(finish && s.preview_dirty) && mesh126::matches_revision(s.geometry, placement(g), *m, world)) return;
  const auto action = mesh126::update(s.geometry, placement(g), *m, world,
                                     s.rig ? mesh126::Event::Reconnect :
                                     saved.enabled ? mesh126::Event::Saved :
                                     released == placement(g) ? mesh126::Event::Release : mesh_event);
  if (action == mesh126::Update::Invalid) {
    // Keep the previous receiver snapshot and retry a rejected final in full.
    if (finish) mesh126::invalidate(s.geometry);
    return;
  }
  s.mesh = stamp_of(m);
  s.rig = false;
  if (action == mesh126::Update::None) return;
  s.preview_dirty = !finish;
  if (action == mesh126::Update::Positions && !geometry && !(reserve && editing == placement(g))) return send_deform(g, *m);
  // A regular GLB carries no baked channel. Queue the current valid binding after it.
  if (auto it = baked.find(placement(g)); it != baked.end()) it->second.stamp = {};
  send_mesh({}, true, g, s, m);
}

/* Sends what changed about one object; true when it is a bone that moved (its rig's pose is sent once, after). */
bool Link::Impl::compare_object(GameObject &g) {
  auto it = sent.find(placement(g));
  const auto *renderer = g.mesh_renderer();
  Sent now = capture(g);
  // Validate before publishing even the slot array. Keep the previous snapshot until repaired.
  bool valid = artist126::material::transferable(renderer);
  if (valid && now.kind == "mesh" && (g.get<Blockout>() || g.get<BlockoutBaked>())) {
    const auto *mesh = g.evaluated_mesh(0);
    if (!renderer || it == sent.end() || it->second.materials.size() != renderer->materials.size() ||
        !(it->second.mesh == stamp_of(mesh)) || mesh_event != mesh126::Event::Edit || released == placement(g))
      valid = artist126::material::valid_blockout_surface(mesh, renderer);
  }
  if (!valid) {
    if (it != sent.end()) it->second.seen = true;
    return false;
  }
  materials_of(g, {}, true, now.materials, true, true);
  if (it == sent.end() || !it->second.structure_equal(now)) {
    now.collider = collider_present(g, true);
    send_object({}, true, g, now);
    if (g.light()) send_light({}, true, g);
    if (g.camera()) send_camera({}, true, g);
    const bool fresh = it == sent.end();
    if (fresh) it = sent.emplace(placement(g), Sent()).first;
    if (!fresh) {  // (what the clients hold of its mesh: a rename or a material doesn't send a rig's skin again - review 378)
      const Sent &was = it->second;
      now.mesh = was.mesh, now.rig = was.rig, now.base = was.base, now.rig_key = was.rig_key, now.rig_rel = was.rig_rel, now.weights = was.weights;
      const bool same_kind = was.kind == now.kind;  // (a kind change makes the object again in the bridges: its collider and levels go again - review 380)
      if (!same_kind && was.kind == "mesh") cancel_meshes(placement(g), 0);
      if (same_kind) {
        now.geometry = std::move(it->second.geometry);
        now.retry_rig_final = was.retry_rig_final;
        now.preview_dirty = was.preview_dirty || now.materials != was.materials;
      }
      now.collider = was.collider;
      now.recreate_collider = !same_kind;
      if (!same_kind)
        for (auto &peer : senders) peer.second.volumes.recreate(placement(g));
      now.lod = same_kind ? was.lod : 0, now.lod_levels = same_kind ? was.lod_levels : 0;
      now.light_volume = same_kind ? was.light_volume : 0, now.light_volume_bake = same_kind ? was.light_volume_bake : 0;
      now.reflection_probe = same_kind ? was.reflection_probe : 0;  // (round 401)
      now.lod_base = was.lod_base, now.lod_seen = was.lod_seen, now.lod_since = was.lod_since;
    }
    it->second = std::move(now);
    it->second.seen = true;
    compare_mesh(g, it->second);
    compare_kit(g, it->second);
    return false;
  }
  Sent &s = it->second;
  s.seen = true;
  const bool moved = s.trs != now.trs;
  s.trs = now.trs;
  if (moved && !s.armature) send_transform(g, s.trs);
  if (s.light != now.light && g.light()) send_light({}, true, g);
  if (s.camera != now.camera && g.camera()) send_camera({}, true, g);
  s.light = now.light, s.camera = now.camera;
  compare_mesh(g, s);
  compare_kit(g, s);
  return moved && s.armature;
}

void Link::Impl::send_transform(const GameObject &g, const Trs &trs) {
  JsonWriter w;
  w.obj().key("t").str("transform").key("id").integer((int64_t)placement(g));
  write_trs(w, trs);
  w.end();
  const int origin = sessions.origin(g);
  if (origin) {
    flush();
    auto targets = server.ready_clients();
    targets.erase(std::remove(targets.begin(), targets.end(), origin), targets.end());
    server.send_to(targets, false, w.out, {}, ckey(placement(g), kTransform));
  }
  else send({}, true, w, ckey(placement(g), kTransform));
  stats.transforms++;
}

void Link::Impl::compare(Scene &scene, double now) {
  ScopedTimer t;
  last_compare = now;
  bool upgraded = false;
  for (auto &[client, sender] : senders) upgraded |= sender.offer(server.client_hello(client));
  if (upgraded) {
    for (auto &entry : sent) entry.second.compound_stamp.reset();
  }
  refresh_instances(scene);
  batching = true;
  material_hash_now.clear();
  for (auto &[id, s] : sent) s.seen = false;
  send_look(scene, {}, true);  // (round 376: the world and the look, when they changed)
  if (!maps) compare_textures(now);  // (round 377: a texture painted, baked or reloaded)
  /* Each rig's bones as they are met; a rig with a moved bone is sent whole, once. */
  std::unordered_map<uint64_t, std::vector<GameObject *>> bones;
  std::vector<uint64_t> moved;
  for (auto &[id, c] : clips) c.seen = false;
  std::vector<GameObject *> animated;  // (round 379: compared after every object - a clip names its root's children)
  std::vector<GameObject *> armatures;  // (round 381)
  SkinIndex skinned;
  for (auto &[id, a] : avatars) a.seen = false;
  members.clear();
  std::set<uint64_t> projected;
  scene.for_each_ordered([&](GameObject &g, int) {
    const auto id = exported_id(g);
    if (!id) return;
    if (!paired.empty()) {
      members.push_back(id);
      collect_uv_decals(scene, g, projected);
    }
    if (g.get<Animation>()) animated.push_back(&g);
    if (g.get<Armature>()) armatures.push_back(&g);
    index_skin(skinned, g);
    const bool bone_moved = compare_object(g);
    auto object = sent.find(id);
    if (object == sent.end()) return;
    const uint64_t arm = object->second.armature;
    if (!arm) return;
    bones[arm].push_back(&g);
    if (bone_moved && std::find(moved.begin(), moved.end(), arm) == moved.end()) moved.push_back(arm);
  });
  // Invalid renderers still belong to the source inventory. Reuse both buffers.
  membership_changed |= members != previous_members || projected != uv_decals;
  uv_decals.swap(projected);
  previous_members.swap(members);
  for (uint64_t arm : moved)
    if (GameObject *a = scene.find(arm)) send_pose(*a, bones[arm]);
  for (GameObject *g : animated) compare_clip(*g, now);
  int looks = 0;
  for (GameObject *a : armatures) {  // (round 381: each armature's VRChat setup looked at once a second, a few a tick)
    AvatarSent &as = avatars[a->id];
    as.seen = true;
    if (now - as.last < kAvatarEvery || looks >= kAvatarLooksPerTick) continue;
    as.last = now;
    looks++;
    send_avatar(scene, *a, skinned[a->name], {}, true);
  }
  for (auto it = avatars.begin(); it != avatars.end();) {
    if (it->second.seen) {
      ++it;
      continue;
    }
    forget_avatar(scene, it->first, it->second);
    it = avatars.erase(it);
  }
  for (auto it = clips.begin(); it != clips.end();) it = it->second.seen ? std::next(it) : clips.erase(it);
  for (auto it = sent.begin(); it != sent.end();) {
    if (it->second.seen) {
      ++it;
      continue;
    }
    JsonWriter w;
    w.obj().key("t").str("delete").key("id").integer((int64_t)it->first).end();
    const bool excluded = local_reference(scene, it->first);
    if (!excluded && it->second.collider) send_collider({}, removed_collider(it->first));
    cancel_meshes(it->first, 0);
    {
      std::lock_guard<std::mutex> lk(cm);
      artist126::recoverywire::retire_clips(it->first, active_clip, clip_order, clip_pending, clip_deferred, clips);
      ccv.notify_all();
    }
    if (!excluded && paired.empty()) send({}, true, w);
    else if (!excluded && !link_update::visible(scene, it->first)) {
      // Preserve the ordering of earlier broadcasts before splitting by destination.
      server.send_batch({}, true, outbox);
      outbox.clear();
      // Only the explicit editor action journals a paired root operation.
      for (int client : server.ready_clients())
        if (!paired.count(client) || !recovery_peer(client, paired.at(client))) server.send_to(client, w.out);
    }
    if (!excluded) stats.deletes++;
    if (history) history->forget(history_session::stream(provider.scope(), it->first));
    sessions.removed(it->first);
    it = sent.erase(it);
  }
  batching = false;
  flush();
  if (maps) {
    // Resolve against the complete slot array, even if only the owner changed.
    indexed = false;
    compare_textures(now);
  }
  send_groups(scene, {});
  stats.ticks++;
  stats.tick_ms = t.ms();
  stats.tick_ms_max = std::max(stats.tick_ms_max, stats.tick_ms);
  stats.tick_ms_total += stats.tick_ms;
}

/* Round 381: an armature's avatar and springs messages, each when it changed (or to new clients); an avatar no more
 * sends {"none":true}, a chain list emptied {"chains":[]}. */
void Link::Impl::send_avatar(Scene &scene, GameObject &arm, const std::vector<GameObject *> &meshes, const std::vector<int> &to, bool all) {
  AvatarSent &as = avatars[arm.id];
  as.seen = true;
  const bool record = all || server.ready_clients().empty();
  const std::string m = avatar_message(scene, arm, meshes, as), sp = springs_message(arm);
  const uint64_t h = m.empty() ? 0 : std::hash<std::string>()(m) | 1, sh = sp.empty() ? 0 : std::hash<std::string>()(sp) | 1;
  if (all ? h != as.avatar : h != 0) send_text(to, all, m.empty() ? avatar_none(arm.id) : m);
  if (all ? sh != as.springs : sh != 0) send_text(to, all, sp.empty() ? springs_none(arm.id) : sp);
  if (!record) return;
  as.avatar = h;
  as.springs = sh;
}

/* An armature no longer one (its Armature taken off): its avatar and chains, if it had them, said gone. */
void Link::Impl::forget_avatar(Scene &scene, uint64_t id, const AvatarSent &as) {
  const auto *object = scene.find(id);
  if (!object || reference_exclusion::excluded(*object)) return;
  if (as.avatar) send_text({}, true, avatar_none(id));
  if (as.springs) send_text({}, true, springs_none(id));
}

// Object creation and AC2 records must precede the memberships that name them.
void Link::Impl::send_groups(Scene &scene, const std::vector<int> &to) {
  bool checked = false, dirty = false;
  for (auto &[client, peer] : senders) {
    if (!peer.volumes.offered()) continue;
    if (!to.empty() && std::find(to.begin(), to.end(), client) == to.end()) continue;
    if (!checked) {
      dirty = volume_inputs.refresh(scene);
      checked = true;
    }
    if (!dirty && !peer.volumes.dirty()) continue;
    auto update = peer.volumes.update(scene.volume_groups, scene.volume_profiles, volume_inputs.active());
    // Keep multi-line sets contiguous even when the mesh worker finishes a job.
    if (!update.lines.empty()) {
      std::vector<net::Server::Out> batch;
      batch.reserve(update.lines.size());
      for (auto &line : update.lines) batch.push_back({std::move(line), {}, 0});
      server.send_batch({client}, false, batch);
    }
    stats.volume_sets += update.sets;
    stats.volume_retirements += update.retirements;
    peer.pending = update.pending;
  }
}

// Targeted records must follow any queued object creation and precede a queued delete.
// Do not coalesce a retirement across a replacement or a change to a single.
void Link::Impl::send_collider(const std::vector<int> &to, const ac123::SenderSnapshot &snapshot, bool recreate) {
  bool sent_any = false;
  for (auto &[client, sender] : senders) {
    if (!to.empty() && std::find(to.begin(), to.end(), client) == to.end()) continue;
    auto update = sender.collision.update(snapshot, recreate);
    if (update.status.empty()) continue;
    if (!update.lines.empty() && !outbox.empty()) {
      server.send_batch({}, true, outbox);
      outbox.clear();
    }
    for (const auto &line : update.lines) server.send_to(client, line);
    sender.volumes.collider(snapshot.event.owner, update.lines);
    sent_any |= !update.lines.empty();
    Log::info("Live Link collider %llu, client %d: %s", (unsigned long long)snapshot.event.owner, client, update.status.c_str());
  }
  if (sent_any) stats.colliders++;
}

/* Round 398: a volume's bake from Blendity, when it has one and Bake in Blendity is on - never Unity's own read back,
 * nor one for another grid than the volume has now (review 398). */
const LightVolumeSH *Link::Impl::baked_volume(const GameObject &g) const {
  const LightVolumeComponent *v = live_volume(g);
  if (!v || !v->bake_in_blendity || !lv_bakes || (transfer_lighting && !transfer_lighting(g.id))) return nullptr;
  const auto it = lv_bakes->find(g.id);
  if (it == lv_bakes->end() || it->second.from_unity) return nullptr;
  int res[3];
  light_volume_resolution(g, *v, res);
  return std::memcmp(res, it->second.res, sizeof(res)) == 0 ? &it->second : nullptr;
}

/* ...sent as the package stores it: in Unity's axes and voxel order, its floats attached, with their checksum and the
 * grid they are for - the bridge checks all three before anything is written. */
void Link::Impl::send_light_volume_bake(const std::vector<int> &to, bool all, GameObject &g, Sent &s) {
  const bool allowed = !sessions.allow_probe_data || sessions.allow_probe_data(g.id);
  if (all || server.ready_clients().empty()) s.light_volume_bake = allowed ? lv_generation : 0;
  if (!allowed) return;
  const auto *volume = live_volume(g);
  if (!volume || !volume->bake_in_blendity || !lv_bakes) return;
  const auto raw = lv_bakes->find(g.id);
  if (raw == lv_bakes->end()) return;
  const LightVolumeSH *sh = baked_volume(g);
  std::vector<int> targets, waiting, verified;
  std::optional<std::string> error;
  for (int client : all ? server.ready_clients() : to) {
    const auto &peer = volume_routes.at(client);
    const auto route = peer.route;
    if (route == VolumeRoute::Verified && peer.session.empty()) continue;
    if (route == VolumeRoute::PendingHello) {
      waiting.push_back(client);
      continue;
    }
    if (route == VolumeRoute::Refused) {
      Log::warn("Live Link needs VRChat Light Volumes 3.0.1 and a compatible Unity bridge for client %d.", client);
      continue;
    }
    if (route == VolumeRoute::Verified) {
      if (!error) error = sessions.volume_error(g, raw->second, volume_scene_key);
      if (!error->empty()) {
        Log::warn("Live Link Light Volume %llu: %s", (unsigned long long)g.id, error->c_str());
        continue;
      }
      verified.push_back(client);
    }
    targets.push_back(client);
  }
  if (!sh || (targets.empty() && waiting.empty())) return;
  const LightVolumeSH unity = light_volume_to_unity(*sh);
  const std::string bin = unity.bytes();
  const float res[3] = {(float)unity.res[0], (float)unity.res[1], (float)unity.res[2]};
  JsonWriter w;
  const Quat q = sh->rotation;  // Match trs_from so the bridge restores the baked world rotation.
  const float rot[4] = {q.x, -q.y, -q.z, q.w};
  w.obj().key("t").str("lightvolumebake").key("id").integer((int64_t)g.id).key("resolution").nums(res, 3).key("rotation").nums(rot, 4);
  w.key("crc").integer((int64_t)crc32(bin));
  w.end();
  // A filtered send must follow the object's queued transform and authoring fields.
  if (batching && !outbox.empty()) {
    server.send_batch({}, true, outbox);
    outbox.clear();
  }
  if (all && !verified.empty()) {
    JsonWriter config;
    config.out = light_volume_message(g, destination_volume(g));
    send(verified, false, config);
  }
  if (!targets.empty()) send(targets, false, w, ckey(g.id, kLightVolumeBake), bin);
  if (!waiting.empty()) {
    w.out.pop_back();
    w.out += R"(,"await_volume_hello":true})";
    send(waiting, false, w, ckey(g.id, kLightVolumeBake), bin);
  }
  stats.light_volume_bakes++;
}

/* Round 397: a VRC Light Volume to `to` (or everyone), recorded as a collider is. */
void Link::Impl::send_light_volume(const std::vector<int> &to, bool all, GameObject &g, Sent &s) {
  if (all || server.ready_clients().empty()) s.light_volume = volume_signature(g);
  std::vector<int> legacy, local;
  const bool prefer_local = destination_volume(g);
  for (int client : all ? server.ready_clients() : to) {
    const auto &peer = volume_routes.at(client);
    if (peer.route == VolumeRoute::Verified && peer.session.empty()) continue;
    if (peer.route == VolumeRoute::Verified && prefer_local) local.push_back(client);
    else legacy.push_back(client);
  }
  if (batching && !outbox.empty()) {
    server.send_batch({}, true, outbox);
    outbox.clear();
  }
  auto configure = [&](const std::vector<int> &clients, bool local_bake) {
    if (clients.empty()) return;
    JsonWriter w;
    w.out = light_volume_message(g, local_bake);
    // Keep configuration after the current world transform and before its bake, even on a slow socket.
    send(clients, false, w);
  };
  configure(legacy, false);
  configure(local, true);
  stats.light_volumes++;
}

/* Round 401: a Reflection Probe to `to` (or everyone), recorded as a collider is. */
void Link::Impl::send_reflection_probe(const std::vector<int> &to, bool all, GameObject &g, Sent &s) {
  lighting_dirty = true;
  JsonWriter w;
  w.out = reflection_probe_message(g);
  const uint64_t h = live_probe(g) ? std::hash<std::string>()(w.out) | 1 : 0;
  if (all || server.ready_clients().empty()) s.reflection_probe = h;
  send(to, all, w, ckey(g.id, kReflectionProbe));
}

/* Round 402: the avatar's VRChat components to `to` (or everyone), recorded as a probe is. */
void Link::Impl::send_avatar_components(const std::vector<int> &to, bool all, GameObject &g, Sent &s) {
  JsonWriter w;
  w.out = avatar_components_message(*g.scene, g);
  const uint64_t h = has_avatar_components(g) ? std::hash<std::string>()(w.out) | 1 : 0;
  if (all || server.ready_clients().empty()) s.avatar_components = h;
  send(to, all, w, ckey(g.id, kAvatarComponents));
}

/* An LOD Group to `to` (or everyone): its message, then each level past 0 built on the mesh worker. */
void Link::Impl::send_lod(const std::vector<int> &to, bool all, GameObject &g, Sent &s) {
  JsonWriter w;
  w.out = lod_message(g);
  const uint64_t h = live_lod(g) ? std::hash<std::string>()(w.out) | 1 : 0;
  const uint64_t levels = lod_levels_key(g);
  const bool record = all || server.ready_clients().empty();
  const bool new_levels = !all || levels != s.lod_levels;
  if (record) s.lod = h, s.lod_levels = levels;
  // Only a broadcast changes what existing clients need. A fresh peer gets a separate snapshot.
  if (all) cancel_meshes(placement(g), live_lod(g) ? lod_levels(*live_lod(g)) : 1);
  send(to, all, w, ckey(placement(g), kLod));
  stats.lods++;
  if (h && new_levels) send_lod_levels(to, all, g, s);
}

/* Drop queued levels when a group shrinks. Level zero also removes the ordinary and baked meshes
 * when the object goes away. The worker may already be encoding one snapshot. */
void Link::Impl::cancel_meshes(uint64_t id, int first_level) {
  std::lock_guard<std::mutex> lk(wm);
  if (!first_level) {
    {
      std::lock_guard<std::mutex> guard(surface_mutex);
      surfaces.remove(id);
    }
    history_retry.erase(id);
    for (auto it = held_levels.begin(); it != held_levels.end();) {
      if (it->second.id == id || it->second.base_owner() == id) it = held_levels.erase(it);
      else ++it;
    }
    auto base = bases.find(id);
    if (base != bases.end()) {
      base->second.ticket->cancelled = true;
      bases.erase(base);
    }
    outstanding.erase({id, tr126::Stream::Mesh});
    if (active_mesh == id) active_mesh = 0;
    // Work already encoded may be waiting for an idle peer. Retire its
    // metadata so the pump drops those bytes even after Undo reuses the ID.
    for (auto &entry : lanes) {
      auto &lane = *entry.second;
      std::lock_guard<std::mutex> guard(lane.mutex);
      const tr126::Key key{id, tr126::Stream::Mesh};
      lane.retry.erase(key);
      lane.lines.erase(key);
    }
  }
  if (!first_level && pending.erase(MeshJob::baked_key(id))) cancelled_meshes = true;
  for (int level = first_level; level < LODGroupComponent::kMax; level++) {
    MeshJob probe;
    probe.id = id, probe.level = level;
    held_levels.erase(probe.queue_key());
    if (pending.erase(probe.queue_key())) cancelled_meshes = true;
  }
  // compare() visits each live object once and requests its new levels after cancellation.
  // The current batch cannot contain removed levels or a deleted object.
}

void Link::Impl::send_lod_levels(const std::vector<int> &to, bool all, GameObject &g, Sent &s) {
  const LODGroupComponent *l = live_lod(g);
  const Mesh *m = l && s.kind == "mesh" ? g.evaluated_mesh(0) : nullptr;
  if (!m || !link_update::valid_geometry(*m)) return;
  s.lod_base = s.lod_seen = stamp_of(m);
  auto copy = std::make_shared<Mesh>(*m);  // (one copy: each level decimates its own from it on the worker)
  for (int level = 1; level < lod_levels(*l); level++) {
    MeshJob job;
    job.id = placement(g), job.name = g.name, job.mesh = copy, job.stamp = s.lod_base, job.clients = to, job.broadcast = all;
    job.level = level, job.ratio = l->ratio[level];
    if (batching || snapshot_meshes) deferred.push_back(std::move(job));
    else queue_mesh(std::move(job));
  }
}

/* A collider or an LOD Group added, changed or taken off; an LOD Group's levels again once its mesh has stood still
 * kLodSettle seconds after changing. */
void Link::Impl::compare_kit(GameObject &g, Sent &s) {
  const bool present = collider_present(g);
  if (!present) {
    s.compound_stamp.reset();
    if (s.collider) {
      // A disabled ancestor or ignored Blockout input can still have an
      // enabled component. Never rebuild its old payload during retirement.
      send_collider({}, removed_collider(placement(g)));
    }
  } else if (!same_compound(g, s.compound_stamp)) {
    send_collider({}, collider_snapshot(g), s.recreate_collider);
  }
  s.recreate_collider = false;
  s.collider = present;
  if (live_volume(g) || s.light_volume) {
    const auto *volume = live_volume(g);
    const bool changed = volume_signature(g) != s.light_volume;
    if (changed) send_light_volume({}, true, g, s);
    else if (!late_volumes.empty()) send_light_volume(late_volumes, false, g, s);
    if (!volume || !volume->bake_in_blendity || (transfer_lighting && !transfer_lighting(placement(g))))
      s.light_volume_bake = 0;
    else if (s.light_volume_bake != lv_generation)
      send_light_volume_bake({}, true, g, s);
    else if (!late_volumes.empty())
      send_light_volume_bake(late_volumes, false, g, s);
  }
  if (live_probe(g) || s.reflection_probe) {  // (round 401)
    const uint64_t h = live_probe(g) ? std::hash<std::string>()(reflection_probe_message(g)) | 1 : 0;
    if (h != s.reflection_probe) send_reflection_probe({}, true, g, s);
  }
  if (has_avatar_components(g) || s.avatar_components) {  // (round 402)
    const uint64_t h = has_avatar_components(g) ? std::hash<std::string>()(avatar_components_message(*g.scene, g)) | 1 : 0;
    if (h != s.avatar_components) send_avatar_components({}, true, g, s);
  }
  if (live_lod(g) || s.lod) {
    const uint64_t h = live_lod(g) ? std::hash<std::string>()(lod_message(g)) | 1 : 0;
    if (h != s.lod) return send_lod({}, true, g, s);
  }
  if (!s.lod || s.mesh == s.lod_base) return;
  if (!(s.mesh == s.lod_seen)) {
    s.lod_seen = s.mesh, s.lod_since = last_compare;
    return;
  }
  if (last_compare - s.lod_since >= kLodSettle) send_lod_levels({}, true, g, s);
}

/* Round 379: a clip to `to` (or everyone): its tracks copied here, baked and sent on the clip worker. With no clients
 * waiting, or to everyone, it records what went. A bake over kMaxClipBytes isn't sent (recorded, so it's said once). */
void Link::Impl::send_clip(GameObject &root, const std::vector<int> &to, bool all) {
  const Animation *a = root.get<Animation>();
  const AnimationClipPtr c = a ? clip_asset(a->clip) : nullptr;
  if (!c) return;
  ClipSent &cs = clips[root.id];
  cs.seen = true;
  const std::vector<ClipUse> uses = clip_uses(*c, root);
  if (all || server.ready_clients().empty()) cs.clip = c, cs.asset = a->clip, cs.version = c->version, cs.stamp = clip_stamp(uses, kind_of(root));
  ClipJob job;
  job.root = root.id, job.name = c->name, job.asset = a->clip, job.fps = c->frame_rate, job.loop = c->loop, job.clients = to, job.broadcast = all;
  job.frames = std::max(1, (int)std::floor(c->end_frame()) + 1);
  const size_t bytes = uses.size() * (size_t)job.frames * kClipFloats * sizeof(float);
  if (bytes > kMaxClipBytes) {
    Log::warn("Live Link: the clip %s is %.0f MB baked (%zu objects, %d frames) - over %zu MB, not sent", a->clip.c_str(), bytes / 1048576.0, uses.size(), job.frames,
              kMaxClipBytes >> 20);
    stats.clips_too_big++;
    return;
  }
  for (const ClipUse &u : uses) {
    ClipTarget t;
    t.id = u.g->id, t.base = u.g->local();
    for (const AnimTrack *k : u.tracks) t.tracks.push_back(*k), t.turns = t.turns || k->property == "Rotation";
    job.targets.push_back(std::move(t));
  }
  if (batching) clip_deferred.push_back(std::move(job));
  else queue_clip(std::move(job));
}

/* A clip keyed, its keys moved or deleted, another chosen, or what else its bake reads changed: sent again, at most every
 * kClipMinGap seconds while it keeps changing, its last state after. */
void Link::Impl::compare_clip(GameObject &g, double now) {
  const Animation *a = g.get<Animation>();
  const AnimationClipPtr c = a && !a->clip.empty() ? clip_asset(a->clip) : nullptr;
  if (!c) return;
  ClipSent &cs = clips[g.id];
  cs.seen = true;
  const bool same_clip = cs.clip.lock() == c && cs.asset == a->clip && cs.version == c->version;
  if (same_clip && cs.stamp == clip_stamp(clip_uses(*c, g), kind_of(g))) return;
  if (now - cs.last < kClipMinGap) return;
  cs.last = now;
  send_clip(g, {}, true);
}

void Link::Impl::queue_clip(ClipJob job) {
  {
    std::lock_guard<std::mutex> lk(cm);
    auto it = clip_pending.find(job.root);
    if (it == clip_pending.end()) clip_order.push_back(job.root);
    else {
      for (int c : it->second.clients)
        if (std::find(job.clients.begin(), job.clients.end(), c) == job.clients.end()) job.clients.push_back(c);
      job.broadcast = job.broadcast || it->second.broadcast;
    }
    clip_pending[job.root] = std::move(job);
  }
  ccv.notify_all();
}

void Link::Impl::clip_loop() {
  for (;;) {
    ClipJob job;
    {
      std::unique_lock<std::mutex> lk(cm);
      ccv.wait(lk, [&] { return clip_quit || !clip_order.empty(); });
      if (clip_quit) return;
      const uint64_t root = clip_order.front();
      clip_order.pop_front();
      auto it = clip_pending.find(root);
      if (it == clip_pending.end()) continue;
      job = std::move(it->second);
      clip_pending.erase(it);
      active_clip = &job;
      clip_busy++;
    }
    std::string bin(job.targets.size() * (size_t)job.frames * kClipFloats * sizeof(float), '\0');
    float *out = reinterpret_cast<float *>(bin.data());
    for (const ClipTarget &t : job.targets) bake_target(t, job.frames, out), out += (size_t)job.frames * kClipFloats;
    JsonWriter w;
    w.obj().key("t").str("clip").key("id").integer((int64_t)job.root).key("name").str(job.name).key("asset").str(job.asset);
    w.key("fps").num(job.fps).key("frames").integer(job.frames).key("loop").boolean(job.loop).key("tracks").arr();
    for (const ClipTarget &t : job.targets) w.integer((int64_t)t.id);
    w.end().key("bin").integer((int64_t)bin.size()).end();
    std::lock_guard<std::mutex> lk(cm);
    if (active_clip == &job) {
      server.send_to(job.clients, job.broadcast, w.out, bin, ckey(job.root, kClip));
      clips_sent++;
    }
    active_clip = nullptr;
    clip_busy--;
    ccv.notify_all();
  }
}

/* A mesh built from a copy older than the scene's mesh now: the positions follow as a deform. */
void Link::Impl::finished_meshes(Scene &scene) {
  std::vector<std::pair<uint64_t, MeshStamp>> list;
  {
    std::lock_guard<std::mutex> lk(wm);
    list.swap(done);
    for (auto it = held_levels.begin(); it != held_levels.end();) {
      auto &job = it->second;
      auto base = bases.find(job.base_owner());
      if (base != bases.end() && base->second.stamp == job.stamp && !base->second.ticket->cancelled) {
        if (!base->second.ticket->accepted) { ++it; continue; }
        order.push_back(it->first);
        pending.emplace(it->first, std::move(job));
        wcv.notify_one();
      }
      it = held_levels.erase(it);
    }
    const double now = now_seconds();
    for (auto it = history_retry.begin(); it != history_retry.end();) {
      if (now < it->second) { ++it; continue; }
      auto object = sent.find(it->first);
      if (object != sent.end()) mesh126::invalidate(object->second.geometry);
      it = history_retry.erase(it);
    }
  }
  for (auto &[id, built] : list) {
    auto it = sent.find(id);
    GameObject *g = exported_member(scene, id);
    if (it == sent.end() || !g || it->second.mesh == built) continue;
    const Mesh *m = it->second.kind == "mesh" ? g->evaluated_mesh(0) : nullptr;
    if (m && it->second.rig) {  // (round 378: a rig went at rest - its posed vertices to the clients that move them by deforms)
      if (!mesh126::matches_revision(it->second.geometry, id, *m, g->world_matrix())) continue;
      const std::vector<int> need = deform_clients();
      if (!need.empty()) send_deform(*g, *m, &need);
      continue;
    }
    if (m && mesh126::matches_revision(it->second.geometry, id, *m, g->world_matrix()) &&
        m->topology_serial() == built.topology && m->positions.size() == built.verts) send_deform(*g, *m);
  }
}

/* ------------------------------------------------------------ Link */

bool Link::review_mesh(Scene &scene, uint64_t owner, const LinkHistoryEntry &entry, RestoreChoice choice,
                       const std::string &scene_digest) {
  auto &d = *d_;
  if (d.transfer || d.playing || scene_digest.size() != 64) return false;
  d.restore_notice = "Select a current static source and one idle, paired bridge supporting mesh restore.";
  const auto ready = d.server.ready_clients();
  if (!d.history || ready.size() != 1 || !d.references_allowed || d.editing ||
      d.context.file != scene.path) return false;
  {
    // A peer without the material module never drains pending_surfaces.
    std::lock_guard<std::mutex> lock(d.wm);
    if (!d.order.empty() || d.busy || !d.done.empty() || !d.history_retry.empty()) return false;
  }
  const int client = ready.front();
  const auto &scope = d.provider.scope();
  const auto *binding = d.sessions.binding(client);
  if (!binding || !d.managed_clients.count(client) || !d.sessions.allows(client, *binding, "history127", 1) ||
      !recovery_ready(client, d.context.generation, scope.scene, scope.project, scope.branch) ||
      d.paired.at(client).inventory_due || d.dirty_roots.count(owner) ||
      history_session::stream(scope, owner) != entry.change.stream) return false;
  auto *g = exported_member(scene, owner);
  const auto route = d.instances.find(owner);
  if (!g || route == d.instances.end() || route->second.owners[0] != owner ||
      route->second.mode != link_instances::Mode::Follow || !g->mesh_renderer()) return false;
  const auto *mesh = g->evaluated_mesh(0);
  if (!mesh || !editable_source(*g, *mesh) || rig_of(*g).on()) return false;
  const auto sent = d.sent.find(owner);
  if (sent == d.sent.end() || !(sent->second.mesh == stamp_of(mesh))) return false;
  for (const auto &[id, lane] : d.lanes) {
    std::lock_guard<std::mutex> lock(lane->mutex);
    if (lane->queue.size() || !lane->retry.empty()) return false;
  }
  const auto next = d.provider.reserve({scope, std::to_string(owner), "mesh", {}});
  if (!next || *next <= entry.change.revision) return false;
  auto transfer = std::make_unique<MeshTransfer>();
  transfer->client = client;
  transfer->binding = *binding;
  transfer->owner = owner;
  transfer->revision = *next;
  transfer->before = stamp_of(mesh);
  transfer->original_scene = &scene;
  transfer->saved_digest = scene_digest;
  transfer->route = route->second;
  transfer->members = followers(d.instances, owner);
  size_t slots = std::max<size_t>(1, g->mesh_renderer()->materials.size());
  for (auto id : transfer->members) {
    auto *member = exported_member(scene, id);
    if (!member || !member->mesh_renderer() || !editable_source(*member, *mesh)) return false;
    slots = std::min(slots, std::max<size_t>(1, member->mesh_renderer()->materials.size()));
  }
  const auto cache = history_session::cache(fs::parent(d.context.storage), d.context.root);
  transfer->selection = entry;
  transfer->recovery = history_session::recovery_cache(cache, scene.path);
  transfer->work = std::async(std::launch::async, [cache, entry, scope, owner, next, choice, slots,
                                                   file = scene.path, scene_digest, recovery = transfer->recovery] {
    if (!history_session::matches_saved_scene(file, scene_digest)) return std::shared_ptr<history_session::Delivery>{};
    auto delivery = std::make_shared<history_session::Delivery>(entry.change.stream);
    LinkHistory history(cache);
    std::lock_guard<std::mutex> lock(history_session::cache_mutex);
    LinkHistory pending(recovery);
    std::vector<LinkHistoryEntry> rows;
    if (choice == RestoreChoice::Both && (!pending.list(rows) ||
        (!rows.empty() && !history_session::same_selection(rows.front(), entry)))) return std::shared_ptr<history_session::Delivery>{};
    LinkHistory &selected = rows.empty() ? history : pending;
    if (!delivery->prepare(selected, entry, scope, owner, *next, 0, choice, slots) ||
        (choice == RestoreChoice::Both && !pending.store(entry.change, delivery->frame))) delivery.reset();
    return delivery;
  });
  d.transfer = std::move(transfer);
  d.restore_notice = "Verifying saved mesh and preparing restore...";
  return true;
}

const std::string &Link::restore_status() const { return d_->restore_notice; }
bool Link::restoring_mesh() const {
  return d_->transfer && (d_->transfer->waiting || !d_->transfer->delivery);
}

bool Link::reviewing_mesh() const {
  const auto &t = d_->transfer;
  return t && !t->waiting && t->delivery && !t->delivery->policy.allows_sync();
}

void Link::resume_mesh() {
  if (!reviewing_mesh()) return;
  d_->transfer->delivery->policy.resume();
  for (auto id : d_->transfer->members) {
    auto it = d_->sent.find(id);
    if (it != d_->sent.end()) mesh126::invalidate(it->second.geometry);
  }
  d_->transfer.reset();
  d_->restore_notice = "Sync resumed from Blendity.";
}

bool Link::take_mesh_restore() {
  return std::exchange(d_->restored_source, false);
}

// Roll back only the exact shared resource we published. Check every member
// before swapping any of them. Never let a delayed refusal undo a later edit.
bool Link::Impl::rollback_refusal(Scene &scene, const MeshTransfer &t) {
  if (&scene != t.original_scene || context.file != scene.path || !provider.current() ||
      !t.previous || !(stamp_of(t.previous.get()) == t.before) ||
      !(stamp_of(t.delivery->source.get()) == t.published_stamp)) return false;
  auto routes = link_update::routes(scene, texture_options, provider.scope(), instances);
  exclude_reference_routes(scene, routes);
  const auto route = routes.find(t.owner);
  if (route == routes.end() || !(route->second == t.route) || followers(routes, t.owner) != t.members)
    return false;
  std::vector<MeshFilter *> filters;
  for (auto id : t.members) {
    auto *member = exported_member(scene, id);
    if (!member || !editable_source(*member, *t.delivery->source) ||
        member->evaluated_mesh(0) != t.delivery->source.get()) return false;
    filters.push_back(member->mesh_filter());
  }
  for (auto *filter : filters) filter->mesh = t.previous;
  restored_source = true;
  return true;
}

// Run before the comparison or any new snapshot. Keep the editor responsive
// while staging and awaiting native confirmation. No queue acceptance counts as an ACK.
bool Link::Impl::pump_restore(Scene &scene, bool playing, double now) {
  auto &t = *transfer;
  const auto *binding = sessions.binding(t.client);
  auto *g = exported_member(scene, t.owner);
  const auto *mesh = g ? g->evaluated_mesh(0) : nullptr;
  const bool unchanged = mesh && stamp_of(mesh) == t.before;
  if (t.delivery && !t.waiting) {
    if (!t.delivery->policy.allows_sync()) return true;
    if (!unchanged) {
      transfer.reset();
      restore_notice = "Geometry changed. Sync resumed from Blendity.";
    }
    return false;
  }
  if (t.work.valid() && t.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
  auto finish_transfer = [&](const char *message) {
    restore_notice = message;
    transfer.reset();
    return true;
  };
  if (!t.waiting) {
    try { t.delivery = t.work.get(); }
    catch (const std::exception &) { t.delivery.reset(); }
    if (!t.delivery) return finish_transfer("Check the saved scene and revision in Recovery. No restore was sent.");
  }
  const auto ready = server.ready_clients();
  const bool preparing = t.delivery->source && !t.published;
  auto complete_selection = [&] {
    if (t.published) history_session::retire(t.recovery, t.selection.change);
    if (hub::mesh_review && history_session::same_selection(hub::mesh_review->entry, t.selection))
      hub::mesh_review.reset();
  };
  if (t.waiting) {
    if (!unchanged && !t.published) t.conflict = true;
    for (const auto &line : server.take_lines(t.client)) {
      using history_session::Receipt;
      const auto result = history_session::receipt(line, t.binding, t.owner, t.revision);
      if (result == Receipt::Other) sessions.receive(t.client, line);
      else if (result == (preparing ? Receipt::Prepared : Receipt::Applied)) t.confirmed = true;
      else if (t.published && result == Receipt::RejectedFinal) t.rejected = true;
    }
    if (t.rejected && !t.confirmed) {
      if (playing || editing || !references_allowed) {
        restore_notice = "Engine refused the restore. Finish the current interaction to check the source.";
        return true;
      }
      if (!t.saved_check.valid()) {
        t.saved_check = std::async(std::launch::async, history_session::matches_saved_scene,
                                   scene.path, t.saved_digest);
        return true;
      }
      if (t.saved_check.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
      bool saved = false;
      try { saved = t.saved_check.get(); }
      catch (const std::exception &) { saved = false; }
      if (!saved || !binding || !ll125::matches(t.binding, *binding) || !rollback_refusal(scene, t))
        return finish_transfer("Engine refused the restore. Source changed and was kept. Review before retrying.");
      LinkHistory(fs::join(t.recovery, "decision")).erase(t.selection.change);
      return finish_transfer("Engine refused the final mesh. Both previous meshes kept. Selection retained.");
    }
    if (!t.confirmed) {
      if (ready.size() == 1 && ready.front() == t.client && now - t.sent_at <= 15) return true;
      // Let the ordinary full snapshot reconcile the authoritative source on reconnect.
      // Never revert a published source just because its final receipt was lost.
      if (t.published) {
        for (auto id : t.members) {
          auto it = sent.find(id);
          if (it != sent.end()) mesh126::invalidate(it->second.geometry);
        }
        return finish_transfer("Confirmation interrupted. Sync will resend the restored source. Selection kept for retry.");
      }
      return finish_transfer(preparing ? "Preparation interrupted. Both meshes kept. Retry the selection." :
                               "Engine confirmation interrupted. Selection kept for retry.");
    }
    if (t.published) {
      complete_selection();
      return finish_transfer("Restored in both editors. Sync resumed.");
    }
    if (t.conflict) return finish_transfer("Source changed. Previous source edits kept. Retry the selection.");
    if (playing || editing || !references_allowed) {
      restore_notice = "Finish the current interaction to complete recovery.";
      return true;
    }
  }
  auto routes = link_update::routes(scene, texture_options, provider.scope(), instances);
  exclude_reference_routes(scene, routes);
  const auto route = routes.find(t.owner);
  if (route == routes.end() || !(route->second == t.route) || followers(routes, t.owner) != t.members ||
      !binding || !ll125::matches(t.binding, *binding) || !sessions.unpaused(t.client) ||
      ready.size() != 1 || ready.front() != t.client || !provider.current() ||
      context.file != scene.path || !references_allowed || editing || playing || !unchanged) {
    return finish_transfer("Scene or connection changed. Selection kept for retry.");
  }
  if (!t.waiting || preparing) {
    std::vector<MeshFilter *> filters;
    for (auto id : t.members) {
      auto *member = exported_member(scene, id);
      if (!member || !editable_source(*member, *mesh))
        return finish_transfer("Source changed during preparation. Restore cancelled.");
      filters.push_back(member->mesh_filter());
    }
    const bool probe = preparing && !t.waiting;
    JsonWriter w;
    w.obj().key("t").str("mesh").key("id").integer(int64_t(t.owner)).key("history127").boolean(true)
      .key("topology").integer(int64_t(t.revision)).key("verts").integer(int64_t(t.delivery->vertices));
    // Older history receivers refuse preview operations. They cannot accidentally
    // apply a prepare as a final even when they ignore the additional field.
    if (probe) w.key("prepare127").boolean(true);
    if (preparing) w.key("guard127").boolean(true);
    w.end();
    auto line = link_update::frame(w.out, t.route, 0);
    if (line.empty()) return finish_transfer("Mesh route changed. Restore cancelled.");
    const id126::Target target{provider.scope(), std::to_string(t.owner), "mesh", {}};
    sync126::stamp(line, t.binding, id126::encode({target, t.revision, probe ? id126::Op::Preview : id126::Op::Final}));
    // Source publication and queue admission happen in one editor turn.
    // A refused queue has no observer and rolls back immediately. Once accepted,
    // the authoritative source must survive even a lost application receipt.
    const bool publish = preparing && !probe;
    MeshPtr before;
    if (publish) {
      if (filters.empty() || !history_session::decision(t.recovery, t.selection, true))
        return finish_transfer("Could not record the restore. Both meshes kept.");
      before = filters.front()->mesh;
      for (auto *filter : filters) filter->mesh = t.delivery->source;
    }
    bool admitted = false;
    try { admitted = server.try_send_idle(t.client, line, t.delivery->frame); }
    catch (const std::exception &) { admitted = false; }
    if (!admitted) {
      if (publish) {
        for (auto *filter : filters) filter->mesh = before;
        LinkHistory(fs::join(t.recovery, "decision")).erase(t.selection.change);
      }
      return finish_transfer("Bridge busy. No restore was sent.");
    }
    t.published = publish;
    if (publish) {
      t.previous = std::move(before);
      t.published_stamp = stamp_of(t.delivery->source.get());
      restored_source = true;
    }
    t.confirmed = false;
    t.waiting = true;
    t.sent_at = now;
    restore_notice = probe ? "Checking the restore in the engine..." : "Waiting for engine confirmation...";
    return true;
  }
  complete_selection();
  t.waiting = false;
  std::string{}.swap(t.delivery->frame);
  t.delivery->decoded.reset();
  if (!t.delivery->policy.allows_sync()) restore_notice = "Restored in engine. Sync paused for review.";
  else if (!t.delivery->policy.allows_geometry(0)) restore_notice = "Restored in engine until the next geometry edit.";
  else {
    restore_notice = "Restored in both editors. Sync resumed.";
    transfer.reset();
  }
  return true;
}

Link::Link() : d_(std::make_unique<Impl>()) {}
Link::~Link() { stop(); }

bool Link::start(int port, std::string *error) {
  stop();
  if (!d_->server.start(port, error)) return false;
  d_->sent.clear();
  d_->materials.clear();
  d_->material_peers.clear();
  d_->material_key.clear();
  d_->negotiated_textures.clear();
  d_->textures.clear(), d_->tex_hash_sent.clear(), d_->next_texture = 1;  // (round 377: a new session's own)
  d_->paint_bursts.clear();
  d_->start_worker();
  return true;
}

void Link::stop() {
  transport_scope({});
  d_->stop_worker();
  d_->surfaces = {};
  d_->server.stop();
  d_->saved = {};
  d_->staged_maps.clear();
  d_->staged_source = nullptr;
  d_->waiting_pairs.clear();
  d_->pending_snapshot = {};
  d_->snapshot_retry = {};
  d_->lanes.clear();
  d_->volume_routes.clear();
  d_->late_volumes.clear();
  d_->sessions.allow_probe_data = {};
  d_->sessions.hybrid_probe = {};
  d_->transfer_lighting = {};
  d_->reserve = {};
  d_->previous_frame = 0;
  d_->active = d_->editing = d_->released = 0;
  d_->senders.clear();
  d_->delay_next_hello_for_test = false;
  d_->references.clear();
  d_->references_allowed = d_->references_changed = false;
  d_->sessions.clear();
  d_->materials.clear();
  d_->material_key.clear();
  d_->skin_caps.clear();
  d_->volume_inputs = {};
  d_->stats.volume_peers = d_->stats.volume_pending = 0;
  d_->bake_caps.clear();
  d_->baked.clear();
  d_->bake_pages.clear();
  d_->bake_clients.clear();
  d_->sent.clear();
}

ll125::Sessions &Link::sessions() { return d_->sessions; }

// A cached hello can survive until the next tick. Require the live transport
// and a bound revision provider without spending an identity revision.
bool Link::recovery_ready(int client, uint64_t generation, const std::string &scene,
                          const std::string &project, const std::string &branch) const {
  if (project != d_->provider.scope().project || branch != d_->provider.scope().branch) return false;
  auto it = d_->paired.find(client);
  if (!d_->sessions.unpaused(client) || it == d_->paired.end() || !d_->recovery_peer(client, it->second) || !d_->provider.current() ||
      !running() || !d_->reserve || generation != d_->session_scene ||
      scene.empty() || scene != d_->session_scope) return false;
  const auto ready = d_->server.ready_clients();
  return std::find(ready.begin(), ready.end(), client) != ready.end();
}

bool Link::restore_linked(int client, const std::string &session, uint64_t generation, uint64_t owner) {
  const auto &scope = d_->provider.scope();
  if (d_->playing || d_->editing || !d_->sent.count(owner) ||
      !recovery_ready(client, generation, scope.scene, scope.project, scope.branch)) return false;
  auto &peer = d_->paired.at(client);
  if (session != peer.binding.session) return false;
  // Do not reopen a receiver tombstone until its full replacement is available.
  if (peer.restore_owner) return false;
  peer.restore_owner = owner;
  return true;
}

void Link::lighting_policy_changed() { d_->lighting_dirty = true; }

bool Link::running() const { return d_->server.running(); }
int Link::port() const { return d_->server.port(); }
int Link::clients() const { return d_->server.client_count(); }
bool Link::take_activity() {
  const bool resumed = d_->history_resumed.exchange(false);
  return d_->server.take_activity() || resumed;
}

/* A hello's "app" (and "bridge" version): {"t":"client","app":"Unity 6000.0","bridge":"1.1"}; read, never acted on. */
std::vector<std::string> Link::client_names() const {
  std::vector<std::string> out;
  for (const std::string &h : d_->server.client_hellos()) {
    JsonParser p{h.data(), h.data() + h.size()};
    const Json j = h.empty() ? Json{} : p.value();
    std::string app = j["t"].str == "client" ? j["app"].str : std::string();
    if (app.size() > 80) app.resize(80);
    const std::string bridge = j["bridge"].str.substr(0, 20);
    out.push_back(app.empty() ? std::string("a client") : bridge.empty() ? app : app + " (bridge " + bridge + ")");
  }
  return out;
}
void Link::set_light_volume_bakes(const std::map<uint64_t, LightVolumeSH> *bakes, uint64_t generation) {
  d_->lv_bakes = bakes;
  d_->lv_generation = generation;
}

const Stats &Link::stats() const {
  d_->sync_stats();
  return d_->stats;
}
net::Server::Stats Link::net_stats() const { return d_->server.stats(); }
void Link::delay_next_hello_for_test() { d_->delay_next_hello_for_test = true; }
void Link::set_interval_for_test(double seconds) { d_->interval = seconds; }

void Link::pause_meshes_for_test(bool paused) {
  std::lock_guard<std::mutex> lk(d_->wm);
  d_->mesh_paused = paused;
  d_->wcv.notify_all();
}

int Link::capture_default_slot(uint64_t owner, uint64_t &stamp) const {
  const auto &object = d_->sent.at(owner);
  if (!object.active || object.kind != "mesh" || object.materials.size() != 1) return 0;
  const int key = object.materials.front();
  const auto &sent = d_->materials.at(key);
  const auto material = sent.ptr.lock();
  if (!material || material != default_material() || material->live_link_token() != sent.identity) return 0;
  // Recompute the same stamp as material_hash without consulting its per-tick cache.
  stamp = hash_reflect([&](Reflector &r) { material->reflect(r); }) ^ std::hash<std::string>()(material->name);
  return stamp == sent.hash ? key : 0;
}

bool Link::capture_meshes_idle() const {
  std::lock_guard<std::mutex> lk(d_->wm);
  return d_->order.empty() && !d_->busy && d_->done.empty() && !d_->pending_surfaces;
}

size_t Link::queued_meshes_for_test() const {
  std::lock_guard<std::mutex> lk(d_->wm);
  return d_->order.size();
}

void Link::note_surface_paint(const std::string &asset, double now_s) {
  if (!asset.empty() && d_->server.client_count() != 0) d_->paint_bursts[asset].until = now_s + kTextureMinGap;
}

void Link::wait_meshes_for_test() {
  {
    std::unique_lock<std::mutex> lk(d_->wm);
    d_->wcv.wait(lk, [&] { return (d_->order.empty() || d_->history_paused) && d_->busy == 0; });
  }
  {
    std::unique_lock<std::mutex> lk(d_->tm);  // (round 377: the textures too)
    d_->tcv.wait(lk, [&] { return d_->tex_order.empty() && d_->tex_busy == 0; });
  }
  std::unique_lock<std::mutex> lk(d_->cm);  // (round 379: and the clips)
  d_->ccv.wait(lk, [&] { return d_->clip_order.empty() && d_->clip_busy == 0; });
}

// Paired receivers use the acknowledged corner stream instead of legacy GLBs.
// Wait for the saved mesh jobs before enqueueing a chart for those surfaces.
void Link::Impl::publish_atlas(Scene &scene, const LightingData *data) {
  auto &due = saved.atlas_due;
  if (due.empty() || saved.retry_due || playing || !profiles_ready) return;
  if (!data || data->entries.empty() || data->pages.empty()) {
    due.clear();
    return;
  }
  {
    std::lock_guard<std::mutex> lock(wm);
    if (busy || !pending.empty() || !done.empty()) return;
  }
  for (const auto &peer : sessions.status()) {
    const int client = peer.client;
    if (!due.count(client) || peer.paused || peer.bake_pending || introductions.count(client)) continue;
    const auto target = paired.find(client);
    if (target == paired.end() || !target->second.accepts(peer.binding)) continue;
    auto lane = lanes.find(client);
    if (lane != lanes.end()) {
      std::lock_guard<std::mutex> lock(lane->second->mutex);
      if (lane->second->queue.size() || !lane->second->retry.empty()) continue;
    }
    due.erase(client);
    auto allows = [&](const char *feature, int version) {
      return sessions.allows(client, peer.binding, feature, version);
    };
    if (!peer.persistent || !peer.transport || !allows("bake127", 1) || !allows("atlas", 1) ||
        !allows("ack", 1) || scene.lighting.padding < 0) continue;
    bool eligible = true;
    for (const auto &item : data->entries) {
      const auto *member = scene.find(item.first);
      const auto id = member ? exported_id(*member) : 0;
      if (!id || (transfer_lighting && (!transfer_lighting(id) || !transfer_lighting(item.first)))) {
        eligible = false;
        break;
      }
    }
    if (!eligible) continue;
    ll125::BakeRequest request;
    const auto rows = link127::report(allows, target->second.png_only);
    request.lightmap = export_session::effective(export_settings, peer.app, {}, rows).lightmap;
    request.ready = request.static_gi = request.current = request.atlas = request.uv2 = true;
    request.shader = request.composition = true;
    request.direction = allows("direction", 1);
    request.mask = allows("mask", 1);
    const auto error = sessions.submit_bake(client, peer.binding, scene, *data, request,
                                            scene.lighting.texels_per_unit, scene.lighting.padding);
    if (!error.empty()) Log::warn("Live Link kept previous lighting. %s", error.c_str());
  }
}

// Legacy peers explicitly opt in to the supplemental GLB. Bindings fence asynchronous mesh completions.
void Link::Impl::lightmaps(Scene &scene, const LightingData *data,
                            const std::function<bool(uint64_t)> &allow) {
  std::vector<int> clients;
  for (int c : server.ready_clients()) {
    auto it = bake_caps.find(c);
    if (it == bake_caps.end()) {
      const std::string h = server.client_hello(c);
      if (h.empty()) continue;
      JsonParser p{h.data(), h.data() + h.size()};
      const Json j = p.value();
      bool accepts = false;
      for (const auto &cap : j["caps"].arr) if (cap.str == "lightmaps") accepts = true;
      it = bake_caps.emplace(c, accepts).first;
    }
    if (it->second) clients.push_back(c);
  }
  std::vector<int> newcomers;
  for (int c : clients)
    if (std::find(bake_clients.begin(), bake_clients.end(), c) == bake_clients.end()) newcomers.push_back(c);
  bake_clients = clients;
  if (clients.empty()) {
    baked.clear();
    bake_pages.clear();
    return;
  }
  // A completed bake can still contain pages whose placements are all stale.
  // Count valid assignments, including unchanged owners sharing the same pixels.
  for (auto &page : bake_pages) page.second.referenced = false;
  auto bind = [&](const std::vector<int> &targets, uint64_t id, const std::string &page, const std::string &binding) {
    JsonWriter w;
    w.obj().key("t").str("lightmapbind").key("id").integer((int64_t)id).key("page").str(page).key("binding").str(binding).end();
    server.send_to(targets, false, w.out);
  };
  for (auto it = baked.begin(); it != baked.end();) {
    if (local_reference(scene, it->first)) {
      it = baked.erase(it);
      continue;
    }
    const auto *member = exported_member(scene, it->first);
    if (allow && (!allow(it->first) || (member && member->id != it->first && !allow(member->id))) &&
        sent.count(it->first)) {
      // Keep existing pages even if the new snapshot omits this owner.
      auto page = bake_pages.find(it->second.page_key);
      if (page != bake_pages.end()) page->second.referenced = true;
      it->second.stamp = {};
      {
        std::lock_guard<std::mutex> lock(wm);
        if (active_bake && active_mesh == it->first) active_mesh = 0;
        const auto key = MeshJob::baked_key(it->first);
        if (pending.erase(key)) {
          order.erase(std::remove(order.begin(), order.end(), key), order.end());
          wcv.notify_all();
        }
      }
      ++it;
    }
    else if (!data || !member || !data->entries.count(member->id)) {
      if (it->second.bound) bind(clients, it->first, "", "");
      it = baked.erase(it);
    }
    else ++it;
  }
  // Bake UVs belong to the evaluated member. The receiver keeps the original Blockout ID.
  if (data) for (const auto &[member_id, entry] : data->entries) {
    GameObject *g = scene.find(member_id);
    const auto id = g ? exported_id(*g) : 0;
    if (!id || exported_member(scene, id) != g) continue;
    if (allow && (!allow(id) || (member_id != id && !allow(member_id)))) continue;
    Baked &state = baked[id];
    auto s = sent.find(id);
    const Mesh *m = g && s != sent.end() && s->second.is_static && !s->second.rig && s->second.kind == "mesh"
        ? g->evaluated_mesh(0) : nullptr;
    const Lightmap *page = (size_t)entry.page < data->pages.size() ? &data->pages[entry.page] : nullptr;
    const bool changed = m && !(state.stamp == stamp_of(m));
    if (changed) {
      state.stamp = stamp_of(m);
      state.mesh_hash = lightmap_mesh_hash(*m);
    }
    if (!m || !page || !m->edit_basis.empty() || !m->face_count() || page->width <= 0 || page->height <= 0 ||
        page->width > 2048 || page->height > 2048 || page->texels.size() != (size_t)page->width * page->height ||
        entry.tri_uv.empty() || entry.tri_uv.size() > (4u << 20) ||
        lightmap_placed_hash(state.mesh_hash, g->world_matrix()) != entry.hash) {
      if (state.bound) bind(clients, id, "", "");
      state.bound = false;
      continue;
    }
    const uint64_t page_key = data->link_page(size_t(entry.page)), uv_key = data->link_uv(member_id);
    BakePage &resident = bake_pages[page_key];
    resident.referenced = true;
    const bool update = changed || !state.bound || state.page_key != page_key || state.uv_key != uv_key;
    const auto &targets = update ? clients : newcomers;
    if (targets.empty()) continue;
    if (!mesh126::valid_baked_uv(*m, m->render_mesh(), entry.tri_uv)) {
      if (state.bound) bind(clients, id, "", "");
      state.bound = false;
      continue;
    }
    const std::string key = std::to_string(page_key);
    auto &holders = resident.holders;
    std::vector<int> missing;
    for (int c : targets)
      if (std::find(holders.begin(), holders.end(), c) == holders.end()) missing.push_back(c);
    if (!missing.empty()) {
      JsonWriter w;
      w.obj().key("t").str("lightmap").key("page").str(key).key("width").integer(page->width).key("height").integer(page->height);
      // Classify by the completed bake, including subtractive and shadowmask overflow, not live inspector settings.
      // Generated emitters use high-bit bake keys but have no remote object (ADR 0205).
      w.key("directLights").arr();
      for (const auto &[light, mode] : data->light_modes)
        if ((mode == 2 || mode == 3) && (!(light >> 63) || scene.find(light))) w.integer((int64_t)light);
      w.end().key("mixedLights").arr();
      for (const auto &[light, mode] : data->light_modes)
        if ((mode == 1 || (mode >= 4 && mode <= 7)) && (!(light >> 63) || scene.find(light))) w.integer((int64_t)light);
      w.end().end();
      static_assert(sizeof(Vec3) == 12, "linear RGB32F");
      server.send_to(missing, false, w.out,
                     std::string((const char *)page->texels.data(), page->texels.size() * sizeof(Vec3)));
      holders.insert(holders.end(), missing.begin(), missing.end());
    }
    MeshJob job;
    job.id = id;
    job.name = g->name;
    job.mesh = std::make_shared<Mesh>(*m);
    job.stamp = state.stamp;
    job.clients = targets;
    job.page = key;
    if (update) state.binding = std::to_string(++binding_serial);
    job.binding = state.binding;
    job.baked_uv = entry.tri_uv;
    bind(targets, id, key, job.binding);
    queue_mesh(std::move(job));
    state.page_key = page_key;
    state.uv_key = uv_key;
    state.bound = true;
  }
  // Forget recipients only after checking the entire snapshot. A later bake
  // with identical pixels must send the page again after its last unbind.
  for (auto it = bake_pages.begin(); it != bake_pages.end();) {
    if (it->second.referenced) {
      ++it;
      continue;
    }
    JsonWriter w;
    w.obj().key("t").str("lightmapdrop").key("page").str(std::to_string(it->first)).end();
    server.send_to(it->second.holders, false, w.out);
    it = bake_pages.erase(it);
  }
}

std::string Link::enable_pairing() {
  if (!running()) return {};
  if (!d_->attempted) {
    if (!d_->provider.open(d_->context)) return {};
    d_->attempted = true;
    d_->reserve = [this](tr126::Key key) { return d_->stamp(key); };
  }
  return d_->provider.current() ? sync126::code(d_->provider.scope()) : std::string{};
}

const artist126::identity::Scope &Link::instance_scope() const {
  return d_->provider.scope();
}

std::vector<std::string> Link::texture_results(const std::string &path, bool data, uint64_t revision) const {
  if (revision != d_->texture_revision) return {"Updating export settings..."};
  if (!d_->profiles_ready) return {"Cannot read export settings."};
  const auto &session = d_->export_settings;
  const auto platform = session.project.get("target_platform");
  const auto asset = export_session::asset_settings(d_->texture_options, path, platform);
  auto lower = asset;
  if (platform.empty()) lower.shared = {};
  else lower.platforms.clear();
  const auto slot = d_->textures.find(artist126::material::map_key(path, data));
  std::vector<std::string> lines;
  for (const auto &peer : d_->sessions.status()) {
    if (!d_->sessions.allows(peer.client, peer.binding, "texture126", 1)) continue;
    const auto pair = d_->paired.find(peer.client);
    const auto rows = link127::report([&](const char *feature, int version) {
      return d_->sessions.allows(peer.client, peer.binding, feature, version);
    }, pair != d_->paired.end() && pair->second.png_only);
    lines.push_back(peer.binding.peer + " / " + export_presets::propose(peer.app, platform, rows).summary);
    const auto role = slot != d_->textures.end() ? slot->second.role : data ? im::Role::Packed : im::Role::Color;
    const auto inherited = export_session::effective(session, peer.app, lower, rows, role).texture;
    const auto requested = export_session::effective(session, peer.app, asset, rows, role).texture;
    Lane126::Evidence evidence;
    auto lane = d_->lanes.find(peer.client);
    if (slot != d_->textures.end() && lane != d_->lanes.end() && lane->second &&
        ll125::matches(lane->second->binding, peer.binding)) {
      std::lock_guard<std::mutex> lock(lane->second->mutex);
      const auto &results = lane->second->results;
      const auto found = results.find({uint64_t(slot->second.key), tr126::Stream::Map});
      if (found != results.end()) evidence = found->second;
    }
    // Source and permission checks may call back into the editor. Release the lane first.
    if (!evidence.current || !evidence.current()) evidence = {};
    const auto &delivery = evidence.delivery;
    if (delivery.actual.transfer_bytes)
      lines.push_back(delivery.queued ? "Queued for transport. Application unconfirmed." : "Encoded. Delivery unconfirmed.");
    auto details = export_results::describe(inherited, requested, delivery.actual);
    lines.insert(lines.end(), details.begin(), details.end());
  }
  if (lines.empty()) lines.push_back("Connect a compatible texture receiver for export results.");
  return lines;
}

bool Link::references_busy() const { return d_->references.busy(); }

bool Link::has_pending_work() const {
  auto &d = *d_;
  if (!d.server.running() || d.history_paused) return false;
  if (d.attempted && d.server.has_new_clients()) return true;
  if (d.senders.empty() || !d.server.client_count()) return false;
  const auto peers = d.sessions.status();
  // A legacy sender has no session row, so a paused peer cannot silence it.
  if (d.senders.size() == peers.size() &&
      std::all_of(peers.begin(), peers.end(), [](const auto &peer) { return peer.paused; })) return false;
  // Workers can hand off their last job to a lane between checks. Inspect
  // the worker queues first, then the lanes, without nesting their locks.
  {
    std::lock_guard<std::mutex> lock(d.wm);
    if (d.busy || !d.done.empty() || (!d.mesh_paused && !d.order.empty())) return true;
    for (const auto &[key, job] : d.held_levels) {
      const auto base = d.bases.find(job.base_owner());
      if (base == d.bases.end() || base->second.ticket->accepted || base->second.ticket->cancelled) return true;
    }
  }
  {
    std::lock_guard<std::mutex> lock(d.tm);
    if (d.tex_busy || !d.tex_order.empty()) return true;
  }
  for (const auto &peer : peers) {
    if (peer.paused) continue;
    const auto lane = d.lanes.find(peer.client);
    if (lane == d.lanes.end()) continue;
    std::lock_guard<std::mutex> lock(lane->second->mutex);
    if (lane->second->queue.size() || !lane->second->retry.empty()) return true;
  }
  return (d.saved.enabled && (d.saved.settle > 0 || d.saved.retry_due)) || d.surfaces_due();
}

bool Link::receiving_references() const { return d_->reference_channel; }

void Link::allow_references(bool enabled) {
  d_->references_allowed = enabled;
  if (!enabled && !d_->saved.enabled) d_->references.clear();
}

bool Link::draw_references(ui::Context &u, ui::Layout &layout, Scene &scene, bool &saved) {
  saved = false;
  if (!d_->references_allowed || d_->context.file != scene.path || d_->editing) return false;
  const bool result = d_->references.draw(u, layout, scene, d_->context.storage, d_->context.root,
                             d_->provider.scope(), [&] { return d_->provider.current(); }, &saved);
  if (saved) refresh_reference_filters();
  return result;
}

bool Link::take_reference_change() {
  const bool changed = d_->references_changed;
  d_->references_changed = false;
  return changed;
}

bool Link::reference_command(Scene &scene, const std::vector<std::string> &args, bool &changed) {
  if (!d_->references_allowed || d_->context.file != scene.path || !d_->provider.current()) return false;
  const bool result = d_->references.command(scene, d_->context.storage, d_->context.root, d_->provider.scope(), args, changed);
  if (result && args.size()==5 && args[2]=="filter") refresh_reference_filters();
  return result;
}

void Link::refresh_reference_filters() {
  if (!d_->saved.enabled) return;
  d_->saved.policies.clear();
  d_->references.clear();
  std::random_device entropy;
  d_->saved.epoch.clear();
  for (int i=0;i<4;++i) d_->saved.epoch+=std::to_string(entropy());
}

void Link::catalog_context(uint64_t change, const std::string &days) {
  auto n = artist126::recoverywire::number(days);
  int value = days == "0" ? 0 : n && n <= INT_MAX ? int(n) : -1;
  if (d_->change == change && d_->days == value) return;
  d_->change = change;
  d_->days = value;
  for (auto &[client, peer] : d_->paired) peer.inventory_due = true;
}

Link::Request Link::catalog(int client, const std::string &session, uint64_t change) const {
  auto it = d_->catalogs.find(client);
  if (it == d_->catalogs.end() || d_->change != change || d_->playing || d_->editing ||
      d_->paired.at(client).inventory_due) return {};
  const auto &r = it->second;
  const auto &s = r.manifest.inventory;
  if (!s.complete || r.manifest.binding.session != session) return {};
  const bool reverse = r.reverse_allowed(d_->destination == "two_way");
  return {s.epoch, reverse ? r.owner : 0, reverse ? r.event : 0, s.destination};
}

bool Link::resolve(int client, const std::string &session, uint64_t generation, uint64_t change,
                   const Request &request, bool remove) {
  auto current = catalog(client, session, change);
  const auto &s = d_->provider.scope();
  if (!current.owner || d_->server.client_stats(client).inbound_bytes || request.owner != current.owner || request.event != current.event ||
      request.epoch != current.epoch || request.destination != current.destination ||
      !recovery_ready(client, generation, s.scene, s.project, s.branch)) return false;
  if (remove && !record_roots(generation, {request.owner}, false)) return false;
  d_->catalogs.at(client).clear();
  return true;
}

std::string Link::root_scope(const std::string &project, const std::string &path,
                             const std::string &scene, uint64_t generation) const {
  return d_->attempted ? d_->provider.history_scope(project, path, scene, generation) : std::string{};
}

bool Link::record_roots(uint64_t generation, const std::vector<uint64_t> &ids, bool restore) {
  if (!d_->attempted || generation != d_->context.generation || ids.empty()) return false;
  if (!d_->provider.record(ids, restore)) {
    Log::warn("Live Link stopped. Could not persist a paired root operation.");
    stop();
    return false;
  }
  d_->dirty_roots.insert(ids.begin(), ids.end());
  d_->membership_changed = true;
  return true;
}

void Link::destination_policy(const std::string &policy) {
  // Receivers pin the policy at sync126. Never mix a new deletion mode into
  // the old session, particularly on a switch back to Protected Sync.
  if (!d_->paired.empty() && sync126::mode(d_->destination) != sync126::mode(policy)) stop();
  d_->destination = policy;
}

void Link::history_engine_cache(const std::string &directory) {
  if (directory == d_->engine_history_root) return;
  d_->engine_history_root = directory;
  if (d_->history) d_->history->engine_cache(directory);
}

void Link::revision_context(const std::string &storage, const std::string &project, const std::string &file,
                            const std::string &scene, uint64_t generation) {
  rw126::Context next{storage, project, file, scene, generation};
  if (d_->context == next) return;
  if (!d_->paired.empty()) {
    // Never allow an already paired socket to inherit another workspace's legacy stream.
    stop();
    Log::warn("Live Link stopped. Pair again after switching the saved scene.");
  }
  transport_scope({});
  d_->context = std::move(next);
  if (!hub::mesh_review && !file.empty() && !project.empty()) {
    const auto cache = history_session::cache(fs::parent(storage), project);
    const auto recovery = history_session::recovery_cache(cache, file);
    LinkHistory pending(recovery);
    std::vector<LinkHistoryEntry> rows;
    if (pending.list(rows) && rows.size() == 1) {
      hub::mesh_review = hub::MeshReview{project, file, cache, rows.front(), RestoreChoice::Both, net::sha256_file(file)};
      if (history_session::decision(recovery, rows.front(), false))
        d_->restore_notice = "Previous restore unconfirmed. Check the current source before retrying.";
    }
  }
  d_->history = std::make_shared<history_session::Session>(fs::parent(storage), project,
                                                           d_->engine_history_root);
}

std::optional<Link::TexturePrompt> Link::texture_prompt() const {
  std::lock_guard<std::mutex> lock(d_->tm);
  if (d_->reviews.empty() || d_->reviews.front().approved) return {};
  return d_->reviews.front().prompt;
}

bool Link::texture_answer(uint64_t id, bool accept) {
  std::lock_guard<std::mutex> lock(d_->tm);
  if (d_->reviews.empty() || d_->reviews.front().approved || d_->reviews.front().prompt.id != id) return false;
  if (accept) d_->reviews.front().approved = true;
  else d_->reviews.pop_front();
  return true;
}

std::optional<BackupResult> Link::history_prompt() const {
  return d_->history ? d_->history->prompt() : std::nullopt;
}

void Link::history_answer(const BackupResult &shown, BackupChoice choice) {
  if (d_->history) d_->history->answer(shown, choice);
}

void Link::transport_scope(Reserve reserve) {
  {
    std::lock_guard<std::mutex> lock(d_->tm);
    d_->tex_cancelled = true;
    d_->reviews.clear();
  }
  d_->transfer.reset();
  d_->restore_notice.clear();
  d_->context = {};
  d_->history.reset();
  {
    std::lock_guard<std::mutex> lock(d_->wm);
    d_->history_retry.clear();
    for (auto &entry : d_->bases) entry.second.ticket->cancelled = true;
    d_->bases.clear();
    d_->held_levels.clear();
    d_->limits = {};
    d_->history_placements.clear();
    d_->history_paused = false;
    d_->history_resumed = false;
  }
  d_->provider = {};
  d_->catalogs.clear();
  d_->dirty_roots.clear();
  d_->references.clear();
  d_->paired.clear();
  d_->instances.clear();
  {
    std::lock_guard<std::mutex> guard(d_->surface_mutex);
    d_->managed_clients.clear();
  }
  d_->introductions.clear();
  d_->membership_changed = false;
  d_->previous_members.clear();
  d_->uv_decals.clear();
  d_->attempted = d_->geometry = d_->maps = false;
  d_->outstanding.clear();
  d_->aliases.clear();
  d_->lanes.clear();
  d_->reserve = std::move(reserve);
}

const export_session::Session *Link::texture_settings_for_test(uint64_t &revision) const {
  revision = d_->texture_revision;
  return d_->profiles_ready ? &d_->export_settings : nullptr;
}

bool Link::texture_settings(const artist126::settings::Store &settings, uint64_t revision, bool readable,
                            std::string_view raw_project) {
  if (revision == d_->texture_revision && readable == d_->texture_readable) return d_->profiles_ready;
  d_->profiles_ready = readable && export_session::load(d_->export_settings, raw_project);
  if (readable && !d_->profiles_ready) Log::warn("Live Link texture held. Check project and export profiles.");
  d_->texture_options = settings;
  d_->texture_readable = readable;
  d_->texture_revision = revision;
  for (auto &entry : d_->textures) entry.second.recheck = true;
  std::lock_guard<std::mutex> lock(d_->tm);
  d_->tex_hash_sent.clear();
  d_->tex_cancelled = true;
  d_->reviews.clear();
  // Negative keys carry independent material bake futures.
  auto &order = d_->tex_order;
  order.erase(std::remove_if(order.begin(), order.end(), [&](int key) {
    if (key < 0) return false;
    d_->tex_pending.erase(key);
    return true;
  }), order.end());
  return d_->profiles_ready;
}

void Link::transport_edit(uint64_t active, bool dragging, tr126::Profile profile,
                          tr126::MeshMode mode, tr126::Budget custom) {
  d_->active = active;
  const uint64_t editing = dragging ? active : 0;
  if (editing != d_->editing) d_->released = d_->editing;
  d_->editing = editing;
  d_->mode = mode;
  const auto &old = d_->custom;
  if (profile != d_->profile || old.preview_interval_ms != custom.preview_interval_ms ||
      old.queue_bytes != custom.queue_bytes || old.preview_bytes != custom.preview_bytes ||
      old.geometry_faces != custom.geometry_faces || old.texture_edge != custom.texture_edge) {
    d_->adaptive.configure(profile, custom);
    for (auto &entry : d_->lanes) entry.second->configure = true;
    d_->profile = profile;
    d_->custom = custom;
    Log::info("Live Link transfer profile changed");
  }
}

void Link::immediate_transport_for_test() { d_->test_transport = true; }

void Link::saved_lighting(std::unique_ptr<LightingData> lighting, std::map<uint64_t,LightVolumeSH> volumes,
                          uint64_t generation) {
  auto &v=d_->saved;
  v.capture=false;
  v.lighting=std::move(lighting);
  v.volumes=std::move(volumes);
  v.volume_revision=generation;
}

void Link::include_autosaves(bool enabled) { d_->saved.automatic = enabled; }

bool Link::saved_view(const Scene &view) const { return d_->saved.scene.get()==&view; }

void Link::stage_maps(Scene &scene) {
  d_->staged_source = &scene;
  auto &maps = d_->staged_maps;
  maps.clear();
  scene.for_each([&](GameObject &g) {
    auto *renderer = g.mesh_renderer();
    if (!renderer) return;
    for (auto &material : renderer->materials) {
      if (!material) continue;
      RefCollector slots;
      material->reflect(slots);
      for (const auto &slot : slots.refs) {
        const auto &ref = slot.first;
        auto entry = maps.emplace(std::make_pair(ref.path,ref.non_color),nullptr);
        if (!entry.second) continue;
        auto tex = resolve_texture_ref(ref);
        // Paint updates can mutate a procedural texture in place.
        if (tex && texture_ref_is_procedural(ref)) tex = std::make_shared<Texture>(*tex);
        entry.first->second = std::move(tex);
      }
    }
  });
}

void Link::saved_revision(std::unique_ptr<Scene> scene, uint64_t identity) {
  auto &v = d_->saved;
  if (!scene || scene->path.empty()) return;
  if (v.identity != identity || scene->path != v.path) {
    v = {};
    v.identity = identity;
    v.path = scene->path;
  }
  if (d_->staged_source != scene.get()) stage_maps(*scene);
  v.images = std::move(d_->staged_maps);
  d_->staged_source = nullptr;
  v.scene = std::move(scene);
  v.pending = v.capture = true;
}

bool Link::use_saved_scene(const std::string &root, const Scene &live, uint64_t identity, bool clean) {
  auto &v = d_->saved;
  if (d_->test_transport) return true;
  if (v.enabled && v.identity==identity && v.path==live.path && v.root==root) return bool(v.scene);
  if (v.identity!=identity || v.path!=live.path || (v.enabled && v.root!=root)) v = {};
  v.enabled=true;
  v.identity=identity;
  v.root=root;
  v.path=live.path;
  v.automatic=saved_link::include_auto(root);
  std::random_device entropy;
  for (int i=0;i<4;++i) v.epoch += std::to_string(entropy());
  if (v.scene) return true;
  const auto path = saved_link::eligible(root,live.path);
  if (path.empty()) return false;
  std::string error;
  auto initial = std::make_unique<Scene>();
  if (clean && path==live.path) initial=live.clone();
  else if (!load_scene(path,*initial,error)) {
    Log::warn("Live Link is waiting for a readable scene save. %s",error.c_str());
    return false;
  }
  initial->path=live.path;
  saved_revision(std::move(initial),identity);
  v.capture = clean && path == live.path;
  return true;
}

void Link::tick(Scene &live,  bool playing, double now_s, const LightingData *lighting,
                uint64_t scene_identity, const std::string &scene_token, mesh126::Event mesh_event,
                const std::function<bool(uint64_t)> &allow_atlas) {
  if (!d_->server.running() || d_->history_paused) return;
  auto &v = d_->saved;
  if (v.enabled && (!v.scene || v.identity != scene_identity || v.path != live.path)) return;
  Scene &scene = v.enabled ? *v.scene : live;
  if (v.enabled) {
    if (v.capture) {
      v.lighting = lighting ? std::make_unique<LightingData>(*lighting) : nullptr;
      if (d_->lv_bakes && d_->lv_bakes != &v.volumes) v.volumes = *d_->lv_bakes;
      v.volume_revision = d_->lv_generation;
      v.capture = false;
    }
    d_->lv_bakes = &v.volumes;
    d_->lv_generation = v.volume_revision;
    lighting = v.lighting.get();
    mesh_event = v.pending ? mesh126::Event::Release : mesh126::Event::Edit;
  }
  d_->transfer_lighting = allow_atlas;
  d_->sessions.allow_probe_data = allow_atlas;
  if (d_->transfer && d_->pump_restore(live, playing, now_s)) return;
  // A paired bridge can connect before its hello reaches the reader. Keep it
  // out of the legacy snapshot until then, with a deadline for silent clients.
  auto fresh = d_->server.take_new_clients(d_->attempted ? 200 : 0);
  // Silent legacy sockets have no hello to use as a liveness check.
  d_->pending_snapshot.resume(fresh, [&](int id) { return d_->server.client_stats(id).accepted != 0; });
  for (int id : d_->waiting_pairs)
    if (!d_->server.client_hello(id).empty()) fresh.push_back(id);
  d_->waiting_pairs.clear();
  const auto ready = d_->server.ready_clients();
  for (auto it = d_->senders.begin(); it != d_->senders.end();) {
    if (std::find(ready.begin(), ready.end(), it->first) == ready.end()) {
      d_->lanes.erase(it->first);
      {
        std::lock_guard<std::mutex> lock(d_->tm);
        d_->negotiated_textures.erase(it->first);
        auto &pending = d_->reviews;
        pending.erase(std::remove_if(pending.begin(), pending.end(), [&](const TextureReview &review) {
          return review.retry.peers.front().client == it->first;
        }), pending.end());
      }
      for (auto &entry : d_->textures) {
        auto &ids = entry.second.missing.ids;
        ids.erase(std::remove(ids.begin(), ids.end(), it->first), ids.end());
      }
      d_->volume_routes.erase(it->first);
      d_->catalogs.erase(it->first);
      d_->references.forget(it->first);
      v.policies.erase(it->first);
      v.atlas_due.erase(it->first);
      d_->paired.erase(it->first);
      d_->introductions.erase(it->first);
      {
        std::lock_guard<std::mutex> guard(d_->surface_mutex);
        d_->managed_clients.erase(it->first);
        d_->surfaces.forget(it->first);
      }
      d_->sessions.forget(it->first);
      d_->skin_caps.erase(it->first);
      d_->bake_caps.erase(it->first);
      d_->forget_bake_recipient(it->first);
      it = d_->senders.erase(it);
    }
    else ++it;
  }
  d_->stats.volume_peers = d_->stats.volume_pending = 0;
  d_->reference_channel = false;
  const bool any = !ready.empty();
  if (!any && fresh.empty()) {
    d_->snapshot_retry = {};
    return;
  }
  const uint64_t identity = scene_identity ? scene_identity : scene.serial;
  const std::string scope = scene_token.empty() ? "live_" + std::to_string(identity) : scene_token;
  if (!d_->paired.empty() && (identity != d_->context.generation || scope != d_->context.scene ||
      (((!v.enabled || now_s >= v.identity_check || v.pending) || !fresh.empty()) && !d_->provider.current()))) {
    stop();
    Log::warn("Live Link stopped. Project identity, branch or revision storage changed.");
    return;
  }
  if (v.enabled && now_s >= v.identity_check) v.identity_check = now_s + 2;
  if (d_->session_scene != identity || d_->session_scope != scope) {
    d_->sessions.clear();
    d_->lanes.clear();
    d_->session_scene = identity;
    d_->session_scope = scope;
  }
  std::vector<std::pair<int, std::string>> announcements;
  using Admission = sync126::Admission;
  auto negotiate = [&](int client, bool defer = false) {
    if (d_->sessions.binding(client)) return Admission::Legacy;
    if (defer && d_->delay_next_hello_for_test) {
      d_->delay_next_hello_for_test = false;
      return Admission::Legacy;
    }
    const auto hello = d_->server.client_hello(client);
    if (hello.empty()) return Admission::Legacy;
    const auto line = d_->sessions.observe(client, hello, scope);
    const auto *binding = d_->sessions.binding(client);
    auto peer = binding && d_->attempted && identity == d_->context.generation && d_->provider.current()
        ? sync126::pair(d_->provider.scope(), *binding, hello) : std::nullopt;
    const auto admission = sync126::admit(hello, peer.has_value(), !defer, d_->editing != 0);
    if (admission == Admission::Refuse || admission == Admission::Stop || admission == Admission::Wait) {
      d_->sessions.forget(client);
      return admission;
    }
    if (!line.empty()) {
      d_->lanes.erase(client);
      if (peer) {
        if (d_->sessions.allows(client, *binding, "geometry126", 1) &&
            d_->sessions.allows(client, *binding, "managed127", 1)) {
          std::lock_guard<std::mutex> guard(d_->surface_mutex);
          d_->managed_clients.insert(client);
        }
        peer->replay_due = playing;
        d_->paired[client] = std::move(*peer);
        d_->introductions[client] = line;
      } else {
        d_->paired.erase(client);
        d_->sessions.legacy_project(client);
      }
      for (const auto &peer : d_->sessions.status())
        if (peer.client == client && d_->sessions.allows(client, peer.binding, "texture126", 1)) {
          std::lock_guard<std::mutex> lock(d_->tm);
          d_->negotiated_textures.insert(client);
        }
      if (std::find(ready.begin(), ready.end(), client) != ready.end())
        for (auto &entry : d_->textures) entry.second.recheck = true;
      d_->server.reset_lines(client);
      d_->pending_surfaces = true;
      d_->lighting_dirty = true;
      if (peer) return admission;
      if (defer) announcements.emplace_back(client, line);
      else d_->server.send_to(client, line);
    }
    return admission;
  };
  // Keep native requests bound to the original receipt through snapshot retries.
  // Only a local Restore Selected action can set restore_owner ahead of preflight.
  auto native_restore = [&](int client) -> uint64_t {
    auto it = d_->catalogs.find(client);
    if (it == d_->catalogs.end() || !it->second.restore || playing || d_->editing) return 0;
    const auto &remote = it->second;
    auto &peer = d_->paired.at(client);
    const auto *object = exported_member(scene, remote.owner);
    if (!remote.pending_restore(peer, d_->server.client_stats(client).inbound_bytes != 0) ||
        !object || reference_exclusion::excluded(*object) || !d_->sent.count(remote.owner) ||
        !recovery_ready(client, identity, scope, peer.scope.project, peer.scope.branch)) return 0;
    return remote.owner;
  };
  std::vector<int> late;
  for (int client : ready) {
    if (negotiate(client) == Admission::Stop) {
      stop();
      Log::warn("Live Link stopped. A late pairing request did not match the local project.");
      return;
    }
    auto peer = d_->paired.find(client);
    if (peer == d_->paired.end()) continue;
    if (playing || !d_->sessions.unpaused(client)) {
      peer->second.inventory_due = peer->second.replay_due = true;
      peer->second.restore_owner = 0;
    }
    auto &restore = peer->second.restore_owner;
    if (restore) {
      const auto *object = exported_member(scene, restore);
      if (playing || !object || reference_exclusion::excluded(*object)) restore = 0;
    }
    if (d_->introductions.count(client) || restore || native_restore(client)) late.push_back(client);
  }
  // Preflight before either sync, comparison, root controls, or publication of
  // the inventory. No scene edits can intervene on this editor-thread tick.
  std::vector<GameObject *> owners;
  if (!fresh.empty() || !late.empty()) {
    if ((!late.empty() && d_->editing) || d_->snapshot_retry.waiting(now_s)) {
      d_->pending_snapshot.remember(fresh);
      return;
    }
    sync126::Snapshot snapshot, physical;
    owners.reserve(scene.object_count());
    size_t projected = 0;
    scene.for_each_ordered([&](GameObject &g, int) {
      if (!snapshot.error.empty()) return;
      // Check every physical ID, including local references and hidden partners.
      if (!physical.accept(g.id, true, nullptr, false, std::nullopt, nullptr, g.world_matrix())) {
        snapshot.error = physical.error;
        return;
      }
      const auto id = exported_id(g);
      if (!id) return;
      ++projected;
      const auto *renderer = g.mesh_renderer();
      const auto *filter = g.mesh_filter();
      const Mesh *m = filter && filter->mesh ? g.evaluated_mesh(0) : nullptr;
      // A zero-face mesh becomes an empty owner only after its offsets and channels validate.
      const auto rig = m && m->face_offsets.size() > 1 ? rig_of(g) : Rig{};
      if (snapshot.accept(id, artist126::material::transferable(renderer), m,
                          g.get<Blockout>() || g.get<BlockoutBaked>(),
                          renderer ? std::optional<size_t>(renderer->materials.size()) : std::nullopt,
                          rig.base, g.world_matrix())) owners.push_back(&g);
    });
    if (!physical.complete(scene.object_count()) && snapshot.error.empty()) snapshot.error = physical.error;
    if (!snapshot.complete(projected)) {
      if (d_->snapshot_retry.error != snapshot.error)
        Log::warn("Live Link snapshot deferred. %s. Repair the scene to retry.", snapshot.error.c_str());
      d_->snapshot_retry = {snapshot.error, now_s};
      d_->pending_snapshot.remember(fresh);
      return;
    }
  }
  d_->snapshot_retry = {};
  late.erase(std::remove_if(late.begin(), late.end(), [&](int client) {
    auto &peer = d_->paired.at(client);
    if (peer.restore_owner || d_->introductions.count(client)) return false;
    peer.restore_owner = native_restore(client);
    return !peer.restore_owner;
  }), late.end());
  for (int client : late) {
    auto &peer = d_->paired.at(client);
    const auto owner = peer.restore_owner;
    if (!owner) continue;
    const auto revision = d_->provider.reserve({peer.scope, std::to_string(owner), "root", {}});
    const auto line = revision ? peer.root(d_->destination, *revision, owner, true, true) : std::string{};
    if (line.empty()) {
      stop();
      Log::warn("Live Link stopped. Cannot reserve a restore revision.");
      return;
    }
    d_->server.send_to(client, line);
  }
  d_->volume_scene_key.reset();
  d_->late_volumes.clear();
  for (int client : fresh)
    d_->volume_routes[client] = {artist126::probes::volume_route(d_->server.client_hello(client)), {}};
  for (int client : ready) {
    auto &peer = d_->volume_routes.at(client);
    if (peer.route == Impl::VolumeRoute::PendingHello)
      peer.route = artist126::probes::volume_route(d_->server.client_hello(client));
    if (peer.route != Impl::VolumeRoute::Verified) continue;
    // Fresh sync defers announcements. Replay once on the first ready tick and on each rebind.
    const auto *binding = d_->sessions.binding(client);
    if (!binding || binding->scene != scope ||
        !d_->sessions.allows(client, *binding, "lighting126", 1) ||
        !d_->sessions.allows(client, *binding, "volumes126", 1)) {
      peer.session.clear();
    } else if (peer.session != binding->session) {
      peer.session = binding->session;
      d_->late_volumes.push_back(client);
    }
  }
  d_->source = &scene;
  d_->indexed = false;
  d_->negotiate_revisions(ready);
  // Late replay must see the current Play state, including the transition tick.
  const bool changed_play = playing != d_->playing;
  d_->playing = !v.enabled && playing;
  if (!late.empty()) {
    d_->sync(scene, late, owners);
    for (auto &entry : d_->textures) {
      entry.second.missing.remember(late);
      entry.second.recheck = true;
    }
    d_->indexed = false;
  }
  if (d_->sessions.resume_descriptors()) d_->pending_surfaces = d_->lighting_dirty = true;
  d_->collect_lighting = d_->sessions.wants_lighting();
  d_->lighting_owners.clear();
  if (!v.enabled && any && changed_play) {
    JsonWriter w;
    w.obj().key("t").str("play").key("playing").boolean(playing).end();
    d_->send({}, true, w);
  }
  if (any) d_->finished_meshes(scene);
  size_t headroom = SIZE_MAX;
  double frame_ms = 0;
  if (d_->previous_frame > 0 && now_s >= d_->previous_frame && !d_->lanes.empty()) {
    static const uint64_t installed = sys::physical_memory_bytes();
    const uint64_t used = sys::working_set_bytes();
    headroom = installed ? installed - std::min(installed, used) : SIZE_MAX;
    frame_ms = (now_s - d_->previous_frame) * 1000;
    // Pacing changes are internal, not scene activity or artist-facing diagnostics.
    d_->adaptive.update({frame_ms, 0, headroom});
  }
  d_->previous_frame = now_s;
  // Editor identity survives undo. Direct Link callers can use the Scene instance serial.
  bool scene_changed = false;
  for (auto &entry : d_->senders)
    scene_changed |= entry.second.volumes.scene(scene_identity ? scene_identity : scene.serial);
  d_->mesh_event = mesh_event;
  const bool compare = any && (!late.empty() || !d_->late_volumes.empty() || (d_->lighting_dirty && d_->collect_lighting) ||
      d_->released || mesh_event != mesh126::Event::Edit || scene_changed || !fresh.empty() ||
      (v.enabled ? v.pending || v.retry_due || (v.settle > 0 && now_s >= v.settle) : now_s - d_->last_compare >= d_->interval));
  auto changes = [&] {
    const auto &s = d_->stats;
    return s.lights + s.worlds + s.transforms + s.objects + s.deletes;
  };
  const auto before = changes();
  if ((!v.enabled || v.pending || !fresh.empty()) && !playing && (!d_->dirty_roots.empty() || std::any_of(d_->paired.begin(), d_->paired.end(),
      [&](const auto &entry) { return entry.second.replay_due && d_->sessions.unpaused(entry.first); }))) {
    if (!d_->provider.current()) {
      stop();
      return;
    }
    for (const auto &[client, peer] : d_->paired)
      if (!d_->introductions.count(client) && (peer.replay_due || !d_->dirty_roots.empty()))
        d_->replay(scene, client, peer.replay_due);
    d_->dirty_roots.clear();
  }
  if (compare) {
    v.retry_due = false;
    d_->compare(scene, now_s);
    if (v.enabled && v.settle <= now_s) v.settle=0;
    d_->released = 0;
  }
  if (!fresh.empty()) {
    // Respect an offered material policy during sync, preserving the legacy handshake order.
    // A silent client still receives legacy data and a late hello is observed next tick.
    fresh.erase(std::remove_if(fresh.begin(), fresh.end(), [&](int client) {
      const auto decision = negotiate(client, true);
      if (decision != Admission::Refuse && decision != Admission::Wait) return false;
      d_->volume_routes.erase(client);
      if (decision == Admission::Wait) d_->waiting_pairs.push_back(client);
      else Log::warn("Live Link project pairing refused. Verify the local pairing code and reconnect.");
      return true;
    }), fresh.end());
  }
  if (!fresh.empty()) {
    d_->collect_lighting = true;
    auto recipients = ready;
    recipients.insert(recipients.end(), fresh.begin(), fresh.end());
    d_->negotiate_revisions(recipients);
    // On a first connection there may be no ready client for compare().
    // Seed the saved inventory now so the settling pass stays silent.
    if (!d_->paired.empty() && ready.empty()) {
      d_->previous_members.clear();
      d_->uv_decals.clear();
      scene.for_each_ordered([&](GameObject &g, int) {
        const auto id = exported_id(g);
        if (!id) return;
        d_->previous_members.push_back(id);
        collect_uv_decals(scene, g, d_->uv_decals);
      });
    }
    d_->sync(scene, fresh, owners);
    d_->indexed = false;  // Sync may have introduced additional texture keys.
    for (const auto &[client, line] : announcements)
      if (d_->sessions.binding(client)) d_->server.send_to(client, line);
    // Wait for the session offer before deciding who may receive a legacy PNG.
    for (auto &[name, ts] : d_->textures) {
      if (!ts.live) continue;
      if (ready.empty()) {
        ts.stamp = texture_stamp(d_->published_map(ts.ref).get());
        ts.generation = d_->maps ? texture_generation126() : decltype(ts.generation){};
      }
      d_->queue_texture(ts, fresh, false, d_->last_compare, ready.empty());
    }
    for (int client : fresh) d_->senders.at(client).volumes.scene(scene_identity ? scene_identity : scene.serial);
  }
  for (const auto &entry : d_->senders) {
    d_->stats.volume_peers += entry.second.volumes.offered();
    d_->stats.volume_pending += entry.second.pending;
  }
  if (compare || !fresh.empty()) {
    d_->lightmaps(scene, lighting, allow_atlas);
    if (d_->collect_lighting && (d_->lighting_dirty || before != changes() || d_->lighting_epoch != edit_epoch::now())) {
      d_->lighting_epoch = edit_epoch::now();
      d_->lighting_dirty = false;
      d_->sessions.lighting(d_->server, scene, d_->lighting_owners);
    }
    d_->lighting_owners.clear();
  }
  // A worker or lane can finish after the saved scene comparison. Retry only
  // the affected descriptors without publishing another scene snapshot.
  if (compare || !fresh.empty() || (any && d_->surfaces_due())) d_->send_surfaces();
  if (v.enabled && (compare || !fresh.empty())) {
    for (const auto &entry : d_->paired)
      if (v.pending || std::find(fresh.begin(), fresh.end(), entry.first) != fresh.end() ||
          std::find(late.begin(), late.end(), entry.first) != late.end())
        v.atlas_due.insert(entry.first);
    if (v.pending) v.settle = now_s + 0.65;
    v.pending = false;
  }
  if (!d_->paired.empty()) d_->inventory(scene);
  d_->sessions.catalog_line = [&](int client, const std::string &line) {
    if (d_->references.receive(client, line)) return true;
    auto it = d_->catalogs.find(client);
    if (it == d_->catalogs.end() || line.find("catalog126") == line.npos ||
        artist126::recoverywire::fields(line)["t"] != "catalog126") return false;
    auto &remote = it->second;
    auto &peer = d_->paired.at(client);
    // Revocation remains valid during a drag, even if the edit is later cancelled.
    if (!playing && !peer.inventory_due && d_->sessions.unpaused(client) && d_->recovery_peer(client, peer))
      remote.receive(line, peer, d_->destination == "two_way", d_->editing != 0);
    return true;
  };
  d_->sessions.update(d_->server, scene, lighting, playing, compare || !fresh.empty());
  d_->sessions.catalog_line = {};
  for (const auto &[client, peer] : d_->paired) {
    const auto *active = d_->sessions.binding(client);
    if (v.enabled && (!d_->references_allowed || playing || d_->editing)) continue;
    if (!d_->references_allowed || playing || d_->editing || d_->introductions.count(client) ||
        !active || !peer.accepts(*active) || !d_->sessions.unpaused(client) ||
        !d_->sessions.allows(client, *active, "geometry126", 1) ||
        !d_->sessions.allows(client, *active, "references127", 1)) {
      d_->references.forget(client);
      continue;
    }
    if (v.enabled) {
      auto policy = v.policies.find(client);
      if (policy==v.policies.end() || policy->second!=v.automatic) {
        if (!d_->sessions.allows(client,*active,"save1549",1)) {
          if (policy==v.policies.end()) Log::warn("Update this Live Link bridge for saved engine references.");
          v.policies[client]=v.automatic;
          continue;
        }
        JsonWriter config;
        config.obj().key("t").str("save1549").key("autosaves").boolean(v.automatic).key("epoch").str(v.epoch).end();
        d_->server.send_to(client,config.out);
        v.policies[client]=v.automatic;
      }
      if (!d_->sessions.allows(client,*active,"save1549",1)) continue;
    }
    d_->reference_channel = true;
    auto request = d_->references.poll(live, d_->context.storage, d_->context.root, client, peer,
        d_->sessions.app(client), now_s,
        [&] { return d_->provider.reserve({peer.scope, "references", "root", {}}); },
        [&] { return d_->provider.current(); }, d_->references_changed, v.enabled);
    if (!request.empty()) d_->server.send_to(client, request);
  }
  d_->indexed = false;  // The session may have applied a material edit.
  d_->resume_copy();
  d_->pump_transport(frame_ms, headroom);
  if (v.enabled) d_->publish_atlas(scene, lighting);
  d_->source = nullptr;
  d_->sessions.pump(d_->server);
}

}  // namespace bl::livelink
