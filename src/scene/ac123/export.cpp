// SPDX-License-Identifier: GPL-2.0-or-later
#include "export.h"

#include "../colliders.h"
#include "../scene.h"
#include "api.h"
#include "save.h"
#include "wire.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace bl::ac123 {
namespace {

AABB bounds(const Part &p) {
  AABB b;
  if (p.shape == Shape::Hull) {
    for (Vec3 v : p.hull.vertices) b.add(p.center + p.rotation.rotate(v));
  } else if (p.shape == Shape::Box) {
    for (int i = 0; i < 8; ++i) {
      Vec3 corner(i & 1 ? .5f : -.5f, i & 2 ? .5f : -.5f, i & 4 ? .5f : -.5f);
      b.add(p.center + p.rotation.rotate(corner * p.size));
    }
  } else {
    const float half = p.shape == Shape::Capsule ? p.height * .5f - p.radius : 0;
    const Vec3 axis = p.rotation.rotate(Vec3(0, half, 0));
    b.add(p.center + axis - Vec3(p.radius));
    b.add(p.center - axis - Vec3(p.radius));
    b.add(p.center + axis + Vec3(p.radius));
    b.add(p.center - axis + Vec3(p.radius));
  }
  return b;
}

std::shared_ptr<Mesh> shape_mesh(const Part &p, const Mesh &source) {
  std::shared_ptr<Mesh> mesh;
  if (p.shape == Shape::Hull) {
    mesh = std::make_shared<Mesh>();
    mesh->positions = p.hull.vertices;
    for (const auto &t : p.hull.triangles) mesh->add_face(t.data(), t.size());
  } else {
    ColliderComponent c;
    c.shape = int(p.shape);
    c.size = p.size;
    c.radius = p.radius;
    c.height = p.height;
    mesh = collider_mesh(c, source);
  }
  for (auto &v : mesh->positions) v = p.center + p.rotation.rotate(v);
  mesh->touch();
  return mesh;
}

std::string folded(std::string name) {
  for (char &c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return name;
}

bool reserved_name(const std::string &key, int engine) {
  if (engine == 1) {
    for (const std::string suffix : {"_collider", "_meshcollider"})
      if (key.size() >= suffix.size() && key.compare(key.size() - suffix.size(), suffix.size(), suffix) == 0)
        return true;
  }
  if (engine == 2)
    for (const char *prefix : {"ucx_", "ubx_", "ucp_", "usp_"})
      if (key.find(prefix) == 0) return true;
  return false;
}

using Names = std::map<std::string, size_t>;

std::string check_owner(const ExportItem &it, const ExportOptions &o, Names &names, ExportBatch &batch) {
  const auto &snapshot = *it.collision;
  const auto &set = snapshot.compound;
  const auto &name = snapshot.name;
  if (!it.mesh || !it.mesh->face_count() || !valid_compound(set)) return "invalid compound or missing render mesh";
  if (snapshot.apply_modifiers != o.apply_modifiers || snapshot.dependencies != set.dependencies)
    return "modifier mismatch";
  FitInput input;
  input.positions = it.mesh->positions;
  input.face_offsets = it.mesh->face_offsets;
  input.corner_verts = it.mesh->corner_verts;
  if (snapshot.source != set.source || geometry_source(input) != set.source) return "stale geometry";
  if (it.skin || !it.shape_weights.empty() || !it.mesh->edit_basis.empty() || set.moving ||
      (o.shape_keys && !it.mesh->shape_keys.empty())) return "moving or deforming collider";
  if (o.collider_names < 1 || o.collider_names > 3 || o.format < 0 || o.format > int(ExportFormat::GLTF))
    return "format or engine cannot preserve collider names";
  if (!finite_bits(o.scale) || o.scale <= 0 || o.scale > 10000) return "invalid export scale";
  if (name.empty() || name != it.name || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos ||
      reserved_name(folded(name), o.collider_names) || names[folded(name)] != 1) return "invalid or ambiguous render name";

  // A named mesh conveys static convex geometry only. Use that exact subset
  // of AC2, then build from the decoded parts so conversion is checked once.
  WireCaps caps;
  caps.version = 2;
  caps.hull = true;
  WireEvent event;
  event.owner = set.owner;
  event.source = set.source;
  event.seq = 1;
  event.parts = set.parts;
  for (auto &p : event.parts) {
    if (p.trigger || !p.material.empty() || p.layer.value_or(0) || p.mask.value_or(UINT32_MAX) != UINT32_MAX)
      return "unsupported trigger, material, layer or mask";
    p.layer.reset();
    p.mask.reset();
  }
  const WireResult encoded = wire_encode(event, caps);
  WireEvent decoded;
  std::string error;
  if (encoded.unsupported || encoded.line.empty() || !wire_decode(encoded.line, decoded, error) ||
      decoded.op != WireOp::Set || decoded.owner != set.owner || decoded.source != set.source ||
      decoded.parts.size() != set.parts.size()) return "compound round trip failed";

  int index = 0;
  for (const auto &p : decoded.parts) {
    auto original = std::find_if(set.parts.begin(), set.parts.end(), [&](const Part &a) { return a.id == p.id; });
    if (original == set.parts.end() || !export_bounds_match(*original, p, it.world))
      return "unsupported transform or changed bounds";
    ExportItem item;
    item.name = o.collider_names == 2 ? "UCX_" + name + (index < 10 ? "_0" : "_") + std::to_string(index) :
        collider_export_name(o.collider_names, 0, name + "_part_" + std::to_string(p.id));
    ++index;
    if (!names.emplace(folded(item.name), 1).second) return "duplicate collider name";
    batch.meshes.push_back(shape_mesh(p, *it.mesh));
    item.mesh = batch.meshes.back().get();
    item.world = it.world;
    item.collider = item.outline = true;
    batch.items.push_back(std::move(item));
  }
  return {};
}

}  // namespace

bool attach_export(const GameObject &owner, const std::string &name, ExportItem &item) {
  const auto *component = owner.get<CompoundColliderComponent>();
  if (!component || !component->enabled || owner.get<ColliderComponent>() ||
      component->data.compare(0, 4, "cc2 ") != 0) return false;
  auto snapshot = std::make_shared<ExportSnapshot>();
  snapshot->name = name;
  auto &set = snapshot->compound;
  bool inactive = false;
  if (installed_compound(owner, set, &inactive)) {
    snapshot->source = set.source;
    const auto *body = owner.get<Rigidbody>();
    if (body && body->enabled) set.moving = true;
  } else {
    if (inactive) return false;
    // Recover IDs for the error list only. Zero source prevents stale output.
    set.owner = owner.id;
    decode_compound(component->data, owner.id, set);
  }
  item.collision = std::move(snapshot);
  return true;
}

bool export_bounds_match(const Part &authored, const Part &decoded, const Mat4 &world) {
  Part a, b;
  if (authored.id != decoded.id || authored.shape != decoded.shape ||
      !world_part(world, authored, a) || !world_part(world, decoded, b)) return false;
  const AABB x = bounds(a), y = bounds(b);
  for (int i = 0; i < 3; ++i) {
    if (!(std::fabs(x.min[i] - y.min[i]) <= kDistanceTolerance &&
          std::fabs(x.max[i] - y.max[i]) <= kDistanceTolerance)) return false;
  }
  return true;
}

std::string prepare_export(const std::vector<ExportItem> &items, const ExportOptions &options, ExportBatch &output) {
  ExportBatch batch;
  batch.items = items;
  Names names;
  for (const auto &it : items) {
    std::string key = folded(it.name.empty() && it.mesh ? it.mesh->name : it.name);
    if (options.format == int(ExportFormat::OBJ)) std::replace(key.begin(), key.end(), ' ', '_');
    ++names[key];
  }
  std::set<uint64_t> owners;
  std::string problems;
  for (const auto &it : items) {
    if (!it.collision || !options.collider_names) continue;
    const auto &set = it.collision->compound;
    const std::string reason = owners.insert(set.owner).second ? check_owner(it, options, names, batch) : "duplicate owner";
    if (reason.empty()) continue;
    problems += "\nOwner " + std::to_string(set.owner) + " (" + reason + "), omitted parts";
    for (const auto &p : set.parts) problems += " " + std::to_string(p.id);
  }
  if (!problems.empty()) return "Collider export cancelled." + problems;
  output = std::move(batch);
  return {};
}

}  // namespace bl::ac123
