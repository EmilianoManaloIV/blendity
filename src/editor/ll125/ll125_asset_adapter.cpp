// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_asset_adapter.h"
#include "ll125_assets.h"
#include "ll125_delta.h"
#include "ll125_streaming.h"
#include "ll125_textures.h"
#include "../artist126/mesh/a126_mesh_channels.h"
#include "../../core/json.h"
#include "../../scene/export.h"
#include "../../scene/scene.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace bl::ll125 {
namespace {

using assets::Kind;
// Synchronous compare path. Leave large static exports to the existing mesh worker.
// Reserve space for hex encoding and envelope in a single 64 KiB submission.
constexpr size_t payload_limit = 28u << 10;

void surface_json(const TextureSlot &slot, JsonWriter &w)
{
  const auto &s = slot.surface;
  const auto &m = slot.source;
  w.key("ll125_surface").obj().key("version").integer(s.version)
    .key("alpha").integer(int(s.alpha)).key("double_sided").boolean(s.double_sided)
    .key("cutoff").num(s.cutoff).key("opacity").num(s.opacity)
    .key("base").arr().num(m.base_color.x).num(m.base_color.y).num(m.base_color.z).end()
    .key("emission").arr().num(m.emission.x).num(m.emission.y).num(m.emission.z).end()
    .key("emission_strength").num(s.emission_strength).key("metallic").num(m.metallic)
    .key("roughness").num(m.roughness).key("normal_strength").num(m.normal_strength)
    .key("maps").arr();
  for (const auto &map : s.maps) {
    w.obj().key("scale").arr().num(map.scale.x).num(map.scale.y).end()
      .key("offset").arr().num(map.offset.x).num(map.offset.y).end()
      .key("radians").num(map.radians).key("uv").integer(map.uv)
      .key("component").integer(map.component).key("srgb").boolean(map.srgb)
      .key("flip_green").boolean(map.flip_green).end();
  }
  w.end().end();
}

bool append_material(const Material &m, assets::Instance &instance, size_t &remaining)
{
  TextureStreamScope stream(true);
  TextureSlot slot;
  if (!extract_slot(m, m.textures(), {}, slot) || !slot.warnings.empty()) return false;
  JsonWriter w;
  w.obj();
  surface_json(slot, w);
  w.key("channels").arr();
  auto &slots = instance.assets;
  const size_t index = slots.size();
  slots.push_back({Kind::Material, {}});
  for (size_t i = 0; i < slot.images.size(); ++i) {
    const auto &image = slot.images[i];
    if (!image) continue;
    if (image->levels.empty() || image->is_float) return false;
    const auto &level = image->levels.front();
    if (level.w <= 0 || level.h <= 0 || uint64_t(level.w) * level.h != level.px8.size())
      return false;
    std::string bytes = std::to_string(level.w) + " " + std::to_string(level.h) +
                        (image->srgb ? " 1\n" : " 0\n");
    if (bytes.size() > remaining || level.px8.size() > (remaining - bytes.size()) / 4)
      return false;
    for (uint32_t pixel : level.px8)
      for (int shift = 0; shift < 32; shift += 8) bytes.push_back(char((pixel >> shift) & 255));
    remaining -= bytes.size();
    slots.push_back({Kind::Texture, std::move(bytes)});
    w.integer(int(i));
  }
  w.end().end();
  if (w.out.size() > remaining) return false;
  remaining -= w.out.size();
  slots[index].bytes = std::move(w.out);
  return true;
}

bool capture(const Mesh &mesh, const MeshRenderer &renderer, assets::Instance &instance)
{
  ExportOptions opts = export_defaults(int(ExportFormat::GLB));
  opts.materials = opts.skins = opts.shape_keys = opts.triangulate = false;
  opts.vertex_ids = true;
  ExportItem item;
  item.name = "Static";
  item.mesh = &mesh;
  item.world = Mat4::identity();
  // Match the mesh worker: opposite tangent signs split otherwise identical vertices.
  item.link_tangents = artist126::mesh::triangle_tangents;
  auto glb = export_gltf({item}, opts, true, "", nullptr);
  if (glb.empty() || glb.size() > payload_limit) return false;
  size_t remaining = payload_limit - glb.size();
  instance.assets.push_back({Kind::Geometry, std::move(glb)});
  const size_t count = std::max<size_t>({1, renderer.materials.size(), size_t(mesh.material_count())});
  if (count > 8) return false;
  for (size_t i = 0; i < count; ++i)
    if (!append_material(*renderer.material(int(i)), instance, remaining)) return false;
  return true;
}

std::string hex_payload(const std::string &bytes)
{
  constexpr char digits[] = "0123456789abcdef";
  std::string out;
  out.reserve(2 * bytes.size());
  for (unsigned char c : bytes) {
    out.push_back(digits[c >> 4]);
    out.push_back(digits[c & 15]);
  }
  return out;
}

std::string envelope(const Binding &b, const assets::Delta &delta, const SceneDelta &change,
                     const assets::PeerAssets &cache)
{
  const auto &a = delta.binding;
  JsonWriter w;
  w.obj().key("t").str("ll125_assets").key("feature").str("assets").key("v").integer(1)
    .key("version").integer(1).key("peer").str(b.peer).key("scene").str(b.scene)
    .key("session").str(b.session).key("owner").str(a.update.key.instance)
    .key("revision").str(std::to_string(a.update.revision)).key("body").obj()
    .key("remove").boolean(a.update.tombstone).key("changed").integer(change.changed)
    .key("invalidated").integer(change.invalidated);
  if (!a.update.tombstone)
    w.key("world").raw(a.transform).key("triggers").boolean(a.triggers == "1");
  w.key("material_keys").arr();
  for (const auto &key : cache.material_keys(a)) w.str(key);
  w.end().key("ids").arr();
  for (auto id : a.ids) w.str(std::to_string(id));
  w.end().key("create").arr();
  constexpr const char *names[] = {"geometry", "texture", "page", "material"};
  for (const auto &entry : delta.create)
    w.obj().key("id").str(std::to_string(entry.id)).key("kind").str(names[int(entry.asset.kind)])
      .key("hex").str(hex_payload(entry.asset.bytes)).end();
  w.end().key("retire").arr();
  for (auto id : delta.retire) w.str(std::to_string(id));
  w.end().end().end();
  w.out.push_back('\n');  // 1074 line separator, no trailing attachment.
  return w.out;
}

struct Sample {
  DeltaFields fields;
  std::string world;
  uint64_t region = 0;
};

const Mesh *observe(GameObject &object, Sample &result)
{
  const auto *mr = object.mesh_renderer();
  if (!mr || !mr->enabled || !mr->contribute_gi || !object.active_in_hierarchy()) return nullptr;
  const auto *skin = object.get<SkinModifier>();
  if (skin && skin->enabled) return nullptr;
  const auto *mesh = object.evaluated_mesh(0);
  if (!mesh || !mesh->face_count() || mesh->positions.empty() || mesh->corner_count() > 1024 ||
      mesh->positions.size() > 1024 || !mesh->shape_keys.empty()) return nullptr;
  const auto world = object.world_matrix();
  for (float f : world.m) if (!finite_bits(f)) return nullptr;
  if (std::fabs(world.m[12]) > 32000000 || std::fabs(world.m[14]) > 32000000) return nullptr;
  result.region = streaming::cell_id(int(std::floor(world.m[12] / 32)), int(std::floor(world.m[14] / 32)));
  JsonWriter w;
  w.nums(world.m, 16);
  result.world = std::move(w.out);
  auto &f = result.fields;
  f.contributes_gi = true;
  f.transform = std::hash<std::string>{}(result.world);
  const auto *compound = object.get<CompoundColliderComponent>();
  f.collider = compound && compound->enabled && compound->triggers_enabled ? 2 : 1;
  f.uv = mesh->uid.v * 1099511628211ULL + mesh->version;
  f.mesh = f.uv * 1099511628211ULL + mesh->deform_version;
  // A catalog pass never reads pixels or resolves file paths. Material edits and
  // texture refreshes invalidate the bounded capture on the next comparison.
  f.image = (material_textures_generation() + 1) * 1099511628211ULL + texture_assets_generation();
  f.shader = 1;
  if (mr->materials.size() > 8) return nullptr;
  for (size_t i = 0; i < std::max<size_t>(1, mr->materials.size()); ++i) {
    const auto &material = mr->material(int(i));
    f.shader = f.shader * 1099511628211ULL + std::hash<MaterialPtr>{}(material);
    f.shader = f.shader * 1099511628211ULL + material->version;
  }
  return mesh;
}

}  // namespace

bool asset_surface(const Material &material, JsonWriter &out)
{
  TextureSlot slot;
  // Legacy texture keys are supplied by the caller. Never resolve file paths here.
  if (!extract_slot(material, {}, {}, slot)) return false;
  surface_json(slot, out);
  return true;
}

struct AssetAdapter::State {
  Binding binding;
  int client = 0;
  std::optional<std::pair<int, int>> focus;
  std::string scope = "scene";
  uint64_t root = 0;
  std::vector<uint64_t> selected;
  size_t budget = 64u << 20;
  std::unique_ptr<assets::PeerAssets> cache;

  streaming::Scheduler scheduler;
  uint64_t serial = 0, revision = 0, waiting = 0, owner = 0;
  size_t cursor = 0;
  std::optional<size_t> retry_cursor;
  bool reconcile = false;
  // Reconciliation discards catalog versions. Count refusals against the
  // source actually sent, including when capture falls back to removal.
  struct Refusal {
    DeltaFields source;
    unsigned count = 0;
  };
  std::map<uint64_t, Refusal> refusals;
  DeltaFields source;

  // Image generations are global. A refresh elsewhere must not restart a
  // refused owner. For an image-only fix, reapply the preset to retry.
  static bool same_owner_fields(const DeltaFields &a, const DeltaFields &b)
  {
    return a.mesh == b.mesh && a.uv == b.uv && a.transform == b.transform &&
           a.shader == b.shader && a.collider == b.collider &&
           a.contributes_gi == b.contributes_gi;
  }

  struct Observation {
    DeltaFields fields;
    uint64_t version;
  };
  std::map<uint64_t, Observation> observed;
  std::map<uint64_t, DeltaFields> delivered;
  DeltaFields staged;
  // The next scope may interrupt a plan between individual receipts.
  // Keep the acknowledged graph separate from the proposed one.
  std::map<uint64_t, uint64_t> parents, proposed;
  std::set<uint64_t> blocked, keep, deferred_children;

  void installed(uint64_t id) {
    const auto it = proposed.find(id);
    if (it == proposed.end()) parents.erase(id);
    else parents[id] = it->second;
  }

  void failed(uint64_t id) {
    blocked.insert(id);
    // A child that failed to migrate or retire still needs its old chain.
    while (parents.count(id) && keep.insert(parents.at(id)).second) id = parents.at(id);
  }
  // An otherwise valid capture can fail while retiring assets are still held.
  std::map<uint64_t, uint64_t> pressure;

  void rescope() {
    if (scheduler.pending()) {
      scheduler.cancel(serial);
      reconcile = true;
    }
  }

  // After a partially rejected plan only acknowledged bindings are resident.
  // Re-seed from those bindings so a refused retirement is never lost.
  bool rebuild_residency()
  {
    streaming::Catalog baseline;
    streaming::Request request{streaming::Mode::Visible, {}};
    for (const auto &entry : delivered) {
      auto &node = baseline.nodes[{cells::Resource::Object, entry.first}];
      node.revision = 1;
      const auto parent = parents.find(entry.first);
      if (parent != parents.end() && delivered.count(parent->second))
        node.prerequisites.push_back({cells::Resource::Object, parent->second});
      request.ids.push_back(entry.first);
    }
    streaming::Scheduler fresh;
    if (!fresh.stage(baseline, request, ++serial) || !fresh.commit(serial)) return false;
    scheduler = std::move(fresh);
    observed.clear();
    reconcile = false;
    return true;
  }

  static void neighborhood(streaming::Catalog &catalog, int x, int z)
  {
    const auto center = streaming::cell_id(x, z);
    if (!center) return;
    catalog.members.try_emplace(cells::Scope{cells::Kind::Cell, center});
    for (int dx = -1; dx <= 1; ++dx) {
      for (int dz = -1; dz <= 1; ++dz) {
        const auto adjacent = streaming::cell_id(x + dx, z + dz);
        if (!adjacent || adjacent == center) continue;
        catalog.members.try_emplace(cells::Scope{cells::Kind::Cell, adjacent});
        catalog.neighbors[center].push_back(adjacent);
      }
    }
  }

  bool schedule(Scene &scene)
  {
    if (reconcile && !rebuild_residency()) return false;
    for (auto it = refusals.begin(); it != refusals.end();) {
      if (!delivered.count(it->first) && !scene.find(it->first)) it = refusals.erase(it);
      else ++it;
    }
    streaming::Catalog catalog;
    streaming::Request request{streaming::Mode::Cells, {}};
    ++serial;
    cursor = 0;
    retry_cursor.reset();
    blocked.clear();
    keep.clear();
    proposed.clear();
    // Narrow the candidate set before evaluating meshes or materials. For
    // cells, only world positions need inspection outside the retention ring.
    std::map<uint64_t, GameObject *> candidates;
    auto add_chain = [&](GameObject *object) {
      while (object && candidates.emplace(object->id, object).second) object = object->parent;
    };
    std::vector<uint64_t> subtree;
    if (focus) {
      const auto [x, z] = *focus;
      for (const auto &object : scene.objects()) {
        const auto &world = object->world_matrix();
        if (std::fabs(std::floor(world.m[12] / 32) - x) <= 2 &&
            std::fabs(std::floor(world.m[14] / 32) - z) <= 2) add_chain(object.get());
      }
    }
    else if (scope == "selected") {
      for (auto id : selected) add_chain(scene.find(id));
    }
    else if (root) {
      std::vector<GameObject *> todo;
      if (auto *object = scene.find(root)) todo.push_back(object);
      while (!todo.empty()) {
        auto *object = todo.back();
        todo.pop_back();
        add_chain(object);
        subtree.push_back(object->id);
        todo.insert(todo.end(), object->children.begin(), object->children.end());
      }
    }
    else {
      for (const auto &object : scene.objects()) candidates.emplace(object->id, object.get());
    }
    for (const auto &candidate : candidates) {
      auto *object = candidate.second;
      Sample sample;
      if (!observe(*object, sample)) continue;
      const auto &f = sample.fields;
      auto &record = observed[object->id];
      const auto &old = record.fields;
      const auto deferred = pressure.find(object->id);
      const bool retry_space = deferred != pressure.end() && cache->release_epoch() != deferred->second;
      if (retry_space || !record.version || old.image != f.image || !same_owner_fields(old, f))
        record = {f, serial};
      const cells::Ref ref{cells::Resource::Object, object->id};
      catalog.nodes[ref].revision = record.version;
      catalog.members[{cells::Kind::Cell, sample.region}].push_back(ref);
    }
    for (auto it = observed.begin(); it != observed.end();) {
      if (!catalog.nodes.count({cells::Resource::Object, it->first})) {
        pressure.erase(it->first);
        deferred_children.erase(it->first);
        it = observed.erase(it);
      }
      else ++it;
    }
    // World matrices already include non-rendering ancestors. Keep the closest
    // eligible ancestor as a prerequisite, even outside the requested region.
    for (auto &[ref, node] : catalog.nodes) {
      const auto *object = scene.find(ref.id);
      for (auto *parent = object->parent; parent; parent = parent->parent) {
        const cells::Ref ancestor{cells::Resource::Object, parent->id};
        if (!catalog.nodes.count(ancestor)) continue;
        node.prerequisites.push_back(ancestor);
        proposed[ref.id] = ancestor.id;
        break;
      }
      // Reparenting can preserve the world matrix and all payload fields.
      // Still advance the graph baseline before retiring the former parent.
      const auto before = parents.find(ref.id), after = proposed.find(ref.id);
      // A smaller replacement parent can fit without freeing any old cache
      // bytes. Its children must resume even when release_epoch is unchanged.
      const bool unblocked = deferred_children.count(ref.id) &&
          (after == proposed.end() || (delivered.count(after->second) && !pressure.count(after->second)));
      const bool reparented = (before == parents.end() ? 0 : before->second) !=
                              (after == proposed.end() ? 0 : after->second);
      if (unblocked || (delivered.count(ref.id) && reparented))
        node.revision = observed.at(ref.id).version = serial;
    }
    if (focus) {
      const auto [x, z] = *focus;
      request.ids.push_back(streaming::cell_id(x, z));
      // Include empty intermediate cells so sparse terrain still has a
      // two-hop retention ring. Only the first ring is prefetched.
      for (int i = x - 1; i <= x + 1; ++i)
        for (int j = z - 1; j <= z + 1; ++j)
          neighborhood(catalog, i, j);
    }
    else if (scope == "selected") {
      request.mode = streaming::Mode::Selected;
      for (auto id : selected)
        if (catalog.nodes.count({cells::Resource::Object, id})) request.ids.push_back(id);
    }
    else if (scope == "visible") {
      request.mode = streaming::Mode::Visible;
      for (const auto &entry : catalog.nodes) request.ids.push_back(entry.first.id);
    }
    else if (root) {
      const bool room = scope == "room";
      request.mode = room ? streaming::Mode::Room : streaming::Mode::Collection;
      request.ids.push_back(root);
      auto &members = catalog.members[{room ? cells::Kind::Room : cells::Kind::Collection, root}];
      for (auto id : subtree) {
        const cells::Ref ref{cells::Resource::Object, id};
        if (catalog.nodes.count(ref)) members.push_back(ref);
      }
    }
    else {
      for (const auto &entry : catalog.members) request.ids.push_back(entry.first.id);
    }
    return scheduler.stage(catalog, request, serial);
  }

  bool send(Scene &scene, TransferQueue &queue)
  {
    if (!scheduler.pending() && !schedule(scene)) return false;
    const auto &plan = *scheduler.pending();
    if (cursor == plan.upsert.size() + plan.retire.size()) {
      scheduler.commit(serial);
      return false;
    }
    const bool retire = cursor >= plan.upsert.size();
    owner = retire ? plan.retire[cursor - plan.upsert.size()].id : plan.upsert[cursor].id;
    const auto parent = proposed.find(owner);
    if ((retire && keep.count(owner)) ||
        (!retire && parent != proposed.end() &&
         (blocked.count(parent->second) || pressure.count(parent->second) ||
          !delivered.count(parent->second)))) {
      failed(owner);
      if (!retire && pressure.count(parent->second)) {
        pressure[owner] = pressure.at(parent->second);
        deferred_children.insert(owner);
      }
      else reconcile = true;
      ++cursor;
      return false;
    }
    deferred_children.erase(owner);
    GameObject *object = retire ? nullptr : scene.find(owner);
    Sample sample;
    const Mesh *mesh = object ? observe(*object, sample) : nullptr;
    source = mesh ? sample.fields : DeltaFields{};
    const auto refused = refusals.find(owner);
    if (refused != refusals.end()) {
      if (!same_owner_fields(refused->second.source, source)) refusals.erase(refused);
      else if (refused->second.count >= 2) {
        failed(owner);
        reconcile = true;
        ++cursor;
        return false;
      }
    }
    const std::string token = std::to_string(owner);
    IdentityUpdate u{{binding.scene, "object", token, "root"}, "blendity", "mesh_" + token,
                     ++revision, !mesh};
    const auto *old = cache->find(u.key);
    // Rebuild just this binding's previous baseline. Rejection must not advance it.
    DeltaTracker tracker(binding.scene, u.owner);
    if (old) tracker.apply(old->update, old->update.tombstone ? DeltaFields{} : delivered.at(owner));
    staged = source;
    auto change = tracker.apply(u, staged, true);
    if (change.result != IdentityResult::Applied) return false;
    // Reverting an over-budget edit to the acknowledged payload also
    // clears pressure, even though it needs no new packet.
    pressure.erase(owner);
    if (!change.changed) {
      if (mesh) installed(owner);
      ++cursor;
      return false;
    }

    const assets::Delta *delta = nullptr;
    assets::Instance instance{sample.world, mesh ? (staged.collider == 2 ? "1" : "0") : "", {}};
    if (mesh && !(change.changed & ~(DeltaTransform | DeltaCollider))) {
      delta = cache->stage_placement(u, instance.transform, instance.triggers);
    }
    else if (!mesh || capture(*mesh, *object->mesh_renderer(), instance)) {
      delta = cache->stage(u, instance, true);
      if (delta && mesh && cache->bytes() > budget) {
        cache->cancel();
        delta = nullptr;
      }
      if (!delta && mesh) {
        failed(owner);
        pressure[owner] = cache->release_epoch();
        ++cursor;
        return false;
      }
    }
    if (!delta && old && !old->update.tombstone && mesh) {
      // A formerly supported resource can become unrepresentable. Retire the
      // supplemental binding so its old cache cannot shadow legacy updates.
      u.tombstone = true;
      staged = {};
      DeltaTracker removal(binding.scene, u.owner);
      removal.apply(old->update, delivered.at(owner));
      change = removal.apply(u, {});
      delta = cache->stage(u, {});
    }
    if (!delta) {
      failed(owner);
      ++cursor;
      return false;
    }
    try {
      auto packet = envelope(binding, *delta, change, *cache);
      if (packet.size() > TransferLimits{}.chunk) {
        cache->cancel();
        failed(owner);
        ++cursor;
        return false;
      }
      if (!queue.push("assets/" + token, revision, packet)) {
        cache->cancel();
        return false;
      }
    }
    catch (...) {
      cache->cancel();
      throw;
    }
    waiting = revision;
    return true;
  }
};

AssetAdapter::AssetAdapter() : AssetAdapter(64u << 20) {}
AssetAdapter::AssetAdapter(std::size_t cache_bytes)
    : cache_bytes_(cache_bytes), state_(std::make_unique<State>()) {}
AssetAdapter::~AssetAdapter() = default;
AssetAdapter::AssetAdapter(AssetAdapter &&) noexcept = default;
AssetAdapter &AssetAdapter::operator=(AssetAdapter &&) noexcept = default;

bool AssetAdapter::configure(const presets::Preset &preset, size_t cache_limit)
{
  auto &s = *state_;
  if (pending() || (s.cache && s.cache->bytes() > cache_limit)) return false;
  int x = 0, z = 0;
  const auto &mode = preset.scope;
  if (mode == "cell") {
    if (!streaming::cell_coordinates(preset.scope_id, x, z)) return false;
  }
  else if (mode == "room" || mode == "collection") {
    if (!preset.scope_id) return false;
  }
  else if (preset.scope_id || (mode != "scene" && mode != "visible" && mode != "selected"))
    return false;
  // Applying a preset explicitly retries even if the scope is unchanged.
  s.rescope();
  s.refusals.clear();
  s.scope = mode;
  s.root = preset.scope_id;
  s.focus.reset();
  if (mode == "cell") s.focus = {x, z};
  if (s.budget != cache_limit) {
    s.budget = cache_limit;
    if (!s.pressure.empty()) s.reconcile = true;
    s.pressure.clear();
  }
  return true;
}

void AssetAdapter::selection(const std::vector<uint64_t> &ids)
{
  if (pending() || state_->selected == ids) return;
  state_->rescope();
  state_->selected = ids;
}

void AssetAdapter::focus(int x, int z)
{
  if (x >= -1000000 && x <= 1000000 && z >= -1000000 && z <= 1000000)
    state_->focus = {x, z};
}

void AssetAdapter::clear_focus() { state_->focus.reset(); }
uint64_t AssetAdapter::pending() const { return state_->waiting; }

bool AssetAdapter::tick(Scene &scene, const LightingData *, const Offer &offer, const Binding &b,
                        net::Server &, int client, TransferQueue *queue)
{
  if (!matches(state_->binding, b) || client != state_->client) {
    auto previous = std::make_unique<State>();
    previous.swap(state_);
    state_->binding = b;
    state_->client = client;
    state_->focus = previous->focus;
    state_->scope = previous->scope;
    state_->root = previous->root;
    state_->budget = previous->budget;
    state_->selected = std::move(previous->selected);
  }
  if (!queue || pending() || offer.peer != b.peer || !matches(b, b) ||
      !check(offer, "assets", 1).supported || !check(offer, "ack", 1).supported ||
      !check(offer, "transport", 1).supported) return false;
  if (!state_->cache)
    state_->cache = std::make_unique<assets::PeerAssets>(b.scene, "blendity", cache_bytes_);
  return state_->send(scene, *queue);
}

bool AssetAdapter::ack(const Json &line)
{
  auto &s = *state_;
  if (!s.waiting || line["t"].str != "ll125_ack" || line["feature"].str != "assets" ||
      line["v"].num != 1 || line["owner"].str != std::to_string(s.owner) ||
      line["revision"].str != std::to_string(s.waiting) ||
      !matches(s.binding, {line["peer"].str, line["scene"].str, line["session"].str}))
    return false;
  if (line["status"].str == "applied") {
    if (s.staged.contributes_gi) {
      s.delivered[s.owner] = s.staged;
      s.installed(s.owner);
    }
    else {
      s.delivered.erase(s.owner);
      s.parents.erase(s.owner);
    }
    s.cache->commit();
    s.refusals.erase(s.owner);
    ++s.cursor;
  }
  else if (line["status"].str == "rejected") {
    s.cache->cancel();
    // Retry once with a fresh revision. A consistently rejected object must
    // not starve unrelated cells. Keep the last acknowledged baseline.
    auto &refused = s.refusals[s.owner];
    refused.source = s.source;
    ++refused.count;
    // Edits between receipts reset the source limit, but cannot keep this
    // owner at the front of the plan. Resume its new source next plan.
    if (refused.count >= 2 || s.retry_cursor == s.cursor) {
      s.failed(s.owner);
      ++s.cursor;
      s.reconcile = true;
    }
    else s.retry_cursor = s.cursor;
  }
  else return false;
  const auto &plan = *s.scheduler.pending();
  if (s.cursor == plan.upsert.size() + plan.retire.size()) s.scheduler.commit(s.serial);
  s.waiting = 0;
  return true;
}

}  // namespace bl::ll125
