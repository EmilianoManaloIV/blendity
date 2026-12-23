// SPDX-License-Identifier: GPL-2.0-or-later
// Tile-binned, multithreaded software rasterizer.
//
// Pipeline (Fundamentals of Computer Graphics ch. 8 "Viewing", ch. 9 "The
// Graphics Pipeline"; Game Engine Architecture Vol. II ch. 11 "Rendering"):
//   1. vertex stage  : model -> clip space (+ Gouraud lighting)  (parallel)
//   2. primitive stage: near-plane clipping, back-face culling,
//                      perspective divide, viewport transform     (parallel)
//   3. binning       : per-chunk counting sort into screen tiles  (parallel)
//   4. raster stage  : per-tile edge functions, z-buffer, id buffer (parallel)
//   5. shading stage : (Deferred) one PBR evaluation per visible pixel from a
//                      visibility buffer, EEVEE-style                (parallel)
// The id buffer gives pixel-exact picking & selection outlines, the same idea
// as Blender's GPU selection (blender/source/blender/gpu/intern/gpu_select.cc)
// and the overlay engine's outline pass (blender/source/blender/draw/engines/overlay).
#pragma once

#include "../core/math.h"
#include "../scene/material.h"
#include "canvas.h"
#include "shading.h"
#include "reflection_probe.h"

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace bl {

/* Triangulated, render-ready geometry (a Blender "batch"/"mesh cache"). */
struct RenderMesh {
  std::vector<Vec3> positions;
  std::vector<Vec3> normals;
  std::vector<Vec2> uvs;            // empty if the mesh has no UV map
  std::vector<Vec4> tangents;       // xyz + bitangent sign; filled on demand
  std::vector<uint32_t> indices;    // 3 per triangle
  std::vector<uint32_t> tri_face;   // source polygon per triangle
  std::vector<uint16_t> tri_material;  // material slot per triangle
  std::shared_ptr<const MaterialContacts> contacts;  // live Blockout only (ADR 0207)
  std::vector<uint32_t> tri_corner;    // 3 per triangle: the mesh corner each came from (lightmap UVs)
  AABB bounds;
  /* Different for every build (never reused, unlike a pointer + version after a free), so caches of
   * what was drawn from it (shadow maps, voxel grids) can key on it. 0 = not cacheable (built by hand). */
  uint64_t serial = 0;
  /* The same for every render cache of one mesh at one version (task 0088): the triangles and their positions,
   * whatever the normals or UVs - the flat cache Edit Mode shades and the smooth one renders use have one shape. What
   * depth alone depends on (a shadow map) keys on it. 0 = not known (built by hand): use `serial`. */
  uint64_t shape = 0;
  /* The serial of the full build this one came from: it stays while the positions move in place (a deforming
   * modifier, ADR 0022; an Edit Mode drag, ADR 0034), when `serial` moves. Same topology, split pattern and triangle
   * order - but not the same `indices`: quads and n-gons are split again from the new positions. */
  uint64_t build_serial = 0;
  /* Task 0099: after an in-place move, the serial it moved from and what changed since - vertex ranges and index
   * ranges, each (first, count) - so a copy kept elsewhere (the GPU views') sends only those. 0 after a build. */
  uint64_t moved_from = 0;
  std::vector<std::pair<uint32_t, uint32_t>> moved_vertices, moved_indices;
  size_t tri_count() const { return indices.size() / 3; }
};

/* A baked lightmap page (task 0012): linear light per texel, what albedo multiplies (irradiance / pi). */
struct Lightmap {
  int width = 0, height = 0;
  std::vector<Vec3> texels;
  /* Round 454: a mask page's fourth channel (Unity's shadowmask holds four lights); empty = 1 everywhere, as on every
   * colour page. */
  std::vector<float> alpha;
  /* Task 0197: which page this is - a new number for every page made, copied or moved into (the GPU views keep their
   * copy by it: pages are published whole, never written after they are shown). */
  uint64_t serial = next_serial();
  Lightmap() = default;
  Lightmap(const Lightmap &o) : width(o.width), height(o.height), texels(o.texels), alpha(o.alpha) {}
  Lightmap(Lightmap &&o) noexcept : width(o.width), height(o.height), texels(std::move(o.texels)), alpha(std::move(o.alpha)) {}
  Lightmap &operator=(const Lightmap &o) {
    width = o.width, height = o.height, texels = o.texels, alpha = o.alpha, serial = next_serial();
    return *this;
  }
  Lightmap &operator=(Lightmap &&o) noexcept {
    width = o.width, height = o.height, texels = std::move(o.texels), alpha = std::move(o.alpha), serial = next_serial();
    return *this;
  }
  static uint64_t next_serial() {
    static std::atomic<uint64_t> n{1};
    return n++;
  }
  /* Bilinear, clamped at the edges; texel centres at ((i + 0.5) / width, (j + 0.5) / height). */
  Vec3 sample(Vec2 uv) const;
  /* Round 454: the same with the fourth channel (a mask page's); 1 where the page holds none. */
  Vec4 sample4(Vec2 uv) const;
};

/* Round 444 (ADR 0117): whether a light's direct light is in a surface's baked light already. */
inline bool light_baked_here(int bake_mode, bool lightmapped, bool probe_baked) {
  if (bake_mode == 2) return lightmapped || probe_baked;
  return bake_mode == 3 && lightmapped;
}
/* Round 444: Unity's default Realtime Shadow Color (Lighting > Subtractive): what a moving object's shadow darkens a
 * Subtractive lightmap toward. */
constexpr Vec3 kSubtractiveShadowColor{0.42f, 0.478f, 0.627f};
/* Round 444: a Shadowmask Mixed light's mask channel (bake_mode 4-7 since round 454: Unity's four), -1 otherwise. */
inline int light_mask_channel(int bake_mode) { return bake_mode >= 4 && bake_mode <= 7 ? bake_mode - 4 : -1; }

struct RenderLight {
  enum Type { Directional = 0, Point = 1, Spot = 2, Area = 3 } type = Directional;
  /* What the bake holds of it: 0 Realtime (nothing), 1 Mixed (its bounce), 2 Baked (in the lightmaps and baked probes:
   * skipped where they light), round 444: 3 a Subtractive Mixed light (in the lightmaps: skipped on lightmapped
   * surfaces only), 4-7 a Shadowmask Mixed light (realtime, its shadow on lightmapped surfaces from mask channel 0-3). */
  int bake_mode = 0;
  Vec3 direction{0, -1, 0};  // the way the light points (directional, spot, area)
  Vec3 right{1, 0, 0};       // area: the rectangle's width direction (height = cross(direction, right))
  float cos_outer = 0.0f, cos_inner = 0.0f;  // spot cone (cosines of the half angles)
  float width = 1.0f, height = 1.0f;         // area size
  bool disk = false;                          // area shape: ellipse instead of rectangle
  Vec3 position;
  Vec3 color{1, 1, 1};
  float intensity = 1.0f;
  float range = 10.0f;
  bool shadows = true;
  /* Round 424: the bake's light size - a point or spot light's ball radius (m), a sun's full angle (degrees). */
  float shadow_radius = 0.0f, shadow_angle = 0.0f;
  /* Round 425: a bake's copy of a Baked or Mixed point or spot light falls off as Unity's built-in pipeline bakes it - the
   * legacy curve 1 / (1 + 25 (d / Range)^2), windowed to nothing at Range by (1 - (d / Range)^4)^2 - not as the views
   * draw it. */
  bool baked_falloff = false;
};

/* An area light is an emissive plane (task 0155, ADR 0050): a Lambertian emitter of radiance intensity x pi over its
 * whole surface - a quad with an emissive material of strength pi x Intensity gives the same light, and a bigger
 * panel gives more. What a point q of it sends toward p, besides N.L and the panel's area: the light's facing
 * cosine, the inverse square of the distance (no nearer than 1 cm, so a surface touching the panel stays finite)
 * and the Range as a window that fades to nothing at Range (Unreal's), not as the falloff. */
inline float area_light_falloff(const RenderLight &l, Vec3 q, Vec3 p) {
  const Vec3 d = p - q;
  const float r2 = dot(d, d);
  const float c = dot(l.direction, d);  // the facing distance: the light's normal toward p
  if (!(c > 0.0f) || !finite_bits(r2)) return 0.0f;
  const float r = std::sqrt(r2), rr = r / (l.range > 1e-3f ? l.range : 1e-3f), rr2 = rr * rr;
  float w = 1.0f - rr2 * rr2;
  w = w > 0.0f ? w * w : 0.0f;
  return (c / r) * w / (r2 > 1e-4f ? r2 : 1e-4f);
}
/* The panel's area in square metres (an ellipse's pi / 4 of its box); a light scaled to nothing keeps a square
 * centimetre, so it still shows where it is. */
inline float area_light_area(const RenderLight &l) {
  const float a = std::fabs(l.width * l.height) * (l.disk ? 0.25f * kPi : 1.0f);
  return finite_bits(a) && a > 1e-4f ? a : 1e-4f;
}

/* A point or spot light's falloff with distance: the views' curve (1 - d / Range)^2, or a bake's legacy curve (round 425,
 * RenderLight::baked_falloff). */
inline float range_falloff(const RenderLight &l, float dist) {
  const float x = dist / (l.range > 1e-3f ? l.range : 1e-3f);
  if (!l.baked_falloff) {
    const float f = 1.0f - x;
    return f > 0.0f ? f * f : 0.0f;
  }
  if (!(x < 1.0f)) return 0.0f;
  const float w = 1.0f - x * x * x * x;
  return w * w / (1.0f + 25.0f * x * x);
}

/* How much of a point, spot or area light reaches p, besides the N.L term:
 * the range falloff (range_falloff: the views' curve, or a bake's Unity legacy curve), the spot cone with its soft
 * edge; an area light taken at its centre (area_light_falloff: its facing, the
 * inverse square, the window). L points from p toward the light. */
inline float light_falloff(const RenderLight &l, Vec3 p, Vec3 L) {
  if (l.type == RenderLight::Directional) return 1.0f;
  if (l.type == RenderLight::Area) return area_light_area(l) * area_light_falloff(l, l.position, p);
  const float dist = length(l.position - p);
  float f = range_falloff(l, dist);
  const float c = -(l.direction.x * L.x + l.direction.y * L.y + l.direction.z * L.z);  // toward p, from the light
  if (l.type == RenderLight::Spot) {
    const float d = l.cos_inner - l.cos_outer;
    float t = d > 1e-6f ? (c - l.cos_outer) / d : (c >= l.cos_outer ? 1.0f : 0.0f);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    f *= t * t * (3.0f - 2.0f * t);
  }
  return f;
}

/* A point on an area light: a, b in [-0.5, 0.5] across its width and its height. A disk maps the square
 * onto its ellipse concentrically (Shirley-Chiu: equal areas stay equal, so a uniform grid stays uniform). */
inline Vec3 area_light_point(const RenderLight &l, float a, float b) {
  if (l.disk) {
    const float u = 2.0f * a, v = 2.0f * b;
    float r = 0.0f, th = 0.0f;
    if (u != 0.0f || v != 0.0f) {
      if (std::fabs(u) > std::fabs(v)) r = u, th = (kPi / 4.0f) * (v / u);
      else r = v, th = (kPi / 2.0f) - (kPi / 4.0f) * (u / v);
    }
    a = 0.5f * r * std::cos(th);
    b = 0.5f * r * std::sin(th);
  }
  const Vec3 up = normalize(cross(l.direction, l.right));
  return l.position + l.right * (a * l.width) + up * (b * l.height);
}

/* An area light's irradiance at p over intensity x pi, unshadowed: the integral over its surface of
 * max(0, n.L) x area_light_falloff (the facing cosine, the inverse square, the window), by Gauss quadrature
 * with the horizon clipped out. What the path tracers' next-event estimate converges to without shadows, with no
 * noise (the lightmaps, probes and views take it). A large light near a surface lights faces turned away from
 * its centre, which a point at the centre doesn't (task 0030: black sides on a cube under a 10 m light). */
float area_light_irradiance(const RenderLight &l, Vec3 p, Vec3 n);
/* The direction to an area light's representative point for a specular lobe (Karis 2013): the point of
 * the light nearest the reflection ray R, else the nearest to p. Also its facing toward p, and the point itself. */
Vec3 area_light_specular_dir(const RenderLight &l, Vec3 p, Vec3 R, float &facing, Vec3 *point = nullptr);

struct VoxelGIFrame;  // voxel_gi.h
struct Rsm;
struct ProbeFrame;  // probe_volume.h
struct LightVolumeFrame;  // light_volume_bake.h

struct LightingEnv {
  Vec3 sky{0.45f, 0.52f, 0.62f};
  Vec3 equator{0.32f, 0.34f, 0.36f};
  Vec3 ground{0.16f, 0.15f, 0.14f};
  std::vector<RenderLight> lights;
  Vec3 camera_pos;
  /* Deferred / path-traced only: */
  const Environment *environment = nullptr;
  const ShadowMap *shadow = nullptr;  // for lights[shadow_light]
  int shadow_light = -1;
  /* Round 454 (ADR 0118): Unity's Shadowmask Mode - 0 Shadowmask, 1 Distance Shadowmask (the key light's realtime shadow
   * within shadow_distance metres of the camera, its mask beyond, a fade over the last tenth). */
  int shadowmask_mode = 0;
  float shadow_distance = 150.0f;
  const VoxelGIFrame *gi = nullptr;   // voxel GI (task 0013): null = off
  /* Realtime lightmaps read without a GI pass this frame (task 0020, Manual): whether the shown bake lacks
   * the sun's bounce (lightmapped surfaces add the maps'), and the specular occlusion setting. */
  bool rt_bounce_not_baked = false;
  float rt_specular_occlusion = 0.0f;
  const ProbeFrame *probes = nullptr; // probe volumes (task 0014): null = none
  const LightVolumeFrame *light_volumes = nullptr;  // round 443 (task 0419): baked VRC Light Volumes - an object without a lightmap takes their light where they hold it; null = none
  std::vector<RenderProbe> reflection_probes;  // round 401: Unity's reflection probes with a bake (the specular environment inside their boxes)
  bool unity_brdf = false;  // round 405: a scene from Unity - the probes' and the sky's reflection weighted as Unity's BRDF does
  ViewTransform view_transform = ViewTransform::Standard;
  float exposure = 0.0f;
};

/* Round 454 (ADR 0118): a Shadowmask light's visibility on a lightmapped point from its realtime shadow and its baked mask:
 * the darker of the two; under Distance Shadowmask, for the light with a realtime map (`has_map`), the realtime shadow
 * within 0.9 x Shadow Distance of the camera, the mask beyond the distance, a linear fade between. The card's
 * mask_combine is the same rule. */
float shadowmask_visibility(const LightingEnv &env, bool has_map, float realtime, float mask, float camera_distance);

struct DrawItem {
  const RenderMesh *mesh = nullptr;
  Mat4 model;
  Vec3 albedo{0.8f, 0.8f, 0.8f};  // Gouraud mode colour
  float specular = 0.25f;
  uint32_t id = 0;
  bool unlit = false;
  bool double_sided = false;
  const std::vector<MaterialPtr> *materials = nullptr;  // Deferred mode (null = default material)
  bool receive_shadows = true;
  bool cast_shadows = true;  // round 415 (ADR 0109): the renderer's Cast Shadows (Unity's Shadows Off): out of the shadow maps on both devices
  const std::vector<uint8_t> *face_highlight = nullptr;  // edit mode: tint selected faces
  /* Baked lighting: its page and the lightmap UVs, 3 per render-mesh triangle (null = not lightmapped). */
  const Lightmap *lightmap = nullptr;
  const std::vector<Vec2> *lightmap_uv = nullptr;
  const Lightmap *lightmap_dir = nullptr;  // round 426: its direction page (same size and UVs), when the bake is directional
  const Lightmap *shadowmask = nullptr;    // round 444: its shadowmask page (same size and UVs), in a Shadowmask bake
  bool use_probes = false;  // takes its indirect light from the probe volume (no lightmap)
  /* Realtime lightmaps (task 0016): voxel GI's bounce and sky share per texel, with their UVs (3 per
   * triangle). Set: the per-pixel GI pass reads these instead of tracing. realtime_lm: the editor wants
   * one for this item (Contribute GI, Receive GI = Lightmaps). */
  const Lightmap *rt_bounce = nullptr, *rt_sky = nullptr;
  const std::vector<Vec2> *rt_uv = nullptr;
  bool realtime_lm = false;
  Vec3 highlight_color{1.0f, 0.55f, 0.1f};
  bool always_cull = false;  // an outline's inverted hull (ADR 0020): back faces culled whatever the view's setting
  Vec3 local_key{0, 1, 0};   // the key light's direction in the item's own space (task 0149: the face shadow map), set by the renderer
  /* Gouraud mode: a colour per render vertex instead of albedo (Weight Paint's weight colours, task 0046). */
  const std::vector<Vec3> *vertex_colors = nullptr;
  /* Task 0533: the mesh's render colour layer per render vertex, for materials with Vertex Color (nullptr: none). */
  const std::vector<Vec4> *material_colors = nullptr;
  /* Camera Flatten (round 334): `model` places the flattened shape; the normals, the face shadow map's key and the
   * object's own space for shading come from `shade_model`, the true placement. */
  bool flattened = false;
  bool view_shaped = false;  // (round 339: its mesh is a camera view's - View Angle Shapes - the plain mesh's topology and UVs)
  Mat4 shade_model;
  /* Round 519 (ADR 0146): a skinned mesh the card poses. `mesh` is then the card's stand-in (the rest's render mesh, whose
   * serial and triangles are the rest's: a pose never changes them), `skin` the posed mesh the CPU makes the vertices from
   * if the card can't (Editor::skin_item_cpu), `skin_box` a box holding every posed vertex (culling and the shadow fit read
   * it through draw_bounds), `skin_stamp` what the pose is (a hash of its palette: part of the item's words). Only a card
   * view's gather makes such items; every other reader gets the posed render mesh in `mesh`. */
  const struct Mesh *skin = nullptr;
  bool skin_tangents = false;
  AABB skin_box;
  uint64_t skin_stamp = 0;
  const char *skin_note = nullptr;  // a skinned mesh left on the CPU: why (listed in the view's notes)
};
/* The item's bounds in its mesh's space: the card's skin box while the card poses it, else the mesh's own. */
inline AABB draw_bounds(const DrawItem &it) { return it.skin_box.valid() ? it.skin_box : it.mesh->bounds; }

/* Round 334: a placement squashed along the unit direction d about the pivot p, keeping `keep` (0..1] of the depth:
 * T(p) . (I + (keep - 1) d d^T) . T(-p). */
Mat4 flatten_matrix(Vec3 p, Vec3 d, float keep);

enum class ShadeMode { Gouraud = 0, Deferred = 1, DepthOnly = 2 };

struct RasterOptions {
  bool multithreaded = true;
  bool backface_culling = true;
  bool frustum_culling = true;
  /* Solve each row's exact inside span instead of scanning the whole bounding box. */
  bool span_rows = true;
  /* Fast triangle setup: AVX2 rejection of 8 triangles at a time (when the CPU
   * has it) and a no-clipping fast path. Off = the general path only (tests
   * check both give the same image). */
  bool fast_setup = true;
  /* A material the same everywhere but for the normal is evaluated once per triangle, not per pixel (task 0088).
   * Off = per pixel (tests check both give the same image). */
  bool uniform_shading = true;
  /* Plain-material pixels lit 8 at a time with AVX2 where the CPU has it (task 0091, ADR 0035): the same operations in
   * the same order as the scalar shader, so the same picture. Off = one pixel at a time. */
  bool simd_shading = true;
  int tile_size = 64;
  ShadeMode shade = ShadeMode::Gouraud;
  /* Camera filters' raster stage (ADR 0007), all off by default:
   * - vertex_snap: screen positions rounded to this many pixels (the PS1's integer vertices);
   * - affine_uv: UVs interpolated in screen space, without perspective correction (PS1 / Saturn);
   * - tex: texture filter, size cap and mipmaps instead of the materials'. */
  float vertex_snap = 0.0f;
  bool affine_uv = false;
  TexOverride tex;
  /* Transparent materials drawn as a checkerboard of opaque pixels, no blending (Saturn's mesh). */
  bool screen_door = false;
};

struct RasterStats {
  int objects_submitted = 0, objects_culled = 0;
  size_t tris_submitted = 0, tris_rasterized = 0;
  double ms_vertex = 0, ms_setup = 0, ms_bin = 0, ms_raster = 0, ms_shade = 0, ms_total = 0;
  double ms_clear = 0;  // clearing the planes (not in ms_total, which is flush())
  double ms_gi = 0;     // voxel GI's per-pixel pass: tracing and blurring the receivers (part of ms_shade)
  size_t gi_traced = 0; // receivers the per-pixel pass traced (realtime lightmaps spare theirs)
  size_t pixels_simd = 0;  // pixels lit 8 at a time (task 0091)
};

/* Color plus depth, id and visibility planes. color may point into a larger
 * image (stride) or be null for depth-only targets (shadow maps). */
struct RenderTarget {
  uint32_t *color = nullptr;
  int stride = 0;
  int width = 0, height = 0;
  std::vector<float> depth;
  std::vector<uint32_t> ids;
  std::vector<uint32_t> vis;  // deferred: packed triangle reference + 1
  /* Optional linear light before exposure and tone mapping (camera filters' bloom, task 0007): filled
   * by deferred shading when want_hdr is set, with the view transform and exposure that encoded the
   * colour. A pixel it didn't shade (the sky, see-through surfaces) has x = -1. */
  bool want_hdr = false;
  bool filters_on_card = false;  // round 416 (ADR 0110): the camera's filters ran on the card over this picture (the CPU's passes are skipped)
  std::vector<Vec3> hdr;
  ViewTransform hdr_view_transform = ViewTransform::Standard;
  float hdr_exposure = 0.0f;
  void attach(Image &img, const Recti &r);
  /* Depth alone (a shadow map): no colour and no ids plane - nothing picks in it (task 0085). */
  void make_depth_only(int w, int h);
  void resize_planes(bool with_ids = true);
  /* (Task 0421) What the planes hold, by capacity - the colour is the image's, not counted. */
  size_t plane_bytes() const {
    return depth.capacity() * sizeof(float) + (ids.capacity() + vis.capacity()) * sizeof(uint32_t) + hdr.capacity() * sizeof(Vec3);
  }
  uint32_t id_at(int x, int y) const {
    return (x >= 0 && y >= 0 && x < width && y < height && !ids.empty()) ? ids[(size_t)y * width + x] : 0;
  }
  float depth_at(int x, int y) const {
    return (x >= 0 && y >= 0 && x < width && y < height) ? depth[(size_t)y * width + x] : 1.0f;
  }
};

class SplatPass;  // gsplat_raster.h (round 532)
struct Shade8Tri;  // a triangle as the 8-wide shader takes it (raster.cpp, task 0091)

class Renderer3D {
 public:
  void begin(RenderTarget *rt, const Mat4 &view, const Mat4 &proj, const LightingEnv &env, const RasterOptions &opt);
  /* Points finished drawing at another target and camera for overlays (lines, points, project),
   * keeping the frame's stats: a camera filter renders small, then draws overlays full size. */
  void rebind(RenderTarget *rt, const Mat4 &view, const Mat4 &proj) {
    rt_ = rt;
    view_ = view;
    proj_ = proj;
    vp_ = proj * view;
    inv_vp_ = vp_.inverse();
  }
  void clear(uint32_t color);
  /* The depth / id / visibility planes (and the colour when given) back to empty. */
  void clear_planes(const uint32_t *color);
  /* Unity-style procedural skybox gradient. */
  void clear_sky(const Mat4 &inv_view_proj, Vec3 sky, Vec3 horizon, Vec3 ground);
  /* Background from a World environment (HDRI / sky / colour), tone mapped. The planes clear at once; the colour is
   * filled by flush() after the opaque surfaces, only where none landed (task 0050: evaluating the sky for every pixel
   * and then shading over most of them cost 2 ms a view on 8 threads). env must live until flush(). */
  void clear_environment(const Mat4 &inv_view_proj, const Environment &env, ViewTransform vt, float exposure);
  void add(const DrawItem &item) { items_.push_back(item); }
  /* Round 532: Gaussian splats the next flush() blends in after the opaque pass and before the see-through one (null =
   * none; cleared by flush). The pass must live until flush() returns. */
  void set_splats(const SplatPass *p) { splats_ = p; }
  /* The renderer's own splat pass (review 532): it moves with the renderer - the editor swaps each window's renderer
   * into its views - so each view keeps the sorted orders of its own camera; made on first use. */
  SplatPass &splat_pass();
  /* Round 557: the scene has no splats any more - the room the pass kept for them goes back (76 MB of screen splats each
   * at 1M, and the sorted orders). */
  void release_splat_pass() { own_splats_.reset(); }
  void flush();

  /* Overlays drawn after flush() (grid, wireframes, gizmo lines). */
  void line(Vec3 a, Vec3 b, uint32_t color, bool depth_test = true, float depth_bias = 0.0f);
  void point(Vec3 p, float radius_px, uint32_t color, bool depth_test = true);
  /* Many lines, or points, at once (task 0089: an Edit Mode cage of 100,000 edges): `get(i, ...)` fills item i and
   * returns false to leave it out. Prepared in parallel, recorded in the order given: the same commands as one call
   * each. */
  void lines(size_t n, const std::function<bool(size_t, Vec3 &, Vec3 &, uint32_t &)> &get, bool depth_test, float bias = 0.0f);
  void points(size_t n, float r, const std::function<bool(size_t, Vec3 &, uint32_t &)> &get, bool depth_test);
  /* Between begin_overlay_batch() and end_overlay_batch(), line() and point() are recorded and then
   * drawn in parallel bands of rows. Each pixel still sees them in the order they were given, so the
   * picture is the same as drawing them one by one; the grid and an Edit Mode cage are thousands. */
  void begin_overlay_batch();
  void end_overlay_batch();
  /* Deferred shading writes a reflective shadow map instead of colour (voxel GI): what each pixel's
   * surface reflects of `sun`. Set before begin(); null turns it off. */
  void set_rsm_output(Rsm *out, const RenderLight &sun) {
    rsm_out_ = out;
    rsm_sun_ = sun;
  }
  /* Orange outline around pixels whose id is in `selected`, Unity/Blender style. */
  void outline_ids(const std::vector<uint32_t> &selected_sorted, uint32_t color, int width = 2);
  /* Task 0192 (ADR 0061): while a record is set, line(), point(), lines(), points() and outline_ids() are kept in it,
   * in the world and in order, instead of drawn - for the card to draw, or replay() to draw here as they would have. */
  struct OverlayRecord {
    struct Op {
      enum Kind : uint8_t { Line, Point, Outline } kind = Line;
      Vec3 a, b;
      uint32_t color = 0;
      float value = 0.0f;  // a line's bias, a dot's radius
      bool depth_test = true;
      uint32_t first = 0, count = 0;  // an outline's ids in `ids`; its width in `value`
    };
    std::vector<Op> ops;
    std::vector<uint32_t> ids;
    void clear() { ops.clear(), ids.clear(); }
  };
  void record_overlays(OverlayRecord *r) { record_ = r; }
  void replay(const OverlayRecord &r);

  bool project(Vec3 world, Vec2 &screen, float &depth) const;
  Ray screen_ray(float x, float y) const;
  const Mat4 &view_proj() const { return vp_; }
  float fog_depth(Vec3 p) const { return std::fabs(view_.point(p).z); }  // (round 401: the view depth Unity fogs by)
  const RasterStats &stats() const { return stats_; }
  /* A frame drawn elsewhere (task 0096: the GPU views) still reports what it drew. */
  void note_submitted(int objects, size_t tris) {
    stats_.objects_submitted = objects;
    stats_.tris_submitted = tris;
  }
  RenderTarget *target() const { return rt_; }
  /* (Task 0421) The scratch this renderer keeps between frames (capacities: cleared, not freed), and giving it back:
   * trim_scratch(keep) frees all of it when it exceeds `keep` bytes - between frames only (it does nothing inside an
   * overlay batch) - and returns what it freed. */
  size_t scratch_bytes() const;
  size_t trim_scratch(size_t keep);
  uint64_t use_count() const { return uses_; }  // (flushes and overlay batches: the editor trims a renderer that has drawn none for a while)

 private:
  struct ScreenTri {
    float x[3], y[3], z[3], iw[3];
    Vec3 c[3];  // Gouraud: colour / w.  Deferred: barycentrics in the source triangle
    uint32_t id;
    uint32_t item, prim;
  };
  /* A unit of setup work: up to kMaxChunkTris source triangles, from one or
   * many draw items (packing small objects keeps the per-chunk tile tables,
   * which every tile walks, few and small). */
  struct ChunkRange {
    uint32_t item, tri_begin, tri_end;
  };
  static constexpr uint32_t kRefShift = 16;  // vis / ref = (chunk << 16 | screen tri) + 1
  static constexpr uint32_t kMaxChunkTris = 32767;  // near clipping can double it: < 65536
  struct Chunk {
    std::vector<ChunkRange> ranges;
    std::vector<ScreenTri> tris;
    std::vector<uint32_t> tile_offsets;  // size tiles+1
    std::vector<uint32_t> tile_tris;
  };
  void raster_tile(int tile_index);
  void shade_deferred();
  /* Cutout / Transparent / Glass triangles: a sorted forward pass after the
   * opaque one (Unity: the Transparent queue; EEVEE: blended materials). */
  void draw_see_through(const std::vector<uint8_t> &see_through);
  /* Lights + image-based lighting for one shaded point (deferred and forward). */
  Vec3 light_surface(const SurfaceSample &s, const SurfacePoint &sp, Vec3 V, const DrawItem &it, const Environment &env) const;
  /* Round 402 (ADR 0100): a lilToon surface - the main pass (the key light plus the ambient, lilToon's shadow model, its
   * extras) and the other lights added as lilToon's ForwardAdd passes; the whole colour (no light_finish). */
  Vec3 light_liltoon(const SurfaceSample &s, const SurfacePoint &sp, Vec3 V, const DrawItem &it, const Environment &env) const;
  float draw_volume_pixel(const DrawItem &it, const Mat4 &inv, const Material &mat, Vec3 eye, Vec3 front, bool from_eye, int x, int y, float behind_z, const Environment &env);  // (its cover, 0..1)
  /* light_surface after its lights' loop (`lo`): reflections, ambient, emission (the 8-wide shader's per-pixel end). */
  Vec3 light_finish(const SurfaceSample &s, const SurfacePoint &sp, Vec3 V, Vec3 lo, const Environment &env) const;
  float subtractive_vis(const RenderLight &l, int li, const SurfacePoint &sp, const DrawItem &it) const;  // (round 444)
  /* 8 pixels of a row on one plain-material triangle, lit at once (task 0091; x86 with AVX2): appended in order. */
  void shade_run8(const Shade8Tri &t, const SurfaceSample &surface, int x, int64_t y, Vec3 eye, const Environment &env,
                  std::vector<Vec3> &row_hdr, std::vector<int> &row_x) const;

  uint64_t uses_ = 0;
  const SplatPass *splats_ = nullptr;  // (round 532)
  std::shared_ptr<SplatPass> own_splats_;  // (round 532: splat_pass(); shared_ptr - SplatPass is incomplete here)
  RenderTarget *rt_ = nullptr;
  Mat4 view_, proj_, vp_, inv_vp_;
  LightingEnv env_;
  int toon_key_ = -1;             // task 0148: the key light (the brightest sun) of this frame's lights, found once in begin()
  Vec3 toon_key_L_{0, 1, 0};      // the direction toward it (up without one)
  RasterOptions opt_;
  RasterStats stats_;
  std::vector<DrawItem> items_;
  struct PendingSky {  // clear_environment()'s background, drawn by flush() where nothing opaque is
    bool on = false;
    Mat4 inv_vp;
    const Environment *env = nullptr;
    ViewTransform vt = ViewTransform::Standard;
    float exposure = 0.0f;
  } sky_;
  void fill_pending_sky();
  /* An overlay prepared for drawing (screen space, clipped). */
  struct OverlayCmd {
    /* (Round 437: left unset - a cage's million commands are resized into the batch and written once by the prepare,
     * not zeroed first: 48 MB of zeros a frame.) */
    OverlayCmd() {}
    float x0, y0, z0, x1, y1, z1;  // line ends, or a point's centre in x0 / y0 / z0 and its radius in x1
    uint32_t color;
    float bias;
    bool point, depth_test;
    int ymin, ymax;  // rows it can touch
  };
  bool batching_ = false;
  std::vector<OverlayCmd> overlay_cmds_;
  std::vector<uint32_t> band_idx_;  // (round 437: end_overlay_batch's band lists, kept between batches - not 7 MB allocated each)
  OverlayRecord *record_ = nullptr;  // (task 0192)
  /* flush() scratch, kept between flushes (cleared, not freed): per item, is it visible, is it big enough
   * for the separate vertex stage, does it have see-through materials; the vertex-stage jobs. */
  std::vector<uint8_t> visible_, big_, see_through_;
  struct VJob { uint32_t item, begin, end; };
  std::vector<VJob> vjobs_;
  Rsm *rsm_out_ = nullptr;
  RenderLight rsm_sun_;
  /* Voxel GI receivers at 1 / downsample resolution (gathered, then blurred). */
  struct GiTexel {
    Vec3 bounce, pos, n;
    float sky = 1.0f;
    bool valid = false;
  };
  std::vector<GiTexel> gi_lo_, gi_blur_;
  bool prepare_line(Vec3 a, Vec3 b, uint32_t color, bool depth_test, float bias, OverlayCmd &out) const;
  /* Records prepared in parallel chunks, then appended in the order given (task 0089). */
  template <class Prepare>
  void record_many(size_t n, const Prepare &prepare);
  bool prepare_point(Vec3 p, float r, uint32_t color, bool depth_test, OverlayCmd &out) const;
  void draw_overlay(const OverlayCmd &c, int ymin, int ymax);  // only rows [ymin, ymax)
  std::vector<Mat4> normal_mats_;
  std::vector<std::vector<Vec4>> clip_pos_;
  std::vector<std::vector<Vec4>> screen_pos_;  // x, y, depth, 1/w (valid where clip z >= 0)
  std::vector<std::vector<Vec3>> colors_;
  std::vector<Chunk> chunks_;
  size_t active_chunks_ = 0;
  int tiles_x_ = 0, tiles_y_ = 0;
};

/* Sun shadow map (Blender EEVEE "Shadow", Unity "Shadow Type: Soft"):
 * depth-only render of the casters from the light, fitted to `bounds`. With `base` (a map of the same frame and
 * resolution) the casters are drawn over its depth instead of an empty map: the result is the map of both sets, bit for
 * bit (a depth buffer keeps the nearest surface whatever the order). Task 0050: the casters that didn't move. */
void render_shadow_map(ShadowMap &out, const std::vector<DrawItem> &casters, Vec3 light_dir, const AABB &bounds,
                       int resolution, const ShadowMap *base = nullptr);
/* The current thread's spare depth plane. Trim between draws, when the rasterizer's workers have finished with it. */
size_t shadow_map_scratch_bytes();
void trim_shadow_map_scratch(size_t max_depth_values);
/* The matrix render_shadow_map fits to `bounds` (task 0096: the GPU views render the map themselves from it). */
Mat4 shadow_view_proj(Vec3 light_dir, const AABB &bounds);

}  // namespace bl
