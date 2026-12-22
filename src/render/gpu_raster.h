// SPDX-License-Identifier: GPL-2.0-or-later
/* The views' 3D on the GPU (task 0095's spike, then task 0096; ADR 0013 amended, ADR 0036).
 *
 * It draws a view the way the CPU's deferred renderer does for what it supports - plain materials, sun / point / spot
 * lights with the sun's shadow map, a Gradient or Color world, the Standard / Filmic / ACES view transforms:
 * - the sun's shadow map (the CPU's fitted matrix, casters as the CPU decides);
 * - a G-buffer (normal and roughness, albedo and metallic, the triangle's own normal and specular, emission and
 *   flags, object id, depth);
 * - a full-screen lighting pass with the CPU's formulas, and the background.
 *
 * The picture then goes one of two ways:
 * - (A) read back into CPU memory (colour 0xAARRGGBB, depth, ids), as the editor's canvas takes it (task 0096);
 * - (B) straight to a window through a Vulkan swapchain, with the CPU's UI canvas uploaded (only its changed rows) and
 *   the view copied into its rectangle (the spike; the editor's next step).
 *
 * Each view draws into a slot of its own (its own targets), so the Scene view, the Game view and the Camera Preview
 * don't make each other's images again every frame. Behind BL_WITH_VULKAN; create() fails cleanly without it. */
#pragma once

#include "camera_filter.h"
#include "gpu_device.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace bl {
class Texture;
}

namespace bl::gpu {

struct RasterVertex {
  float p[3];
  float n[3];
  float uv[2] = {0, 0};        // task 0101: the render mesh's UVs and tangents (0 where it has none)
  float t[4] = {0, 0, 0, 0};
};

/* Round 519 (ADR 0146, task 0502): a skinned mesh on the card. The card moves the vertices; the CPU sends each bone's
 * matrix a frame. SkinWeights is what a vertex follows (made once per binding, scene/skin_render.h's skin_card_weights),
 * the palette is a flat float array laid out as the skin pass reads it. */
struct SkinWeights {
  uint32_t slots = 0;          // bone slots a vertex has (1..8)
  uint32_t bones = 0;          // bones in the palette (indices are 16-bit: at most 65,535)
  bool tangents = false;       // the rest vertices carry tangents (skinned too)
  std::vector<uint8_t> count;  // per vertex: slots used (0: the vertex stays at rest)
  std::vector<uint16_t> bone;  // slots a vertex: the palette's bone
  std::vector<float> weight;   // slots a vertex: already divided by their sum (the CPU's floats)
};
/* The palette: kSkinPaletteHeader floats (owner x 12, owner inverse x 12 - each the four columns' xyz -, then the dual
 * quaternion flag), then per bone kSkinPaletteBone floats: matrix x 12 (as the header's), dual quaternion real x 4 and
 * dual x 4, rigid flag, padding. */
constexpr uint32_t kSkinPaletteHeader = 32, kSkinPaletteBone = 24;
inline size_t skin_palette_floats(uint32_t bones) { return (size_t)kSkinPaletteHeader + (size_t)bones * kSkinPaletteBone; }

/* One drawn object: its mesh (from add_mesh), its model matrix (column-major) and its material - plain, textured
 * (task 0101) or toon (task 0102). */
struct RasterInstance {
  /* Mirrored: a placement that turns the faces inside out (negative determinant); culling keeps the other side. */
  /* AlwaysCull: back faces culled whatever the view's setting (a toon outline's inverted hull). Toon: the toon
   * settings below shade it (task 0102, ADR 0020). */
  /* Axis: an axis material (task 0195) - its settings below, its parts instances of their own flagged AxisPart (read
   * by it, never drawn). (128 is the g-buffer's own flag.) */
  enum Flags : uint32_t { Unlit = 1, ReceiveShadows = 2, CastShadows = 4, DoubleSided = 8, Mirrored = 16, AlwaysCull = 32, Toon = 64, Axis = 256, AxisPart = 512,
                          ToonMaps = 1024 };  // (task 0196: a toon material with painted maps or a hair highlight)
  float model[16];
  float albedo_rough[4] = {0.8f, 0.8f, 0.8f, 0.5f};  // albedo rgb, roughness
  /* metallic, specular (Principled's IOR Level), the cutout threshold (-1: not a cutout; task 0163), the material's
   * alpha. (Given defaults: an instance that left them unset was a cutout by chance - task 0193 found a test doing it.) */
  float metal_spec[4] = {0.0f, 0.5f, -1.0f, 1.0f};
  float emission[3] = {0, 0, 0};
  uint32_t flags = ReceiveShadows | CastShadows;
  uint32_t mesh = 0;
  uint32_t id = 0;        // written to the ids plane
  /* Task 0101 (ADR 0038): a material that varies over the surface, evaluated per pixel as evaluate_surface does.
   * Then albedo_rough, metal_spec and emission hold the material's own values (base colour, roughness; metallic,
   * specular; emission x strength), which the maps multiply. */
  bool textured = false;
  float tiling[3] = {1, 1, 1}, offset[3] = {0, 0, 0};
  float normal_strength = 1.0f, procedural_scale = 1.0f;
  float color2[3] = {0, 0, 0};             // the procedural's second colour
  int32_t tex[5] = {-1, -1, -1, -1, -1};   // base, metallic, roughness, normal, emission: add_texture's ids
  int32_t mapping = 0, procedural = 0, wrap = 0, filter = 2;  // MaterialMapping, Procedural, TexWrap, TexFilter
  float bounds_min[3] = {0, 0, 0}, bounds_max[3] = {-1, -1, -1};  // the mesh's own (Generated mapping; empty: none)
  bool has_uv = false, has_tangent = false;
  /* The part of the mesh drawn (a material's triangles, grouped on the card): count 0 is all of it. */
  uint32_t first_index = 0, index_count = 0;
  /* Task 0166: Edit Mode's face highlight - 1 + the index in RasterFrame::highlight_bits of this draw's first
   * triangle's bit (0: none); the g-buffer pass mixes the highlight colour into a set triangle's albedo. */
  uint32_t highlight = 0;
  /* Task 0195: Weight Paint's colours - 1 + this mesh's first vertex's in RasterFrame::vertex_colors (0: none), lit per
   * vertex in place of the albedo with RasterFrame::gouraud. */
  uint32_t vertex_colors = 0;
  /* Task 0537: the colours at `vertex_colors` reach the vertices for a Vertex Color material (its own, or an Axis part's)
   * rather than replace the albedo (Solid shading's Weight Paint colours) - `vertex_color_src`; this instance's own
   * material multiplies them - `vertex_color_mul` (packed as tex2.w = 2). */
  bool vertex_color_src = false, vertex_color_mul = false;
  /* Task 0195: a see-through surface (MaterialSurface: 2 Transparent, 3 Glass; else 0), drawn by the see-through pass
   * from RasterFrame::see_through rather than the g-buffer's; Glass's index of refraction. */
  int32_t surface = 0;
  float ior = 1.45f;
  /* Task 0195: an axis material's (ADR 0018) cos(angle), half blend, 1 / scale, mode; noise amount, 1 / noise scale,
   * high start, high half-width; its Top, Side, Bottom, High as instance indices (-1: its own maps; High -1: no band). */
  float axis[4] = {0, 0, 1, 0}, axis2[4] = {0, 0.25f, 0, 1};
  float axis_parts[4] = {-1, -1, -1, -1};
  /* Task 0196: a toon material's painted maps (add_texture's ids, -1 none): shade, bias, specular mask, rim mask, face
   * shadow, inner lines, hatching; the face's forward axis (Material::face_forward), the hatching's scale, the lines in
   * the shadow only, the face shadow's softness, the hair's highlight across the strands. */
  int32_t toon_maps[7] = {-1, -1, -1, -1, -1, -1, -1};
  int32_t face_forward = 0;
  float hatch_scale = 8.0f, face_softness = 0.02f;
  bool line_only_shadow = false, hair = false;
  /* Task 0197: baked light - its lightmap, realtime bounce and sky (add_texture's ids, -1 none), its first triangle's
   * corners in RasterFrame::corners (-1 none; gl_PrimitiveID counts on from it), flags (1 probe-lit, 2 the realtime
   * bounce onto the lightmap); `baked`: the baked pass draws it. */
  int32_t lightmap = -1, rt_bounce = -1, rt_sky = -1, corner_base = -1;
  int32_t lightmap_dir = -1;  // round 426: the lightmap's direction page (add_texture's id, -1 none)
  int32_t shadowmask = -1;    // round 444: its shadowmask page (add_texture's id, -1 none; BakedRef.b.w)
  float exposure_occlusion = 0.0f;  // round 429: Material::exposure_occlusion (BakedRef.b.z)
  uint32_t baked_flags = 0;
  bool baked = false;
  /* Round 416 (ADR 0110): lilToon's own settings (96 floats, 24 vec4 as the shader's LilSet lays them out - see
   * gpu_views.cpp's raster_lil) and its maps' texture ids (shadow, 2nd shadow, strength mask, border mask, rim,
   * backlight, emission, matcap mask, emission mask, matcap; -1 none); `lil` on: the lighting pass shades with them. */
  bool lil = false;
  float lil_p[96] = {};
  int32_t lil_maps[10] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
  /* Task 0102: a toon material's settings (Material's toon_*), as shade_toon, toon_rim and light_finish read them. */
  int toon_bands = 1;
  float toon_softness = 0.02f, toon_threshold = 0.15f, toon_specular_size = 0.0f, toon_specular_smooth = 0.05f;
  float toon_shadow[3] = {0.55f, 0.5f, 0.68f}, toon_rim[3] = {1, 1, 1};
  float toon_rim_width = 0.0f, toon_rim_strength = 0.5f;
  bool toon_flat_ambient = true;
  /* Task 0148: the spot's colour, the light wrap, the rim's side (0 both, 1 lit, 2 shadow), the key light alone banding.
   * (A toon material with painted maps or a hair highlight draws on the CPU: the lighting pass has no UVs.) */
  float toon_specular_color[3] = {1, 1, 1}, toon_wrap = 0.0f;
  int toon_rim_side = 0;
  bool toon_key_light_only = false;
  int32_t toon_ramp = -1;  // the Toon Ramp's texture (add_texture's id; -1: the bands): read in the lighting pass by how lit
};

/* The Edit Mode cage (task 0100), drawn over the picture as the CPU draws its overlay lines and dots
 * (Renderer3D::prepare_line / draw_overlay / prepare_point). Colours are 0xAARRGGBB; alpha 0 leaves one out. */
struct CageVertex {
  float p[3];      // in the world
  uint32_t color;  // its dot's
};
struct CageEdge {
  uint32_t a, b;   // vertices
  uint32_t color;
  uint32_t pad = 0;
};

/* Task 0192 (ADR 0061): the overlays the CPU draws over a view - Renderer3D's lines, dots and selection outlines -
 * drawn over the picture on the card instead, as the cage is (the same per-pixel rules: draw_overlay, prepare_point,
 * outline_ids). Colours 0xAARRGGBB. */
struct OverlayLine {
  float a[3];
  uint32_t color;
  float b[3];
  float bias;  // the depth test's bias; negative: no depth test
};
struct OverlayPoint {
  float p[3];
  uint32_t color;
  float radius;         // in pixels
  uint32_t depth_test;  // 0 / 1
  uint32_t pad[2] = {0, 0};
};
/* Pixels next to (within `width` of) a pixel showing one of `ids` (sorted), not themselves one, set to `color`. */
struct OverlayOutline {
  std::vector<uint32_t> ids;
  uint32_t color = 0;
  int width = 1;
};

/* A light: type 0 sun, 1 point, 2 spot (as RenderLight; a sun's direction points where its light goes). */
/* Round 401: a reflection probe on the card - its box, settings and its equirect map (a texture id). Sent after the
 * lights in their buffer, one light-sized record each. */
struct RasterProbe {
  float position[3] = {0, 0, 0}, box_min[3] = {0, 0, 0}, box_max[3] = {0, 0, 0};
  float intensity = 1.0f, blend = 1.0f;
  int importance = 1, projection = 0, texture = -1, levels = 0;
};
struct RasterLight {
  int type = 0;
  float position[3] = {0, 0, 0};
  float direction[3] = {0, -1, 0};
  float color[3] = {1, 1, 1};
  float intensity = 1.0f;
  float range = 10.0f;
  float spot_cos_outer = 0.0f, spot_cos_inner = 0.0f;
  /* Task 0163: an area light's panel (RenderLight's right, width, height, disk), lit on the card as on the CPU. */
  float right[3] = {1, 0, 0};
  float width = 1.0f, height = 1.0f;
  bool disk = false;
  int bake_mode = 0;  // task 0197: RenderLight's (2 Baked: in the lightmaps and baked probes, skipped where they light)
  bool shadows = true;  // round 543: RenderLight's - whether it casts traced shadows (RasterFrame::rt_shadows)
};

/* Task 0195: a see-through triangle's corner: the mesh's vertex (local), its instance, whether its face is highlighted. */
struct SeeCorner {
  float p[3];
  uint32_t inst;
  float n[3];
  float highlight;
  float uv[2], pad[2];
  float t[4];
};
static_assert(sizeof(SeeCorner) == 64, "SeeCorner: the shaders' layout");

/* Round 543: the traced shadows' work so far (tests and the timed rows read it). */
struct RtShadowStats {
  uint64_t blas_builds = 0, tlas_builds = 0;
  double last_build_ms = 0;  // the last frame's recording of its builds, on the host
};

/* Round 557 (task 0539): a Gaussian splat as the card keeps it, 64 bytes (std430: the shader's SplatSrc). The card projects
 * it itself each frame (round 532's EWA, ported to GLSL), so this is the static part: the centre and opacity, the
 * covariance's upper triangle (splat_covariance's xx, xy, xz, yy, yz, zz), the base colour (PointCloud::color) and the
 * cloud's index in the frame's list (RasterFrame::splat_clouds / splat_ids). `flags` & 1: a Points cloud's dot. */
struct RasterSplatSrc {
  float pos[3], opacity;
  float cov[6];
  float color[3];
  uint32_t cloud;
  uint32_t flags;
  uint32_t pad;
};
static_assert(sizeof(RasterSplatSrc) == 64, "RasterSplatSrc: the shaders' layout");

/* One cloud's values for a frame (std430: the shader's SplatCloud), 112 bytes. mvp is proj x view x model in the CPU's
 * convention (column-major, left-handed, y up, depth 0..1): the vertex shader projects as gsplat_project_one does and
 * counts pixel rows from the top as the CPU's splats do, so it takes no y flip of its own (the meshes' view_proj has
 * Vulkan's flip folded in; this is not that matrix). cam_local the camera in the cloud's space, dot_px a Points dot's radius
 * in pixels times w (gsplat_draw_view), ortho_dir an orthographic view's direction (zero for perspective). `first` is the
 * cloud's first splat in the static set, sh_count the SH coefficients past the base (0, 3, 8, 15), sh_first the cloud's
 * first uint in the SH array (a splat takes (3 * sh_count + 1) / 2 uints, halves, coefficient-major rgb). */
struct RasterSplatCloud {
  float mvp[16];
  float cam_local[3], dot_px;
  float ortho_dir[3], pad;
  uint32_t first, sh_count, sh_first, pick_id;
};
static_assert(sizeof(RasterSplatCloud) == 112, "RasterSplatCloud: the shaders' layout");

struct RasterFrame {
  int slot = 0;               // which view (0-3): its own targets
  int width = 0, height = 0;
  float view_proj[16];        // the CPU's convention (left-handed, depth 0..1, y up); the GPU flips y itself
  float eye[3] = {0, 0, 0};
  float sun_view_proj[16];    // the shadow map's (ShadowMap::view_proj)
  int shadow_size = 2048;     // 0: no shadow map
  int shadow_light = 0;       // which light casts it
  /* Round 543 (task 0523, ADR 0151): shadows traced through ray queries (Raster::can_trace_shadows) for every light with
   * `shadows` among the first 32, in place of the map - the lighting pass and its linear-light copy. */
  bool rt_shadows = false;
  float shadow_bias = 0.002f;
  bool shadow_fast = false;   // the Low tier's 2 x 2 bilinear lookup instead of 3 x 3
  bool cull_backfaces = true; // (double-sided instances never are)
  float shadowmask_distance = 0.0f;  // round 454 (ADR 0118): Distance Shadowmask's Shadow Distance in metres; 0 = plain Shadowmask
  std::vector<RasterLight> lights;
  std::vector<RasterProbe> probes;  // (round 401: the reflection probes with a bake)
  std::vector<uint32_t> highlight_bits;  // task 0166: a bit per triangle of the highlighted meshes (see RasterInstance::highlight)
  /* Task 0195: Solid shading (the CPU raster's Gouraud): each vertex lit by shade()'s formulas - the ambient from
   * sky / equator / ground, Lambert and a ^32 highlight per light - and written as it is; a cutout per pixel. */
  bool gouraud = false;
  std::vector<float> vertex_colors;  // rgba per vertex (RasterInstance::vertex_colors)
  /* Task 0195: the see-through surfaces' triangles back to front, three corners each (Renderer3D::draw_see_through's
   * order), drawn after the lighting. */
  std::vector<SeeCorner> see_through;
  uint64_t see_generation = 0;  // a nonzero identity from the raster owner denotes identical corner bytes; 0 means unknown
  /* Round 532 (task 0512), round 557 (task 0539): Gaussian splats, blended over the lit picture before the see-through
   * surfaces. The card keeps the static splats (and their SH) between frames while `splat_set_key` holds
   * (Raster::splat_set_key_held); splat_src / splat_sh are filled only when it doesn't (null otherwise) and must live
   * until the frame is written. Each frame sends the clouds' values and `splat_order`, global indices into the static
   * set, back to front (the clouds one after another, the farthest first; each cloud in its own sorted order), drawn one
   * instance each. splat_ids: cloud index (RasterSplatSrc::cloud) -> the object's pick id. At most 255 clouds. A key is
   * never 0. */
  uint64_t splat_set_key = 0;
  const std::vector<RasterSplatSrc> *splat_src = nullptr;
  const std::vector<uint32_t> *splat_sh = nullptr;
  std::vector<RasterSplatCloud> splat_clouds;
  std::vector<uint32_t> splat_order;
  std::vector<uint32_t> splat_ids;
  /* Task 0197: the baked-lit triangles' corners, two vec4 each - (local position, lightmap u), (lightmap v, realtime
   * u, v, 0) - three a triangle, in the card's triangle order; the probe volume's settings; realtime GI's specular
   * occlusion. */
  std::vector<float> corners;  // (since round 415 the editor keeps the corners on the card in blocks: add_corners; this stays for a card without them)
  float probe_normal_bias = 0.25f, probe_view_bias = 0.1f;
  bool probe_leak = true, probe_live = false;
  float gi_specular_occlusion = 1.0f;
  bool unity_brdf = false;  // (round 405: the reflections weighted as Unity's BRDF does)
  bool want_hdr = false;  // task 0197: also the picture in linear light (read_hdr), for a camera's bloom
  /* Round 416 (ADR 0110): the camera's filters run on the card after the lighting (Bloom reads the linear-light plane:
   * want_hdr), in this order, the picture left in the slot as the CPU's passes would have left it. */
  std::vector<PostPass> post;
  /* The world's light (Environment Gradient or Color, times its strength). */
  int env_mode = 0;           // 0 gradient (sky / equator / ground), 1 one colour, 2 a Sky or HDRI world's map
  /* Task 0102: a Sky or HDRI world (env_mode 2): its equirectangular map (add_texture's id; -1: none yet, the
   * gradient), turned env_rotation degrees round +Y, and its irradiance as nine spherical-harmonic coefficients. */
  int env_map = -1;
  float env_rotation = 0.0f;
  float sh[9][3] = {};
  bool sh_valid = false;
  float sky[3] = {0.45f, 0.52f, 0.62f}, equator[3] = {0.32f, 0.34f, 0.36f}, ground[3] = {0.16f, 0.15f, 0.14f};
  float env_color[3] = {0.05f, 0.05f, 0.05f};
  float env_strength = 1.0f;
  /* Task 0248: the stylized sky (the disc's direction, cos and softness, its colour; the band's colour and half-width)
   * and the fog (start, end, on; the near and far colours). */
  float sky_disc[4] = {0.3f, 0.8f, 0.5f, 2.0f}, sky_disc_color[4] = {1.0f, 0.95f, 0.8f, 0.3f}, sky_band[4] = {0.95f, 0.75f, 0.6f, 0.0f};
  float fog[4] = {10.0f, 60.0f, 0.0f, 0.0f}, fog_color[4] = {0.6f, 0.65f, 0.75f, 0.0f}, fog_far[4] = {0.75f, 0.8f, 0.9f, 0.0f};
  /* The background: 0 one colour (`clear`, as displayed), 1 the editor's own sky (bg_*: Renderer3D::clear_sky's
   * gradient, not tone mapped), 2 the world (as lit, through the view transform). */
  int background = 0;
  uint32_t clear = 0xFF303030u;
  float bg_sky[3] = {0, 0, 0}, bg_horizon[3] = {0, 0, 0}, bg_ground[3] = {0, 0, 0};
  int view_transform = 0;     // 0 Standard, 1 Filmic, 2 ACES, 3 the LUT given by set_view_lut (an OpenColorIO view), 4 ACES full fit (gpu_view_transform_code)
  float exposure = 0.0f;      // stops
  /* The cage set by set_cage_vertices / set_cage_edges, over the picture (task 0100): its edges with this depth bias,
   * its vertices as dots of this radius in pixels (0: no dots). */
  bool cage = false;
  float cage_bias = 0.0f, cage_point_radius = 0.0f;
  uint32_t cage_point_first = 0;  // (task 0205: the dots are the cage's vertices from here on - Face mode's after the mesh's)
  /* Task 0192: the overlays over the picture, before the cage, in the CPU's order: runs of lines, dots or outlines as
   * they were recorded (an outline run's outlines are drawn in one pass, which reads them all). */
  std::vector<OverlayLine> overlay_lines;
  std::vector<OverlayPoint> overlay_points;
  std::vector<OverlayOutline> outlines;
  struct OverlayRun {
    uint32_t kind = 0;  // 0 lines, 1 dots, 2 the outlines
    uint32_t first = 0, count = 0;
  };
  std::vector<OverlayRun> overlay_runs;
  /* Dots drawn over the cage, after its edges (Face mode's: a dot a face; drawn only with the cage and the overlays). */
  std::vector<OverlayPoint> cage_dots;
};

/* GPU time of the last render() (timestamps), in ms; submit_wall is the last submission's wall time from the queue
 * submit to the fence (task 0160: the copies out and the wait are submit_wall - total). */
struct RasterTimes {
  double shadow = 0, gbuffer = 0, lighting = 0, total = 0, submit_wall = 0;
};

/* Round 565 (task 0547): where a card frame goes, finer than RasterTimes - totals over every frame the device drew, for a
 * measurement to take before and after its frames. `gpu`: the card's own ms between timestamps (0 without them); RasterTimes'
 * "g-buffer" is Gbuffer + Toon + Baked here, its "lighting" Light to Post; Skin is everything before the first pass: the
 * skins' poses, the queued mesh copies, a view's see-through corners when they are sent, the traced shadows' builds. `host`: the render call's own steps on the CPU (Settle: waiting
 * for the frame left running before; Record: with the toon / baked / linear-light targets made when first needed; Submit and
 * Wait: the frame's own submission, not an upload's; Wait: the fence of a frame that copies planes back). */
struct RasterDetail {
  enum Gpu { Skin, Shadow, Gbuffer, Toon, Baked, Light, Splats, SeeThrough, Overlays, Hdr, Post, Copies, kGpu };
  enum Host { Settle, Targets, Write, WriteSee, Tables, Record, Submit, Wait, Unpack, kHost };
  double gpu[kGpu] = {}, host[kHost] = {};
  uint64_t frames = 0, frames_read = 0;  // frames drawn; those waited for - render() and render_read(), which copies planes back (the others were left running)
  uint64_t draws = 0, pipeline_binds = 0, mesh_binds = 0, set_writes = 0;  // the instanced passes' calls; descriptor set rewrites (images or buffers)
  uint64_t instances = 0, lights = 0, outline_ids = 0, see_corners = 0, overlay_prims = 0, pixels = 0;  // what the frames held
  uint64_t see_compared = 0, see_generation_hits = 0;  // byte comparisons and frames which reused a known corner list
  uint64_t see_sent = 0, see_kept = 0;  // frames that sent their see-through corners to the card / whose corners were the slot's last ones (nothing sent)
  uint64_t lighting_draws = 0;  // full-screen lighting evaluations, including a separate linear-light pass
  static const char *gpu_name(int k) {
    static const char *n[kGpu] = {"skin and copies in", "shadow maps", "g-buffer", "toon planes", "baked planes", "lighting", "splats", "see-through", "overlays", "linear light", "filters", "copies out"};
    return n[k];
  }
  static const char *host_name(int k) {
    static const char *n[kHost] = {"wait for the frame before", "targets", "frame tables", "of them the see-through corners", "texture tables and uploads", "recording", "submit", "wait", "unpack"};
    return n[k];
  }
};

/* A GPU picture against the CPU's, scored where it says something: covered pixels (id not 0: the background is the
 * same clear colour on both) whose 3 x 3 neighbourhood on the CPU is one object (a silhouette's pixel may fall either
 * way on two rasterisers). Worst channel difference per pixel, 8-bit. */
struct RasterMatch {
  size_t pixels = 0;          // scored
  double mean = 0;            // mean difference, of 255
  double within3 = 0;         // share within 3 / 255
  double ids_same = 0;        // share with the same id
};
RasterMatch raster_match(const uint32_t *cpu_color, const uint32_t *cpu_ids, const uint32_t *gpu_color, const uint32_t *gpu_ids, int width,
                         int height);

/* Task 0211: compiles the shaders of the GPU tracer and of a GPU view on the first card into `dir` (the build's
 * dist/<platform>/shaders, read when the user's own cache lacks one). False, with why, when no card opens. The
 * shaders a card without some feature never asks for (dual-source blending, geometry shaders) are compiled only when
 * this card has it; another card compiles those itself, once. */
bool warm_shaders(const std::string &dir, std::string *report);

enum class MeshRetirementEvent {
  BeforeWorkerFree, AfterWorkerFree, PressureWait, AllocationWait, BeforeWorkerJoin, BeforeDeviceDestroy, SyncFree, PartialMeshFreed
};
enum class MeshRetirementFault { Fence, IndexAllocation, DeviceMemoryPressure };
using MeshRetirementObserver = void (*)(void *, MeshRetirementEvent, size_t, uint64_t);

class Raster {
 public:
  static constexpr int kSlots = 4;
  static std::unique_ptr<Raster> create(int device_index, std::string *error);
  virtual ~Raster() = default;
  /* A mesh in GPU memory; its index for RasterInstance::mesh, or -1. */
  virtual int add_mesh(const std::vector<RasterVertex> &v, const std::vector<uint32_t> &indices, std::string *error) = 0;
  /* New positions and normals for the same vertex count (an Edit Mode drag), and new indices when given (the same
   * count: quads split again from the new positions). */
  virtual bool update_mesh(int mesh, const std::vector<RasterVertex> &v, const std::vector<uint32_t> *indices, std::string *error) = 0;
  /* Only parts changed (task 0099): vertex ranges, each (first, count), from `v` holding just those vertices one range
   * after another; index ranges from the whole `indices`. False (nothing sent) when a range doesn't fit. Sent with the
   * next render() (task 0100). */
  virtual bool update_mesh_ranges(int mesh, const std::vector<RasterVertex> &v, const std::vector<std::pair<uint32_t, uint32_t>> &vertex_ranges,
                                  const std::vector<uint32_t> &indices, const std::vector<std::pair<uint32_t, uint32_t>> &index_ranges,
                                  std::string *error) = 0;
  /* Frees a mesh's memory; its index may be handed out again. A skin's too (remove_skin is the same call). */
  virtual void remove_mesh(int mesh) = 0;
  virtual void retire_unused_mesh(int mesh) { remove_mesh(mesh); }
  virtual void drain_mesh_retirements() {}
  /* Round 519 (ADR 0146): skinning on the card. add_skin makes a mesh (its id is RasterInstance::mesh's) whose vertices
   * the skin pass writes: `rest` posed by the palette last given, over `indices`. Until set_skin_palette it is the rest.
   * The pass runs once a frame, before the first pass, for each skin whose palette changed since; every view and pass of
   * the frame reads the one result. Its own compute pipeline and descriptors, made by the first add_skin. A raster that
   * can't skin says no and the caller poses on the CPU. */
  virtual bool can_skin() const { return false; }
  virtual int add_skin(const std::vector<RasterVertex> &rest, const std::vector<uint32_t> &indices, const SkinWeights &weights, std::string *error) {
    (void)rest, (void)indices, (void)weights;
    if (error) *error = "this device doesn't skin";
    return -1;
  }
  /* The palette (skin_palette_floats(bones) floats); the same one as last time changes nothing (no second dispatch). */
  virtual bool set_skin_palette(int mesh, const std::vector<float> &palette, std::string *error) {
    (void)mesh, (void)palette;
    if (error) *error = "this device doesn't skin";
    return false;
  }
  /* Round 521: a skin's rest vertices moved (a shape key's blink), same count and triangles: only `ranges` (each (first, count), from
   * `v` holding just those vertices one range after another) are written into its rest buffer, and the pass runs again the
   * next frame with the palette it has. False (nothing changed) when the skin isn't there, a range doesn't fit, or the device can't. */
  virtual bool update_skin_rest(int mesh, const std::vector<RasterVertex> &v, const std::vector<std::pair<uint32_t, uint32_t>> &ranges, std::string *error) {
    (void)mesh, (void)v, (void)ranges;
    if (error) *error = "this device doesn't skin";
    return false;
  }
  /* Round 521: the same skin's triangles changed with their count held (a quad's diagonal flipped under a shape key): `indices`
   * is the whole new array, only `ranges` (first, count, in indices) are written. False (nothing changed) when it doesn't fit. */
  virtual bool update_skin_triangles(int mesh, const std::vector<uint32_t> &indices, const std::vector<std::pair<uint32_t, uint32_t>> &ranges, std::string *error) {
    (void)mesh, (void)indices, (void)ranges;
    if (error) *error = "this device doesn't skin";
    return false;
  }
  virtual void remove_skin(int mesh) { remove_mesh(mesh); }
  /* Pass 27's hook (ray-traced shadows): extra VkBufferUsageFlags for the posed vertex buffers add_skin makes from now
   * on (the acceleration-structure build input), what a skin's posed buffer was made with, and the skinned meshes whose
   * posed buffers the pass wrote since the last call (to refit their acceleration structures from). */
  virtual void set_skin_extra_usage(uint32_t flags) { (void)flags; }
  virtual uint32_t skin_usage(int mesh) const { (void)mesh; return 0; }
  virtual std::vector<int> take_skin_writes() { return {}; }
  /* Dispatches of the skin pass so far, and the skins held (tests, the Profiler). */
  virtual uint64_t skin_dispatches() const { return 0; }
  virtual size_t skin_count() const { return 0; }
  /* Whether its cage pipelines were made (task 0100: else the CPU draws the cage). */
  virtual bool can_draw_cage() const = 0;
  /* Whether the g-buffer pass can tint Edit Mode's selected faces (task 0166: it needs gl_PrimitiveID, which Vulkan
   * ties to the geometryShader feature); without it the edit object draws on the CPU as before. */
  virtual bool can_highlight_faces() const { return false; }
  /* Task 0192: whether RasterFrame's overlays are drawn (else the caller draws them itself). */
  virtual bool can_draw_overlays() const { return false; }
  virtual bool can_draw_see_through() const { return false; }  // task 0195: Transparent and Glass (dual-source blending)
  virtual bool can_draw_splats() const { return false; }        // round 532: RasterFrame::splat_order (Gaussian splats)
  /* Round 557: the key of the static splat set on the card (0: none) and how many times a set was uploaded (tests). */
  virtual uint64_t splat_set_key_held() const { return 0; }
  virtual uint64_t splat_uploads() const { return 0; }
  virtual uint64_t splat_set_key_failed() const { return 0; }       // the key of a set whose upload failed (the editor refuses it)
  virtual uint64_t max_storage_buffer_bytes() const { return 0; }  // the card's largest storage buffer (0: unknown)
  virtual void release_splats() {}  // frees the static set (the scene has no splats left); the key is 0 after
  virtual bool pipelines_from_cache() const { return false; }   // round 557: the pipelines came from the disk cache
  virtual bool can_draw_toon_maps() const { return false; }   // task 0196: toon materials' painted maps (the toon pass)
  virtual bool can_draw_baked() const { return false; }         // task 0197: lightmaps and probes (the baked pass)
  virtual bool can_draw_hdr() const { return false; }           // task 0197: the picture in linear light
  virtual bool can_draw_see_through_hdr() const { return false; }  // round 414: see-through surfaces over it (their pixels marked "none", as the CPU's)
  virtual bool can_draw_post() const { return false; }  // round 416 (ADR 0110): the camera's filters (RasterFrame::post) over the picture
  /* Task 0197: the slot's last picture in linear light (a frame with want_hdr), rgba a pixel, x -1 where none. */
  virtual bool read_hdr(int slot, float *rgba, std::string *err) { (void)slot, (void)rgba; if (err) *err = "no linear light"; return false; }
  /* Task 0197: the probe volume, packed (the editor's probe_pack), kept until replaced. */
  virtual void set_probe_volume(std::vector<float> packed) { (void)packed; }
  /* The Edit Mode cage, kept on the card (task 0100): sent whole when the count changes or `ranges` is null, else only
   * those (first, count) ranges of the arrays given, with the next render(). */
  virtual bool set_cage_vertices(const std::vector<CageVertex> &v, const std::vector<std::pair<uint32_t, uint32_t>> *ranges, std::string *error) = 0;
  virtual bool set_cage_edges(const std::vector<CageEdge> &e, const std::vector<std::pair<uint32_t, uint32_t>> *ranges, std::string *error) = 0;
  /* Round 415 (ADR 0109): a block of baked-lit triangles' corners (24 floats a triangle, as RasterFrame::corners held
   * them) kept on the card: its base in triangles (RasterInstance::corner_base counts from it), -1 when the card has no
   * room; `remove_corners` frees the block. The frame's own `corners` are sent each frame only where no block is used. */
  virtual int add_corners(const float *data, size_t floats, std::string *error) { (void)data, (void)floats; if (error) *error = "no corner blocks"; return -1; }
  virtual void remove_corners(int base, size_t floats) { (void)base, (void)floats; }
  /* Task 0101: a texture's mip chain, as Texture holds it (8-bit texels as stored, or float), kept on the card; the id
   * is RasterInstance::tex's. -1 when it doesn't fit (the error says why). */
  virtual int add_texture(const Texture &t, std::string *error) = 0;
  virtual void remove_texture(int texture) = 0;
  /* Base rows [y0, y1) and their mip descendants, after Texture::refresh_mip_rows.
   * A changed chain returns false so the caller can replace the resident texture. */
  virtual bool update_texture_rows(int texture, const Texture &t, int y0, int y1, std::string *error) {
    (void)texture, (void)t, (void)y0, (void)y1;
    if (error) *error = "not on this device";
    return false;
  }
  /* Read back one 8-bit mip level for comparison with a fresh build. */
  virtual bool read_texture(int texture, std::vector<uint32_t> &px8, std::string *error, size_t level = 0) {
    (void)texture, (void)px8, (void)level;
    if (error) *error = "not on this device";
    return false;
  }
  /* What the card holds for a mesh, read back (tests: partial updates leave it as a whole upload would). */
  virtual bool read_mesh(int mesh, std::vector<RasterVertex> &v, std::vector<uint32_t> &indices, std::string *error) = 0;
  /* An OpenColorIO view's LUT as colormanagement::view_lut gives it (size^3 colours, red fastest, a log2 shaper);
   * uploaded only when `key` changes. */
  virtual bool set_view_lut(uint64_t key, const float *rgb, int size, float log_min, float log_max, std::string *error) = 0;
  /* The objects drawn by the next render (uploaded then). */
  virtual void set_instances(const std::vector<RasterInstance> &instances) = 0;
  /* Draws the frame into its slot and waits for the GPU. */
  virtual bool render(const RasterFrame &frame, std::string *error) = 0;
  /* Task 0204: the frame submitted and left running on the card (nothing copied back): the next call that touches the
   * card's resources waits for it first, so the CPU goes on meanwhile. A slot's planes come back later by read_back. */
  virtual bool render_async(const RasterFrame &frame, std::string *error) { return render(frame, error); }
  /* The card's own times of the frames left running that have finished since the last call (render_async's own times()
   * have no passes: they come here once the card is done), for the Profiler. */
  virtual RasterTimes take_async_times() { return {}; }
  virtual RasterTimes times() const = 0;
  virtual RasterDetail detail() const { return {}; }  // (round 565)
  /* (A): a slot's last frame into CPU memory; any pointer may be null (not read back then). */
  virtual bool read_back(int slot, uint32_t *color, float *depth, uint32_t *ids, std::string *error) = 0;
  /* Task 0160 (ADR 0051): render() and read_back() as one submission - the copies out are recorded behind the frame's
   * passes, so the card is waited for once; what the editor's views use. */
  virtual bool render_read(const RasterFrame &frame, uint32_t *color, float *depth, uint32_t *ids, std::string *error) = 0;
  /* How many times the queue was submitted to and waited for (tests: a view costs one, plus any uploads). */
  virtual uint64_t submits() const = 0;
  /* Round 448: draw calls the shadow, G-buffer, toon and baked passes issued so far (neighbouring instances of one mesh
   * are one instanced call). */
  virtual uint64_t draw_calls() const { return 0; }
  /* Task 0193 (ADR 0061): presenting windows. attach_window makes a swapchain on an OS window (Win32: `window` is the
   * HWND, `display` unused; X11: the Display* and the Window id) and returns its id (-1: refused, *error says why).
   * present_window shows a frame: the UI canvas's changed rows (all of them when `all`) go up into the window's image of
   * it, each view's last picture (its slot's) is copied to its place, and the UI is blended over them - a view shows
   * where the canvas is transparent. compose_read makes the same frame in memory instead (tests). */
  /* Task 0198: a changed part of the canvas to take up: columns x0..x1, rows y0..y1 (ends excluded). */
  struct PresentRect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  };
  struct PresentView {
    int slot = 0;
    int x = 0, y = 0;  // where its picture goes in the window
  };
  virtual int attach_window(void *display, void *window, std::string *error) = 0;
  virtual void detach_window(int id) = 0;
  /* Skipped: nothing shown this time, nothing wrong (the window minimised, being resized, its image not ready) - the
   * caller shows everything next time. Failed: the card can't present this window (*error says why). */
  enum PresentResult { Shown, Skipped, Failed };
  virtual PresentResult present_window(int id, const uint32_t *ui, int width, int height, const std::vector<PresentRect> &rects,
                                       bool all, const std::vector<PresentView> &views, std::string *error) = 0;
  virtual bool compose_read(const uint32_t *ui, int width, int height, const std::vector<PresentView> &views, uint32_t *out,
                            std::string *error) = 0;
  virtual const DeviceInfo &info() const = 0;
  /* Round 543: the views' shadows can be traced on this device (ray queries opened, their structures ready). */
  virtual bool can_trace_shadows() const { return false; }
  virtual RtShadowStats rt_shadow_stats() const { return {}; }
  virtual void fail_rt_shadows_for_test() {}  // (the next traced frame's build fails: the map from then on)
  virtual void fail_next_frame_for_test() {}  // (round 565: the next frame fails after it is recorded, before it reaches the card - what it recorded never runs)
  /* Configure on the renderer thread with no pending retirements. The observer may run on either thread. */
  virtual void observe_mesh_retirements_for_test(MeshRetirementObserver, void *) {}
  virtual void limit_mesh_retirements_for_test(size_t, uint64_t) {}
  virtual void limit_additional_device_allocations_for_test(size_t) {}
  virtual void fail_mesh_retirement_for_test(MeshRetirementFault) {}
  virtual size_t pending_mesh_upload_count_for_test() const { return 0; }
  virtual void separate_lighting_for_test(bool, bool = false) {}  // compare both filtered-camera paths on the same card
};

/* Round 450: BLENDITY_VIEW_OFF=sh,lv,mask (any of them, comma-separated) compiles the views' shaders without round
 * 442's SH probes, round 443's Light Volumes or round 444's Shadowmask / Subtractive work - a diagnostic for
 * attributing the views' cost per feature (as BLENDITY_UNITY_BRDF=0). view_off_defines_from turns a value into the
 * shader defines (unknown words ignored); view_off_defines reads the environment once. */
std::string view_off_defines_from(const char *spec);
const std::string &view_off_defines();

}  // namespace bl::gpu
