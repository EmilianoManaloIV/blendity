// SPDX-License-Identifier: GPL-2.0-or-later
// Opt-in editor workload. Each projector has one surface and a 32 px mark.
// Direct component creation avoids timing an Undo snapshot for every placement.
#include "../src/scene/decal_state.h"

namespace decal_stress {
struct Pair {
  uint64_t wall, decal;
  MeshPtr mesh;
  MaterialPtr material;
  uint64_t version = 0;
};

static MeshPtr quad() {
  auto m = std::make_shared<Mesh>();
  m->positions = {{-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}};
  const uint32_t corners[] = {0, 1, 2, 3};
  const Vec2 uv[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  m->add_face(corners, 4, uv, 0);
  return m;
}

static Pair place(Scene &scene, int i, bool uv, const std::string &image) {
  const Vec3 center(float(i % 32) * 3, float(i / 32) * 3, 0);
  auto *wall = scene.create("Panel " + std::to_string(i));
  wall->set_local_position(center);
  wall->add<MeshFilter>()->mesh = quad();
  wall->add<MeshRenderer>()->materials = {make_material("Panel", {0.2f, 0.4f, 0.6f})};
  auto *g = scene.create("Mark " + std::to_string(i));
  g->set_local_position(center);
  auto *d = g->add<SurfaceDecal>();
  d->targets = std::to_string(wall->id);
  d->maps[0].path = image;
  d->resolution = 32;
  d->output = uv ? 1 : 0;
  return {wall->id, g->id, {}, {}, 0};
}

static bool valid_geometry(const Mesh &m) {
  if (!m.face_count() || !m.has_uvs()) return false;
  for (uint32_t v : m.corner_verts)
    if (v >= m.positions.size()) return false;
  for (const auto &v : m.positions)
    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) return false;
  for (const auto &uv : m.uvs)
    if (!std::isfinite(uv.x) || !std::isfinite(uv.y)) return false;
  return true;
}

static bool valid_pair(const Scene &scene, Pair &pair, bool uv, bool repeat) {
  const auto *wall = scene.find(pair.wall);
  const auto *g = scene.find(pair.decal);
  if (!wall || !g || !g->get<SurfaceDecal>() || !wall->mesh_renderer()) return false;
  const auto *overlay = g->mesh_filter();
  if (uv && overlay && overlay->mesh && overlay->mesh->face_count()) return false;
  if (!uv && !wall->mesh_renderer()->main_material().base_map.empty()) return false;
  const auto *target = uv ? wall : g;
  const auto *renderer = target->mesh_renderer();
  const auto *filter = target->mesh_filter();
  if (!filter || !filter->mesh || !renderer || renderer->materials.size() != 1) return false;
  const auto &mat = renderer->materials[0];
  if (!mat || mat->base_map.empty() || !valid_geometry(*filter->mesh)) return false;
  if (!uv && mat->surface != int(MaterialSurface::Transparent)) return false;
  if (!fs::exists(resolve_asset_path(mat->base_map.path))) return false;
  if (repeat) return pair.material == mat && pair.mesh == filter->mesh && pair.version == filter->mesh->version;
  pair.mesh = filter->mesh;
  pair.version = pair.mesh->version;
  pair.material = mat;
  return true;
}

static int run(Report &rep, int count, bool uv, const std::string &image) {
  Editor ed;
  ed.init_headless(640, 400);
  ed.scene().clear();
  std::vector<Pair> pairs;
  pairs.reserve(count);
  for (int i = 0; i < count; ++i) pairs.push_back(place(ed.scene(), i, uv, image));
  const auto name = std::string("StressDecals") + (uv ? "UV" : "Wrap") + std::to_string(count);
  int problems = 0;
  const double first = time_ms([&] { ed.command("save " + name); });
  for (auto &pair : pairs) problems += !valid_pair(ed.scene(), pair, uv, false);
  const double second = time_ms([&] { ed.command("save"); });
  int replaced = 0;
  for (auto &pair : pairs) replaced += !valid_pair(ed.scene(), pair, uv, true);
  Scene loaded;
  std::string error;
  if (ed.scene().path.empty() || !load_scene(ed.scene().path, loaded, error)) ++problems;
  else for (auto &pair : pairs) problems += !valid_pair(loaded, pair, uv, false);
  rep.row({uv ? "UV" : "Wrap", std::to_string(count), f2(first), f2(second),
           std::to_string(replaced), std::to_string(problems)});
  return problems + replaced;
}
static int stack(Report &rep, int resolution, const std::string &image) {
  Editor ed;
  ed.init_headless(640, 400);
  ed.scene().clear();
  auto pair = place(ed.scene(), 0, true, image);
  auto *source = ed.scene().find(pair.decal)->get<SurfaceDecal>();
  source->resolution = resolution;
  auto *upper = ed.scene().create("Weathering");
  auto *mark = upper->add<SurfaceDecal>();
  mark->targets = source->targets;
  mark->maps = source->maps;
  mark->output = mark->layer = 1;
  mark->resolution = resolution;
  mark->opacity = .4f;
  upper->set_local_position({.15f, .3f, 0});
  const double first = time_ms([&] { ed.command("save Weather" + std::to_string(resolution)); });
  int problems = !valid_pair(ed.scene(), pair, true, false);
  const double second = time_ms([&] { ed.command("save"); });
  int replaced = !valid_pair(ed.scene(), pair, true, true);
  Scene loaded;
  std::string error;
  if (!load_scene(ed.scene().path, loaded, error) || !valid_pair(loaded, pair, true, false)) ++problems;
  rep.row({"Stack " + std::to_string(resolution), "2", f2(first), f2(second),
           std::to_string(replaced), std::to_string(problems)});
  return problems + replaced;
}
// A curved, ribbed shell and a flexible sleeve share a continuous UV grid.
static MeshPtr surface(int n, bool sleeve) {
  auto mesh = std::make_shared<Mesh>();
  for (int y = 0; y <= n; ++y) {
    for (int x = 0; x <= n; ++x) {
      float u = 2.f * x / n - 1, v = 2.f * y / n - 1;
      float z = sleeve ? -.18f * u * u : -.24f * (u*u + v*v) + .035f * std::sin(13*u + 3*v);
      mesh->positions.push_back({u, v, z});
      if (!x || !y) continue;
      uint32_t a = uint32_t((y - 1) * (n + 1) + x - 1);
      const uint32_t corners[] = {a, a + 1, a + n + 2, a + n + 1};
      const Vec2 uv[] = {{float(x-1)/n, float(y-1)/n}, {float(x)/n, float(y-1)/n},
                         {float(x)/n, float(y)/n}, {float(x-1)/n, float(y)/n}};
      mesh->add_face(corners, 4, uv, 0);
    }
  }
  if (sleeve) {
    // Different motion above and below the bending joint. Keep the mark
    // centers outside the transition for an independent displacement oracle.
    std::vector<Vec3> deltas;
    for (auto pos : mesh->positions) {
      const float t = std::clamp(.5f + pos.y * 6.f, 0.f, 1.f);
      deltas.push_back(Vec3(.25f, .1f, 0) * (.5f + .5f*t*t*(3 - 2*t)));
    }
    mesh->shape_keys.push_back({"Lift", std::move(deltas)});
    mesh->touch();
  }
  return mesh;
}

static std::string ink(int index, bool green) {
  const auto name = "Assets/Textures/Production" + std::to_string(index) + ".png";
  const auto path = resolve_asset_path(name);
  std::vector<uint32_t> pixels(64 * 64, green ? 0xff00ff00u : 0xffff0000u);
  // Distinct line patterns leave a solid center for sampling.
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 64; ++x)
      if ((x + index) % 17 < 4) pixels[y * 64 + x] = 0xffffffffu;
  if (!write_png(path, pixels.data(), 64, 64, 64, true)) return {};
  texture_cache_forget(path);
  return name;
}

static bool sampled(const Material &material, bool green, bool uv, float width) {
  Bitmap bmp;
  std::string error;
  if (!load_image(resolve_asset_path(material.base_map.path), bmp, error) || bmp.rgba8.empty()) return false;
  const size_t center = 4 * (size_t(bmp.height / 2) * bmp.width + bmp.width / 2);
  const auto *p = &bmp.rgba8[center];
  if (p[green ? 1 : 0] < 220 || p[green ? 0 : 1] > 60 || p[3] < 240) return false;
  if (!uv) return true;
  // The panel is two metres wide. The strip at u=.70 enters the first
  // projector only after its width changes from .70 to .90 metres.
  const size_t strip = center + 4 * size_t(bmp.width / 5);
  const bool painted = bmp.rgba8[strip + (green ? 1 : 0)] > 220;
  return painted == (width > .8f) && bmp.rgba8[0] < 200 && bmp.rgba8[1] < 200 && bmp.rgba8[2] < 200;
}

static float projected_area(const Mesh &mesh) {
  double total = 0;
  for (size_t i = 0; i < mesh.face_count(); ++i) {
    if (mesh.face_size(i) != 3) return 0;
    const Vec2 *uv = &mesh.uvs[mesh.face_offsets[i]];
    Vec2 a = uv[1] - uv[0], b = uv[2] - uv[0];
    total += std::fabs(a.x*b.y - a.y*b.x) * .5;
  }
  return float(total);
}

struct Placement {
  Pair pair;
  bool uv, green;
  Vec3 center;
  float width;
  std::string output;
};

static int inspect(Report &rep, Scene &scene, std::vector<Placement> &marks, const char *stage,
                   bool repeat, bool reopened, Vec3 shift = {}) {
  int failures = 0;
  for (auto &m : marks) {
    auto &p = m.pair;
    auto *g = scene.find(p.decal);
    bool ok = valid_pair(scene, p, m.uv, repeat);
    if (ok) {
      if (reopened) ok = p.material->base_map.path == m.output;
      else m.output = p.material->base_map.path;
      ok = ok && sampled(*p.material, m.green, m.uv, m.width);
      if (!m.uv) {
        const auto bounds = p.mesh->bounds();
        const Vec3 center = g->world_matrix().point(bounds.center());
        const auto expected = m.center.y < 0 ? shift * .5f : shift;
        const Vec3 delta = g->world_matrix().inverse().dir(center - m.center - expected);
        ok = ok && std::fabs(projected_area(*p.mesh) - 1) < .01f &&
             std::fabs(bounds.max.x - bounds.min.x - m.width) < .002f &&
             std::fabs(delta.x) < .002f && std::fabs(delta.y) < .002f &&
             std::fabs(delta.z) < g->get<SurfaceDecal>()->depth * .5f;
      }
    }
    if (ok) continue;
    if (!failures) rep.note(std::string(stage) + " failed for mark " + std::to_string(p.decal) +
                            (g && g->get<SurfaceDecal>() ? " " + g->get<SurfaceDecal>()->status : ""));
    ++failures;
  }
  return failures;
}

static int production(Report &rep, int kind, bool quick) {
  Editor ed;
  ed.init_headless(640, 400);
  Scene &scene = ed.scene();
  scene.clear();
  const bool room = kind == 0, sleeve = kind == 2;
  const std::string name = room ? "Interior" : sleeve ? "Sleeve" : "Organic";
  const int count = quick ? 6 : room ? 48 : 24;
  const int n = quick ? 32 : sleeve ? 96 : 256;
  const auto shared = ink(0, false);
  if (shared.empty()) return 1;
  std::vector<Placement> marks;
  std::set<std::string> sources;
  size_t faces = 0;
  GameObject *host = nullptr;
  for (int i = 0; i < count; ++i) {
    const bool uv = room && i % 3 == 0;
    const bool green = i % 2 != 0;
    const auto image = green ? ink(i, true) : shared;
    if (image.empty()) return 1;
    sources.insert(image);
    if (room || !host) {
      host = scene.create(room ? "Interior surface" : name);
      auto mesh = room ? quad() : surface(n, sleeve);
      faces += mesh->face_count();
      host->add<MeshFilter>()->mesh = mesh;
      host->add<MeshRenderer>()->materials = {make_material(name, {.2f, .3f, .4f})};
      if (room) {
        // Each bay has a wall, return, floor, ceiling and two cupboard fronts.
        const int part = i % 6;
        const Vec3 positions[] = {{0,0,0}, {1,0,1}, {0,-1,1}, {0,1,1}, {-.5f,0,.25f}, {.5f,0,.25f}};
        host->set_local_position(positions[part] + Vec3(float(i/6)*3, 0, 0));
        if (part == 1) host->set_local_rotation(Quat::axis_angle({0,1,0}, -1.5707963f));
        if (part == 2 || part == 3)
          host->set_local_rotation(Quat::axis_angle({1,0,0}, part == 2 ? -1.5707963f : 1.5707963f));
        if (part >= 4) host->set_local_scale({.5f,.65f,1});
      }
    }
    auto *g = scene.create("Production mark");
    auto *d = g->add<SurfaceDecal>();
    d->resolution = quick ? 64 : 256;
    d->targets = std::to_string(host->id);
    d->maps[0].path = image;
    d->output = uv;
    d->width = d->height = room ? .7f : .18f;
    d->first = false;  // One sheet per target, including the curved shell.
    if (room) {
      g->set_local_position(host->world_matrix().translation());
      g->set_local_rotation(host->local().rotation);
    } else {
      g->set_local_position({.26f * (i%6 - 2.5f), .26f * (i/6 - 1.5f), -.09f});
    }
    marks.push_back({{host->id, g->id, {}, {}, 0}, uv, green, g->world_matrix().translation(), d->width, {}});
  }
  ed.select_object(marks.front().pair.decal);
  const double first = time_ms([&] { ed.command("decal bake"); });
  int problems = inspect(rep, scene, marks, "Initial", false, false);
  AnimationClip clip;
  auto &track = clip.track("", "MeshRenderer.BlendShape/Lift", 0);
  track.set_key(0, 0, AnimLinear);
  track.set_key(12, 1, AnimLinear);
  Vec3 shift;
  double changed = 0;
  const int frames = sleeve ? (quick ? 2 : 12) : 1;
  for (int i = 1; i <= frames; ++i) {
    if (sleeve) {
      apply_clip(clip, *host, float(i) * 12 / frames);
      shift = Vec3(.25f, .1f, 0) * (float(i) / frames);
    } else {
      auto *g = scene.find(marks.front().pair.decal);
      marks.front().width = room ? .9f : .22f;
      g->get<SurfaceDecal>()->width = marks.front().width;
    }
    changed += time_ms([&] { ed.command("decal bake"); });
    problems += inspect(rep, scene, marks, "Updated", false, false, shift);
  }
  const double save = time_ms([&] { ed.command("save Production" + name); });
  const double repeat = time_ms([&] { ed.command("save"); });
  const int replaced = inspect(rep, scene, marks, "Repeat", true, false, shift);
  problems += replaced;
  const auto memory = scene.memory_bytes();
  std::error_code ec;
  const auto bytes = std::filesystem::file_size(scene.path, ec);
  if (ec || !bytes) ++problems;
  Scene loaded;
  std::string error;
  if (!load_scene(scene.path, loaded, error)) {
    rep.note(error);
    ++problems;
  } else problems += inspect(rep, loaded, marks, "Reopened", false, true, shift);
  const auto removed = marks.front();
  scene.destroy(scene.find(removed.pair.decal));
  marks.erase(marks.begin());
  ed.select_object(marks.front().pair.decal);
  const double removal = time_ms([&] { ed.command("decal bake"); });
  if (scene.find(removed.pair.decal)) ++problems;
  if (removed.uv && !scene.find(removed.pair.wall)->mesh_renderer()->main_material().base_map.empty()) ++problems;
  problems += inspect(rep, scene, marks, "After removal", false, false, shift);
  rep.row({name, std::to_string(faces), std::to_string(count), std::to_string(sources.size()),
           f2(first), f2(changed / frames), f2(save), f2(repeat), f2(removal),
           format_bytes(memory), ec ? "Error" : format_bytes(size_t(bytes)), std::to_string(replaced),
           std::to_string(problems)});
  return problems;
}
}  // namespace decal_stress

static int test_decals(Report &rep, const Options &o) {
  rep.title("Surface decals", "One projector per panel, one shared 32 px source. First save evaluates and writes the scene. "
            "Repeat save checks mesh and material reuse. Both modes are checked against the reloaded file.");
  rep.table({"Mode", "Decals", "First save ms", "Repeat save ms", "Changed outputs", "Problems"});
  const std::string image = "Assets/Textures/StressDecal.png";
  const auto path = resolve_asset_path(image);
  fs::make_dirs(fs::parent(path));
  std::vector<uint32_t> pixels(32 * 32, 0x80c04020u);
  for (int i = 0; i < 32; ++i) pixels[i] = 0;
  if (!write_png(path, pixels.data(), 32, 32, 32, true)) {
    rep.note("Could not write the scratch decal image.");
    return 1;
  }
  int problems = 0;
  for (int count : {1, 100, 1000}) {
    if (o.quick && count == 1000) continue;
    for (bool uv : {false, true}) problems += decal_stress::run(rep, count, uv, image);
  }
  for (int resolution : {512, 1024, 2048, 4096}) {
    if (o.quick && resolution > 512) break;
    problems += decal_stress::stack(rep, resolution, image);
  }
  rep.title("Production decals", "Mixed Wrap and UV interior, sculpted shell and keyframed sleeve. "
            "Update is the mean bake per changed frame. Memory estimates the live scene. "
            "Checks include projected UV area, texture pixels, pose displacement and removal.");
  rep.table({"Scene", "Faces", "Marks", "Images", "Bake ms", "Update ms", "Save ms", "Repeat save ms",
             "Remove ms", "Memory", "Scene file", "Repeat failures", "Problems"});
  for (int kind = 0; kind < 3; ++kind) problems += decal_stress::production(rep, kind, o.quick);
  return problems;
}
