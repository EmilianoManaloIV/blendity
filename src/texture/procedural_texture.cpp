// SPDX-License-Identifier: GPL-2.0-or-later
#include "procedural_texture.h"
#include "surface.h"

#include <functional>

#include "../core/core.h"
#include "../core/jobs.h"
#include "../render/display.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <atomic>
#include <mutex>
#include <set>
#include <unordered_map>

namespace bl {

/* ===================================================================== */
/* Planes, hashing                                                        */
/* ===================================================================== */

void TexPlanes::reset(int width, int height_) {
  w = std::max(1, width);
  h = std::max(1, height_);
  height.assign(size(), 0.5f);
  rough.assign(size(), 0.5f);
  mask.assign(size(), 1.0f);
  albedo.assign(size(), Vec3(0.5f));
  alpha_written = false;
  alpha.clear(), metal.clear(), emit.clear();  // (round 456: allocated when a layer needs them)
  if (eager_all) ensure_planes(PlaneAlpha | PlaneMetal | PlaneEmit);
  rx0 = ry0 = rx1 = ry1 = 0;
  layer_mask = nullptr;
}

void TexPlanes::ensure_planes(int bits) {
  if (bits & PlaneAlpha) ensure_alpha();
  if (bits & PlaneMetal) ensure_metal();
  if (bits & PlaneEmit) ensure_emit();
}

TextureLayer::~TextureLayer() = default;
TextureLayer::TextureLayer(const TextureLayer &o) { *this = o; }
TextureLayer &TextureLayer::operator=(const TextureLayer &o) {
  if (this == &o) return *this;
  enabled = o.enabled, ui_expanded = o.ui_expanded, blend = o.blend, opacity = o.opacity, targets = o.targets, use_mask = o.use_mask, name = o.name;
  map_offset[0] = o.map_offset[0], map_offset[1] = o.map_offset[1], map_rotation = o.map_rotation;
  map_scale[0] = o.map_scale[0], map_scale[1] = o.map_scale[1], map_seamless = o.map_seamless;
  mask_layers.clear();
  for (const auto &l : o.mask_layers) mask_layers.push_back(l->clone());
  return *this;
}

uint32_t texture_hash(uint32_t a, uint32_t b, uint32_t c) {
  uint32_t h = a * 0x8DA6B343u ^ b * 0xD8163841u ^ c * 0xCB1AB31Fu;
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  h *= 0x297A2D39u;
  h ^= h >> 15;
  return h;
}
float texture_rand(uint32_t a, uint32_t b, uint32_t c) { return (texture_hash(a, b, c) & 0xFFFFFF) / 16777216.0f; }

/* ===================================================================== */
/* Layers: the common fields and the generator blend                      */
/* ===================================================================== */

static const char *kBlendNames[] = {"Normal", "Multiply", "Add", "Screen", "Overlay", "Height Max", "Height Min", "Darken", "Lighten", "Difference",
                                    "Exclusion", "Subtract", "Divide", "Color Dodge", "Color Burn", "Soft Light", "Linear Light", "Hue", "Saturation",
                                    "Color", "Value"};

/* The target bits as three checkboxes (files, undo and hashing see three bools). */
static void reflect_targets(Reflector &r, int &targets) {
  bool a = targets & TargetAlbedo, h = targets & TargetHeight, ro = targets & TargetRoughness, me = targets & TargetMetallic, em = targets & TargetEmission;
  r.field("Writes Albedo", a);
  r.field("Writes Height", h);
  r.field("Writes Roughness", ro);
  r.field("Writes Metallic", me);
  r.field("Writes Emission", em);
  targets = (a ? TargetAlbedo : 0) | (h ? TargetHeight : 0) | (ro ? TargetRoughness : 0) | (me ? TargetMetallic : 0) | (em ? TargetEmission : 0) | (targets & (TargetMask | TargetAlpha));
}

void TextureLayer::reflect_common(Reflector &r, bool with_enabled) {
  if (with_enabled) r.field("Enabled", enabled);
  r.text("Name", name);
  r.help("A name an Anchor effect in another layer's mask reads this layer's mask by (task 0244).");
  r.enumeration("Blend", blend, kBlendNames, (int)LayerBlend::Count);
  r.help("How this layer combines with what is below (Substance's layer blend modes; Height Max / Min for stacking heights;\n"
         "from Darken on, Blender's Mix node's modes - Hue, Saturation, Color and Value mix in HSV).");
  r.field("Opacity", opacity, 0.01f, 0.0f, 1.0f);
  reflect_targets(r, targets);
  r.field("Use Mask", use_mask);
  r.layer_list("Mask", mask_layers, "M");  // (task 0244: the layer's own mask as a stack of effects, "M0 ...")
}

/* Round 327: Blender's Mapping node, folded, after the layer's own fields (its edits are matched by the fields' order,
 * so a folded group can't sit before them). */
void TextureLayer::reflect_mapping(Reflector &r) {
  if (!mappable()) return;
  if (r.group("Mapping", false)) {  // (the fields' names start "Map": a `settex L0Scale` never lands on them by prefix - review 328)
    r.field("Map Offset U", map_offset[0], 0.01f, -100.0f, 100.0f);
    r.help("The pattern moved across the tile (1 is the tile's width), as Blender's Mapping node's Location.");
    r.field("Map Offset V", map_offset[1], 0.01f, -100.0f, 100.0f);
    r.field("Map Rotation", map_rotation, 1.0f, -360.0f, 360.0f);
    r.help("The pattern turned about the tile's middle, in degrees (Seamless: to the nearest quarter turn).");
    r.field("Map Scale U", map_scale[0], 0.05f, 0.01f, 100.0f);
    r.help("How many times the pattern repeats across the tile (Seamless: a whole number).");
    r.field("Map Scale V", map_scale[1], 0.05f, 0.01f, 100.0f);
    r.field("Map Seamless", map_seamless);
    r.help("Keeps the tile repeating without a seam: the scale to whole numbers, the turn to quarter turns.");
  }
  r.group_end();
}

/* The point a generator samples for the tile's (u, v): scaled and turned about the tile's middle, then moved; wrapped
 * into the tile. Seamless: whole repeats and quarter turns, so the tile's edges still meet. */
void TextureLayer::map_uv(float &u, float &v) const {
  const auto fin1 = [](float x, float d) { return finite_bits(x) && std::fabs(x) < 1e30f ? x : d; };  // (as the file's fin1, declared below)
  float su = fin1(map_scale[0], 1.0f), sv = fin1(map_scale[1], 1.0f), deg = fin1(map_rotation, 0.0f);
  if (map_seamless) su = std::max(1.0f, std::round(su)), sv = std::max(1.0f, std::round(sv)), deg = 90.0f * std::round(deg / 90.0f);
  const float a = deg * kPi / 180.0f, c = std::cos(a), s = std::sin(a);
  const float x = u - 0.5f, y = v - 0.5f;
  float mu = (c * x - s * y) * su + 0.5f - fin1(map_offset[0], 0.0f), mv = (s * x + c * y) * sv + 0.5f - fin1(map_offset[1], 0.0f);
  mu -= std::floor(mu), mv -= std::floor(mv);
  u = mu, v = mv;
}

LayerSample TextureLayer::sample(float, float, const LayerContext &) const { return LayerSample{}; }

float LayerAux::sample_plane(const std::vector<float> &pl, float u, float v) const {
  if (w <= 0 || h <= 0 || pl.size() < (size_t)w * h) return 0.0f;
  const float fx = (u - std::floor(u)) * w - 0.5f, fy = (v - std::floor(v)) * h - 0.5f;
  const int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
  const float tx = fx - x0, ty = fy - y0;
  auto at = [&](int x, int y) { return pl[(size_t)(((y % h) + h) % h) * w + (((x % w) + w) % w)]; };
  return (at(x0, y0) * (1 - tx) + at(x0 + 1, y0) * tx) * (1 - ty) + (at(x0, y0 + 1) * (1 - tx) + at(x0 + 1, y0 + 1) * tx) * ty;
}

Vec3 LayerAux::sample_c(float u, float v) const {
  if (w <= 0 || h <= 0 || c.size() < (size_t)w * h) return Vec3(0.0f);
  const float fx = (u - std::floor(u)) * w - 0.5f, fy = (v - std::floor(v)) * h - 0.5f;
  const int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
  const float tx = fx - x0, ty = fy - y0;
  auto at = [&](int x, int y) { return c[(size_t)(((y % h) + h) % h) * w + (((x % w) + w) % w)]; };
  return lerp(lerp(at(x0, y0), at(x0 + 1, y0), tx), lerp(at(x0, y0 + 1), at(x0 + 1, y0 + 1), tx), ty);
}

/* Finite and sane, else the default (finite_bits: a `v == v` test can be folded away under /fp:fast). */
static inline float fin1(float v, float d) { return finite_bits(v) && std::fabs(v) < 1e30f ? v : d; }

/* One value's blend (Blender's ramp_blend for the Mix modes, factor 1: the layer's opacity is its factor). A scalar
 * plane under Hue, Saturation or Color keeps what is below; under Value it takes the layer's. */
float texture_blend(int mode, float below, float v) {
  switch ((LayerBlend)mode) {
    case LayerBlend::Multiply: return below * v;
    case LayerBlend::Add: return below + v;
    case LayerBlend::Screen: return 1.0f - (1.0f - below) * (1.0f - v);
    case LayerBlend::Overlay: return below < 0.5f ? 2.0f * below * v : 1.0f - 2.0f * (1.0f - below) * (1.0f - v);
    case LayerBlend::HeightMax: case LayerBlend::Lighten: return std::max(below, v);
    case LayerBlend::HeightMin: case LayerBlend::Darken: return std::min(below, v);
    case LayerBlend::Difference: return std::fabs(below - v);
    case LayerBlend::Exclusion: return below + v - 2.0f * below * v;
    case LayerBlend::Subtract: return below - v;
    case LayerBlend::Divide: return v != 0.0f ? below / v : below;
    case LayerBlend::ColorDodge: return below == 0.0f ? 0.0f : v >= 1.0f ? 1.0f : std::min(1.0f, below / (1.0f - v));  // (Blender's: black stays black)
    case LayerBlend::ColorBurn: return v <= 0.0f ? 0.0f : clampf(1.0f - (1.0f - below) / v, 0.0f, 1.0f);
    case LayerBlend::SoftLight: return (1.0f - below) * v * below + below * (1.0f - (1.0f - below) * (1.0f - v));
    case LayerBlend::LinearLight: return below + 2.0f * v - 1.0f;
    case LayerBlend::Hue: case LayerBlend::Saturation: case LayerBlend::Color: return below;
    default: return v;
  }
}

namespace {
Vec3 rgb_to_hsv(Vec3 c) {
  const float mx = std::max({c.x, c.y, c.z}), mn = std::min({c.x, c.y, c.z}), d = mx - mn;
  float h = 0.0f;
  if (d > 1e-6f) h = mx == c.x ? (c.y - c.z) / d : mx == c.y ? 2.0f + (c.z - c.x) / d : 4.0f + (c.x - c.y) / d;
  h /= 6.0f;
  if (h < 0.0f) h += 1.0f;
  return {h, mx > 1e-6f ? d / mx : 0.0f, mx};
}
Vec3 hsv_to_rgb(Vec3 c) {
  const float h = (c.x - std::floor(c.x)) * 6.0f, s = c.y, v = c.z;
  const int i = (int)h % 6;
  const float f = h - std::floor(h), p = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
  const Vec3 out[6] = {{v, t, p}, {q, v, p}, {p, v, t}, {p, q, v}, {t, p, v}, {v, p, q}};
  return out[i];
}
}  // namespace

/* A colour's blend: the HSV modes as Blender's (Hue: the layer's hue where it has saturation; Saturation: the layer's
 * saturation where below has some; Color: the layer's hue and saturation; Value: the layer's value), the rest per
 * channel. */
static inline Vec3 blend_color(int mode, Vec3 below, Vec3 v) {
  const LayerBlend m = (LayerBlend)mode;
  if (m != LayerBlend::Hue && m != LayerBlend::Saturation && m != LayerBlend::Color && m != LayerBlend::Value)
    return {texture_blend(mode, below.x, v.x), texture_blend(mode, below.y, v.y), texture_blend(mode, below.z, v.z)};
  Vec3 a = rgb_to_hsv(below);
  const Vec3 b = rgb_to_hsv(v);
  if (m == LayerBlend::Hue && b.y > 0.0f) a.x = b.x;
  if (m == LayerBlend::Saturation && a.y > 0.0f) a.y = b.y;
  if (m == LayerBlend::Color && b.y > 0.0f) a.x = b.x, a.y = b.y;
  if (m == LayerBlend::Value) a.z = b.z;
  return hsv_to_rgb(a);
}

void TextureLayer::apply_point(TexPoint &p, float u, float v, const LayerContext &c, const LayerAux *) const {
  /* A generator's blend at one point: exactly apply()'s per texel. */
  const float op = clampf(fin1(opacity, 1.0f), 0.0f, 1.0f);
  if (op <= 0.0f || !is_generator()) return;
  if (mapped()) map_uv(u, v);  // (round 327)
  const LayerSample s = sample(u, v, c);
  const float cover = clampf(fin1(s.cover, 1.0f), 0.0f, 1.0f), below = p.mask;  // (the mask read before anything here writes)
  const bool card = targets & TargetAlpha;
  if (card) {
    /* A card's cover joins the cover plane (task 0150): the first card sets it, the next adds to it; with Use Mask
     * only where the mask below allows. */
    const float cov = use_mask ? cover * below : cover;
    p.alpha = p.alpha_written ? std::max(p.alpha, cov) : cov;
    p.alpha_written = true;
  }
  /* A card's colour lands everywhere (the holes keep its background colour, so the cut's filtered edge has no grey
   * fringe); its height and roughness, and every plane of other generators, by the cover. */
  float k = op * cover * p.layer_mask, ka = (card ? op : k) * (card ? p.layer_mask : 1.0f);
  if (use_mask) k *= below, ka *= below;
  if (k <= 0.0f && ka <= 0.0f) return;
  if (k > 0.0f && (targets & TargetHeight)) p.height = clampf(lerpf(p.height, texture_blend(blend, p.height, fin1(s.height, 0.0f)), k), 0.0f, 1.0f);
  if (k > 0.0f && (targets & TargetRoughness)) p.rough = clampf(lerpf(p.rough, texture_blend(blend, p.rough, fin1(s.rough, 0.5f)), k), 0.0f, 1.0f);
  if (k > 0.0f && (targets & TargetMetallic)) p.metal = clampf(lerpf(p.metal, texture_blend(blend, p.metal, fin1(s.metal, 0.0f)), k), 0.0f, 1.0f);
  if (k > 0.0f && (targets & TargetEmission)) p.emit = vmax(Vec3(0.0f), lerp(p.emit, blend_color(blend, p.emit, Vec3(fin1(s.emit.x, 0.0f), fin1(s.emit.y, 0.0f), fin1(s.emit.z, 0.0f))), k));
  if (ka > 0.0f && (targets & TargetAlbedo)) {
    const Vec3 a{fin1(s.albedo.x, 0.5f), fin1(s.albedo.y, 0.5f), fin1(s.albedo.z, 0.5f)};
    p.albedo = vmax(Vec3(0.0f), vmin(Vec3(1.0f), lerp(p.albedo, blend_color(blend, p.albedo, a), ka)));
  }
}

void TextureLayer::apply(TexPlanes &p, const LayerContext &c) const {
  const float op = clampf(fin1(opacity, 1.0f), 0.0f, 1.0f);
  if (op <= 0.0f) return;
  const bool wa = targets & TargetAlbedo, wh = targets & TargetHeight, wr = targets & TargetRoughness, card = targets & TargetAlpha;
  const bool wm = targets & TargetMetallic, we = targets & TargetEmission;
  p.ensure_planes(planes_needed());  // (round 456)
  const bool first_card = card && !p.alpha_written;  // (as apply_point: the first card sets the cover plane, the next adds)
  const int rx0 = p.x_begin(), rx1 = p.x_end(), ry0 = p.y_begin(), ry1 = p.y_end();  // (task 0244: the active rect)
  const std::vector<float> *own = p.layer_mask;
  const bool transform = mapped();  // the same mapping for every texel of this generator
  JobSystem::global().parallel_for(ry1 - ry0, 8, [&](int64_t ya, int64_t yb) {
    for (int64_t y = ry0 + ya; y < ry0 + yb; y++) {
      const float v = (y + 0.5f) / p.h;
      for (int x = rx0; x < rx1; x++) {
        const size_t i = (size_t)y * p.w + x;
        float su = (x + 0.5f) / p.w, sv = v;
        if (transform) map_uv(su, sv);
        const LayerSample s = sample(su, sv, c);
        const float cover = clampf(fin1(s.cover, 1.0f), 0.0f, 1.0f), below = p.mask[i], mine = own ? (*own)[i] : 1.0f;
        if (card) {
          const float cov = (use_mask ? cover * below : cover) * mine;  // (with Use Mask: only where the mask below allows)
          p.alpha[i] = first_card ? cov : std::max(p.alpha[i], cov);
        }
        float k = op * cover * mine, ka = (card ? op : k) * (card ? mine : 1.0f);
        if (use_mask) k *= below, ka *= below;
        if (k <= 0.0f && ka <= 0.0f) continue;
        if (k > 0.0f && wh) p.height[i] = clampf(lerpf(p.height[i], texture_blend(blend, p.height[i], fin1(s.height, 0.0f)), k), 0.0f, 1.0f);
        if (k > 0.0f && wr) p.rough[i] = clampf(lerpf(p.rough[i], texture_blend(blend, p.rough[i], fin1(s.rough, 0.5f)), k), 0.0f, 1.0f);
        if (k > 0.0f && wm) p.metal[i] = clampf(lerpf(p.metal[i], texture_blend(blend, p.metal[i], fin1(s.metal, 0.0f)), k), 0.0f, 1.0f);
        if (k > 0.0f && we) p.emit[i] = vmax(Vec3(0.0f), lerp(p.emit[i], blend_color(blend, p.emit[i], Vec3(fin1(s.emit.x, 0.0f), fin1(s.emit.y, 0.0f), fin1(s.emit.z, 0.0f))), k));
        if (ka > 0.0f && wa) {
          const Vec3 a{fin1(s.albedo.x, 0.5f), fin1(s.albedo.y, 0.5f), fin1(s.albedo.z, 0.5f)};
          p.albedo[i] = vmax(Vec3(0.0f), vmin(Vec3(1.0f), lerp(p.albedo[i], blend_color(blend, p.albedo[i], a), ka)));
        }
      }
    }
  });
  if (card) p.alpha_written = true;
}

/* ===================================================================== */
/* The layer list in files, undo, hashing and `settex` (like filter_effects)  */
/* ===================================================================== */

namespace {
struct LayerPrefixReflector : Reflector {
  Reflector &in;
  std::string prefix;
  LayerPrefixReflector(Reflector &r, std::string p) : in(r), prefix(std::move(p)) {}
  std::string n(const char *name) const { return prefix + name; }
  bool all_fields() const override { return in.all_fields(); }
  bool hashing() const override { return in.hashing(); }
  bool serializing() const override { return in.serializing(); }
  bool group(const char *name, bool open) override { return in.group(name, open); }
  void group_end() override { in.group_end(); }
  void field(const char *name, float &v, float speed, float mn, float mx) override { in.field(n(name).c_str(), v, speed, mn, mx); }
  void field(const char *name, int &v, int mn, int mx) override { in.field(n(name).c_str(), v, mn, mx); }
  void field(const char *name, bool &v) override { in.field(n(name).c_str(), v); }
  void field(const char *name, Vec3 &v) override { in.field(n(name).c_str(), v); }
  void color(const char *name, Vec3 &v) override { in.color(n(name).c_str(), v); }
  void enumeration(const char *name, int &v, const char *const *o, int c) override { in.enumeration(n(name).c_str(), v, o, c); }
  void text(const char *name, std::string &v) override { in.text(n(name).c_str(), v); }
  void object(const char *name, std::string &v, const char *type) override { in.object(n(name).c_str(), v, type); }
  void asset(const char *name, std::string &p, const char *ext, const char *kind) override { in.asset(n(name).c_str(), p, ext, kind); }
  void mesh(const char *name, MeshPtr &m) override { in.mesh(n(name).c_str(), m); }
  void texture(const char *name, TextureRef &t) override { in.texture(n(name).c_str(), t); }
  void help(const char *h) override { in.help(h); }
};
}  // namespace

void Reflector::layer_list(const char *name, TextureLayerList &layers, const char *item_prefix) {
  std::string types;
  for (const auto &l : layers) types += std::string(l->type_name()) + ";";
  const std::string before = types;
  text(name, types);
  if (types != before) {  // a reader brought another list: rebuild it (unknown types are skipped)
    TextureLayerList fresh;
    size_t a = 0;
    while (a < types.size()) {
      size_t b = types.find(';', a);
      if (b == std::string::npos) b = types.size();
      if (b > a)
        if (auto l = create_texture_layer(types.substr(a, b - a))) fresh.push_back(std::move(l));
        else fresh.push_back(create_missing_texture_layer(types.substr(a, b - a)));  // keeps the L<i> fields after it in place
      a = b + 1;
    }
    layers = std::move(fresh);
  }
  for (size_t i = 0; i < layers.size(); i++) {
    LayerPrefixReflector p(*this, std::string(item_prefix) + std::to_string(i) + " ");
    layers[i]->reflect_common(p);
    layers[i]->reflect(p);
    layers[i]->reflect_mapping(p);
  }
}

/* ===================================================================== */
/* The texture                                                            */
/* ===================================================================== */

ProceduralTexture::ProceduralTexture(const ProceduralTexture &o) { *this = o; }

ProceduralTexture &ProceduralTexture::operator=(const ProceduralTexture &o) {
  if (this == &o) return *this;
  name = o.name;
  asset_path = o.asset_path;
  width = o.width;
  height = o.height;
  physical_size = o.physical_size;
  seamless = o.seamless;
  normal_strength = o.normal_strength;
  seed = o.seed;
  version = o.version;
  live_shading = o.live_shading;
  use_normal = o.use_normal, use_roughness = o.use_roughness, use_height = o.use_height;  // (the output switches were left behind: a preset without a normal map got one back)
  alpha_from_cover = o.alpha_from_cover;
  surface = o.surface;
  maps = o.maps;
  maps_from = o.maps_from;
  layers.clear();
  for (const auto &l : o.layers) layers.push_back(l->clone());
  return *this;
}

void ProceduralTexture::touch() {
  version++;
  invalidate_material_textures();  // materials re-resolve their maps: the cached output changes with the hash
}

static int pow2_size(int v) {
  v = std::max(64, std::min(4096, v));
  int p = 64;
  while (p * 2 <= v) p *= 2;
  return p;
}

void ProceduralTexture::reflect(Reflector &r) {
  /* (The name is the file's: renamed in the Project window, so it isn't a field.) */
  r.field("Width", width, 64, 4096);
  r.field("Height", height, 64, 4096);
  r.help("The images' size in texels (powers of two, 64 to 4096).");
  r.field("Physical Size", physical_size, 0.05f, 0.01f, 1000.0f);
  r.help("Metres one tile of the texture covers (Unity's Tiling the other way up: 2 m = Tiling 0.5). Changing it re-tiles every\n"
         "material using the texture, unless its Tiling was set by hand.");
  r.field("Seamless", seamless);
  r.field("Normal Strength", normal_strength, 0.05f, 0.0f, 10.0f);
  r.field("Seed", seed, 0, 1000000);
  r.field("Live Shading", live_shading);
  r.help("Up close the views evaluate the layers per pixel, like a shader (sharp at any distance), instead of\n"
         "reading the image; further away, and in path-traced renders and exports, the image at this size.");
  r.field("Surface", surface);
  r.help("The texture is one object's surface in its UV space (task 0244): no wrap, no seamless blend; its Mesh Map layers\n"
         "read the object's baked maps (Textures > Load Mesh Maps) and the neighbourhood filters stay inside the UV islands.");
  r.text("Mesh Maps", maps_from);
  r.help("The mesh maps record this surface reads (GameObject > Bake Mesh Maps..., then Textures > Load Mesh Maps - or Bake All Maps): reloaded when the file opens.");
  r.field("Alpha From Cover", alpha_from_cover);
  r.help("The albedo image's alpha is what the cards cover (task 0150): a Leaves, Grass or Clouds generator covers only\n"
         "its shapes, so a Cutout material shows holes between them (a foliage card, a cloud card). Stacked cards add\n"
         "up; Warp and Tile move the cover with the color; Mask by Height shapes the mask, not this.");
  r.layer_list("Layers", layers);
  /* After the stack (the part most used stays at the top of the window). */
  r.field("Normal Map", use_normal);
  r.help("The bumps of the height as a normal map. Off: a flat one (the layers still use the height inside,\n"
         "for example a Color Ramp coloring by it).");
  r.field("Roughness Map", use_roughness);
  r.help("The roughness the layers make. Off: the material's own Roughness everywhere.");
  r.field("Height Map", use_height);
  r.help("The height as an output image. Off: a flat mid grey.");
}

uint64_t ProceduralTexture::hash() {
  uint64_t h = hash_reflect([this](Reflector &r) { reflect(r); });
  const uint64_t sz = (uint64_t)pow2_size(width) << 32 | (uint64_t)pow2_size(height);
  if (maps) h ^= maps->hash * 0x9e3779b97f4a7c15ull;  // (task 0244: the maps the Mesh Map layers read)
  return (h ^ sz) * 1099511628211ull;
}

TextureLayer *ProceduralTexture::add(const std::string &type, int at) {
  auto l = create_texture_layer(type);
  if (!l) return nullptr;
  TextureLayer *raw = l.get();
  if (at < 0 || at >= (int)layers.size()) layers.push_back(std::move(l));
  else layers.insert(layers.begin() + at, std::move(l));
  touch();
  return raw;
}

/* A kept plane at most `side` texels across, box-averaged (Blur's planes, the wear and the mean height are
 * smooth at that scale; a 4096 texture's three blurred planes would otherwise hold 335 MB). */
static void shrink_aux(LayerAux &a, int side) {
  if (a.w <= side && a.h <= side) return;
  const int f = std::max((a.w + side - 1) / side, (a.h + side - 1) / side), w = std::max(1, a.w / f), h = std::max(1, a.h / f);
  auto shrink = [&](auto &pl) {
    if (pl.size() < (size_t)a.w * a.h) return;
    using T = typename std::decay<decltype(pl[0])>::type;
    std::vector<T> out((size_t)w * h);
    const float inv = 1.0f / (f * f);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        T sum = pl[0] * 0.0f;
        for (int j = 0; j < f; j++)
          for (int i = 0; i < f; i++) sum = sum + pl[(size_t)(y * f + j) * a.w + x * f + i];
        out[(size_t)y * w + x] = sum * inv;
      }
    pl.swap(out);
  };
  shrink(a.a);
  shrink(a.b);
  shrink(a.c);
  a.w = w;
  a.h = h;
}

LayerContext ProceduralTexture::context(int w, int h) const {
  LayerContext c;
  c.w = w;
  c.h = h;
  c.physical_size = fin1(physical_size, 1.0f) > 0.0f ? fin1(physical_size, 1.0f) : 1.0f;
  c.surface = surface;
  c.maps = surface ? maps.get() : nullptr;
  c.seed = (uint32_t)seed;
  c.seamless = seamless;
  return c;
}

void ProceduralTexture::evaluate(TexPlanes &out, std::vector<LayerAux> *aux, int size) const {
  const int w = size > 0 ? std::min(size, pow2_size(width)) : pow2_size(width), h = size > 0 ? std::min(size, pow2_size(height)) : pow2_size(height);
  out.reset(w, h);
  LayerContext c = context(out.w, out.h);
  c.texel_scale = (float)out.w / (float)pow2_size(width);
  if (aux) {
    aux->clear();
    aux->resize(layers.size());
  }
  std::map<std::string, std::vector<float>> anchors;
  apply_layer_range(layers, 0, layers.size(), out, c, anchors, aux);  // (task 0244: own masks, anchors, the surface's dilation)
  if (aux)
    for (auto &a : *aux) shrink_aux(a, 1024);
  if (c.maps && !c.maps->empty()) dilate_uncovered(out, *c.maps);  // (the outputs' padding: each island's own border)
}

void ProceduralTexture::evaluate_below(TexPlanes &out, size_t n, std::map<std::string, std::vector<float>> *anchors) const {
  out.reset(pow2_size(width), pow2_size(height));
  LayerContext c = context(out.w, out.h);
  std::map<std::string, std::vector<float>> own;
  apply_layer_range(layers, 0, std::min(n, layers.size()), out, c, anchors ? *anchors : own, nullptr);
}

Vec3 texture_blend_color(int mode, Vec3 below, Vec3 v) { return blend_color(mode, below, v); }

/* ===================================================================== */
/* Live textures (task 0031)                                              */
/* ===================================================================== */

size_t LiveTexture::memory_bytes() const {
  size_t n = (stack_.capacity() + height_stack_.capacity()) * sizeof(size_t);
  for (const LayerAux &a : aux_) n += (a.a.capacity() + a.b.capacity()) * sizeof(float) + a.c.capacity() * sizeof(Vec3);
  return n;
}

LiveTexture::LiveTexture(const ProceduralTexture &t, std::vector<LayerAux> aux, int w, int h)
    : tex_(t), aux_(std::move(aux)), w_(w), h_(h) {
  ctx_ = tex_.context(w, h);
  ns_ = clampf(fin1(tex_.normal_strength, 1.0f), 0.0f, 10.0f);
  hash_ = tex_.hash() ^ ((uint64_t)w << 40 | (uint64_t)h << 20);
  aux_.resize(tex_.layers.size());
  /* The copy's mask effects are made mask effects once here (task 0244), so a point evaluation applies them as they
   * are instead of cloning each one per point. */
  std::function<void(TextureLayerList &)> prepare = [&](TextureLayerList &ls) {
    for (auto &l : ls) {
      for (auto &e : l->mask_layers) make_mask_effect(*e), e->mask_layers.clear();
      if (l->children()) prepare(*l->children());
    }
  };
  prepare(tex_.layers);
  may_remap_ = std::any_of(tex_.layers.begin(), tex_.layers.end(), [](const auto &l) {
    return l->enabled && l->reads_anywhere();
  });
  if (may_remap_) return;
  for (size_t i = 0; i < tex_.layers.size(); i++) {
    const TextureLayer &l = *tex_.layers[i];
    if (!l.enabled) continue;
    stack_.push_back(i);
    if (l.targets & (TargetHeight | TargetMask)) height_stack_.push_back(i);
  }
}

TexPoint LiveTexture::eval(size_t n, float u, float v, bool height_only) const {
  u -= std::floor(u);
  v -= std::floor(v);
  if (!finite_bits(u) || !finite_bits(v)) u = v = 0.0f;
  n = std::min(n, tex_.layers.size());
  TexPoint p;
  /* Only remappers recurse into prefixes. Ordinary stacks can apply the snapshot's enabled layers
   * directly and the normal's height samples can visit just the height and mask writers, in order. */
  if (!may_remap_) {
    /* A lone generator (Brick in Bricks) has no downstream mask or filter reading
     * its other planes. For normal differences blend only its height, preserving
     * apply_point's cover, initial height and rounding even at full opacity. */
    if (height_only && height_stack_.size() == 1) {
      const TextureLayer &l = *tex_.layers[height_stack_.front()];
      if ((l.targets & TargetHeight) && l.mask_layers.empty() && l.is_generator()) {
        const float op = clampf(fin1(l.opacity, 1.0f), 0.0f, 1.0f);
        if (op <= 0.0f) return p;
        if (l.mapped()) l.map_uv(u, v);
        const LayerSample s = l.sample(u, v, ctx_);
        const float k = op * clampf(fin1(s.cover, 1.0f), 0.0f, 1.0f);
        if (k > 0.0f) p.height = clampf(lerpf(p.height, texture_blend(l.blend, p.height, fin1(s.height, 0.0f)), k), 0.0f, 1.0f);
        return p;
      }
    }
    for (size_t i : height_only ? height_stack_ : stack_) {
      const TextureLayer &l = *tex_.layers[i];
      if (!l.mask_layers.empty()) p.layer_mask = own_mask_at(l, p, u, v, ctx_);
      l.apply_point(p, u, v, ctx_, aux_[i].empty() ? nullptr : &aux_[i]);
      p.layer_mask = 1.0f;
    }
    return p;
  }
  size_t start = 0;
  /* A Warp / Tile at full opacity over every plane, with nothing above it reading the mask, replaces what is below
   * with what is below at the moved point: start there (stacked ones would otherwise each re-evaluate the layers
   * under them, twice the work per layer). */
  bool mask_read = false;
  for (size_t i = n; i-- > 0;) {
    const TextureLayer &l = *tex_.layers[i];
    if (!l.enabled) continue;
    float mu = u, mv = v;
    const bool full = !l.use_mask && clampf(fin1(l.opacity, 1.0f), 0.0f, 1.0f) >= 1.0f &&
                      (l.targets & (TargetHeight | TargetRoughness | TargetAlbedo)) == (TargetHeight | TargetRoughness | TargetAlbedo);
    if (full && !mask_read && l.remap(mu, mv, ctx_)) {
      p = eval(i, mu, mv, height_only);
      p.mask = 1.0f;  // (no layer above reads it)
      start = i + 1;
      break;
    }
    mask_read = mask_read || l.use_mask || (l.targets & TargetMask);  // (Mask by Height blends into the mask below)
  }
  for (size_t i = start; i < n; i++) {
    const TextureLayer &l = *tex_.layers[i];
    if (!l.enabled || (height_only && !(l.targets & (TargetHeight | TargetMask)))) continue;
    float mu = u, mv = v;
    if (l.remap(mu, mv, ctx_)) {
      /* Warp / Tile: what the layers below give at the moved point, blended in as apply() does. */
      const float k = clampf(fin1(l.opacity, 1.0f), 0.0f, 1.0f) * (l.use_mask ? p.mask : 1.0f);
      if (k <= 0.0f) continue;
      const TexPoint m = eval(i, mu, mv, height_only);
      if (l.targets & TargetHeight) p.height = lerpf(p.height, m.height, k);
      if (l.targets & TargetRoughness) p.rough = lerpf(p.rough, m.rough, k);
      if (l.targets & TargetAlbedo) {
        p.albedo = lerp(p.albedo, m.albedo, k);
        p.alpha = lerpf(p.alpha, m.alpha, k);  // (the cover moves with the colour, task 0150)
        p.alpha_written = p.alpha_written || m.alpha_written;
      }
      continue;
    }
    p.layer_mask = own_mask_at(l, p, u, v, ctx_);  // (task 0244: the layer's own mask at the point)
    l.apply_point(p, u, v, ctx_, aux_[i].empty() ? nullptr : &aux_[i]);
    p.layer_mask = 1.0f;
  }
  return p;
}

Vec3 LiveTexture::normal(float u, float v, const float *height_here) const {
  /* Central differences one texel apart: what the image's Sobel measures (its scale: a 64-texel tile with
   * strength 1 tilts 45 degrees for a unit height over the tile, whatever the size). */
  const float du = 1.0f / std::max(1, w_), dv = 1.0f / std::max(1, h_);
  const size_t n = tex_.layers.size();
  if (height_here) {
    const float h0 = *height_here;
    const float fu = (eval(n, u + du, v, true).height - h0) / du, fv = (eval(n, u, v + dv, true).height - h0) / dv;
    return normalize(Vec3(-fu * ns_ / 64.0f, fv * ns_ / 64.0f, 1.0f));
  }
  const float dhdu = (eval(n, u + du, v, true).height - eval(n, u - du, v, true).height) / (2.0f * du);
  const float dhdv = (eval(n, u, v + dv, true).height - eval(n, u, v - dv, true).height) / (2.0f * dv);
  return normalize(Vec3(-dhdu * ns_ / 64.0f, dhdv * ns_ / 64.0f, 1.0f));
}

Bitmap ProceduralTexture::output(int which, const TexPlanes &p) const {
  Bitmap b;
  b.width = p.w;
  b.height = p.h;
  b.rgba8.resize(p.size() * 4);
  const float ns = clampf(fin1(normal_strength, 1.0f), 0.0f, 10.0f);
  if (!output_on(which)) {  // switched off: neutral (flat normal, roughness 1, mid height)
    const uint8_t v[3] = {which == 1 ? (uint8_t)128 : which == 2 ? (uint8_t)255 : (uint8_t)128, which == 1 ? (uint8_t)128 : which == 2 ? (uint8_t)255 : (uint8_t)128,
                          which == 1 ? (uint8_t)255 : which == 2 ? (uint8_t)255 : (uint8_t)128};
    for (size_t i = 0; i < p.size(); i++) b.rgba8[i * 4] = v[0], b.rgba8[i * 4 + 1] = v[1], b.rgba8[i * 4 + 2] = v[2], b.rgba8[i * 4 + 3] = 255;
    return b;
  }
  JobSystem::global().parallel_for(p.h, 16, [&](int64_t y0, int64_t y1) {
    for (int64_t y = y0; y < y1; y++)
      for (int x = 0; x < p.w; x++) {
        const size_t i = (size_t)y * p.w + x;
        uint8_t *o = &b.rgba8[i * 4];
        o[3] = which == 0 && alpha_from_cover ? (uint8_t)std::lround(clampf(p.alpha_at(i), 0.0f, 1.0f) * 255.0f) : (uint8_t)255;
        switch ((TextureOutput)which) {
          case TextureOutput::Albedo:
            o[0] = display::linear_to_srgb8(p.albedo[i].x);
            o[1] = display::linear_to_srgb8(p.albedo[i].y);
            o[2] = display::linear_to_srgb8(p.albedo[i].z);
            break;
          case TextureOutput::Normal: {
            /* A Sobel of the height, wrapping; the tile's size in metres gives the slope its scale. */
            auto H = [&](int64_t xx, int64_t yy) { return p.height[(size_t)p.wrap_y((int)yy) * p.w + p.wrap_x((int)xx)]; };
            const float dx = (H(x + 1, y - 1) + 2.0f * H(x + 1, y) + H(x + 1, y + 1)) - (H(x - 1, y - 1) + 2.0f * H(x - 1, y) + H(x - 1, y + 1));
            const float dy = (H(x - 1, y + 1) + 2.0f * H(x, y + 1) + H(x + 1, y + 1)) - (H(x - 1, y - 1) + 2.0f * H(x, y - 1) + H(x + 1, y - 1));
            /* A 64-texel tile with strength 1: a unit height over the tile tilts 45 degrees; each axis by its own size. */
            const float kx = ns * p.w / 64.0f, ky = ns * p.h / 64.0f;
            const Vec3 n = normalize(Vec3(-dx * kx / 8.0f, dy * ky / 8.0f, 1.0f));  // +Y up (OpenGL / Blender convention)
            o[0] = (uint8_t)clampf((n.x * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            o[1] = (uint8_t)clampf((n.y * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            o[2] = (uint8_t)clampf((n.z * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            break;
          }
          case TextureOutput::Roughness: o[0] = o[1] = o[2] = (uint8_t)clampf(p.rough[i] * 255.0f + 0.5f, 0.0f, 255.0f); break;
          case TextureOutput::Metallic: o[0] = o[1] = o[2] = (uint8_t)clampf(p.metal_at(i) * 255.0f + 0.5f, 0.0f, 255.0f); break;
          case TextureOutput::Emission:
            o[0] = display::linear_to_srgb8(p.emit_at(i).x);
            o[1] = display::linear_to_srgb8(p.emit_at(i).y);
            o[2] = display::linear_to_srgb8(p.emit_at(i).z);
            break;
          default: o[0] = o[1] = o[2] = (uint8_t)clampf(p.height[i] * 255.0f + 0.5f, 0.0f, 255.0f); break;
        }
      }
  });
  return b;
}

Bitmap ProceduralTexture::output(int which) const {
  TexPlanes p;
  evaluate(p);
  return output(which, p);
}

static const char *kOutputNames[] = {"albedo", "normal", "roughness", "height", "metallic", "emission"};
const char *texture_output_name(int which) { return which >= 0 && which < (int)TextureOutput::Count ? kOutputNames[which] : "albedo"; }
int texture_output_index(const std::string &name) {
  for (int i = 0; i < (int)TextureOutput::Count; i++)
    if (name == kOutputNames[i]) return i;
  return -1;
}

bool split_texture_ref(const std::string &path, std::string &asset, int &output) {
  const size_t hash = path.rfind('#');
  if (hash == std::string::npos) return false;
  const std::string base = path.substr(0, hash);
  if (base.size() < 5 || to_lower(base.substr(base.size() - 5)) != ".ptex") return false;
  const int idx = texture_output_index(to_lower(path.substr(hash + 1)));
  if (idx < 0) return false;
  asset = base;
  output = idx;
  return true;
}

/* ===================================================================== */
/* The output cache                                                       */
/* ===================================================================== */

namespace {
struct CachedOutput {
  uint64_t hash = 0;
  TexturePtr tex[(int)TextureOutput::Count];
  bool have[(int)TextureOutput::Count] = {false, false, false, false, false, false};
  LiveTexturePtr live;
  uint64_t used = 0;  // (task 0421) the cache's clock when it was stored or last answered
  /* Round 456 (task 0432): an output that is one flat colour (switched off, or Metallic / Emission with no layer writing
   * them) is not built with the rest: tex[k] stays null and procedural_texture_output makes it from flat[k] at w x h when
   * something asks - the same image, only when it is used. */
  std::string key;  // where this entry sits in g_cache
  int w = 0, h = 0;
  uint8_t flat[(int)TextureOutput::Count][4] = {};
};
uint64_t g_cache_clock = 0;
std::unordered_map<std::string, uint64_t> g_trimmed;  // (task 0421) asset paths dropped to fit the budget, with the hash they had (under g_cache_mutex)
const size_t kPreviewSuffix = 8;  // strlen("#preview")
size_t g_cache_budget = 0;        // 0: the default
std::mutex g_cache_mutex;
std::unordered_map<std::string, CachedOutput> g_cache;
std::set<std::string> g_previews;  // asset paths in preview (under g_cache_mutex)
std::set<std::string> g_async;     // asset paths a worker evaluates (task 0244): a stale entry is returned, not recomputed
thread_local int tl_final_depth = 0;  // (round 412: inside a ProceduralTextureFinalScope - no stand-ins)
const int kPreviewSize = 256;

uint64_t cache_hash(ProceduralTexture &t) {
  /* The images don't depend on Live Shading: hashed without it, so toggling it doesn't re-evaluate them. */
  const bool live = t.live_shading;
  t.live_shading = true;
  const uint64_t h = t.hash();
  t.live_shading = live;
  return h;
}

/* Round 456: is output k one flat colour for these planes (no texel of it depends on a layer)? */
bool output_is_flat(const ProceduralTexture &t, const TexPlanes &p, int k) {
  if (k >= 1 && k <= 3) return !t.output_on(k);
  if (k == (int)TextureOutput::Metallic) return p.metal.empty();
  if (k == (int)TextureOutput::Emission) return p.emit.empty();
  return false;
}

/* The six images with their mips from evaluated planes; a flat one is only noted (its colour from a 1 x 1 render of it). */
void build_outputs(const ProceduralTexture &t, const TexPlanes &planes, CachedOutput &out) {
  out.w = planes.w;
  out.h = planes.h;
  for (int k = 0; k < (int)TextureOutput::Count; k++) {
    out.have[k] = true;
    if (output_is_flat(t, planes, k)) {
      TexPlanes one;
      one.w = one.h = 1;
      const Bitmap b = t.output(k, one);
      std::memcpy(out.flat[k], b.rgba8.data(), 4);
      continue;
    }
    auto tex = std::make_shared<Texture>();
    tex->name = t.name + "#" + texture_output_name(k);
    tex->build(t.output(k, planes), k == (int)TextureOutput::Albedo);
    out.tex[k] = tex;
  }
}

/* The image of a flat output (build_outputs noted its colour and size). */
TexturePtr flat_texture(const ProceduralTexture &t, const CachedOutput &c, int k) {
  Bitmap b;
  b.width = c.w;
  b.height = c.h;
  b.rgba8.resize((size_t)c.w * c.h * 4);
  for (size_t i = 0; i < (size_t)c.w * c.h; i++) std::memcpy(&b.rgba8[i * 4], c.flat[k], 4);
  auto tex = std::make_shared<Texture>();
  tex->name = t.name + "#" + texture_output_name(k);
  tex->build(b, k == (int)TextureOutput::Albedo);
  return tex;
}

/* A flat output made when asked for, stored in its entry if that is still there (the cache then trims to its budget). */
TexturePtr make_flat_output(const ProceduralTexture &t, CachedOutput &c, int k) {
  TexturePtr tex = flat_texture(t, c, k);
  {
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    const auto it = g_cache.find(c.key);
    if (it == g_cache.end() || it->second.hash != c.hash) return tex;
    if (it->second.tex[k]) return it->second.tex[k];  // (another thread made it first)
    it->second.tex[k] = tex;
  }
  procedural_texture_cache_trim();
  return tex;
}

const CachedOutput &cached_outputs(ProceduralTexture &t, CachedOutput &out) {
  const std::string path = t.asset_path.empty() ? "<" + t.name + ">" : t.asset_path;
  const bool live = t.live_shading;
  const uint64_t h = cache_hash(t);
  bool preview;
  {
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    preview = g_previews.count(path) > 0;
    auto it = g_cache.find(path + (preview ? "#preview" : ""));
    g_trimmed.erase(path);  // (task 0421: asked for again)
    if (it != g_cache.end()) it->second.used = ++g_cache_clock;
    if (it != g_cache.end() && it->second.hash == h && it->second.have[0] && (!live || it->second.live)) return out = it->second;
    if (it != g_cache.end() && it->second.have[0] && !preview && g_async.count(path)) return out = it->second;  // (task 0244: the last result until the worker's lands; a drag's preview is always fresh)
  }
  const std::string key = path + (preview ? "#preview" : "");
  /* Round 412 (ADR 0106): a texture asked for asynchronously before it has any result gets a 16 x 16 stand-in here -
   * stored under another hash, so the worker's full evaluation is still wanted and replaces it when it lands - instead
   * of the main thread evaluating the whole stack (a new surface's first frame: 118 ms at 1024 x 1024). */
  bool stand_in = false;
  if (!preview && tl_final_depth == 0) {
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    stand_in = g_async.count(path) > 0;
  }
  /* Evaluated outside the lock (a stack can take a while, and its parallel_for may run other work on this
   * thread); the four outputs and the live snapshot at once, from one evaluation. */
  TexPlanes planes;
  std::vector<LayerAux> aux;
  t.evaluate(planes, live ? &aux : nullptr, preview ? kPreviewSize : stand_in ? 16 : 0);  // (the kept planes only for live shading)
  CachedOutput fresh;
  fresh.hash = stand_in ? (h ^ 1) : h;
  fresh.key = key;
  build_outputs(t, planes, fresh);
  if (live) fresh.live = std::make_shared<const LiveTexture>(t, std::move(aux), planes.w, planes.h);
  {
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    fresh.used = ++g_cache_clock;
    g_cache[key] = fresh;
  }
  procedural_texture_cache_trim();  // (task 0421: over its budget after this store; `fresh` is in use, so it stays)
  return out = fresh;
}
}  // namespace

TexturePtr procedural_texture_output(ProceduralTexture &t, int which) {
  CachedOutput c;
  const int k = std::max(0, std::min((int)TextureOutput::Count - 1, which));
  cached_outputs(t, c);
  return c.tex[k] ? c.tex[k] : make_flat_output(t, c, k);  // (round 456: a flat output is made when asked for)
}

LiveTexturePtr procedural_texture_live(ProceduralTexture &t) {
  CachedOutput c;
  return cached_outputs(t, c).live;
}

ProceduralTextureFinalScope::ProceduralTextureFinalScope() { tl_final_depth++; }
ProceduralTextureFinalScope::~ProceduralTextureFinalScope() { tl_final_depth--; }

void procedural_texture_set_async(const std::string &asset_path, bool on) {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  if (on) g_async.insert(asset_path);
  else g_async.erase(asset_path);
}

uint64_t procedural_texture_cache_hash(ProceduralTexture &t) { return cache_hash(t); }

bool procedural_texture_cached(const std::string &asset_path, uint64_t hash) {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  auto it = g_cache.find(asset_path);
  return it != g_cache.end() && it->second.hash == hash && it->second.have[0];
}


bool procedural_texture_current_image(ProceduralTexture &texture, int output, const TexturePtr &image) {
  const uint64_t hash = cache_hash(texture);
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  const auto it = g_cache.find(texture.asset_path);
  return image && it != g_cache.end() && it->second.hash == hash && it->second.tex[output] == image;
}

struct TextureOutputsHandle {
  CachedOutput out;
};

std::shared_ptr<TextureOutputsHandle> procedural_texture_cache_build(const ProceduralTexture &t, uint64_t hash, TexPlanes &planes, std::vector<LayerAux> aux) {
  auto h = std::make_shared<TextureOutputsHandle>();
  h->out.hash = hash;
  build_outputs(t, planes, h->out);
  /* Every surface material references the metallic map: made here on the worker, so the main thread's next material resolve
   * doesn't fill and mip it (85 MB at 4096 x 4096). */
  const int metallic = (int)TextureOutput::Metallic;
  if (!h->out.tex[metallic]) h->out.tex[metallic] = flat_texture(t, h->out, metallic);
  if (t.live_shading) h->out.live = std::make_shared<const LiveTexture>(t, std::move(aux), planes.w, planes.h);
  return h;
}

void procedural_texture_cache_store(const std::string &asset_path, const std::shared_ptr<TextureOutputsHandle> &built) {
  if (!built) return;
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  g_cache[asset_path] = built->out;
  g_cache[asset_path].used = ++g_cache_clock;
  g_cache[asset_path].key = asset_path;
  g_trimmed.erase(asset_path);
}

static size_t cached_output_bytes(const CachedOutput &c) {
  size_t n = c.live ? c.live->memory_bytes() : 0;
  for (const TexturePtr &t : c.tex)
    if (t) n += t->memory_bytes();
  return n;
}

/* Round 456: the optional planes the enabled layers (groups' children too) read or write. */
static int layers_planes_needed(const TextureLayerList &layers) {
  int bits = 0;
  for (const auto &l : layers) {
    if (!l->enabled) continue;
    bits |= l->planes_needed();
    if (const TextureLayerList *kids = l->children_const()) bits |= layers_planes_needed(*kids);
  }
  return bits;
}

size_t procedural_texture_planes_bytes(const ProceduralTexture &t, bool building) {
  const size_t texels = (size_t)pow2_size(t.width) * (size_t)pow2_size(t.height);
  const int bits = layers_planes_needed(t.layers);
  size_t per = 24;  // height, roughness, mask 4 each; albedo 12
  if (bits & PlaneAlpha) per += 4;
  if (bits & PlaneMetal) per += 4;
  if (bits & PlaneEmit) per += 12;
  if (!building) return texels * per;
  /* The images built (an image's mips are 16 / 3 bytes a texel): the albedo, the switched-on normal, roughness and height,
   * and the metallic and emission ones when a layer writes them; the flat ones wait until asked for. */
  size_t images = 1 + (t.use_normal ? 1 : 0) + (t.use_roughness ? 1 : 0) + (t.use_height ? 1 : 0) + (bits & PlaneMetal ? 1 : 0) + (bits & PlaneEmit ? 1 : 0);
  return texels * per + texels * images * 16 / 3;
}

size_t procedural_texture_cache_bytes() {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  size_t n = 0;
  for (const auto &kv : g_cache) n += cached_output_bytes(kv.second);
  return n;
}

size_t procedural_texture_cache_budget() {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  if (g_cache_budget) return g_cache_budget;
  const uint64_t ram = sys::physical_memory_bytes();
  return (size_t)std::max<uint64_t>((uint64_t)128 << 20, std::min<uint64_t>(ram ? ram / 32 : (uint64_t)256 << 20, (uint64_t)512 << 20));
}

void procedural_texture_cache_set_budget(size_t bytes) {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  g_cache_budget = bytes;
}

/* Only the cache holds these images: nothing shades with them, so dropping them costs a re-evaluation when something asks. */
static bool cached_output_unshared(const CachedOutput &c) {
  for (const TexturePtr &t : c.tex)
    if (t && t.use_count() > 1) return false;
  return !c.live || c.live.use_count() <= 1;
}

/* The budget is for what can be dropped: entries in use are pinned and not counted against it, so a few big surfaces in use
 * don't empty every unused one (each would then evaluate again, in the frame something asks). */
size_t procedural_texture_cache_trim() {
  const size_t budget = procedural_texture_cache_budget();
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  size_t total = 0, freed = 0;
  for (const auto &kv : g_cache)
    if (cached_output_unshared(kv.second)) total += cached_output_bytes(kv.second);
  while (total > budget) {
    auto oldest = g_cache.end();
    for (auto it = g_cache.begin(); it != g_cache.end(); ++it)
      if (cached_output_unshared(it->second) && (oldest == g_cache.end() || it->second.used < oldest->second.used)) oldest = it;
    if (oldest == g_cache.end()) break;  // (everything left is in use)
    const size_t n = cached_output_bytes(oldest->second);
    const std::string &key = oldest->first;
    const bool preview = key.size() > kPreviewSuffix && key.compare(key.size() - kPreviewSuffix, kPreviewSuffix, "#preview") == 0;
    if (!preview) g_trimmed[key] = oldest->second.hash;  // (a dropped drag preview says nothing of the full images)
    g_cache.erase(oldest);
    total -= std::min(total, n);
    freed += n;
  }
  return freed;
}

bool procedural_texture_trimmed(const std::string &asset_path, uint64_t hash) {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  const auto it = g_trimmed.find(asset_path);
  return it != g_trimmed.end() && it->second == hash;
}

void procedural_texture_set_preview(const std::string &asset_path, bool on) {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  if (on) g_previews.insert(asset_path);
  else g_previews.erase(asset_path);
}
void procedural_texture_cache_forget(const std::string &asset_path) {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  g_cache.erase(asset_path);
  g_cache.erase(asset_path + "#preview");
  g_trimmed.erase(asset_path);
}

void procedural_texture_clear_previews() {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  g_previews.clear();
}
bool procedural_texture_preview() {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  return !g_previews.empty();
}

void procedural_texture_cache_clear() {
  std::lock_guard<std::mutex> lock(g_cache_mutex);
  g_cache.clear();
  g_trimmed.clear();
}

/* ===================================================================== */
/* Presets                                                                */
/* ===================================================================== */

/* The presets by theme (round 327), the themes in their menu's order; an anime one sits with its subject. */
const std::vector<TexturePreset> &texture_presets() {
  static const std::vector<TexturePreset> presets = {
      {"Noise", "Basics", false},          {"Perlin Noise", "Basics", false},    {"Checker", "Basics", false},         {"Gradient", "Basics", false},
      {"Stripes", "Basics", false},        {"Bricks", "Architecture", false},    {"Tiles", "Architecture", false},
      {"Plaster", "Architecture", false},  {"Roof Tiles", "Architecture", false}, {"Windows", "Architecture", false},
      {"Anime Wall", "Architecture", true}, {"Anime Windows", "Architecture", true}, {"Anime Roof", "Architecture", true},
      {"Wood Floor", "Floors & Wood", false}, {"Planks", "Floors & Wood", false}, {"Tatami", "Floors & Wood", false},
      {"Grass", "Nature", false},          {"Leaves", "Nature", false},          {"Rock", "Nature", false},
      {"Water", "Nature", false},          {"Sand", "Nature", false},            {"Moss", "Nature", false},
      {"Snow", "Nature", false},           {"Anime Grass", "Nature", true},      {"Anime Leaves", "Nature", true},
      {"Anime Rock", "Nature", true},      {"Anime Water", "Nature", true},      {"Sky", "Sky & Weather", false},
      {"Clouds", "Sky & Weather", false},  {"Anime Sky", "Sky & Weather", true}, {"Anime Clouds", "Sky & Weather", true},
      {"Brushed Metal", "Metal & Fabric", false}, {"Rust", "Metal & Fabric", false}, {"Fabric Weave", "Metal & Fabric", false},
      {"Kiln Brick", "Architecture", false}, {"Glazed Subway", "Architecture", false},
      {"Awning Canvas", "Metal & Fabric", false}, {"Ripple Silk", "Metal & Fabric", false},
      {"Basalt", "Stone", false},          {"Rose Quartz", "Stone", false},
      {"Marble", "Stone", false},          {"Granite", "Stone", false},
  };
  return presets;
}

const std::vector<std::string> &texture_preset_themes() {
  static const std::vector<std::string> themes = {"Basics", "Architecture", "Floors & Wood", "Nature", "Sky & Weather", "Metal & Fabric", "Stone"};
  return themes;
}


const std::vector<std::string> &texture_preset_names() {
  static const std::vector<std::string> names = [] {
    std::vector<std::string> n;
    for (const TexturePreset &p : texture_presets()) n.push_back(p.name);
    return n;
  }();
  return names;
}

namespace {
/* A preset's layer field set by its name (round 327): numbers, enumerations by index, colours. */
struct PresetField : Reflector {
  std::string key;
  float number = 0.0f;
  Vec3 colour{0.0f};
  bool is_colour = false, done = false;
  void field(const char *n, float &v, float, float mn, float mx) override {
    if (!done && !is_colour && key == n) v = std::max(mn, std::min(mx, number)), done = true;
  }
  void field(const char *n, int &v, int mn, int mx) override {
    if (!done && !is_colour && key == n) v = std::max(mn, std::min(mx, (int)std::lround(number))), done = true;
  }
  void field(const char *n, bool &v) override {
    if (!done && !is_colour && key == n) v = number != 0.0f, done = true;
  }
  void field(const char *, Vec3 &) override {}
  void color(const char *n, Vec3 &v) override {
    if (!done && is_colour && key == n) v = colour, done = true;
  }
  void enumeration(const char *n, int &v, const char *const *, int count) override {
    if (!done && !is_colour && key == n) v = std::max(0, std::min(count - 1, (int)std::lround(number))), done = true;
  }
  void text(const char *, std::string &) override {}
  void mesh(const char *, MeshPtr &) override {}
};
Vec3 hex_colour(uint32_t c) { return {((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f}; }
int g_preset_misses = 0;  // (a preset naming a field its layer hasn't: counted, and the tests want none - review 328)
void set_num(TextureLayer *l, const char *k, float v) {
  if (!l) return;
  PresetField f;
  f.key = k, f.number = v;
  l->reflect(f);
  if (!f.done) g_preset_misses++, Log::warn("texture preset: %s has no field '%s'", l->type_name(), k);
}
void set_col(TextureLayer *l, const char *k, uint32_t c) {
  if (!l) return;
  PresetField f;
  f.key = k, f.colour = hex_colour(c), f.is_colour = true;
  l->reflect(f);
  if (!f.done) g_preset_misses++, Log::warn("texture preset: %s has no colour '%s'", l->type_name(), k);
}

/* The presets made in round 327 from the layers there are. False for other names. */
bool themed_texture_preset(ProceduralTexture &t, const std::string &preset) {
  auto noise = [&](float scale, uint32_t col, int blend, float op, int targets) {
    TextureLayer *n = t.add("Noise");
    set_num(n, "Scale", scale), set_col(n, "Color", col);
    if (n) n->blend = blend, n->opacity = op, n->targets = targets;
    return n;
  };
  const int mul = (int)LayerBlend::Multiply, over = (int)LayerBlend::Overlay, normal = (int)LayerBlend::Normal;
  if (preset == "kiln brick" || preset == "glazed subway") {
    const bool glaze = preset == "glazed subway";
    t.physical_size = glaze ? 1.2f : 2.0f;
    TextureLayer *b = t.add("Brick");
    set_num(b, "Rows", glaze ? 12 : 16);
    set_num(b, "Columns", glaze ? 4 : 8);
    set_num(b, "Mortar", glaze ? 0.025f : 0.08f);
    set_num(b, "Color Jitter", glaze ? 0.04f : 0.4f);
    set_col(b, "Color", glaze ? 0x47AFA1 : 0x952F14);
    set_col(b, "Mortar Color", glaze ? 0xE5EAE4 : 0x372F2B);
    noise(glaze ? 6 : 45, 0xFFFFFF, mul, glaze ? 0.08f : 0.35f, TargetAlbedo);
    return true;
  }
  if (preset == "awning canvas" || preset == "ripple silk") {
    const bool silk = preset == "ripple silk";
    t.physical_size = silk ? 0.5f : 1.0f;
    TextureLayer *w = t.add("Wave");
    set_num(w, "Bands", silk ? 14 : 5);
    set_num(w, "Direction", silk ? 2 : 1);
    set_num(w, "Distortion", silk ? 0.7f : 0);
    set_col(w, "Color", silk ? 0xBD90C9 : 0xF7EBCC);
    set_col(w, "Color 2", silk ? 0x21143A : 0x0A2E56);
    noise(90, 0xFFFFFF, mul, silk ? 0.06f : 0.25f, TargetAlbedo | TargetHeight);
    return true;
  }
  if (preset == "basalt" || preset == "rose quartz") {
    const bool rose = preset == "rose quartz";
    t.physical_size = rose ? 0.6f : 2.0f;
    TextureLayer *p = t.add("Perlin Noise");
    set_num(p, "Scale", rose ? 5 : 16);
    set_num(p, "Turbulence", rose);
    set_num(p, "Distortion", rose ? 1.3f : 0.3f);
    set_col(p, "Color", rose ? 0xFFEDE0 : 0x505762);
    set_col(p, "Color 2", rose ? 0xB95065 : 0x07090D);
    noise(65, 0xFFFFFF, mul, rose ? 0.12f : 0.5f, TargetAlbedo | TargetHeight);
    return true;
  }
  if (preset == "gradient") return t.add("Gradient"), true;
  if (preset == "perlin noise") return t.add("Perlin Noise"), true;  // (round 328)
  if (preset == "stripes") return t.add("Stripes"), true;
  if (preset == "plaster") {
    t.physical_size = 2.0f;
    t.add("Plaster");
    noise(8.0f, 0xD8D2C4, mul, 0.2f, TargetAlbedo | TargetHeight);
    return true;
  }
  if (preset == "roof tiles") return t.physical_size = 2.0f, t.add("Roof Tiles"), true;
  if (preset == "windows") return t.physical_size = 6.0f, t.add("Window Grid"), true;
  if (preset == "planks") {
    t.physical_size = 3.0f;
    TextureLayer *w = t.add("Wood Floor");
    set_num(w, "Rows", 4);
    noise(6.0f, 0x6B4A2B, over, 0.25f, TargetAlbedo);
    return true;
  }
  if (preset == "grass") return t.add("Grass"), noise(10.0f, 0x3F6B2A, mul, 0.3f, TargetAlbedo), true;
  if (preset == "leaves") return t.add("Leaves"), true;
  if (preset == "rock") return t.physical_size = 2.0f, t.add("Rocks"), noise(4.0f, 0x777068, over, 0.3f, TargetAlbedo | TargetHeight), true;
  if (preset == "water") return t.physical_size = 4.0f, t.add("Water"), true;
  if (preset == "sand") {
    noise(24.0f, 0xD9C08A, normal, 1.0f, TargetAlbedo | TargetHeight | TargetRoughness);
    TextureLayer *w = t.add("Wave");
    set_num(w, "Bands", 6), set_col(w, "Color", 0xCDB27A), set_col(w, "Color 2", 0xE3CC98);
    if (w) w->blend = over, w->opacity = 0.35f;
    return true;
  }
  if (preset == "moss") {
    noise(6.0f, 0x4C6B2E, normal, 1.0f, TargetAlbedo | TargetHeight | TargetRoughness);
    TextureLayer *v = t.add("Voronoi");
    set_num(v, "Cells", 14), set_col(v, "Color", 0x5E7F36), set_col(v, "Edge Color", 0x2F4419);
    if (v) v->blend = over, v->opacity = 0.5f;
    return true;
  }
  if (preset == "snow") {
    noise(10.0f, 0xF2F5FA, normal, 1.0f, TargetAlbedo | TargetHeight | TargetRoughness);
    noise(40.0f, 0xDDE6F2, mul, 0.2f, TargetAlbedo);
    return true;
  }
  if (preset == "sky") return t.physical_size = 100.0f, t.add("Sky Gradient"), true;
  if (preset == "clouds") return t.physical_size = 20.0f, t.add("Clouds"), true;
  if (preset == "brushed metal") {  // (Gabor kernels all along one way: brushed - round 328)
    TextureLayer *g = t.add("Gabor");
    set_num(g, "Scale", 24), set_num(g, "Frequency", 3.0f), set_num(g, "Anisotropy", 1.0f), set_col(g, "Color", 0xC4C8CE), set_col(g, "Color 2", 0x8E939A);
    if (g) g->targets = TargetAlbedo | TargetHeight | TargetRoughness | TargetMetallic;
    noise(30.0f, 0xAEB2B8, over, 0.2f, TargetAlbedo);
    return true;
  }
  if (preset == "rust") {
    noise(5.0f, 0x8A4B22, normal, 1.0f, TargetAlbedo | TargetHeight | TargetRoughness);
    TextureLayer *w = t.add("Edge Wear");
    if (w) w->opacity = 0.7f;
    noise(18.0f, 0x5A2E14, mul, 0.4f, TargetAlbedo);
    return true;
  }
  if (preset == "fabric weave") {
    TextureLayer *c = t.add("Checker");
    set_num(c, "Count", 64), set_col(c, "Color", 0x5B6F8C), set_col(c, "Color 2", 0x4A5C76);
    noise(40.0f, 0x55698A, over, 0.3f, TargetAlbedo | TargetHeight);
    return true;
  }
  if (preset == "marble") {
    TextureLayer *w = t.add("Wave");
    set_num(w, "Bands", 3), set_num(w, "Distortion", 1.6f), set_num(w, "Direction", 2), set_col(w, "Color", 0xF4F1EC), set_col(w, "Color 2", 0x9C9A98);
    TextureLayer *warp = t.add("Warp");
    set_num(warp, "Strength", 0.08f);
    return true;
  }
  if (preset == "granite") {
    TextureLayer *v = t.add("Voronoi");
    set_num(v, "Cells", 40), set_num(v, "Color Jitter", 0.6f), set_col(v, "Color", 0x8C8783), set_col(v, "Edge Color", 0x3C3936);
    noise(30.0f, 0x6E6A66, over, 0.5f, TargetAlbedo | TargetHeight);
    return true;
  }
  return false;
}
}  // namespace

int texture_preset_field_misses() { return g_preset_misses; }

/* The anime background presets (task 0150): one cel-toned generator each; the cards (leaves, grass, clouds) cut out
 * by their cover. Returns false for other names. */
static bool anime_texture_preset(ProceduralTexture &t, const std::string &preset) {
  struct P {
    const char *name, *layer;
    float size;
    bool alpha;  // a card: the albedo's alpha from its cover
  };
  static const P presets[] = {{"anime leaves", "Leaves", 1.0f, true}, {"anime grass", "Grass", 1.0f, true}, {"anime wall", "Plaster", 2.0f, false},
                              {"anime windows", "Window Grid", 6.0f, false}, {"anime roof", "Roof Tiles", 2.0f, false}, {"anime sky", "Sky Gradient", 100.0f, false},
                              {"anime clouds", "Clouds", 20.0f, true}, {"anime rock", "Rocks", 2.0f, false}, {"anime water", "Water", 4.0f, false}};
  for (const P &p : presets) {
    if (preset != p.name) continue;
    t.physical_size = p.size;
    t.alpha_from_cover = p.alpha;
    t.use_normal = false;  // (a drawn look: flat, the tones do the shading)
    t.add(p.layer);
    return true;
  }
  return false;
}

bool apply_texture_preset(ProceduralTexture &t, const std::string &preset_in) {
  const std::string preset = to_lower(preset_in);
  t.layers.clear();
  if (preset == "bricks" || preset == "brick") {
    t.physical_size = 2.0f;
    t.add("Brick");
    if (TextureLayer *n = t.add("Noise")) n->blend = (int)LayerBlend::Multiply, n->opacity = 0.25f, n->targets = TargetAlbedo;
    if (TextureLayer *w = t.add("Edge Wear")) w->opacity = 0.6f;
  }
  else if (preset == "wood floor" || preset == "wood" || preset == "woodfloor") {
    t.physical_size = 2.0f;
    t.add("Wood Floor");
    if (TextureLayer *n = t.add("Noise")) n->blend = (int)LayerBlend::Overlay, n->opacity = 0.15f, n->targets = TargetAlbedo;
  }
  else if (preset == "tatami") {
    t.physical_size = 1.8f;
    t.add("Tatami");
  }
  else if (preset == "tiles" || preset == "tile") {
    t.physical_size = 1.0f;
    t.add("Tiles");
    if (TextureLayer *n = t.add("Noise")) n->blend = (int)LayerBlend::Multiply, n->opacity = 0.2f, n->targets = TargetAlbedo;
  }
  else if (preset == "noise") {
    t.add("Noise");
  }
  else if (preset == "checker") {
    t.add("Checker");
  }
  else if (!anime_texture_preset(t, preset) && !themed_texture_preset(t, preset)) {
    t.touch();
    return false;
  }
  t.touch();
  return true;
}

}  // namespace bl
