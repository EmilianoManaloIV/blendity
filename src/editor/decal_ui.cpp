// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "../scene/decal_state.h"
#include "../scene/decal_attachment.h"
#include "../scene/decal_projection.h"
#include "../scene/raycast.h"
#include "../../extern/fast_float/fast_float.h"

#include <algorithm>
#include <charconv>
#include <sstream>

namespace bl {
namespace {
const char *const modes[] = {"Planar", "Surface Conforming", "Cylindrical", "Spherical"};
const char *const policies[] = {"Preview fallback", "Pause placement", "Skip incompatible"};
const char *const outputs[] = {"Wrapped Mesh", "UV Texture"};
const char *const reaches[] = {"Single Object", "Selected Objects", "Volume"};
const char *const map_names[] = {"Image", "Opacity Map", "Normal Map", "Roughness Map",
                             "Metallic Map", "Occlusion Map", "Height Map", "Emission Map"};
const char *const enables[] = {"Use Color", "Use Opacity", "Use Normal", "Use Roughness",
                                "Use Metallic", "Use Occlusion", "Use Height", "Use Emission"};

int channel_of(const std::string &s) {
  const std::string name = to_lower(s);
  if (name == "image" || name == "base") return 0;
  if (name == "occlusion") return 5;
  const char *const keys[] = {"color", "opacity", "normal", "roughness", "metallic", "ao", "height", "emission"};
  for (int i = 0; i < 8; ++i)
    if (name == keys[i]) return i;
  return -1;
}

int mode_of(const std::string &s) {
  const std::string name = to_lower(s);
  for (int i = 0; i < 4; ++i)
    if (name == to_lower(modes[i])) return i;
  if (name == "conform" || name == "surface") return 1;
  if (name == "cylinder") return 2;
  if (name == "sphere") return 3;
  return -1;
}

// The bundled parser supports floating-point numbers on older libc++ and
// follows the same locale-independent syntax as std::from_chars.
template <class T>
bool number(const std::string &s, T &value, double low, double high) {
  const auto end = s.data() + s.size();
  const auto parsed = fast_float::from_chars(s.data(), end, value);
  return parsed.ec == std::errc{} && parsed.ptr == end && finite_bits(value) && value >= low && value <= high;
}

// The token has already passed the decimal grammar and range checks. A
// nonzero digit must land on or to the left of the shifted decimal point.
bool whole_decimal(const std::string &s) {
  const size_t exponent_at = s.find_first_of("eE");
  const size_t end = exponent_at == std::string::npos ? s.size() : exponent_at;
  const size_t last = s.find_last_of("123456789", end - 1);
  if (last == std::string::npos) return true;  // Zero with any exponent.
  const size_t dot = s.find('.');
  const size_t point = dot == std::string::npos ? end : dot;
  const int64_t places = last < point ? -int64_t(point - last - 1) : int64_t(last - point);
  int64_t exponent = 0;
  if (exponent_at != std::string::npos) {
    const char *first = s.data() + exponent_at + 1;
    if (*first == '+') ++first;
    const auto result = std::from_chars(first, s.data() + s.size(), exponent);
    if (result.ec != std::errc{}) return false;
  }
  return exponent >= places;
}

bool integer_setting(const std::string &s, int &value, int low, int high) {
  double parsed = 0;
  if (!number(s, parsed, low, high) || !whole_decimal(s)) return false;
  value = int(parsed);
  return true;
}

bool setting(const std::string &s, bool &value) {
  const std::string key = to_lower(s);
  if (key == "on" || key == "1") value = true;
  else if (key == "off" || key == "0") value = false;
  else return false;
  return true;
}

bool eligible(const GameObject &g) {
  if (g.get<SurfaceDecal>() || !g.mesh_renderer() || !g.active_in_hierarchy()) return false;
  const Mesh *mesh = g.evaluated_mesh();
  return mesh && mesh->face_count();
}

std::vector<GameObject *> from_ids(const Scene &scene, const std::string &ids) {
  std::vector<GameObject *> result;
  std::istringstream in(ids);
  uint64_t id;
  while (in >> id)
    if (auto *g = scene.find(id)) result.push_back(g);
  return result;
}

std::string to_ids(const std::vector<GameObject *> &objects) {
  std::string result;
  for (const auto *g : objects) {
    if (!result.empty()) result += " ";
    result += std::to_string(g->id);
  }
  return result;
}

bool resolve_targets(const Scene &scene, const std::vector<std::string> &args,
                     const std::vector<GameObject *> &selected, std::vector<GameObject *> &objects) {
  if (args.size() == 2) {
    for (auto *g : selected)
      if (eligible(*g)) objects.push_back(g);
    return !objects.empty();
  }
  for (size_t i = 2; i < args.size(); ++i) {
    const auto &name = args[i];
    uint64_t id = 0;
    const auto end = name.data() + name.size();
    const auto result = std::from_chars(name.data(), end, id);
    auto *g = result.ec == std::errc{} && result.ptr == end ? scene.find(id) : scene.find_by_name(name);
    if (!g || !eligible(*g)) return false;
    if (std::find(objects.begin(), objects.end(), g) == objects.end()) objects.push_back(g);
  }
  return !objects.empty();
}

Quat facing(Vec3 normal) {
  const Vec3 up = std::fabs(normal.y) > 0.99f ? Vec3(0, 0, -1) : Vec3(0, 1, 0);
  const Vec3 right = normalize(cross(up, normal));
  return quat_from_axes(right, cross(normal, right), normal);
}

int recommendation(const GameObject &g) {
  return decal::recommend({g.evaluated_mesh(), g.world_matrix(), g.id});
}

void position_decal(GameObject &decal, const GameObject &target, Vec3 point, Vec3 normal) {
  if (decal.get<SurfaceDecal>()->mode < 2) {
    decal.set_world_position(point);
    decal.set_world_rotation(facing(normal));
    return;
  }
  const Vec3 center = target.world_bounds().center();
  const Quat rotation = target.world_rotation();
  const Vec3 direction = Mat4::trs(center, rotation, Vec3(1)).inverse().point(point);
  const Quat yaw = Quat::axis_angle({0, 1, 0}, std::atan2(direction.x, direction.z));
  if (decal.get<SurfaceDecal>()->mode == 2) {
    decal.set_world_position(center + rotation.rotate({0, direction.y, 0}));
    decal.set_world_rotation(rotation * yaw);
  } else {
    const float elevation = std::atan2(direction.y, std::hypot(direction.x, direction.z));
    decal.set_world_position(center);
    decal.set_world_rotation(rotation * yaw * Quat::axis_angle({1, 0, 0}, -elevation));
  }
}

void aim_front(GameObject &decal, const std::vector<GameObject *> &targets) {
  AABB bounds;
  for (const auto *g : targets) bounds.add(g->world_bounds());
  Vec3 point = bounds.center();
  point.z = bounds.min.z;
  position_decal(decal, *targets.front(), point, {0, 0, -1});
}

std::string plane_image(const GameObject *g) {
  if (!g || g->get<SurfaceDecal>() || !g->mesh_renderer()) return {};
  const auto *mesh = g->evaluated_mesh();
  const auto &materials = g->mesh_renderer()->materials;
  if (!mesh || mesh->vert_count() != 4 || materials.empty() || !materials.front()) return {};
  return materials.front()->base_map.path;
}

bool read_image(const std::string &path, float &aspect) {
  if (path.empty()) return false;
  const TexturePtr tex = resolve_texture_ref({path, false});
  if (!tex || tex->width <= 0 || tex->height <= 0) return false;
  aspect = float(tex->width) / tex->height;
  return true;
}

bool hit_surface(const Scene &scene, const Ray &ray, SceneHit &hit) {
  return scene_raycast(scene, ray.origin, normalize(ray.dir), 1e5f, hit,
                       [](const GameObject &g) { return g.get<SurfaceDecal>() != nullptr; }) &&
         hit.object && eligible(*hit.object);
}

void usage() {
  Log::warn("Decal: add or place an image path, or use plane. Select a decal for wrap, uv, freeze, auto, bake, "
            "policy preview|pause|skip, approve, target, exclude, recommend, mode, map, channel, volume, shared, opacity, layer and size.");
}

bool invertible_pose(const Mat4 &pose) {
  for (float x : pose.m)
    if (!finite_bits(x)) return false;
  const float det = dot(cross(pose.column(0), pose.column(1)), pose.column(2));
  return finite_bits(det) && std::fabs(det) > 1e-30f;
}

void retain_visible_wrap(GameObject &owner, const Mat4 &before) {
  auto *filter = owner.mesh_filter();
  auto *renderer = owner.mesh_renderer();
  if (!filter || !filter->mesh || !filter->mesh->face_count() || !renderer || !renderer->enabled) return;
  const Mat4 after = owner.world_matrix();
  if (std::equal(before.m, before.m + 16, after.m) || !invertible_pose(before) || !invertible_pose(after)) return;

  // Until the next projection lands, the old patch must still draw at its original world position.
  // Copy without render caches so Undo and any renderer holding the old mesh keep their original data.
  const Mat4 positions = after.inverse() * before;
  const Mat4 normals = (before.inverse() * after).transposed();
  auto patch = mesh_copy_bare(*filter->mesh);
  for (auto &v : patch->positions) {
    v = positions.point(v);
    if (!finite_bits(v.x) || !finite_bits(v.y) || !finite_bits(v.z)) return;
  }
  for (auto &n : patch->custom_normals) {
    const Vec3 transformed = normals.dir(n);
    const float size = length(transformed);
    if (!finite_bits(size) || size < 1e-20f) return;
    n = transformed / size;
  }
  patch->touch();
  filter->mesh = std::move(patch);
}

void reaim_projection(SurfaceDecal &d, int old_mode) {
  auto *owner = d.owner;
  if (!owner || !owner->scene || d.reach == 2) return;
  auto objects = from_ids(*owner->scene, d.targets);
  if (objects.empty()) return;
  if (!d.reach) objects.resize(1);
  if (objects.size() > 1) return aim_front(*owner, objects);
  const auto &target = *objects.front();
  if (!eligible(target)) return;
  if (d.mode >= 2) {
    // A frozen wrap holds the last visible patch even if the host moves again.
    const auto *patch = owner->mesh_filter();
    if (d.frozen && patch && patch->mesh && patch->mesh->face_count())
      return position_decal(*owner, target, owner->world_bounds().center(), {});
    Mat4 pose = owner->world_matrix();
    if (!d.frozen && !d.anchor.empty() &&
        !decal::attach({target.evaluated_mesh(), target.world_matrix(), target.id},
                       pose, d.anchor, d.status, d.backfaces)) {
      d.mode = old_mode;
      Log::warn("Decal '%s': %s", owner->name.c_str(), d.status.c_str());
      return;
    }
    position_decal(*owner, target, pose.translation(), {});
    return;
  }
  // Start outside the target so the ray reaches the marked side first.
  const AABB bounds = target.world_bounds();
  const Vec3 point = owner->world_position();
  const Vec3 outward = owner->world_rotation().rotate({0, 0, 1});
  const float distance = length(bounds.extent()) + length(point - bounds.center());
  SceneHit hit;
  if (scene_raycast(*owner->scene, point + outward * distance, -outward, 2 * distance, hit,
                    [&](const GameObject &g) { return &g != &target; }))
    position_decal(*owner, target, hit.point, hit.normal);
  else aim_front(*owner, objects);
}
}  // namespace

void SurfaceDecal::projection_edited(int old_mode) {
  if (owner && (old_mode >= 2) != (mode >= 2)) {
    const Mat4 before = owner->world_matrix();
    reaim_projection(*this, old_mode);
    // UV output can also have an enabled renderer for an approved wrapped fallback.
    retain_visible_wrap(*owner, before);
  }
  if (old_mode == mode) return;
  frozen = false;
  anchor.clear();
  fallback_approved = false;
}

void SurfaceDecal::reflect(Reflector &r) {
  r.texture("Image", maps[0]);
  r.help("Choose the source image. Its alpha controls the transparent edge.");
  const int old_mode = mode;
  r.enumeration("Projection", mode, modes, 4);
  if (r.inspector()) projection_edited(old_mode);
  r.help("Use Planar for flat panels, Surface Conforming for uneven surfaces, Cylindrical for columns or Spherical for domes.");
  const int old_output = output;
  r.enumeration("Output", output, outputs, 2);
  if (r.inspector() && old_output != output) {
    frozen = false;
    generate = false;
    fallback_approved = false;
  }
  r.help("Wrapped Mesh adds a transparent surface. UV Texture composites an editable layer into the target material.");
  if (output || r.all_fields()) {
    const int old_policy = policy;
    r.enumeration("Compatibility", policy, policies, 3);
    if (r.inspector() && old_policy != policy) fallback_approved = false;
    r.help("When a surface cannot use the UV decal, preview a wrapped mesh, pause the whole placement or skip only that surface.");
  }
  const int old_reach = reach;
  r.enumeration("Targets", reach, reaches, 3);
  if (r.inspector() && old_reach != reach) {
    fallback_approved = false;
    anchor.clear();
  }
  r.help("Choose one object, the selected objects or all eligible surfaces inside the projection volume.");
  r.field("Width", width, 0.01f, 0.001f, 100000.0f);
  r.help("Width in metres. For a full cylindrical wrap use the circumference.");
  r.field("Height", height, 0.01f, 0.001f, 100000.0f);
  r.help("Height in metres. Use Size or the transform handles to fit the image.");
  r.field("Opacity", opacity, 0.01f, 0.0f, 1.0f);
  r.help("Multiply the image alpha and opacity mask by this amount.");
  r.field("Visible", visible);
  r.help("Hide this decal while keeping its placement and maps.");
  if (r.group("Decal Channels", false)) {
    for (int i = 0; i < 8; ++i) {
      r.field(enables[i], channels[i]);
      r.help("Enable this channel for this decal. Turn it off to preserve the underlying material.");
      if (i) {
        r.texture(map_names[i], maps[i]);
        r.help(i == 1 ? "The red channel supplies the opacity mask." : "Choose the image for this channel.");
      }
    }
    r.field("Height Strength", strength, 0.01f, -1024.0f, 1024.0f);
    r.help("Combine height detail with the normal map for compatible export.");
  }
  r.group_end();
  if (r.group("Decal Advanced", false)) {
    r.field("Depth", depth, 0.01f, 0.001f, 100000.0f);
    r.help("Total distance along the projector normal. The center is halfway through this volume.");
    r.field("Angle Limit", angle, 1.0f, 0.0f, 180.0f);
    r.help("Reject faces tilted farther than this angle away from the projector.");
    r.field("First Surface", first);
    r.help("Stop at the nearest eligible face. Turn this off to reach deeper surfaces.");
    r.field("Include Backfaces", backfaces);
    r.help("Include triangles facing away from the projector.");
    r.field("Surface Offset", offset, 0.0001f, 0.0f, 1.0f);
    r.help("Move the wrapped surface slightly outward to avoid depth flicker.");
    r.samples("Resolution", resolution, 16, 4096);
    r.help("Output texture size in pixels per side. Larger maps need more memory.");
    r.field("Shared Material", shared);
    r.help("Apply projected layers to every user of the material. Leave off to isolate the targets.");
    r.field("Layer", layer, -10000, 10000);
    r.help("Higher layers appear on top when projected decals overlap.");
    const std::string previous_exclusions = exclude;
    r.text("Excluded IDs", exclude);
    if (r.inspector() && previous_exclusions != exclude) fallback_approved = false;
    r.help("Space-separated object IDs to skip. Use Exclude Selection to fill this list.");
  }
  r.group_end();
  if (r.all_fields()) {
    r.text("Target IDs", targets);
    r.text("Surface Anchor", anchor);
    r.field("Fallback Approved", fallback_approved);
    r.text("Fallback Targets", fallback_targets);
    r.field("Frozen", frozen);
    r.field("Generate UVs", generate);
  }
}

namespace {

GameObject *new_decal(Scene &scene, const std::string &path, float aspect,
                      const std::vector<GameObject *> &targets, const SceneHit *hit = nullptr) {
  if (targets.empty()) return nullptr;
  const std::string base = "Decal " + fs::stem(path);
  std::string name = base;
  for (int i = 1; scene.find_by_name(name); ++i) name = base + strprintf(".%03d", i);
  GameObject *g = scene.create(name);
  auto *decal = g->add<SurfaceDecal>();
  decal->maps[0].path = path;
  for (int i = 1; i < 7; ++i) decal->maps[i].non_color = true;
  decal->height = std::clamp(1.0f / aspect, 0.001f, 100000.0f);
  decal->targets = to_ids(targets);
  decal->reach = targets.size() > 1 ? 1 : 0;
  decal->mode = targets.size() == 1 ? recommendation(*targets.front()) : 0;
  if (hit) position_decal(*g, *targets.front(), hit->point, hit->normal);
  else aim_front(*g, targets);
  return g;
}

bool change_settings(SurfaceDecal &d, const std::vector<std::string> &args) {
  const auto &op = args[1];
  if (op == "policy" && args.size() == 3) {
    const auto name = to_lower(args[2]);
    if (name == "preview") d.policy = 0;
    else if (name == "pause") d.policy = 1;
    else if (name == "skip") d.policy = 2;
    else return false;
    d.fallback_approved = false;
    return true;
  }
  if (args.size() == 2) {
    if (op == "uv" || op == "wrap" || op == "generate") {
      d.output = op == "wrap" ? 0 : 1;
      d.generate = op == "generate";
      d.fallback_approved = false;
      d.frozen = false;
    } else if (op == "freeze" || op == "auto") d.frozen = op == "freeze";
    else if (op == "shared") d.shared = !d.shared;
    else if (op == "volume") {
      d.reach = 2;
      d.fallback_approved = false;
      d.anchor.clear();
    }
    else if (op == "bake") return true;
    else return false;
    return true;
  }
  if (op == "size" && (args.size() == 3 || args.size() == 4)) {
    float width, height = d.height;
    if (!number(args[2], width, 0.001f, 100000.0f)) return false;
    if (args.size() == 4 && !number(args[3], height, 0.001f, 100000.0f)) return false;
    if (args.size() == 3 && d.width > 0) height = std::clamp(d.height * width / d.width, 0.001f, 100000.0f);
    d.width = width;
    d.height = height;
    return true;
  }
  if (op == "channel" && args.size() == 4) {
    const int index = channel_of(args[2]);
    return index >= 0 && setting(args[3], d.channels[index]);
  }
  if (args.size() != 3) return false;
  if (op == "shared") return setting(args[2], d.shared);
  if (op == "visible") return setting(args[2], d.visible);
  if (op == "first") return setting(args[2], d.first);
  if (op == "backfaces") return setting(args[2], d.backfaces);
  float value = 0;
  if (op == "opacity" && number(args[2], value, 0, 1)) d.opacity = value;
  else if (op == "depth" && number(args[2], value, 0.001f, 100000.0f)) d.depth = value;
  else if (op == "angle" && number(args[2], value, 0, 180)) d.angle = value;
  else if (op == "layer") return integer_setting(args[2], d.layer, -10000, 10000);
  else if (op == "resolution") return integer_setting(args[2], d.resolution, 16, 4096);
  else return false;
  return true;
}
}  // namespace

void Editor::decal_browse() {
  if (playing_ || edit_mode_) {
    Log::warn("Leave Play or Edit Mode before placing a decal.");
    return;
  }
  std::string path;
  const std::vector<platform::FileFilter> filters{{"Images", {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".exr", ".hdr"}}};
  const auto result = pick_open_path("Choose a Decal Image", assets_dir_, filters, path);
  if (result == PathPick::Chosen) decal_command({"decal", "place", path});
  if (result == PathPick::Unavailable) picker_unavailable("Decal");
}

void Editor::decal_command(const std::vector<std::string> &input) {
  if (playing_ || edit_mode_) {
    Log::warn("Leave Play or Edit Mode before editing a decal.");
    return;
  }
  if (input.size() < 2) return usage();
  auto args = input;
  const std::string op = args[1] = to_lower(args[1]);
  GameObject *g = active_object();
  auto *d = g ? g->get<SurfaceDecal>() : nullptr;
  if (op == "cancel") {
    decal_pending_.clear();
    decal_pick_id_ = 0;
    ui_.redraw = true;
    return;
  }
  if (op == "browse") return decal_browse();
  if (op == "clear-exclusions") return decal_command({"decal", "exclude", "none"});
  if (op == "plane" && args.size() == 2) {
    const std::string path = plane_image(g);
    if (path.empty()) return Log::warn("Select an image plane with a source texture first.");
    return decal_command({"decal", "place", path});
  }
  if (op == "place" && args.size() == 2 && d) {
    ui_.focus_release();
    decal_pending_.clear();
    decal_pick_id_ = g->id;
    ui_.redraw = true;
    return;
  }
  if ((op == "add" || op == "place") && args.size() == 3) {
    float aspect;
    if (!read_image(args[2], aspect)) return Log::warn("Choose a readable image for the decal.");
    if (op == "place") {
      ui_.focus_release();
      decal_pending_ = args[2];
      decal_pick_id_ = 0;
      ui_.redraw = true;
      return;
    }
    std::vector<GameObject *> targets;
    for (auto *target : selected_objects(false))
      if (eligible(*target)) targets.push_back(target);
    if (targets.empty()) return Log::warn("Select a surface first, or choose Place Decal and click a surface.");
    std::string path = resolve_asset_path(args[2]);
    if (!assets_dir_.empty() && make_asset_relative(path) == path) path = keep_in_references(path);
    g = new_decal(*scene_, make_asset_relative(path), aspect, targets);
    select(g->id);
  } else if (!d) {
    return Log::warn("Select a decal first. Use Create > Decal... to place a new image.");
  } else if (op == "approve" && args.size() == 2) {
    if (!d->needs_approval || d->policy != 0) return Log::warn("There is no wrapped fallback to approve.");
    d->fallback_approved = true;
  } else if (op == "target" || op == "exclude") {
    std::vector<GameObject *> targets;
    if (op == "exclude" && args.size() == 3 && to_lower(args[2]) == "none") d->exclude.clear();
    else if (!resolve_targets(*scene_, args, selected_objects(false), targets))
      return Log::warn("Choose one or more surface objects by name or ID.");
    else if (op == "exclude") d->exclude = to_ids(targets);
    else {
      d->targets = to_ids(targets);
      d->reach = targets.size() > 1 ? 1 : 0;
      d->frozen = false;
      d->anchor.clear();
      aim_front(*g, targets);
    }
    d->fallback_approved = false;
  } else if (op == "mode" || op == "recommend") {
    const auto targets = from_ids(*scene_, d->targets);
    if (targets.empty() || !eligible(*targets.front())) return Log::warn("Pick a surface before choosing a projection.");
    int mode = -1;
    if (op == "recommend" && args.size() == 2) mode = targets.size() == 1 ? recommendation(*targets.front()) : 0;
    if (op == "mode" && args.size() == 3) mode = mode_of(args[2]);
    if (mode < 0) return usage();
    const bool change_origin = (d->mode >= 2) != (mode >= 2);
    d->mode = mode;
    d->frozen = false;
    d->anchor.clear();
    d->fallback_approved = false;
    if (change_origin) aim_front(*g, targets);
  } else if (op == "map" && args.size() == 4) {
    const int index = channel_of(args[2]);
    if (index < 0) return usage();
    std::string path;
    if (to_lower(args[3]) != "none") {
      float aspect;
      if (!read_image(args[3], aspect)) return Log::warn("Choose a readable image for the map.");
      path = resolve_asset_path(args[3]);
      if (!assets_dir_.empty() && make_asset_relative(path) == path) path = keep_in_references(path);
      path = make_asset_relative(path);
    }
    d->maps[index] = {path, index > 0 && index < 7};
  } else if (!change_settings(*d, args)) {
    return usage();
  }
  decal_pending_.clear();
  decal_pick_id_ = 0;
  decal_dirty_ = true;
  decal_refresh(!jobs_async() || op == "bake");
  mark_changed(op == "add" ? "Add Decal" : op == "bake" ? "Bake Decal" : "Edit Decal");
}

bool Editor::decal_pick(const Recti &view) {
  if (!decal_pick_id_ && decal_pending_.empty()) return false;
  auto &in = ui_.in;
  GameObject *g = decal_pick_id_ ? scene_->find(decal_pick_id_) : nullptr;
  if (in.key_pressed[platform::KEY_ESCAPE] || playing_ || edit_mode_ ||
      (decal_pick_id_ && (!g || !g->get<SurfaceDecal>()))) {
    decal_pending_.clear();
    decal_pick_id_ = 0;
    ui_.redraw = true;
    return true;
  }
  if (!scene_hovered_ || in.alt()) return false;
  ui_.cursor = platform::Cursor::Hand;
  const bool enter = in.key_pressed[platform::KEY_ENTER] && !ui_.wants_keyboard() && !ui_.any_popup_open();
  if (!in.pressed[0] && !enter) return true;
  if (enter) in.key_pressed[platform::KEY_ENTER] = false;
  else ui_.consume_click();
  SceneHit hit;
  const Ray ray = scene_r3d_.screen_ray(float(in.mx - view.x) + 0.5f, float(in.my - view.y) + 0.5f);
  if (!hit_surface(*scene_, ray, hit)) {
    Log::warn("Click a mesh or a Blockout surface, or press Escape to cancel.");
    return true;
  }
  auto *target = scene_->find(hit.object->id);
  if (!target) return true;
  if (g) {
    auto *d = g->get<SurfaceDecal>();
    d->targets = std::to_string(target->id);
    d->anchor.clear();
    d->fallback_approved = false;
    d->reach = 0;
    d->frozen = false;
    position_decal(*g, *target, hit.point, hit.normal);
  } else {
    float aspect;
    if (!read_image(decal_pending_, aspect)) {
      Log::warn("The chosen image is missing. Choose another decal image.");
      decal_pending_.clear();
      return true;
    }
    std::string path = resolve_asset_path(decal_pending_);
    if (!assets_dir_.empty() && make_asset_relative(path) == path) path = keep_in_references(path);
    g = new_decal(*scene_, make_asset_relative(path), aspect, {target}, &hit);
  }
  decal_pending_.clear();
  decal_pick_id_ = 0;
  select(g->id);
  decal_dirty_ = true;
  decal_refresh(!jobs_async());
  mark_changed("Place Decal");
  return true;
}

void Editor::decal_preview(const Recti &view) {
  const bool picking = decal_pick_id_ || !decal_pending_.empty();
  const GameObject *g = decal_pick_id_ ? scene_->find(decal_pick_id_) : active_object();
  const SurfaceDecal *d = g ? g->get<SurfaceDecal>() : nullptr;
  if (!picking && (!d || !d->visible || playing_)) return;
  auto &u = ui_;
  Mat4 world;
  float width = d ? d->width : 1.0f, height = d ? d->height : 1.0f, depth = d ? d->depth : 0.5f;
  if (picking) {
    const char *title = "Click or press Enter to place. Esc cancels.";
    if (u.font.text_width(title) + u.px(16) > view.w) title = "Enter to place. Esc cancels.";
    int w = std::min(view.w, u.font.text_width(title) + u.px(16));
    Recti label{view.x + (view.w - w) / 2, view.y + u.px(8), w, u.row_h() + u.px(4)};
    u.canvas.fill_rect(label, u.theme.panel);
    u.label(label, title, u.theme.text, ui::Align::Center);
    if (!scene_hovered_) return;
    const Ray ray = scene_r3d_.screen_ray(float(u.in.mx - view.x) + 0.5f, float(u.in.my - view.y) + 0.5f);
    SceneHit hit;
    if (!hit_surface(*scene_, ray, hit)) return;
    world = Mat4::trs(hit.point, facing(hit.normal), Vec3(1));
    if (!decal_pick_id_) {
      width = 1.0f;
      TexturePtr tex = texture_cached(resolve_asset_path(decal_pending_), true);
      height = tex && tex->width > 0 ? float(tex->height) / tex->width : 1.0f;
    }
  } else world = g->world_matrix();

  const uint32_t color = Color::hex(0x44D6EA, 240);
  auto world_line = [&](Vec3 a, Vec3 b, uint32_t ink) {
    Vec2 p, q;
    float z;
    if (!scene_r3d_.project(a, p, z) || !scene_r3d_.project(b, q, z)) return;
    // The dark edge keeps the outline visible on white, cyan and unlit surfaces.
    u.canvas.line(p.x + view.x, p.y + view.y, q.x + view.x, q.y + view.y, Color::hex(0x101820), 3.5f);
    u.canvas.line(p.x + view.x, p.y + view.y, q.x + view.x, q.y + view.y, ink, 1.5f);
  };
  auto line = [&](Vec3 a, Vec3 b) { world_line(world.point(a), world.point(b), color); };
  u.canvas.push_clip(view);
  if (!picking && d->needs_approval && d->fallback_preview) {
    const auto &mesh = *d->fallback_preview;
    // Limit the overlay to a representative set of faces on dense surfaces.
    const size_t step = std::max<size_t>(1, (mesh.face_count() + 1023) / 1024);
    for (size_t f = 0; f < mesh.face_count(); f += step) {
      const auto *v = mesh.face_verts(f);
      const size_t count = mesh.face_size(f);
      for (size_t i = 0; i < count; ++i)
        world_line(mesh.positions[v[i]], mesh.positions[v[(i + 1) % count]], Color::hex(0xFFCE55));
    }
  }
  const Vec3 half(width * 0.5f, height * 0.5f, depth * 0.5f);
  for (int i = 0; i < 8; ++i) {
    Vec3 a(i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z);
    for (int axis = 0; axis < 3; ++axis) {
      if (i & (1 << axis)) continue;
      Vec3 b = a;
      b[axis] = half[axis];
      line(a, b);
    }
  }
  line({0, 0, 0}, {0, 0, depth});
  u.canvas.pop_clip();
}

void Editor::decal_inspector(GameObject &g, ui::Layout &lay) {
  auto *d = g.get<SurfaceDecal>();
  auto &u = ui_;
  if (!d) {
    if (plane_image(&g).empty() || edit_mode_ || playing_) return;
    if (u.button(lay.row(), "Decal from Image Plane")) decal_command({"decal", "plane"});
    u.tooltip("Use this plane's image. Click the receiving surface, or press Escape to cancel.");
    return;
  }
  auto message = [&](const std::string &text, uint32_t color) {
    for (auto span : u.wrap_lines(text, std::max(1, lay.area.w - lay.indent)))
      u.label(lay.row(), text.substr(span.first, span.second - span.first), color);
  };
  auto action = [&](const char *label, const char *op, const char *tip) {
    if (u.button_enabled(lay.row(), label, !playing_ && !edit_mode_, "Leave Play or Edit Mode to edit the decal.")) {
      const auto id = g.id;
      defer([this, id, op] {
        if (active_ == id && scene_->find(id)) decal_command({"decal", op});
      });
    }
    u.tooltip(tip);
  };
  const auto targets = from_ids(*scene_, d->targets);
  std::string label = d->reach == 2 ? "All eligible surfaces in the volume" : "";
  if (d->reach != 2) {
    for (const auto *target : targets) {
      if (!label.empty()) label += ", ";
      label += target->name;
      if (!d->reach) break;
    }
  }
  message(label.empty() ? "Pick a surface to place this decal." : label, u.theme.text_dim);
  if (!d->status.empty()) message(d->status, u.theme.text);
  if (d->needs_approval && d->policy == 0 && !d->fallback_approved) {
    message("Preview only. Approve the wrapped fallback or change Compatibility.", u.theme.text_bright);
    action("Approve fallback", "approve", "Apply the previewed wrapped mesh to the listed surfaces.");
  }
  action("Pick Surface", "place", "Point at a new surface in Scene. Click or press Enter to place. Escape cancels.");
  if (d->output == 0) {
    action(d->frozen ? "Auto Conform" : "Freeze", d->frozen ? "auto" : "freeze",
           d->frozen ? "Follow changes to the target shape again." : "Keep the current shape as the target changes.");
    action("Project to UV", "uv", "Composite an editable layer into the target's texture. Check UVs before using this mode.");
  } else {
    action("Wrapped Mesh", "wrap", "Use a transparent surface with its own UVs. The target texture stays intact.");
    action("Generate UVs", "generate", "Build a unique layout on an editable mesh copy. For a tiled Blockout, use Wrapped Mesh or convert it first.");
    action("Bake", "bake", "Refresh the flattened texture for export and retain the editable layers.");
  }
  action("Recommend", "recommend", "Choose a projection based on the target's shape. You can override it under Projection.");
  if (selection_.size() > 1) {
    action("Use Selection", "target", "Project across the selected surfaces, keeping the decal as one object.");
    action("Exclude Selection", "exclude", "Skip the selected surfaces inside this decal's volume.");
  }
  if (!d->exclude.empty()) action("Clear Exclusions", "clear-exclusions", "Allow all eligible surfaces in the selected targets or volume.");
}

}  // namespace bl
