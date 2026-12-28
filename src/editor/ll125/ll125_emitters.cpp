// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_emitters.h"

#include "../editor.h"
#include "../../core/json.h"
#include "../../render/probe_volume.h"
#include "../../render/reflection_probe.h"
#include "../../render/sky_sun.h"

#include <utility>

namespace bl::ll125 {
namespace {
bool finite_xyz(Vec3 v) {
  return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z);
}
bool positive_or_zero(float x) {
  return finite_bits(x) && x >= 0;
}
void triple(JsonWriter &w, Vec3 v) {
  w.num(v.x).num(v.y).num(v.z);
}
void vector_field(JsonWriter &w, const char *key, Vec3 v) {
  w.key(key).arr();
  triple(w, v);
  w.end();
}
void frame(JsonWriter &w, const LightFrame &f) {
  vector_field(w, "position", f.position);
  vector_field(w, "forward", f.forward);
  vector_field(w, "up", f.up);
}
}  // namespace

std::string emitter_body(const GameObject &g, bool render) {
  const auto *l = g.light();
  if (!l || !l->enabled || !g.active_in_hierarchy()) return R"({"type":"lights","lights":[]})";
  if (l->type < 0 || l->type > 3 || (l->type == 3 && l->area_shape != 0 && l->area_shape != 1) ||
      (l->use_temperature && l->temperature == 0)) return {};

  const auto base = to_render_light(g, *l);
  LightSpec s;
  s.kind = l->type == 3 && base.disk ? LightKind::Disc : LightKind(l->type);
  // Legacy intensity has no unit tag. Keep its numeric value and flag the approximation.
  s.assumed_unit = l->type == 0 ? LightUnit::Lux : l->type == 3 ? LightUnit::Nit : LightUnit::Candela;
  s.color = l->color;
  s.kelvin = l->use_temperature ? l->temperature : 0;
  s.intensity = l->intensity;
  if (l->type != 0) s.range_m = l->range;
  if (l->type == 2) {
    s.inner_deg = l->inner_spot_angle;
    s.outer_deg = l->spot_angle;
  }
  if (l->type == 3) {
    s.width_m = base.width;
    s.height_m = base.height;
  }
  s.mode = l->mode;
  s.shadows = l->shadows;
  s.shadow_strength = l->shadow_strength;
  s.shadow_radius_m = l->shadow_radius;
  s.shadow_angle_deg = l->shadow_angle;

  std::vector<RenderLight> poses;
  append_render_lights(poses, g, base, render);
  JsonWriter w;
  w.obj().key("type").str("lights").key("lights").arr();
  int ordinal = 0;
  for (const auto &pose : poses) {
    s.frame = {pose.position, pose.direction, cross(pose.direction, pose.right)};
    if (validate_light(s)) return {};
    w.obj().key("ordinal").integer(ordinal++);
    frame(w, s.frame);
    w.key("kind").integer(int(s.kind)).key("unit").integer(int(s.unit))
        .key("assumed_unit").integer(int(s.assumed_unit)).key("intensity").num(s.intensity);
    vector_field(w, "color", s.color);
    w.key("kelvin").num(s.kelvin).key("range_m").num(s.range_m)
        .key("inner_deg").num(s.inner_deg).key("outer_deg").num(s.outer_deg)
        .key("width_m").num(s.width_m).key("height_m").num(s.height_m)
        .key("mode").integer(s.mode).key("shadows").integer(s.shadows)
        .key("shadow_strength").num(s.shadow_strength).key("shadow_radius_m").num(s.shadow_radius_m)
        .key("shadow_angle_deg").num(s.shadow_angle_deg).end();
  }
  return w.end().end().out;
}

static std::string sky_body(const EnvironmentSettings &e, uint64_t hdri_asset, Vec3 sun) {
  if (!finite_xyz(sun) || !finite_bits(length_sq(sun)) || length_sq(sun) < 0.5f) return {};
  if (e.mode < 0 || e.mode > 3 || !finite_bits(e.rotation) || !positive_or_zero(e.strength) ||
      !positive_or_zero(e.reflection_intensity) || !finite_bits(e.sun_rotation) ||
      !finite_bits(e.sun_elevation) || !positive_or_zero(e.sun_intensity) ||
      !positive_or_zero(e.turbidity) || !positive_or_zero(e.ground_albedo)) return {};
  for (Vec3 v : {e.sky, e.equator, e.ground, e.color})
    if (!finite_xyz(v) || v.x < 0 || v.y < 0 || v.z < 0) return {};
  JsonWriter w;
  w.obj().key("type").str("environment").key("mode").integer(e.mode)
      .key("rotation_deg").num(e.rotation).key("hdri_asset").str(std::to_string(e.mode == 2 ? hdri_asset : 0))
      .key("strength").num(e.strength).key("reflection_intensity").num(e.reflection_intensity)
      .key("turbidity").num(e.turbidity).key("ground_albedo").num(e.ground_albedo)
      .key("sun_lights_scene").boolean(e.sun_lights_scene).key("sun_intensity").num(e.sun_intensity)
      .key("sun_elevation_deg").num(e.sun_elevation).key("sun_rotation_deg").num(e.sun_rotation);
  vector_field(w, "sun_direction", sun);
  vector_field(w, "sky", e.sky);
  vector_field(w, "equator", e.equator);
  vector_field(w, "ground", e.ground);
  vector_field(w, "color", e.color);
  return w.end().out;
}

std::string environment_body(const EnvironmentSettings &e, uint64_t hdri_asset) {
  return sky_body(e, hdri_asset, sky_world_sun(e));
}

std::string environment_body(const Scene &scene, uint64_t hdri_asset) {
  Vec3 sun = sky_world_sun(scene.environment);
  // Match Editor::update_environment, including traversal order and authored pose.
  if (scene.environment.mode == 1) {
    scene.for_each([&](GameObject &g) {
      const auto *l = g.light();
      if (l && l->enabled && l->type == 0 && g.active_in_hierarchy())
        sun = -normalize(g.world_rotation().rotate({0, 0, 1}));
    });
  }
  return sky_body(scene.environment, hdri_asset, sun);
}

namespace {
// The same canonical descriptor is the capture key. Comparing it also catches movement
// when a caller updates placement without incrementing the lighting revision.
std::string descriptor(const ProbePlacement &p) {
  const auto &s = p.spec;
  if (!p.owner || s.samples != ProbeSamples::None || validate_probe(s) || !finite_xyz(p.center) ||
      !positive_or_zero(p.blend) || !positive_or_zero(p.intensity) || !positive_or_zero(p.near_clip) ||
      !finite_bits(p.far_clip) || p.far_clip <= p.near_clip || p.mode < 0 || p.mode > 2 ||
      p.resolution <= 0) return {};
  JsonWriter w;
  w.obj().key("type").str("probe").key("kind").integer(int(s.kind))
      .key("owner").str(std::to_string(p.owner)).key("revision").str(std::to_string(s.revision));
  frame(w, s.frame);
  vector_field(w, "center", p.center);
  vector_field(w, "size_m", s.size_m);
  w.key("global").boolean(p.global);
  if (s.kind == ProbeKind::Reflection) {
    w.key("projection").boolean(p.projection).key("blend_m").num(p.blend)
        .key("intensity").num(p.intensity).key("mode").integer(p.mode)
        .key("importance").integer(p.importance).key("resolution").integer(p.resolution)
        .key("near_m").num(p.near_clip).key("far_m").num(p.far_clip)
        .key("hdr").boolean(p.hdr).key("mask").integer(p.mask);
  }
  return w.end().out;
}
}  // namespace

std::optional<ProbePlacement> probe_placement(const GameObject &g, ProbeKind kind,
                                              uint64_t revision, const AABB *bounds) {
  if (!g.active_in_hierarchy()) return std::nullopt;
  ProbePlacement p;
  p.owner = g.id;
  p.spec.kind = kind;
  p.spec.revision = revision;
  const auto q = g.world_rotation();
  p.spec.frame = {g.world_position(), q.rotate({0,0,1}), q.rotate({0,1,0})};
  AABB box;
  if (kind == ProbeKind::Reflection) {
    const auto *r = g.get<ReflectionProbeComponent>();
    if (!r || !r->enabled) return std::nullopt;
    r->world_box(g, box.min, box.max);
    p.mode = r->mode;
    p.projection = r->box_projection;
    p.blend = r->blend_distance;
    p.intensity = r->intensity;
    p.importance = r->importance;
    // Match the evaluated capture planes used by the native reflection bake.
    if (!positive_or_zero(r->near_clip) || !finite_bits(r->far_clip) ||
        r->far_clip <= r->near_clip) return std::nullopt;
    p.near_clip = std::max(0.01f, r->near_clip);
    p.far_clip = std::max(1.0f, r->far_clip);
    p.resolution = r->resolution;
    p.hdr = r->hdr;
    p.mask = r->culling_mask;
  }
  else {
    const auto *v = g.get<ProbeVolume>();
    if (!v || !v->enabled) return std::nullopt;
    p.global = v->global;
    if (p.global) {
      if (!bounds) return std::nullopt;
      box = *bounds;
    }
    else {
      if (!finite_xyz(v->size)) return std::nullopt;
      AABB local;
      local.add(v->size * -0.5f);
      local.add(v->size * 0.5f);
      box = local.transformed(g.world_matrix());
    }
  }
  p.spec.size_m = box.max - box.min;
  p.center = box.center();
  if (descriptor(p).empty()) return std::nullopt;
  return p;
}

ProbeCapture::ProbeCapture(std::string placement, std::string data)
    : placement_(std::move(placement)), data_(std::move(data)) {}

namespace {
JsonWriter capture_header(ProbeSpec s, uint64_t count) {
  const bool cube = s.kind == ProbeKind::Reflection;
  s.samples = cube ? ProbeSamples::Reflection : ProbeSamples::Irradiance;
  s.sample_revision = s.revision;
  s.sample_count = count;
  JsonWriter w;
  if (!validate_probe(s)) {
    w.obj().key("source").str("blendity").key("revision").str(std::to_string(s.revision))
        .key("format").str(cube ? "cube_rgb" : "sh9_rgb").key("count").integer(int64_t(count));
  }
  return w;
}
}  // namespace

std::optional<ProbeCapture> ProbeCapture::reflection(const ProbePlacement &p, const ReflectionProbeBake &b) {
  auto key = descriptor(p);
  const Vec3 eye = p.spec.frame.position;
  std::string why;
  // Bound inline captures to 128² per face. Larger captures need a separately
  // negotiated asset path. Never relabel a Unity or unknown-origin cube as native.
  if (key.empty() || p.spec.kind != ProbeKind::Reflection || b.from_unity || !b.has_capture ||
      b.capture_eye.x != eye.x || b.capture_eye.y != eye.y || b.capture_eye.z != eye.z ||
      b.capture_near != p.near_clip || b.capture_far != p.far_clip ||
      b.size != p.resolution || b.size > 128 || !b.valid(why)) return std::nullopt;
  auto w = capture_header(p.spec, 6ull * b.size * b.size);
  if (w.out.empty()) return std::nullopt;
  w.key("size").integer(b.size).key("data").arr();
  for (const auto &face : b.faces)
    for (Vec3 rgb : face) triple(w, rgb);
  w.end().end();
  return ProbeCapture(std::move(key), std::move(w.out));
}

std::optional<ProbeCapture> ProbeCapture::irradiance(const ProbePlacement &p, const ProbeVolumeData &d) {
  auto key = descriptor(p);
  if (key.empty() || p.spec.kind != ProbeKind::Irradiance || d.sh.empty() ||
      d.scene_key != p.spec.revision ||
      d.sh.size() > 8192 || d.sh.size() != d.position.size()) return std::nullopt;
  auto w = capture_header(p.spec, d.sh.size());
  if (w.out.empty()) return std::nullopt;
  // ADR 0116. World-space convolved SH only. Report whether the sky is already included.
  w.key("includes_sky").boolean(d.sky_in_sh).key("data").arr();
  for (size_t i = 0; i < d.sh.size(); ++i) {
    if (!finite_xyz(d.position[i])) return std::nullopt;
    triple(w, d.position[i]);
    for (Vec3 c : d.sh[i].c) {
      if (!finite_xyz(c)) return std::nullopt;
      triple(w, c);
    }
  }
  w.end().end();
  return ProbeCapture(std::move(key), std::move(w.out));
}

std::string probe_body(const ProbePlacement &p, const ProbeCapture *capture) {
  auto body = descriptor(p);
  if (body.empty()) return {};
  const bool frozen = capture && capture->placement_ == body;
  body.pop_back();
  body += R"(,"capture":)";
  if (frozen) body += capture->data_;
  else body += "null";
  body += '}';
  return body;
}

}  // namespace bl::ll125
