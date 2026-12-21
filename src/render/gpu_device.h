// SPDX-License-Identifier: GPL-2.0-or-later
// GPU render devices (Cycles: intern/cycles/device). One portable backend,
// Vulkan, covers NVIDIA, AMD and Intel GPUs on Windows and Linux (and Apple
// GPUs through MoltenVK): the kernel runs as a compute shader, and on GPUs
// with ray tracing hardware (RTX RT cores, RDNA2+ ray accelerators, Intel Arc
// RTUs) rays go through VK_KHR_ray_query instead of the software BVH.
//
// The Vulkan loader is opened at run time, so Blendity still starts - and
// renders on the CPU - on machines without Vulkan drivers. Builds without
// Blender's vulkan + shaderc libraries have no GPU devices at all.
#pragma once

#include "gsplat_gpu.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bl::gpu {

struct DeviceInfo {
  int index = 0;            // into devices()
  std::string name;         // "NVIDIA GeForce RTX 4070 SUPER"
  std::string type;         // "Discrete GPU", "Integrated GPU", ...
  std::string vendor;       // "NVIDIA", "AMD", "Intel", "Apple", ...
  std::string driver;       // driver version
  uint64_t memory_mb = 0;   // device-local memory
  bool hardware_rt = false; // VK_KHR_ray_query + acceleration structures
};

bool compiled_in();                    // built with Blender's vulkan + shaderc libraries
bool available();                      // compiled in, a Vulkan loader found and at least one GPU
const std::vector<DeviceInfo> &devices();  // enumerated once per run
const std::vector<DeviceInfo> *devices_async();  // starts discovery, null while pending, empty when unavailable
void log_devices(bool background);  // gpu list, including OptiX diagnostics
std::string status(bool open = false);  // one line for the Console / libs command (round 418: `open` opens Vulkan to list the cards; else a card not opened yet says so)
/* Compiles the kernel in the background (once per run, cached on disk), so
 * the first GPU render doesn't stall the editor; with open_devices (the
 * interactive editor) it also opens a renderer for each GPU (take_renderer). */
void prewarm(bool open_devices = false, bool hardware_rt = true);
/* Task 0211: the kernel compiled now, on this thread (both variants when `ray_query`); false with why when it can't. */
bool compile_kernels(bool ray_query, std::string *error);

/* --- the flattened scene, in the kernel's std430 layouts (gpu_kernel.h) --- */
struct GParams {
  float inv_vp[16];
  float cam_pos[4];
  int32_t size[4];      // width, height, max bounces, objects
  float settings[4];    // clamp, sun cos max, point radius, mesh-light power
  int32_t counts[4];    // lights, mesh lights, see-through present, TLAS nodes
  int32_t env_i[4];     // mode, map texture
  float env_f[4];       // strength, rotation
  float env_sky[4], env_equator[4], env_ground[4], env_color[4];
  /* (The stylized sky and fog, task 0248: appended at the block's end in the kernel; see env_disc below.) */
  float lens[4];        // aperture radius, focus distance, blades, blade rotation (a bake's gather: x 1 = xorshift-like random directions, 0 = Sobol - round 465)
  float cam_right[4], cam_up[4], cam_fwd[4];
  float background[4];  // a camera's Solid Color for camera rays (w: on)
  float retro_vp[16];   // a camera filter's view-projection (task 0032)
  float retro[4];       // affine UVs, screen door, internal width, height (0: off)
  float key_light[4];   // task 0148: the direction toward the key light (the brightest sun), its index (-1: none)
  float misc[4];        // task 0149: x the toon map reads (8); task 0157: y a bake gather weights its first emissive hit; round 330: z where the Principled extras' records start (a material's flags[3] bit 4096: it has one)
  float env_disc[4], env_disc_color[4], env_band[4], fog[4], fog_color[4], fog_far[4];  // (task 0248: the disc's direction + cos, its colour + softness, the band's colour + width, the fog's start / end / on, its colours)
};
struct GNode { float bmin[3]; uint32_t left; float bmax[3]; uint32_t count; };
struct GTri { float v0[4], e1[4], e2[4]; };
struct GInstance {
  float to_world[16], to_local[16], normal_mat[16];
  float bmin[4], bmax[4];
  uint32_t off[4];   // BLAS node offset, BLAS tri offset, vertex offset, index offset
  uint32_t info[4];  // material offset, material count, has uv, has tangent
};
struct GVertex { float p[4], n[4], t[4], uv[4]; };
struct GMaterial {
  float base_color[4], emission[4], params[4], tiling[4], offset[4], color2[4];
  int32_t tex0[4], tex1[4], flags[4];
  float axis[4];      // an axis material (ADR 0018): cos(angle), half blend, 1 / scale, mode (0 off, 1 world, 2 local)
  int32_t axis_i[4];  // its Top, Side, Bottom, High in this table (-1: its own maps; High -1: no band)
  float axis2[4];     // task 0040: noise amount, 1 / noise scale, high start, high half-width
  /* Toon (ADR 0020; flags[3] bit 1): bands, softness, threshold, specular smoothness; shadow colour, specular
   * size; rim colour x strength, rim width. Task 0148: tex2 the ramp, shade, bias and specular maps; tex3 the rim
   * mask, hair highlight, rim side, key light only; toon3 the specular colour and the light wrap. */
  float toon0[4], toon1[4], toon2[4];
  int32_t tex2[4], tex3[4];
  float toon3[4];
  /* Task 0149 packs into tex3 (the kernel's Material must not grow: every copy of it costs SPIR-V ids): tex3[1] the
   * flag bits (hair 1, rim side 2-3, key light only 8, face forward 16-32, lines only in shadow 64), tex3[2] the face
   * map id | the hatch map id << 16 (0xFFFF: none), tex3[3] the line map id | the hatch scale x 64 << 16; the face
   * shadow's softness in color2[3]. */
};
struct GLight { float a[4], b[4], c[4], d[4], e[4]; };  // see gpu_kernel.h Light
struct GMeshLight { uint32_t obj, prim; float area, power; };
struct GTexInfo { uint32_t offset; int32_t w, h; uint32_t flags; };
/* One unique mesh, for hardware acceleration structures. */
struct GBlas {
  uint32_t vtx_off, vtx_count, idx_off, tri_count;
  uint32_t kind = 0;  // round 534: kBlasSplats - a splat cloud's AABBs (idx_off its first splat / AABB, tri_count how many)
};

struct Scene {
  GParams params{};
  std::vector<GNode> nodes;          // TLAS, then every BLAS
  std::vector<GTri> tris;
  std::vector<GInstance> instances;  // one per object
  std::vector<GVertex> verts;
  std::vector<uint32_t> idx;         // 4 per triangle: i0, i1, i2, material slot
  std::vector<GMaterial> materials;
  std::vector<GLight> lights;
  std::vector<GMeshLight> mesh_lights;
  std::vector<float> mesh_cdf;
  std::vector<uint32_t> tex8;
  std::vector<float> texf;           // 4 per texel
  std::vector<GTexInfo> textures;
  std::vector<uint32_t> tlas_order;  // TLAS leaf slot -> object
  std::vector<GBlas> blas;           // unique meshes
  std::vector<uint32_t> object_blas; // object -> blas
  /* Round 534 (gsplat_gpu.h): Gaussian splats - bindings 17 and 18, and each splat's box for the hardware structures. */
  std::vector<GSplat> splats;
  std::vector<float> splat_sh;       // RGB triples
  std::vector<float> splat_aabbs;    // 6 per splat: min, max (the cloud's space)
  uint64_t splat_hash = 0;           // which clouds, at which versions (the upload's sections compare it, not 300 MB of bytes)
};

/* One GPU rendering samples of the full frame into its own accumulation
 * buffers (averaged with the other devices' by PathTracer). */
class Renderer {
 public:
  /* hardware_rt: use ray tracing hardware if the device has it. */
  static std::unique_ptr<Renderer> create(int device_index, bool hardware_rt, std::string *error);
  /* How long opening took, and whether the pipeline came from the cache on disk (task 0037). */
  struct OpenStats {
    double device_ms = 0, pipeline_ms = 0;
    bool from_pipeline_cache = false;
  };
  virtual OpenStats open_stats() const { return {}; }
  virtual ~Renderer() = default;
  virtual bool upload(const Scene &scene, std::string *error) = 0;
  /* Task 0162: one section of an uploaded scene replaced, the rest kept - the instances (with the TLAS rebuilt on
   * a card with ray tracing hardware; the BLASes stay), the materials (the texture arena must be the same), the
   * lights (the mesh lights and their cdf with them). The default does a whole upload. */
  virtual bool update_instances(const Scene &scene, std::string *error) { return upload(scene, error); }
  virtual bool update_materials(const Scene &scene, std::string *error) { return upload(scene, error); }
  virtual bool update_lights(const Scene &scene, std::string *error) { return upload(scene, error); }
  /* How many times the queue was submitted to (an upload is one submission, the BLAS builds one, the TLAS one). */
  virtual uint64_t submits() const { return 0; }
  /* Camera, resolution and other per-frame parameters (clears the buffers). */
  virtual void set_params(const GParams &p) = 0;
  virtual void clear() = 0;
  /* Renders samples [first, first + count) and waits for them. */
  virtual bool render(int first_sample, int count, std::string *error) = 0;
  /* Task 0161 (ADR 0052): the same without waiting - up to two submissions in flight (a third waits for the
   * oldest first); wait_oldest() returns when the oldest in flight has finished (false when nothing is),
   * wait_all() when every one has. in_flight() counts them. Only one thread may drive a device. */
  virtual bool submit(int first_sample, int count, std::string *error) { return render(first_sample, count, error); }
  virtual bool wait_oldest(std::string *error) { (void)error; return true; }  // (a device without flights: submit() waited already)
  virtual bool wait_all(std::string *error) { (void)error; return true; }
  virtual int in_flight() const { return 0; }
  /* The card's own time of the submissions that finished since the last take (-1 without timestamps). */
  virtual double take_busy_ms() { return -1.0; }
  /* Accumulated sums (4 floats per pixel): the colour after every render call,
   * albedo and normal + depth only when the denoiser needs them. */
  virtual void download_accum(std::vector<float> &accum) = 0;
  virtual void download_aux(std::vector<float> &albedo, std::vector<float> &normal_depth, std::vector<float> *coverage = nullptr) = 0;
  /* Baking (task 0018, GParams::env_i z / w): the points' origins then normals or directions, 4 floats
   * each, written where the kernel reads them (after set_params, which clears). */
  virtual bool set_points(const float *data, size_t floats, std::string *error) = 0;
  virtual const DeviceInfo &info() const = 0;
  virtual bool using_hardware_rt() const = 0;
  /* The GPU's own time in the last render() (timestamp queries round its dispatches, task 0159): what the card was
   * busy, against the wall time the call took; -1 on a device without timestamps. */
  virtual double last_gpu_ms() const { return -1.0; }
};

/* A general compute kernel on one GPU (task 0018: voxel GI's gathers): GLSL compiled once per run (and
 * cached on disk, as the path tracer's kernel), storage buffers by binding (0..15), dispatches of
 * 64-wide groups, read-backs. Every call waits for the GPU. Null without Vulkan. */
/* --- renderers opened in the background (task 0037, ADR 0021) ---
 * Opening a renderer builds the kernel's pipeline: under a second with a warm driver cache, over a minute with a
 * cold one. take_renderer hands over one that is already open, or returns null with *pending while one opens on a
 * background thread; after a hand-over a spare opens, so the next view gets one at once. */
std::unique_ptr<Renderer> take_renderer(int index, bool hardware_rt, bool *pending, std::string *error = nullptr);
/* A ready one from the pool, else opened here (may take long: worker threads, headless runs). */
std::unique_ptr<Renderer> open_renderer(int index, bool hardware_rt, std::string *error = nullptr);
void return_renderer(std::unique_ptr<Renderer> r, int index, bool hardware_rt);  // back into the pool
uint64_t renderers_generation();  // changes when a background open finishes (waiting tracers check it)
bool renderer_ready(int index, bool hardware_rt);  // one is waiting in the pool
/* Whether new path tracers open their GPUs in the background (the interactive editor turns it on). */
void set_background_open_default(bool on);
bool background_open_default();
bool renderers_opening();         // a background open is running
/* Tests: slow every background open down, and drop the ready renderers (a cold start). */
void set_open_delay_for_test(int ms);
void drop_ready_renderers_for_test();
void drop_ready_renderers();  // (task 0170: the backend changed - the spares were opened for the other one)
/* The pipeline cache file of a device (task 0037): a Vulkan VkPipelineCache kept on disk. */
std::string pipeline_cache_file(int index, bool hardware_rt);
/* Round 557: the rasterizer's pipeline cache file (its graphics pipelines: a new build's first card view takes them from
 * here when the driver's own per-program cache is cold). */
std::string raster_pipeline_cache_file(int index);
/* A cache file's data for device `index` (its trailer checked and removed, its header naming this card and driver),
 * false and empty otherwise; and storing vkGetPipelineCacheData's bytes atomically. */
bool pipeline_cache_load(int index, const std::string &path, std::string &blob);
void pipeline_cache_store(const std::string &path, std::string data);

class Compute {
 public:
  static std::unique_ptr<Compute> create(int device_index, const std::string &glsl, std::string *error);
  virtual ~Compute() = default;
  /* Uploads `bytes` to `binding` (a device-local buffer, grown as needed). */
  virtual bool set(int binding, const void *data, size_t bytes, std::string *error) = 0;
  /* A zeroed device buffer of `bytes` at `binding`, for the kernel to write. */
  virtual bool output(int binding, size_t bytes, std::string *error) = 0;
  /* Runs `groups` work groups with up to 128 bytes of push constants. */
  virtual bool run(uint32_t groups, const void *push, uint32_t push_bytes, std::string *error) = 0;
  /* Copies `bytes` of `binding` back. */
  virtual bool read(int binding, void *out, size_t bytes, std::string *error) = 0;
  virtual const DeviceInfo &info() const = 0;
};

}  // namespace bl::gpu
