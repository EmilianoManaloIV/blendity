// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "../scene/decal_attachment.h"
#include "../scene/decal_state.h"
#include "../scene/blockout_object.h"
#include "../image/decal_bake.h"
#include "../core/net.h"
#include <sstream>
#include <cstring>
#include <set>
#include <future>

namespace bl {
struct DecalPreviewBatch {
  struct Result {
    std::array<std::string, 8> paths;
    std::string error;
  };
  uint64_t key = 0;
  size_t cursor = 0;
  bool wait = false, pending = false, failed = false;
  std::vector<Result> ready;
  // Only the synchronous pass reuses validated content-addressed files.
  std::set<std::string> verified;
  std::future<Result> running;
  bool poll() {
    if (!running.valid()) return true;
    if (!wait && running.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return false;
    try {
      ready.push_back(running.get());
    } catch (...) {
      ready.push_back({{}, "Texture generation failed. Try a smaller resolution."});
    }
    return true;
  }
};
namespace {
using namespace decal;
using Slots = std::vector<MaterialPtr>;
using Ids = std::set<uint64_t>;
Ids parse_ids(const std::string &text) {
  Ids ids;
  std::istringstream in(text);
  uint64_t id;
  while (in >> id) ids.insert(id);
  return ids;
}

bool read_map(const TextureRef &ref, Bitmap &bmp, std::string &err) {
  if (ref.empty()) return true;
  if (ref.path.find("generated:") != 0) {
    if (load_image(resolve_asset_path(ref.path), bmp, err)) return true;
    err = "Cannot read " + ref.path + ". Choose another image.";
    return false;
  }
  auto t = resolve_texture_ref(ref);
  if (!t || t->levels.empty() || t->levels.front().px8.empty()) {
    err = "Cannot read " + ref.path + ". Choose another image.";
    return false;
  }
  const auto &l = t->levels.front();
  bmp.width = l.w;
  bmp.height = l.h;
  bmp.is_float = false;
  bmp.rgba8.resize(l.px8.size() * 4);
  std::memcpy(bmp.rgba8.data(), l.px8.data(), bmp.rgba8.size());
  err.clear();
  return true;
}

TextureRef *texture(Material &m, int i) {
  switch (i) {
  case 0:
    return &m.base_map;
  case 2:
    return &m.normal_map;
  case 3:
    return &m.roughness_map;
  case 4:
    return &m.metallic_map;
  case 7:
    return &m.emission_map;
  default:
    return nullptr;
  }
}

bool store(const std::string &folder, const Bitmap &b, std::string &output, std::set<std::string> *verified = nullptr) {
  const auto &v = b.rgba8;
  if (!b.width || v.size() != size_t(b.width) * b.height * 4) return false;
  std::string key = std::to_string(b.width) + "x" + std::to_string(b.height) + ":";
  key.append(reinterpret_cast<const char *>(v.data()), v.size());
  auto path = fs::join(folder, net::sha256(key) + ".png");
  if (verified && verified->count(path) && fs::exists(path)) {
    output = path;
    return true;
  }
  Bitmap existing;
  std::string error;
  if (!load_image(path, existing, error) || existing.width != b.width || existing.height != b.height ||
      existing.rgba8 != v) {
    fs::make_dirs(folder);
    std::vector<uint32_t> pixels(v.size() / 4);
    for (size_t j = 0; j < v.size(); j += 4)
      pixels[j / 4] = uint32_t(v[j + 3]) << 24 | v[j] << 16 | v[j + 1] << 8 | v[j + 2];
    static std::atomic<unsigned> serial{0};
    auto tmp = path + "." + std::to_string(++serial) + ".tmp.png";
    Bitmap check;
    bool ok = write_png(tmp, pixels.data(), b.width, b.height, b.width, true) &&
              load_image(tmp, check, error) && check.width == b.width && check.height == b.height &&
              check.rgba8 == v;
    if (ok && fs::exists(path)) fs::remove_file(path);
    if (!ok || !fs::move(tmp, path)) {
      fs::remove_file(tmp);
      return false;
    }
  }
  if (verified) verified->insert(path);
  output = path;
  return true;
}

uint8_t byte_value(float x) { return uint8_t(std::min(1.f, std::max(0.f, x)) * 255 + 0.5f); }
void seed(Bitmap &b, Vec3 rgb, float alpha) {
  if (!b.width) {
    b.width = b.height = 1;
    b.rgba8 = {255, 255, 255, 255};
  }
  float factors[] = {rgb.x, rgb.y, rgb.z, alpha};
  for (size_t j = 0; j < b.rgba8.size(); ++j) {
    float x = b.rgba8[j] / 255.f;
    b.rgba8[j] = byte_value(j % 4 == 3 ? x * alpha : linear_to_srgb(srgb_to_linear(x) * factors[j % 4]));
  }
  for (size_t j = 0; j < b.rgbaf.size(); ++j) b.rgbaf[j] *= factors[j % 4];
}

Patch slot_patch(const Patch &p, int slot) {
  Patch sub;
  for (size_t f = 0; f < p.mesh.face_count(); ++f) {
    if (p.mesh.material_of(f) != slot) continue;
    for (size_t c = f * 3; c < f * 3 + 3; ++c) {
      sub.mesh.corner_verts.push_back((uint32_t)sub.mesh.positions.size());
      sub.mesh.positions.push_back(p.mesh.positions[p.mesh.corner_verts[c]]);
      sub.mesh.uvs.push_back(p.mesh.uvs[c]);
      sub.host_uv.push_back(p.host_uv[c]);
    }
    sub.mesh.face_offsets.push_back((uint32_t)sub.host_uv.size());
  }
  return sub;
}

struct Layer {
  SurfaceDecal &d;
  std::string path;
  Maps images;
  DecalPreviewBatch &batch;
  bool read() {
    bool any = false;
    for (int i = 0; i < 8; ++i) {
      if (!d.channels[i] || d.maps[i].empty()) continue;
      if (!read_map(d.maps[i], images[i], d.status)) return false;
      any = true;
    }
    if (!any) d.status = "Choose an image and enable a channel.";
    return any;
  }
  bool apply(Material &mat, const Patch *patch, const Mesh *original = nullptr, const Mesh *derived = nullptr,
             int slot = 0) {
    Maps maps;
    if (patch) {
      if (mat.mapping || mat.axis_mode || mat.tiling.x != 1 || mat.tiling.y != 1 || mat.offset.x || mat.offset.y) {
        d.status = "Non-default material coordinates. Use Wrap to keep the mapping.";
        return false;
      }
      for (int i = 0; i < 8; ++i) {
        auto *ref = texture(mat, i);
        if (ref && !read_map(*ref, maps[i], d.status)) return false;
      }
      bool mapped = std::any_of(maps.begin(), maps.end(), [](const Bitmap &b) { return b.width > 0; });
      if (original && mapped && !remap(*original, *derived, slot, maps, d.resolution, d.status)) return false;
      if (patch->host_uv.empty()) {
        for (int i = 0; i < 8; ++i) {
          auto *ref = texture(mat, i);
          if (ref && maps[i].width && !store(path, maps[i], ref->path)) {
            d.status = "Cannot write the unwrapped material.";
            return false;
          }
          if (ref && maps[i].width) ref->path = make_asset_relative(ref->path);
        }
        return true;
      }
      if (images[0].width || images[5].width) {
        seed(maps[0], mat.base_color, mat.alpha);
        mat.base_color = {1, 1, 1};
        mat.alpha = 1;
      }
      for (int i : {3, 4}) {
        if (!images[i].width) continue;
        float &value = i == 3 ? mat.roughness : mat.metallic;
        if (!maps[i].width) {
          uint8_t b = byte_value(value);
          maps[i].width = maps[i].height = 1;
          maps[i].rgba8 = {b, b, b, 255};
        }
        value = 1;
      }
    }
    // Run large interactive bakes on immutable data. Only the editor resolves
    // asset paths or publishes materials. A save settles the current batch.
    auto render = [size = d.resolution, opacity = d.opacity, strength = d.strength, folder = path,
                   remapped = bool(original)](const Maps &ink, Maps base, const Patch *part,
                                              std::set<std::string> *verified = nullptr) {
      DecalPreviewBatch::Result result;
      if (!bake(ink, part, base, size, opacity, strength, result.error)) return result;
      for (int i : {0, 2, 3, 4, 7}) {
        if (!base[i].width ||
            (part && !remapped && !ink[i].width && !(i == 2 && ink[6].width) && !(i == 0 && ink[5].width)))
          continue;
        if (!store(folder, base[i], result.paths[i], verified)) {
          result.error = "Cannot write Textures/Decals. Check project access.";
          break;
        }
      }
      return result;
    };
    auto index = batch.cursor++;
    if (index == batch.ready.size()) {
      if (!batch.wait && d.resolution > 512) {
        auto part = patch ? std::make_shared<Patch>(*patch) : nullptr;
        batch.running = std::async(std::launch::async, [render, part, ink = images, base = std::move(maps)]() mutable {
          return render(ink, std::move(base), part.get());
        });
        d.status = "Generating texture...";
        batch.pending = true;
        return false;
      }
      batch.ready.push_back(render(images, std::move(maps), patch, &batch.verified));
    }
    auto &result = batch.ready[index];
    if (!result.error.empty()) {
      d.status = result.error;
      return false;
    }
    for (int i : {0, 2, 3, 4, 7}) {
      if (result.paths[i].empty()) continue;
      auto *ref = texture(mat, i);
      ref->path = make_asset_relative(result.paths[i]);
      ref->non_color = i != 0 && i != 7;
    }
    if (images[7].width) {
      mat.emission = {1, 1, 1};
      mat.emission_strength = 1;
    }
    return true;
  }
};

struct Previous {
  Slots slots;
  MeshPtr derived;
};
using Saved = std::unordered_map<GameObject *, Previous>;
DecalBase *remember(GameObject &g) {
  if (auto b = g.get<DecalBase>()) return b;
  auto b = g.add<DecalBase>();
  b->materials = g.mesh_renderer()->materials;
  return b;
}
MaterialPtr reconcile(const MaterialPtr &current, const MaterialPtr &last, const MaterialPtr &base) {
  if (!current || !last || current->version == last->version || !base) return base;
  auto edited = std::make_shared<Material>(*current);
  edited->renew_live_link_id();
  edited->name = base->name;
  // Preserve artist edits, replacing only unchanged generated channels.
  for (int i : {0, 2, 3, 4, 7}) {
    auto &ref = *texture(*edited, i);
    if (ref.path == texture(*last, i)->path) ref = *texture(*base, i);
  }
  if (edited->base_color == last->base_color) edited->base_color = base->base_color;
  if (edited->alpha == last->alpha) edited->alpha = base->alpha;
  if (edited->roughness == last->roughness) edited->roughness = base->roughness;
  if (edited->metallic == last->metallic) edited->metallic = base->metallic;
  if (edited->emission == last->emission) edited->emission = base->emission;
  if (edited->emission_strength == last->emission_strength) edited->emission_strength = base->emission_strength;
  // The copy inherited the preview of the generated maps.
  edited->touch();
  return edited;
}

void restore(Scene &s, Saved &saved) {
  for (auto &object : s.objects()) {
    auto &g = *object;
    auto b = g.get<DecalBase>();
    if (!b) continue;
    auto &old = saved[&g];
    if (auto r = g.mesh_renderer()) {
      old.slots = r->materials;
      std::istringstream in(b->generated);
      std::string token;
      for (size_t i = 0; i < r->materials.size(); ++i) {
        auto &m = r->materials[i];
        if (!(in >> token) || !m || token != m->live_link_id) continue;
        if (i < b->materials.size())
          m = reconcile(m, i < b->last_output.size() ? b->last_output[i] : nullptr, b->materials[i]);
        else if (!i && r->materials.size() == 1)
          r->materials.clear();
      }
    }
    if (b->original && g.mesh_filter()) {
      old.derived = g.mesh_filter()->mesh;
      // Holding the derived mesh makes subsequent edits copy-on-write.
      if (old.derived == b->derived)
        g.mesh_filter()->mesh = b->original;
      else if (old.derived && b->derived && old.derived->corner_verts == b->derived->corner_verts &&
               old.derived->face_offsets == b->derived->face_offsets &&
               old.derived->uvs.size() == b->derived->uvs.size() &&
               std::equal(old.derived->uvs.begin(), old.derived->uvs.end(), b->derived->uvs.begin(),
                          [](Vec2 a, Vec2 b) { return a.x == b.x && a.y == b.y; })) {
        auto edited = std::make_shared<Mesh>(*old.derived);
        edited->uvs = b->original->uvs;
        edited->touch();
        g.mesh_filter()->mesh = edited;
      }
    }
    g.remove_component(b);
  }
}

bool composite(Scene &scene, GameObject &g, Layer &layer, const Patch &patch, const MeshPtr &derived, Saved &saved) {
  auto &d = layer.d;
  auto &current = g.mesh_renderer()->materials;
  Slots next = current;
  if (next.empty()) next.resize(1);
  auto base = g.get<DecalBase>();
  auto original = derived ? g.mesh_filter()->mesh : nullptr;
  if (derived && d.shared) {
    d.status = "Use an isolated material for generated UVs.";
    return false;
  }
  for (size_t i = 0; i < next.size(); ++i) {
    auto part = slot_patch(patch, (int)i);
    if (part.host_uv.empty() && !derived) continue;
    auto m = next[i] ? std::make_shared<Material>(*next[i]) : make_material("Surface", {.8f, .8f, .8f});
    m->asset_path.clear();
    if (!base || i >= base->materials.size() || base->materials[i] == next[i]) {
      m->renew_live_link_id();
      auto &old = saved[&g].slots;
      if (i < old.size() && old[i] && old[i] != next[i]) m->live_link_id = old[i]->live_link_id;
      m->name += " Decal";
    }
    if (!layer.apply(*m, &part, original.get(), derived.get(), (int)i)) return false;
    // A rendered host's copy may still have its original maps resolved.
    m->touch();
    next[i] = m;
  }
  auto b = remember(g);
  if (!b->layers.empty()) b->prefixes.insert(b->prefixes.end(), current.begin(), current.end());
  b->layers += std::to_string(d.owner->id) + " ";
  if (derived) {
    b->original = original;
    b->derived = derived;
    g.mesh_filter()->mesh = derived;
  }
  if (d.shared) {
    Slots before = current;
    for (auto &o : scene.objects()) {
      auto r = o->mesh_renderer();
      if (!r || o.get() == &g || o->get<SurfaceDecal>()) continue;
      for (auto &m : r->materials) {
        auto it = std::find(before.begin(), before.end(), m);
        if (!m || it == before.end()) continue;
        auto other = remember(*o);
        if (!parse_ids(other->layers).count(d.owner->id)) {
          if (!other->layers.empty())
            other->prefixes.insert(other->prefixes.end(), r->materials.begin(), r->materials.end());
          other->layers += std::to_string(d.owner->id) + " ";
        }
        m = next[it - before.begin()];
      }
    }
  }
  current = std::move(next);
  return true;
}

void append_patch(Mesh &mesh, const Patch &patch, const Mat4 &world_to_local, const Mat4 &normal_to_local) {
  meshops::append_mesh(mesh, patch.mesh, world_to_local);
  // Projection emits one world normal per vertex. A reflection reverses corners only.
  for (Vec3 normal : patch.mesh.custom_normals)
    mesh.custom_normals.push_back(normalize(normal_to_local.dir(normal)));
}

void overlay(GameObject &g, Layer &layer, std::vector<Patch> &patches) {
  auto mat = make_material(g.name, {1, 1, 1});
  mat->surface = (int)MaterialSurface::Transparent;
  mat->cast_shadows = false;
  mat->double_sided = true;
  if (!layer.apply(*mat, nullptr)) { layer.batch.failed = true; return; }
  auto mesh = std::make_shared<Mesh>();
  mesh->name = g.name;
  const Mat4 world = g.world_matrix();
  const Mat4 inv = world.inverse();
  const Mat4 normal_to_local = world.transposed();
  for (auto &p : patches) {
    p.mesh.face_material.clear();
    append_patch(*mesh, p, inv, normal_to_local);
  }
  auto mf = g.mesh_filter();
  if (!mf) mf = g.add<MeshFilter>();
  auto r = g.mesh_renderer();
  if (!r) r = g.add<MeshRenderer>();
  if (!r->materials.empty() && r->materials[0]) mat->live_link_id = r->materials[0]->live_link_id;
  mf->mesh = mesh;
  r->materials = {mat};
  r->enabled = true;
}

void evaluate(Scene &scene, GameObject &g, const std::string &folder, Saved &saved, DecalPreviewBatch &batch) {
  auto &d = *g.get<SurfaceDecal>();
  auto mf = g.mesh_filter();
  d.needs_approval = false;
  d.fallback_preview.reset();
  if (!d.enabled || !d.visible || !g.active_in_hierarchy()) {
    if (auto r = g.mesh_renderer()) r->enabled = false;
    return;
  }
  bool data_only = !d.channels[0] || d.maps[0].empty();
  const bool uv = d.output || data_only;
  if (!uv && d.frozen && mf && mf->mesh) {
    if (auto r = g.mesh_renderer()) r->enabled = true;
    return;
  }
  if (uv && mf) {
    mf->mesh.reset();
    if (auto r = g.mesh_renderer()) {
      r->materials.clear();
      r->enabled = false;
    }
  }
  d.status.clear();
  Layer layer{d, folder, {}, batch};
  if (!layer.read()) { batch.failed = true; return; }
  auto include = parse_ids(d.targets), skip = parse_ids(d.exclude);
  if (!d.reach) {
    uint64_t first = 0;
    std::istringstream(d.targets) >> first;
    include = {first};
  }
  std::vector<Target> targets;
  std::unordered_map<uint64_t, MeshPtr> copies;
  std::unordered_map<uint64_t, std::string> issues;
  for (auto &o : scene.objects()) {
    auto r = o->mesh_renderer();
    if (!r || !r->enabled || !o->active_in_hierarchy() || o->get<SurfaceDecal>() || skip.count(o->id)) continue;
    if (d.reach != 2 && !include.count(o->id)) continue;
    auto mesh = o->evaluated_mesh();
    if (!mesh) continue;
    // A bad UV layout still occludes surfaces behind it.
    if (uv) {
      auto issue = uv_issue(*mesh);
      if (!mesh->has_uvs()) issue = "Missing UVs.";
      if (!issue.empty() && d.generate && !d.shared && !o->get<Blockout>() &&
          o->mesh_filter() && mesh == o->mesh_filter()->mesh.get()) {
        auto copy = std::make_shared<Mesh>(*mesh);
        if (unique_uv(*copy)) {
          copies[o->id] = copy;
          mesh = copy.get();
          issue.clear();
        }
      }
      if (!issue.empty()) issues[o->id] = issue;
    }
    targets.push_back({mesh, o->world_matrix(), o->id});
  }
  Projector projector{g.world_matrix(), d.mode, d.width, d.height, d.depth, d.angle, d.offset, d.first, d.backfaces};
  if (!d.reach && !d.frozen && d.mode < 2 && targets.size() == 1 &&
      !attach(targets.front(), projector.world, d.anchor, d.status, d.backfaces)) {
    batch.failed = true;
    return;
  }
  auto patches = project(projector, targets);
  if (patches.empty()) {
    if (mf) mf->mesh.reset();
    if (d.status.empty()) d.status = "No surface hit. Check target, angle and depth.";
    return;
  }
  // The local projector faces out. Look back along its normal to read the image.
  for (auto &p : patches)
    for (auto &coord : p.mesh.uvs) coord.x = 1 - coord.x;
  if (!uv) {
    overlay(g, layer, patches);
  } else {
    std::vector<Patch> fallback;
    std::string names;
    for (auto &p : patches) {
      auto &slots = scene.find(p.id)->mesh_renderer()->materials;
      auto &why = issues[p.id];
      if (p.host_uv.size() != p.mesh.corner_verts.size()) why = "Missing UVs.";
      for (size_t f = 0; f < p.mesh.face_count(); ++f) {
        size_t index = p.mesh.material_of(f);
        if (index >= slots.size()) {
          if (index || !slots.empty()) why = "Missing material slot.";
          continue;
        }
        auto &m = slots[index];
        if (m && (m->mapping || m->axis_mode || m->tiling.x != 1 || m->tiling.y != 1 ||
                  m->offset.x || m->offset.y)) why = "Non-default material coordinates.";
      }
      if (why.empty()) continue;
      names += scene.find(p.id)->name + " (" + why + ") ";
      fallback.push_back(std::move(p));
    }
    if (!fallback.empty()) {
      std::string hits;
      for (auto &part : fallback) hits += std::to_string(part.id) + " ";
      if (hits != d.fallback_targets) d.fallback_approved = false;
      d.fallback_targets = hits;
      d.status = names;
      if (d.policy == 1 || (data_only && d.policy != 2)) {
        d.status += "Paused. Choose Generate or Skip.";
        batch.failed = true;
        return;
      }
      if (d.policy == 0 && !d.fallback_approved) {
        d.needs_approval = true;
        d.status += "Approve Wrap fallback or change policy.";
        d.fallback_preview = std::make_shared<Mesh>();
        const Mat4 identity = Mat4::identity();
        for (const auto &part : fallback)
          append_patch(*d.fallback_preview, part, identity, identity);
        return;
      }
      d.status += d.policy == 2 ? "Skipped." : "Wrapped.";
    }
    for (auto &p : patches) {
      if (!issues[p.id].empty()) continue;
      if (!composite(scene, *scene.find(p.id), layer, p, copies[p.id], saved)) {
        batch.failed = true;
        return;
      }
    }
    if (!fallback.empty() && d.policy == 0) overlay(g, layer, fallback);
  }
  if (d.status.empty())
    d.status = data_only && !d.output ? "Data only. Using UV projection to preserve the surface color."
                                      : std::to_string(patches.size()) + " surface(s)";
}

void record_outputs(Scene &s) {
  for (auto &o : s.objects()) {
    auto b = o->get<DecalBase>();
    auto r = o->mesh_renderer();
    if (!b || !r) continue;
    b->generated.clear();
    b->last_output.clear();
    for (auto &m : r->materials) {
      b->generated += (m ? m->live_link_id : "-") + " ";
      b->last_output.push_back(m ? std::make_shared<Material>(*m) : nullptr);
    }
  }
}

uint64_t stamp(Scene &scene, const std::vector<GameObject *> &layers) {
  Ids tracked;
  bool all = false;
  for (auto *o : layers) {
    auto &d = *o->get<SurfaceDecal>();
    if (d.reach == 2 || d.shared) {
      all = true;
      break;
    }
    auto ids = parse_ids(d.targets);
    tracked.insert(ids.begin(), ids.end());
  }
  uint64_t h = scene.serial;
  auto mix = [&](auto v) { h = (h ^ std::hash<decltype(v)>{}(v)) * 1099511628211ULL; };
  for (auto &o : scene.objects()) {
    auto d = o->get<SurfaceDecal>();
    if (!d && (!o->mesh_renderer() || (!all && !tracked.count(o->id)))) continue;
    mix(o->id);
    mix(o->active_in_hierarchy());
    for (float x : o->world_matrix().m) mix(x);
    if (!d) {
      mix(o->evaluated_key());
      mix(o->mesh_renderer()->enabled);
      for (auto &m : o->mesh_renderer()->materials) {
        mix(m.get());
        if (m) mix(m->version);
      }
      continue;
    }
    mix(d->targets);
    mix(d->exclude);
    mix(d->mode);
    mix(d->reach);
    mix(d->output);
    mix(d->policy);
    mix(d->fallback_approved);
    mix(d->resolution);
    mix(d->layer);
    for (bool b : {d->enabled, d->frozen, d->shared, d->first, d->backfaces, d->generate, d->visible}) mix(b);
    for (float x : {d->width, d->height, d->depth, d->angle, d->offset, d->opacity, d->strength}) mix(x);
    for (int i = 0; i < 8; ++i) {
      mix(d->maps[i].path);
      mix(d->channels[i]);
    }
  }
  return h;
}
} // namespace

void Editor::decal_refresh(bool force) {
  std::vector<GameObject *> layers;
  bool restore_needed = false;
  for (auto &o : scene_->objects()) {
    if (o->get<SurfaceDecal>()) layers.push_back(o.get());
    if (o->get<DecalBase>()) restore_needed = true;
  }
  if (layers.empty() && !restore_needed) {
    decal_key_ = 0;
    decal_dirty_ = false;
    return;
  }
  uint64_t key = stamp(*scene_, layers);
  if (decal_key_ != key || decal_scene_ != scene_.get()) {
    decal_scene_ = scene_.get();
    if (!decal_dirty_) decal_due_ = clock_now() + .1;
    decal_dirty_ = true;
    decal_key_ = key;
  }
  if (!decal_dirty_) return;
  if (!force && clock_now() < decal_due_) {
    ui_.redraw = true;
    return;
  }
  std::stable_sort(layers.begin(), layers.end(), [](GameObject *a, GameObject *b) {
    return a->get<SurfaceDecal>()->layer < b->get<SurfaceDecal>()->layer;
  });
  auto batch = layers.empty() ? nullptr : layers[0]->get<SurfaceDecal>()->preview;
  if (batch) {
    batch->wait = force;
    if (!batch->poll()) {
      ui_.redraw = true;
      return;
    }
  }
  if (!batch || batch->key != key) batch = std::make_shared<DecalPreviewBatch>();
  batch->key = key;
  batch->cursor = 0;
  batch->verified.clear();
  batch->pending = batch->failed = false;
  batch->wait = force;
  // Hold only published outputs. Never expose a half-built material stack.
  struct Snapshot {
    GameObject *object;
    MeshPtr mesh;
    Slots slots;
    bool enabled;
    std::shared_ptr<DecalBase> base;
  };
  std::vector<Snapshot> previous;
  for (auto &o : scene_->objects()) {
    auto b = o->get<DecalBase>();
    if (!b && !o->get<SurfaceDecal>()) continue;
    auto r = o->mesh_renderer();
    auto f = o->mesh_filter();
    previous.push_back({o.get(), f ? f->mesh : nullptr, r ? r->materials : Slots{}, r && r->enabled,
                        b ? std::make_shared<DecalBase>(*b) : nullptr});
  }
  Saved saved;
  restore(*scene_, saved);
  auto folder = fs::join(assets_dir_, "Textures/Decals");
  Ids held;
  for (auto *o : layers) {
    batch->failed = false;
    try {
      evaluate(*scene_, *o, folder, saved, *batch);
    } catch (const std::bad_alloc &) {
      o->get<SurfaceDecal>()->status = "Not enough memory. Reduce decal resolution.";
      batch->failed = true;
    } catch (const std::system_error &) {
      o->get<SurfaceDecal>()->status = "Texture job failed. Retry with a smaller resolution.";
      batch->failed = true;
    }
    if (batch->pending) break;
    auto &d = *o->get<SurfaceDecal>();
    if (!batch->failed && !d.needs_approval) continue;
    // A blocked layer may hold its own hosts, never unrelated decals.
    held.insert(o->id);
    const auto explicit_hosts = parse_ids(d.targets);
    for (auto &state : previous) {
      if (!state.base) continue;
      auto &base = *state.base;
      auto *host = state.object;
      if (base.layers.empty()) {
        // Legacy scenes have only the final bake and the authored targets.
        if ((d.output || d.maps[0].empty() || !d.channels[0]) &&
            (explicit_hosts.count(host->id) || d.reach == 2 || d.shared)) held.insert(host->id);
        continue;
      }
      if (!parse_ids(base.layers).count(o->id)) continue;
      // Recover only this prefix, then let later layers recompose normally.
      auto *r = host->mesh_renderer();
      auto *current = host->get<DecalBase>();
      auto before = current ? current->layers : std::string();
      auto prefix = before + std::to_string(o->id) + " ";
      if (!r || base.layers.compare(0, prefix.size(), prefix) != 0) {
        d.status += " Layer order changed. Restore the image to rebuild this layer.";
        continue;
      }
      const size_t offset = parse_ids(before).size() * state.slots.size();
      if (base.layers != prefix && offset + state.slots.size() > base.prefixes.size()) {
        held.insert(host->id);
        continue;
      }
      auto *recovered = current ? current : host->add<DecalBase>();
      *recovered = base;
      recovered->layers = prefix;
      recovered->prefixes.resize(std::min(offset, base.prefixes.size()));
      if (base.layers == prefix) r->materials = state.slots;
      else r->materials.assign(base.prefixes.begin() + offset, base.prefixes.begin() + offset + state.slots.size());
      if (host->mesh_filter()) host->mesh_filter()->mesh = state.mesh;
    }
    for (auto &host : scene_->objects()) {
      auto b = host->get<DecalBase>();
      if (!b || !parse_ids(b->layers).count(o->id)) continue;
      if (!saved.count(host.get())) held.insert(host->id);
    }
  }
  if (!layers.empty()) layers[0]->get<SurfaceDecal>()->preview = batch->pending ? batch : nullptr;
  if (batch->pending || !held.empty()) {
    for (auto &o : scene_->objects()) {
      if (!batch->pending && !held.count(o->id)) continue;
      auto b = o->get<DecalBase>();
      if (!b) continue;
      if (auto r = o->mesh_renderer()) r->materials = b->materials;
      if (b->original && o->mesh_filter()) o->mesh_filter()->mesh = b->original;
      o->remove_component(b);
    }
    for (auto &state : previous) {
      auto o = state.object;
      if (!batch->pending && !held.count(o->id)) continue;
      if (auto f = o->mesh_filter()) f->mesh = state.mesh;
      if (auto r = o->mesh_renderer()) {
        r->materials = std::move(state.slots);
        r->enabled = state.enabled;
      }
      if (state.base) *o->add<DecalBase>() = *state.base;
    }
  }
  if (!batch->pending) record_outputs(*scene_);
  decal_key_ = stamp(*scene_, layers);
  batch->key = decal_key_;
  decal_dirty_ = batch->pending;
  if (decal_dirty_) ui_.redraw = true;
}
} // namespace bl
