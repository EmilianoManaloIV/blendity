// SPDX-License-Identifier: GPL-2.0-or-later
// Progressive CPU path tracer - the "Cycles-like" render engine.
//
//   Blender Cycles                    here
//   -----------------------------     ----------------------------------
//   BVH2 / Embree, instancing         two-level binned-SAH BVH2 (FoCG 12.3):
//                                     one object-space BVH per unique mesh,
//                                     cached across rebuilds, + a top level
//   Principled BSDF closures          Lambert + GGX (VNDF sampling, Heitz 2018)
//   Light sampling (NEE)              sun (with angular diameter) + point lights
//   Max Bounces / Clamp Indirect      max_bounces / clamp_indirect
//   Russian roulette                  after bounce 3
//   OpenImageDenoise                  edge-avoiding A-Trous wavelet filter
//                                     (Dammertz et al. 2010) on albedo-demodulated
//                                     radiance, guided by normal + depth
// Theory: FoCG ch. 4 "Ray Tracing", ch. 13 "Sampling" (13.3 Monte Carlo
// Integration), ch. 14 "Physics-Based Rendering" (14.8 Transport Equation,
// 14.10 Monte Carlo Ray Tracing); GEA Vol. II 12.3 & 12.6.
#pragma once

#include "raster.h"
#include "../core/core.h"
#include "gpu_device.h"
#include "gsplat_embree.h"
#include "light_tree.h"
#include "panoramic.h"
#include "shading.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace bl {

/* Embree scenes and device (defined in pathtracer.cpp when built with Embree). */
struct PTEmbreeData;
/* OpenPGL guiding field and per-thread recorders (pathtracer.cpp). */
struct PTGuidingData;
struct PTGuidingThread;

struct PTObject {
  const RenderMesh *mesh = nullptr;  // needs tangents for normal maps
  Mat4 model;
  const std::vector<MaterialPtr> *materials = nullptr;
  uint32_t id = 0;  // the object's id, for the first-hit id plane (camera filters outline by it)
  bool flattened = false;  // (round 334: Camera Flatten - placed by model, shaded by shade_model, the true placement)
  Mat4 shade_model;
  const std::vector<Vec4> *colors = nullptr;  // (task 0533) the render colour layer per render vertex (DrawItem::material_colors)
};

/* Task 0537: a bake's object's colours for PTObject::colors - the mesh's render layer per vertex of `rm`, filled only
 * when one of `materials` reads them (Vertex Color); empty otherwise. Cache-free: for a bake's worker thread. */
void pt_object_colors(const struct Mesh &mesh, const RenderMesh &rm, const std::vector<MaterialPtr> &materials, std::vector<Vec4> &out);

/* A thin lens for depth of field (Cycles: kernel/camera/camera.h). */
struct PTLens {
  float radius = 0.0f;           // world units; 0 = pinhole
  float focus_distance = 10.0f;  // along the view direction
  int blades = 0;                // 0 round, 3+ polygonal
  float rotation = 0.0f;         // radians
  PanoramicParams pano;          // round 538: type > 0 - a panoramic camera: the primary rays come from panoramic.h (no thin lens, CPU only)
};

struct PTSettings {
  int max_bounces = 4;
  float clamp_indirect = 10.0f;  // 0 = off
  float sun_angle_deg = 0.526f;  // Blender's default sun angular diameter
  float point_radius = 0.1f;     // Blender's default point light radius
  bool denoise = true;
  ViewTransform view_transform = ViewTransform::Filmic;
  float exposure = 0.0f;
  /* A camera's Clear Flags: Solid Color (ADR 0016): camera rays that miss everything return this
   * radiance instead of the world's; bounces still see the world, so the lighting doesn't change. */
  bool solid_background = false;
  Vec3 background{0.0f, 0.0f, 0.0f};
  /* Film > Transparent (task 0035; set with solid_background black): only the camera ray itself sees the empty
   * background; rays out of glass see the world and the glass counts as covered (Cycles' Transparent Glass off). */
  bool transparent_film = false;
  /* Library backends (used when compiled in, see deps/deps.h). Like Cycles:
   * Embree for ray queries, OpenImageDenoise for denoising. Changing
   * use_embree takes effect on the next build(). */
  bool use_embree = true;
  /* Round 533: the Gaussian splat clouds (scene_splat_views), traced after the meshes; a scene with splats is traced
   * on the CPU until round 534. Their arrays are kept alive by each view's owner. */
  std::vector<SplatCloudView> splats;
  bool use_oidn = true;
  /* Task 0094: where OpenImageDenoise runs. 0 Auto (a GPU when OIDN's CUDA or HIP module finds one, unless
   * BLENDITY_DENOISE_DEVICE=cpu), 1 CPU, 2 GPU (the CPU without one). A GPU error denoises on the CPU. */
  int denoise_device = 0;
  /* Path guiding with OpenPGL (Cycles: Light Paths > Path Guiding): learns
   * where light comes from during the first training samples and steers
   * bounces there, mixed with BSDF sampling (one-sample MIS). Opt-in, as in
   * Cycles. */
  bool use_guiding = false;
  /* Sample emissive meshes directly (Cycles: mesh lights in the light tree),
   * MIS-combined with BSDF hits. Off only for comparisons. Takes effect on build(). */
  bool sample_mesh_lights = true;
  /* Round 464 (ADR 0121): pick an emissive triangle by what it can give the point (a light tree) rather than by its
   * share of the scene's power alone. Both are unbiased; off only for comparisons. Takes effect on build(). */
  bool light_tree = true;
  /* Render devices (Cycles: Preferences > System > Render Devices plus the
   * scene's Device). Every enabled device renders whole samples of the frame;
   * their sums are averaged, so the CPU and any number of GPUs combine. */
  bool use_cpu = true;
  std::vector<int> gpus;         // gpu::devices() indices (empty = CPU only)
  bool gpu_hardware_rt = true;   // use ray tracing hardware where a GPU has it
  int gpu_backend = -1;          // task 0170: 0 Auto (GPU Compute for now), 1 Vulkan, 2 OptiX; -1 leave gpu::backend() as it is
  double merge_interval_ms = 100.0;  // how often GPU results are read back for display
  float guiding_probability = 0.5f;  // Cycles' "Surface Guiding Probability"
  int guiding_training_samples = 128;
  /* A camera filter's rasterizer stages (task 0032, ADR 0008 amended), as the rasterizer applies them: at a
   * camera ray's first hits, UVs interpolated across the screen (affine) and Transparent surfaces as a 2 x 2
   * checkerboard (screen door), both by the hit projected through view_proj into width x height; the texture
   * rules on every hit. Vertex snapping is done to the meshes before build() (the editor's snapped copies). */
  struct Retro {
    bool affine_uv = false, screen_door = false;
    TexOverride tex;
    Mat4 view_proj;
    int width = 0, height = 0;
    bool active() const { return width > 0 && height > 0 && (affine_uv || screen_door || tex.active()); }
  } retro;
  // Headless CPU reference only. The editor admits one unfiltered pinhole sample.
  bool centered_reference = false;
  static constexpr uint32_t path_seed = 1u;
};

struct PTStats {
  size_t triangles = 0, bvh_nodes = 0;
  size_t unique_meshes = 0, meshes_rebuilt = 0;  // bottom-level BVHs: total / rebuilt by the last build()
  double bvh_build_ms = 0;
  uint64_t rays = 0;
  double render_ms = 0;
  double mrays_per_s() const { return render_ms > 0 ? rays / (render_ms * 1000.0) : 0.0; }
  int guiding_updates = 0;  // OpenPGL field updates so far
  int cpu_samples = 0;             // samples per device (combined rendering)
  std::vector<int> gpu_samples;
  double max_submit_ms = 0;        // the longest single GPU submission (task 0051: under 100 ms after the first)
  /* Task 0159: over the GPUs' submissions since the last reset, the cards' own time (timestamp queries) and the rest
   * of the calls' wall time - the wait on the CPU side: submitting, the fence, the driver. busy stays -1 while no
   * device reported a time (no timestamps). */
  double gpu_busy_ms = -1, gpu_wait_ms = 0;
  /* Task 0162: how the scene reached the cards since the last build that sent it whole - whole uploads, and the
   * sections replaced alone (a moved object, a material edit, a light edit). */
  int upload_calls = 0, instance_updates = 0, material_updates = 0, light_updates = 0;
  double upload_ms = 0;  // the last upload_gpus (flattening, hashing, sending)
};

/* Round 487: how PathTracer::gpu_gather_on shares `total` points between cards whose weights are `rates` (speeds in
 * paths a millisecond, or the cards' batches before every card is measured; 0: the mean of the others, all equal
 * when none is set). A share under `least`
 * points goes to the fastest card. One count a card, adding up to total. */
std::vector<size_t> gpu_gather_shares(const std::vector<double> &rates, size_t total, size_t least);

class PathTracer {
 public:
  /* Scene input (world space). Environment and lights are copied. */
  void build(const std::vector<PTObject> &objects, const std::vector<RenderLight> &lights, const Environment &env);
  void set_camera(const Mat4 &view, const Mat4 &proj, int width, int height, const PTLens &lens = PTLens());
  void set_settings(const PTSettings &s);  // (pauses the cards' workers first: they read the settings)
  const PTSettings &settings() const { return settings_; }
  /* What the camera sees first through each pixel's centre (no jitter, no lens), as the rasterizer's depth and id
   * planes hold it: the distance along that ray (1e6 for the sky) and the object's id (0 for the sky). Traced once
   * per scene and camera, for a FilterFrame (task 0039: the samples' jittered hits made creases noisy). Transparent
   * and glass surfaces and an outline's back faces are looked through; cutout holes too. */
  void first_hit_planes(std::vector<float> &distance, std::vector<uint32_t> &ids);
  void reset();
  /* Round 533: the Gaussian splat clouds to trace with the meshes - PTSettings::splats, set here or with the settings
   * (an F12 job's and a bake's settings carry them). Takes effect on the next build(). */
  void set_splats(std::vector<SplatCloudView> clouds) { settings_.splats = std::move(clouds); }
  const std::vector<SplatCloudView> &splat_views() const { return settings_.splats; }
  size_t splat_count() const { return splats_ ? splats_->splat_count() : 0; }  // kept by the last build()
  size_t memory_bytes() const;  // (task 0421) the sample planes, the bottom-level trees and the object list, by capacity

  /* Adds samples for up to `budget_ms` (at least one full sample pass).
   * Returns the number of completed samples per pixel. With GPUs (task 0161, ADR 0052) the cards work on their
   * own threads between calls: the call starts them toward max_samples, renders the CPU's own samples for the
   * budget when the CPU is a device, else waits at most the budget for the cards, merges what they have finished
   * when a merge is due, and returns the samples finished so far. */
  int render(double budget_ms, int max_samples);
  /* The cards' threads stopped (their submissions finished); the stats and sums settled. Called before anything
   * that touches a device or the sums; cheap when nothing runs. */
  void pause();
  bool gpu_async() const { return !gpus_.empty(); }  // (the cards work between render() calls)
  uint64_t gpu_submits() const {  // (task 0162: the cards' queue submissions so far, summed; tests and stress)
    uint64_t n = 0;
    for (const auto &g : gpus_) n += g->r->submits();
    return n;
  }
  ~PathTracer();
  int samples() const { return samples_; }
  int width() const { return w_; }
  int height() const { return h_; }

  /* Tone-mapped output (optionally denoised). */
  void resolve(uint32_t *out, int stride, bool denoise);
  /* Same, from a buffer linear_rgb() returned (avoids denoising twice). */
  void resolve_rgb(const std::vector<float> &rgb, uint32_t *out, int stride) const;
  /* Linear float RGB (3 per pixel), for .hdr export. */
  std::vector<float> linear_rgb(bool denoise);
  /* The share of camera samples that hit something, per pixel (alpha for a transparent render, task 0035): a
   * surface seen through a Transparent one counts, the world doesn't. */
  std::vector<float> coverage();

  /* Ray queries (also used by tests / picking). */
  struct Hit {
    float t = 1e30f, u = 0, v = 0;
    uint32_t tri = UINT32_MAX;     // triangle in the mesh (RenderMesh order)
    uint32_t object = UINT32_MAX;  // index into the objects passed to build()
  };
  bool intersect(const Ray &r, Hit &h) const;
  /* The true face normal at a hit (probe volumes: is a probe behind a surface?). */
  Vec3 hit_geo_normal(const Hit &h) const {
    SurfacePoint sp;
    surface_at(h.object, h.tri, h.u, h.v, sp);
    return sp.geo_normal;
  }
  /* Round 430: a ray along `d` met the hit's back face - its geometry faces along the ray and its material isn't Double
   * Sided (Unity's Double Sided GI: such back faces count as front ones). */
  bool hit_back_face(const Hit &h, Vec3 d) const {
    SurfacePoint sp;
    const Material *m = surface_at(h.object, h.tri, h.u, h.v, sp);
    return dot(sp.geo_normal, d) > 0.0f && !(m && m->double_sided);
  }
  /* Round 451 (task 0427): the surface a ray meets first, as a capture of the lit scene shades it (the reflection
   * probes' bake from the lightmaps) - see-through faces passed (a Volume's, an outline hull's, a Cutout's holes, a
   * Transparent one by its alpha), the material evaluated, the normals turned toward the ray (sp.back_side says they
   * were, as the rasterizer's). `cull_back`: a single-sided face seen from behind is passed too, as the views cull it
   * (review 451). False on a miss. `past` (optional): the ray moved past the faces it passed, for a caller that traces on. */
  bool first_surface(const Ray &r, uint32_t &rng, Hit &h, SurfacePoint &sp, SurfaceSample &s, bool cull_back = false, Ray *past = nullptr) const;
  /* Round 451: one sample of the light `l` reaching a Lambert surface at p (shading normal n, true normal geo): the
   * radiance it scatters toward any eye per unit albedo - colour x power x N.L / pi through the shadow ray. */
  Vec3 direct_diffuse(const RenderLight &l, Vec3 p, Vec3 n, Vec3 geo, uint32_t &rng) const;
  /* The radiance arriving along -r.dir at r.origin: the full path (lights, emission, the world, every
   * bounce up to max_bounces), as a camera ray would see it. Thread-safe; the lightmapper's gather. */
  Vec3 incoming_radiance(const Ray &r, uint32_t &rng, uint64_t &rays) const { return trace(r, rng, nullptr, nullptr, nullptr, nullptr, rays, nullptr, false); }
  /* The same with the solid-angle pdf of r's direction (a cosine gather's cos / pi): an emissive surface the ray hits
   * first is weighted against sample_mesh_light (MIS), so a bake that samples emitters at the texel counts each
   * once (task 0157). */
  Vec3 incoming_radiance(const Ray &r, uint32_t &rng, uint64_t &rays, float first_pdf) const {
    return trace(r, rng, nullptr, nullptr, nullptr, nullptr, rays, nullptr, false, first_pdf);
  }
  /* Round 464: a texel's gather ray, told what the texel's own emitter and sky samples were (ADR 0121, MIS with the
   * sample counts): its normal (the light tree's pick there depends on it) and how many gather rays it sends for
   * each emitter or sky sample. */
  struct GatherFirst {
    float pdf = 0.0f;       // the ray's solid-angle pdf (cos / pi)
    Vec3 normal{0, 1, 0};   // the texel's normal: the emitter pick the texel made was from here
    float emit_ratio = 1.0f, env_ratio = 1.0f;  // gather rays / emitter samples, gather rays / sky samples
  };
  Vec3 incoming_radiance(const Ray &r, uint32_t &rng, uint64_t &rays, const GatherFirst &first) const {
    return trace(r, rng, nullptr, nullptr, nullptr, nullptr, rays, nullptr, false, first.pdf, &first);
  }
  /* One emissive triangle by power and a uniform point on it, seen from `origin` with normal `n`: the direction, the
   * distance, the emitted radiance and the solid-angle pdf (the texel's next-event estimation of emissive meshes,
   * task 0157). False when there are none or the point is behind the surface or the emitter. */
  bool has_mesh_lights() const { return !mesh_lights_.empty(); }
  /* Round 441 (task 0417): the world sampled by its light - a sky or HDRI map's brightness over a 256 x 128 grid of
   * directions (each cell's radiance x its solid angle), one cell by that and a direction inside it. Gradients and flat
   * colours aren't sampled this way (the cosine gather is already right for them). */
  bool has_env_dist() const { return env_w_ > 0; }
  bool sample_env(uint32_t &rng, Vec3 &dir, float &pdf, const float *u3 = nullptr) const;  // u3: the cell's pick and the point in it, given (round 465: Sobol), else random
  float env_pdf(Vec3 dir) const;  // the solid-angle pdf sample_env draws `dir` with
  /* Round 441: which lights a bake's own sampling at the texel covers, so the gather's first hit is weighted against them
   * (MIS) and nothing counts twice: emitters (task 0157, the default) and the world. */
  void set_bake_mis(bool emitters, bool env) { bake_mis_emitters_ = emitters, bake_mis_env_ = env; }
  bool sample_mesh_light(uint32_t &rng, Vec3 origin, Vec3 n, Vec3 &dir, float &dist, Vec3 &Le, float &pdf, float light_u = -1.0f,
                         LightTree::Cache *cache = nullptr, float pu = -1.0f, float pv = -1.0f) const;  // light_u in [0,1): the emitter choice given (stratified), else random; cache: begun at (origin, n) - round 464; pu, pv (round 465): the point on the triangle given (both in [0,1)), else random
  /* Round 464: the probability an emitter sample from P (normal N, or nullptr) picks emissive triangle `light` - the
   * light tree's, or its power share without the tree; and whether the tree is in use. */
  float mesh_light_pick_pmf(uint32_t light, Vec3 P, const Vec3 *N, bool tree = true) const;  // tree false: by power
  bool uses_light_tree() const { return !light_tree_.empty(); }
  const LightTree &light_tree() const { return light_tree_; }
  bool occluded(const Ray &r, float tmax) const;
  /* Baking on a GPU (task 0018): the radiance arriving at each origin, `samples` paths each - mode 1:
   * cosine-weighted around dirs[i] as a normal (the mean is irradiance / pi, as incoming_radiance's
   * cosine gather), mode 2: along dirs[i]. `hit` (optional) gets the share of paths whose first ray hit
   * something. The scene goes up on the first call after a build(). False (with why) if the GPU can't.
   * Round 463: `seed` (0: as before) moves every point's random sequence to another one - the noise measurement's second bake. */
  bool gpu_gather(int device, int mode, const std::vector<Vec3> &origins, const std::vector<Vec3> &dirs, int samples, std::vector<Vec3> &out,
                  std::vector<float> *hit, std::string *error, float mis_first_hit = 0.0f, uint32_t seed = 0, bool sobol = true,
                  std::vector<float> *sq = nullptr) const { return gpu_gather_on({device}, mode, origins, dirs, samples, out, hit, error, mis_first_hit, seed, sobol, sq); }  // sq (round 466): mode 1 - each point's samples' mean squared luminance, for the bake's variance  // sobol (round 465): mode 1's first directions from the Owen-scrambled Sobol sequence, else random  // mis_first_hit: the gather's rays for each of the texel's own emitter samples (round 464), 0 off
  /* Round 487: the same gather on every card of `devices` at once (gpu::devices() indices; one card is gpu_gather). The
   * points are shared between the cards as contiguous ranges, by the speed each card showed on the calls before (by
   * the batches they take until every card is measured); a point's random sequence is its place in the call whichever card gathers it, so the
   * split does not change the result. A card that is still opening, cannot hold the scene or fails leaves its range
   * to the others; false (with why) only when no card could gather. A device listed twice gets two ranges on its card,
   * one after the other. Bit for bit the one-card result where the cards run the same kernel on the same scene (a card
   * with less memory may hold smaller textures: logged). Every card asked for keeps its renderer and its copy of the
   * scene for this PathTracer's life. */
  bool gpu_gather_on(const std::vector<int> &devices, int mode, const std::vector<Vec3> &origins, const std::vector<Vec3> &dirs, int samples,
                     std::vector<Vec3> &out, std::vector<float> *hit, std::string *error, float mis_first_hit = 0.0f, uint32_t seed = 0, bool sobol = true,
                     std::vector<float> *sq = nullptr, size_t first_index = 0) const;
  /* Round 487: the points the listed cards want in the next gpu_gather_on call of `samples` samples - each card the
   * paths it returned in about three quarters of a second on the calls before (a card's time for a small call is
   * mostly its wait for the longest paths of each dispatch: it starts at about 8M paths and grows at most fourfold a
   * call, to about 270M, and never over 131072 points a card - the caller's own work on a batch is a step too). A
   * card that failed, cannot hold the scene or is still opening wants none. `first_index` of gpu_gather_on is
   * where a call begins in the caller's run of points (a bake's texels): a point's random sequence is its place in the
   * run, so the result does not depend on how the run was cut into calls - for runs of up to 2^23 points: the place
   * wraps there, and a call that crosses the wrap does not wrap with it. */
  size_t gpu_gather_batch(const std::vector<int> &devices, int samples) const;
  /* The cards gpu_gather_on used since the last reset and the points each gathered: "NVIDIA A 61 %, NVIDIA B 39 %"
   * (empty: none; one card: its name alone). A bake's own PathTracer starts at none; reset is for one that is kept. */
  std::string gpu_gather_cards() const;
  void gpu_gather_reset_cards() const;
  /* Round 487: where the gather's time went since the reset - the calls' wall time, and for each card its ranges'
   * wall time and the time its own clock counted for the samples. Empty when no card gathered. */
  std::string gpu_gather_times() const;
  /* Round 331: the fogs a path is in - a Volume material's object, entered by a front face, left by a back face. Fogs
   * inside fogs add up (their densities sum where they overlap), up to four deep. */
  struct Medium {
    const Material *mat = nullptr;
    uint32_t object = UINT32_MAX;
  };
  struct Media {
    Medium m[4];
    int n = 0;
    const Medium *top() const { return n ? &m[n - 1] : nullptr; }
    void enter(Medium md) {
      leave(md.object);
      if (n < 4) m[n++] = md;
    }
    void leave(uint32_t object) {
      int i = 0;
      while (i < n && m[i].object != object) i++;
      if (i == n) return;
      for (int k = i; k + 1 < n; k++) m[k] = m[k + 1];
      n--;
    }
  };
  /* Light passing along a shadow ray: 0 when blocked, partial through
   * transparent surfaces, full through cutout holes; dimmed by the fogs it crosses - `in`, the fogs its origin is in
   * (round 331: a lamp in a foggy room), else the ones it is found to start in. */
  Vec3 transmittance(const Ray &r, float tmax, const Media *in = nullptr) const;
  const PTStats &stats() const { return stats_; }

  static bool embree_available();
  static bool oidn_available();
  /* Round 423: a lightmap page's light denoised by OIDN's lightmap filter (RTLightmap, the one Unity's Progressive
   * Lightmapper runs), in place, on the CPU device. False without OIDN or on its error (the caller filters instead). */
  static bool oidn_denoise_lightmap(std::vector<Vec3> &rgb, int w, int h);
  /* Whether this OIDN build can (an 8 x 8 page tried once: Blender's libraries may leave the lightmap filter's trained
   * weights out); its error kept for the log. */
  static bool oidn_lightmap_available(std::string *why = nullptr);
  /* Task 0094: OIDN found a GPU and opened it (whatever Denoise Device says); its fallbacks to the CPU so far; a
   * test hook that makes the GPU fail. */
  static bool oidn_gpu_available();
  static size_t oidn_gpu_fallbacks();
  static void oidn_fail_gpu_for_test(bool on);
  /* The GPU denoiser's filter and buffers (about 0.6-1.2 GB at 1080p) leave the card; the next denoise makes them
   * again. Called before a GPU render fits its scene to the card's memory. */
  static void oidn_release_gpu();
  static bool oidn_gpu_holds_buffers();
  static bool guiding_available();
  bool guiding_active() const;  // the field has learned something and steers bounces
  /* "Embree" or "Blendity BVH", and "OpenImageDenoise" (", CUDA: <card>" when the last denoise ran there) or
   * "A-Trous". */
  const char *ray_backend() const;
  const char *denoise_backend() const;
  /* "CPU", "NVIDIA GeForce RTX 4070 SUPER (RT cores)", "CPU + 2 GPUs" ... */
  std::string device_summary() const;
  /* Task 0037: with background opening, a GPU that is still opening leaves the tracer on the CPU (gpu_starting);
   * adopt_ready_gpus, called every frame, takes it when ready, uploads the scene and restarts the samples on it
   * (true then). The editor's views turn it on; headless runs and tests open synchronously. */
  void set_background_gpu_open(bool on) { background_gpu_open_ = on; }
  bool gpu_starting() const { return gpu_starting_; }
  bool waiting_for_gpu() const { return gpus_.empty() && gpu_starting_; }  // tracing on the CPU only because of it
  bool adopt_ready_gpus();
  /* gpu_gather returned false because its device is still opening (the caller gathers on the CPU this time). */
  bool gpu_gather_waiting() const { return gpu_gather_waiting_; }
  static bool gpu_available();
  /* Errors from GPU devices that had to drop out (empty if none). */
  const std::string &gpu_error() const { return gpu_error_; }
  const std::string &gpu_note() const { return gpu_note_; }  // (round 331: why the GPUs sit a scene out)

 private:
  /* Round 331: a free flight through the fogs the ray is in, up to tmax - true when it scatters (the ray turned by the
   * phase function, beta weighted, the lights' and the fog's own light added to L). */
  bool volume_scatter(const Media &media, Ray &ray, float tmax, Vec3 &beta, Vec3 &L, uint32_t &rng, uint64_t &rays) const;
  float volume_density(const Medium &md, Vec3 p) const;
  Media media_at(Vec3 p) const;  // the fogs a point is in (a camera in a fog-filled room)
  bool sample_light(const RenderLight &l, Vec3 from, Vec3 at, uint32_t &rng, Vec3 &dir, float &dist, float &power) const;
  /* Round 402 (ADR 0100): a lilToon surface the eye sees - its whole colour (the main light plus the sky's SH through
   * lilToon's shadow model, the other lights added, the extras); the path ends there (lilToon has no bounce light but
   * the SH). */
  Vec3 lil_surface(const SurfaceSample &s, const SurfacePoint &sp, Vec3 n, Vec3 V, Vec3 origin, bool backface, uint32_t &rng, uint64_t &rays, const Media &media) const;
  Vec3 transmittance_volumes(const Ray &r, float tmax, const Media *in) const;
  Vec3 volume_transmittance(const Medium &md, const Ray &r, float len) const;
  bool has_volume_ = false;
  std::string gpu_note_;     // (why the GPUs sit this scene out: a Volume material)
  std::vector<Mat4> inv_models_;  // each object's world to its own space (the fog's noise)
  Media camera_media_;       // the fogs the camera is in (each render() call)
  void build_embree(double &ms);
  bool use_embree_ = false;  // decided at build()
  /* Round 533: the splat clouds' scene (gsplat_embree.h), built by build() from settings_.splats. */
  std::shared_ptr<SplatSet> splats_;
  mutable std::atomic<bool> splats_too_big_noted_{false};  // round 534: "splats don't fit the card" said once
  /* occluded() and transmittance() without the splats. */
  bool occluded_meshes(const Ray &r, float tmax) const;
  Vec3 transmittance_meshes(const Ray &r, float tmax, const Media *in) const;
  std::shared_ptr<PTEmbreeData> embree_;
  std::shared_ptr<PTGuidingData> guiding_;
  void guiding_begin_scene();
  /* Emissive triangles sampled as lights (Cycles: mesh lights). */
  struct MeshLight {
    uint32_t object, prim;
    float area, power;
  };
  std::vector<MeshLight> mesh_lights_;
  int env_w_ = 0, env_h_ = 0;  // (round 441: the world's grid; 0 when not sampled)
  uint64_t env_key_ = 0;       // (the world the grid was built for)
  std::vector<float> env_cdf_, env_cell_;  // cumulative and per-cell probabilities
  bool bake_mis_emitters_ = true, bake_mis_env_ = false;
  void build_env_dist();
  std::vector<float> light_cdf_;  // cumulative power
  LightTree light_tree_;          // round 464: over the same triangles (empty: picked by light_cdf_)
  uint64_t light_tree_key_ = 0;   // (the emitters it was built from: kept while they don't change - review 464)
  bool pick_mesh_light(float u, Vec3 P, const Vec3 *N, uint32_t &li, float &pmf, bool tree) const;
  float light_power_ = 0.0f;
  std::unordered_map<uint64_t, uint32_t> light_of_;  // (object << 32 | triangle) -> mesh light
  void collect_mesh_lights();
  void build_light_tree();
 public:
  /* Round 439: the light a material sends, for picking emitters by power (its emission, and an Unlit one's colour). */
  static float emitter_luminance(const Material &m);
  /* What a sampled emitter point sends: its emission, plus its colour when Unlit (round 439). */
  static Vec3 emitted(const SurfaceSample &s) { return s.unlit ? s.emission + s.albedo : s.emission; }
 private:
  float mesh_light_pdf(uint32_t light, Vec3 P, const Vec3 *N, float dist, float cos_light, bool tree) const;
  const Material *surface_at(uint32_t object, uint32_t prim, float u, float v, SurfacePoint &sp) const;
  std::vector<float> denoised_oidn() const;
  mutable const char *oidn_label_ = "OpenImageDenoise";  // the device the last OIDN denoise ran on
  struct Tri {
    Vec3 v0, e1, e2;
  };
  struct Node {
    AABB box;
    uint32_t left_or_first;  // inner: left child (right = left+1); leaf: first primitive
    uint32_t count;          // 0 = inner node
  };
  /* Bottom level: one mesh in object space (shared by every instance). */
  struct Blas {
    std::vector<Tri> tris;        // BVH order
    std::vector<uint32_t> prim;   // BVH order -> RenderMesh triangle
    std::vector<Node> nodes;
    uint64_t hash = 0;            // content hash: rebuilt only when the mesh changes
    size_t tri_count = 0;
    const void *data = nullptr;
  };
  struct Instance {
    const Blas *blas;
    Mat4 inv;  // world -> object
    uint32_t object;
  };
  static void build_sah(const std::vector<AABB> &boxes, std::vector<Node> &nodes, std::vector<uint32_t> &order, uint32_t max_leaf);
  static bool intersect_blas(const Blas &b, const Ray &r, Hit &h);
  /* camera: a camera's ray (the bakes' gathers are not: toon tones, outlines and the Retro stages are for the eye). */
  Vec3 trace(Ray ray, uint32_t &rng, Vec3 *albedo, Vec3 *normal, float *depth, uint32_t *id, uint64_t &rays, PTGuidingThread *guide,
             bool camera = true, float first_pdf = 0.0f, const GatherFirst *first = nullptr) const;
  /* The Retro stages (task 0032): where p lands on the filter's internal image; a triangle's UVs interpolated
   * there in screen space. */
  bool retro_screen(Vec3 p, Vec2 &s) const;
  void retro_affine_uv(uint32_t object, uint32_t prim, Vec2 s, SurfacePoint &sp) const;
  std::vector<float> denoised() const;
  int render_cpu(double budget_ms, int max_samples, std::atomic<int> *claim);
  /* GPU devices (gpu_device.h): their renderers, kept across builds. */
  struct GpuSlot {
    std::unique_ptr<gpu::Renderer> r;
    int index = 0;
    bool hw_rt = false;
    bool optix = false;      // task 0170: the OptiX device (its info().type)
    /* Task 0161 (ADR 0052): the card's worker thread and its state. Under work_mutex_: samples, ms_per_sample,
     * failed, error, active, merge_wanted, quit and the timing sums; under host_mutex: the host copy of the sums. */
    int samples = 0;         // finished on the card
    double ms_per_sample = 0;
    std::thread worker;
    bool active = false;     // in its render loop (counted from start_workers, so a poll never sees it idle before it wakes)
    bool merge_wanted = false;
    bool quit = false;
    bool failed = false;
    std::string error;
    double busy_ms = 0, wait_ms = 0, max_submit_ms = 0;  // since the last gather (the stats are the main thread's)
    std::vector<float> host_accum;  // the card's sums as last downloaded
    int host_samples = 0;           // how many samples host_accum holds
    bool host_fresh = false;
    std::mutex host_mutex;
  };
  void start_workers(int max_samples);
  void stop_worker(GpuSlot &g);
  void stop_all_workers();
  void render_cpu_beside_gpus(double budget_ms, int max_samples);
  void wait_for_workers(double budget_ms);
  void gather_workers(int max_samples);
  void drop_failed_gpus(const std::vector<size_t> &failed);
  int finished_samples_locked() const;
  bool workers_idle_locked() const;
  void worker_loop(GpuSlot &g);
  void worker_render(GpuSlot &g);
  bool worker_submit_chunk(GpuSlot &g, int &n);
  void worker_finish_oldest(GpuSlot &g, int n);
  void worker_drain(GpuSlot &g, std::vector<int> &flight);
  void worker_download(GpuSlot &g);
  int worker_chunk(const GpuSlot &g);
  std::atomic<int> next_sample_{0};
  int target_samples_ = 0;      // (under work_mutex_)
  bool workers_go_ = false;     // (under work_mutex_)
  std::mutex work_mutex_;
  std::condition_variable work_cv_, idle_cv_;
  std::vector<std::unique_ptr<GpuSlot>> gpus_;
  /* gpu_gather's cards (round 487: one a device asked for, kept for the next call), each with the build its scene came
   * from. Under bake_gpu_mutex_. */
  struct BakeCard {
    std::unique_ptr<gpu::Renderer> r;
    int index = -1;
    uint64_t build = 0;             // the build whose scene is on the card
    uint64_t nofit_build = ~0ull;   // the build whose scene didn't fit it (task 0051): not tried again for that scene
    uint64_t failed_build = ~0ull;  // the build it failed on while gathering: the others gather that scene
    gpu::GParams params{};
    double rate = 0.0;              // paths a millisecond on the calls before (0: not measured yet)
    double batch_paths = 8388608.0; // the paths it is given a call (gpu_gather_batch): what it returns in about 750 ms
    int idle_calls = 0;             // calls in a row it was given no share (a small one every sixteenth: measured again)
    std::string error;              // what it failed with on failed_build
    uint64_t points = 0;            // gathered since gpu_gather_reset_cards
    double wall_ms = 0.0;           // its ranges' wall time since the reset (set-up, samples, read-back)
    double busy_ms = 0.0;           // of that, what the card's own clock counted for the samples
    double setup_ms = 0.0;          // and the wall time before the samples were sent (parameters, the points)
    double read_ms = 0.0;           // and after them (the sums read back)
  };
  mutable std::vector<std::unique_ptr<BakeCard>> bake_cards_;
  mutable double gather_wall_ms_ = 0.0;  // (round 487: gpu_gather_on's calls since the reset)
  mutable int gather_calls_ = 0;
  mutable double gather_ready_ms_ = 0.0;  // (of that: opening the cards and sending them the scene)
  struct BakePart {  // a card's range of one gpu_gather_on call
    BakeCard *card;
    size_t off, count;
    bool ok = true;
    std::string err;
    double ms = 0.0;
  };
  using BakeGather = std::function<bool(BakeCard &, size_t, size_t, std::string *)>;  // (a card, a range's first point and count, why not)
  BakeCard *bake_card_open(int device, bool *pending, std::string *error) const;
  std::vector<BakeCard *> bake_cards_ready(const std::vector<int> &devices, bool *waiting, std::string *why) const;
  std::vector<BakePart> bake_parts(const std::vector<BakeCard *> &cards, size_t points) const;
  void bake_parts_run(std::vector<BakePart> &parts, const BakeGather &gather) const;
  void bake_parts_measured(std::vector<BakePart> &parts, int samples, std::string *why) const;
  bool bake_part_retry(BakePart &p, const std::vector<BakeCard *> &good, const BakeGather &gather, std::string *why) const;
  std::shared_ptr<gpu::Scene> bake_card_scene(BakeCard &c, std::shared_ptr<gpu::Scene> &whole, std::string *error) const;
  bool bake_card_gather(BakeCard &c, int mode, const std::vector<Vec3> &origins, const std::vector<Vec3> &dirs, size_t off, size_t count, int samples,
                        std::vector<Vec3> &out, std::vector<float> *hit, std::string *error, float mis_first_hit, uint32_t seed, bool sobol,
                        std::vector<float> *sq, size_t first_index) const;
  uint64_t build_count_ = 0;
  mutable std::mutex bake_gpu_mutex_;
  gpu::GParams gpu_params_{};
  std::string gpu_error_;
  int cpu_samples_ = 0;
  double cpu_ms_per_sample_ = 0;  // measured, for sharing samples with GPUs
  bool aux_merged_ = true;        // albedo / normal / depth include the GPUs' sums
  int done_total_ = 0;            // samples finished on every device (samples_ = merged into accum_)
  ScopedTimer merge_clock_;
  void merge_gpus();
  void merge_aux();
  std::vector<Vec3> cpu_accum_, cpu_albedo_, cpu_normal_;
  std::vector<float> cpu_depth_;
  std::vector<uint32_t> cpu_ids_, ids_;  // first-hit object index + 1 (0 = sky), the last sample's
  std::vector<float> cpu_cov_, cov_;      // camera samples that hit something (summed)
  std::vector<float> centre_dist_;  // first_hit_planes' cache, for centre_key_
  std::vector<uint32_t> centre_ids_;
  uint64_t centre_key_ = 0;
  std::vector<float> cpu_last_dist_, last_dist_;  // the last hitting sample's first-hit distance (0 = none yet)
  /* textures: when given, each texture the scene uses and the level it starts from (before tex_skip). */
  void build_gpu_scene(gpu::Scene &s, int tex_skip = 0, std::vector<std::pair<const Texture *, size_t>> *textures = nullptr) const;

 public:
  /* The scene for GPUs with `memory_mb` of memory (task 0051): built whole, then with every texture a mip level
   * smaller at a time until it takes at most 80 % of it (a texture never under 256 texels a side). False when even
   * then it doesn't fit: the caller leaves the GPU to the CPU. The levels skipped go in *skipped. */
  bool build_gpu_scene_fit(gpu::Scene &s, uint64_t memory_mb, int *skipped = nullptr, bool with_frame = true) const;
  int gpu_texture_levels_skipped() const { return gpu_tex_skip_; }  // the last upload's (0: whole)
  bool gpu_parked() const { return !parked_gpus_.empty(); }       // the scene didn't fit: the GPUs wait for the next one

 private:
  int gpu_tex_skip_ = 0;
  /* Task 0051: the GPUs set aside (open, kept) while the scene or frame doesn't fit them; the next build takes them
   * back. What the last upload took and the frame size it allowed for, and the card's memory. */
  std::vector<std::unique_ptr<GpuSlot>> parked_gpus_;
  uint64_t gpu_upload_bytes_ = 0, gpu_vram_mb_ = 0;
  /* Task 0162: the uploaded scene's sections, hashed, so the next upload sends only what changed. */
  struct GpuSections {
    uint64_t geometry = 0, instances = 0, materials = 0, lights = 0, textures = 0;
    bool valid = false;
  } gpu_sections_;
  static GpuSections gpu_scene_sections(const gpu::Scene &s);
  bool upload_gpus_partial(const gpu::Scene &gs, const GpuSections &now);
  int gpu_fit_w_ = -1, gpu_fit_h_ = -1;
  void sync_gpus();
  bool background_gpu_open_ = gpu::background_open_default();
  bool gpu_starting_ = false;
  uint64_t gpu_generation_seen_ = 0;
  std::vector<std::pair<int, bool>> gpu_pending_;  // the devices it waits for (index, ray tracing hardware)
  mutable bool gpu_gather_waiting_ = false;
  void upload_gpus();

  std::vector<PTObject> objects_;
  bool see_through_ = false;  // any Cutout / Transparent / Glass material (shadow rays must look closer)
  std::vector<Mat4> normal_mats_;
  std::vector<RenderLight> lights_;
  std::vector<Vec3> local_keys_;  // the key light's direction in each object's space (task 0149: the face shadow map)
  int toon_key_ = -1;         // task 0148: the key light among lights_ (the brightest sun), found at build
  Vec3 toon_key_L_{0, 1, 0};  // the direction toward it (up without one)
  Environment env_;
  std::unordered_map<const RenderMesh *, std::unique_ptr<Blas>> blas_cache_;
  std::vector<Instance> instances_;  // top-level BVH order
  std::vector<Node> tlas_;
  PTSettings settings_;
  Mat4 inv_vp_;
  Vec3 cam_pos_;
  PTLens lens_;
  Vec3 cam_right_{1, 0, 0}, cam_up_{0, 1, 0}, cam_fwd_{0, 0, 1};
  int w_ = 0, h_ = 0;
  int samples_ = 0;
  std::vector<Vec3> accum_, albedo_, normal_;
  std::vector<float> depth_;
  PTStats stats_;
};

}  // namespace bl
