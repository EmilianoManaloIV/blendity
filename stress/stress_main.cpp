// SPDX-License-Identifier: GPL-2.0-or-later
// blendity_stress - pushes every subsystem until it breaks a time budget and
// compares naive vs optimised implementations ("find the efficiencies").
//
//   blendity_stress                 full run (a few minutes)
//   blendity_stress --quick         smaller sizes (CI)
//   blendity_stress --only raster   run tests whose name contains "raster"
//   blendity_stress --out DIR       where reports go (default stress/results)
//   blendity_stress --budget 16.7   frame budget in ms used for "limit" searches
//
// Theory: GEA Vol. I 2.3 Profiling Tools, 10.8 In-Game Profiling;
//         FoCG 12.3 Spatial Data Structures.
#include "../src/image/edit_doc.h"
#include "../src/scene/curve.h"
#include "../src/core/core.h"
#include "../src/core/jobs.h"
#include "../src/editor/editor.h"
#include "../src/image/image.h"
#include "../src/render/camera_filter.h"
#include "../src/render/colormanagement.h"
#include "../src/render/display.h"
#include "../src/render/gpu_device.h"
#include "../src/render/gpu_raster.h"
#include "../src/render/optix_device.h"
#include "../src/render/realtime_lightmap.h"
#include "../src/render/voxel_gi_gpu.h"
#include "../src/core/cpu.h"
#include "../src/render/pathtracer.h"
#include "../src/render/raster.h"
#include "../src/render/texture_bake.h"
#include "../src/scene/material.h"
#include "../src/scene/mesh.h"
#include "../src/scene/skin_weights.h"
#include "../src/scene/animation.h"
#include "../src/scene/sequence.h"
#include "../src/scene/physics.h"
#include "../src/scene/quad_remesh.h"
#include "../src/scene/scene.h"
#include "../src/texture/procedural_texture.h"
#include "../src/scene/uv.h"
#include "../src/scene/pointcloud.h"
#include "../src/render/gsplat_embree.h"
#include "../src/render/gsplat_gpu.h"
#include "../src/scene/export.h"
#include "../src/scene/import.h"
#include "../src/scene/autophysics.h"
#include "../src/scene/ragdoll.h"
#include "../src/scene/pointcloud.h"
#include "../src/render/gsplat_raster.h"
#include "../src/editor/scene_splats.h"  // (round 557: splat_stats_text)
#include "../tests/fixtures/synthetic_mmd.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <functional>
#include <string>
#include <thread>
#include <limits>
#include <map>
#include <set>
#include <unordered_map>
#include <vector>

static void install_crash_handler();  // Windows: symbolised stack on crash (end of file)

using namespace bl;

/* ------------------------------------------------------------------ report */

struct Report {
  std::string md, csv;
  std::string section;
  void title(const std::string &t, const std::string &what) {
    section = t;
    std::printf("\n=== %s ===\n%s\n", t.c_str(), what.c_str());
    md += "\n## " + t + "\n\n" + what + "\n\n";
  }
  void table(const std::vector<std::string> &head) {
    std::string h = "|", s = "|";
    for (auto &c : head) { h += " " + c + " |"; s += "---|"; }
    if (md.size() > 1 && md.back() == '\n' && md[md.size() - 2] != '\n') md += "\n";  // (round 421: a table right after another's rows starts its own)
    md += h + "\n" + s + "\n";
    for (auto &c : head) std::printf("%-26s", c.c_str());
    std::printf("\n");
  }
  static std::string csv_cell(const std::string &c) {  // (round 411: a cell with a comma or a quote, quoted)
    if (c.find_first_of(",\"") == std::string::npos) return c;
    std::string q = "\"";
    for (char ch : c) q += ch == '"' ? "\"\"" : std::string(1, ch);
    return q + "\"";
  }
  void row(const std::vector<std::string> &cells) {
    std::string r = "|";
    for (auto &c : cells) r += " " + c + " |";
    md += r + "\n";
    csv += section;
    for (auto &c : cells) csv += "," + csv_cell(c);
    csv += "\n";
    for (auto &c : cells) std::printf("%-26s", c.c_str());
    std::printf("\n");
    std::fflush(stdout);
  }
  void note(const std::string &n) {
    md += "\n> " + n + "\n";
    std::printf("  -> %s\n", n.c_str());
  }
};

static std::string f2(double v) { return strprintf("%.2f", v); }
static std::string f1(double v) { return strprintf("%.1f", v); }
static std::string num(double v) {
  if (v >= 1e9) return strprintf("%.2fG", v / 1e9);
  if (v >= 1e6) return strprintf("%.2fM", v / 1e6);
  if (v >= 1e3) return strprintf("%.1fk", v / 1e3);
  return strprintf("%.0f", v);
}

template<class F> static double time_ms(F &&fn, int reps = 1) {
  ScopedTimer t;
  for (int i = 0; i < reps; i++) fn();
  return t.ms() / reps;
}

struct Options {
  bool quick = false;
  std::string only;
  std::string out = "stress/results";
  double budget = 16.7;
  std::string quality;  // --quality low|medium|high: the editor sections run at that tier (task 0050)
};

/* --------------------------------------------------------- scene helpers */

static Scene make_grid_scene(int count, MeshPtr mesh, float spacing = 1.6f) {
  Scene s;
  int side = (int)std::ceil(std::sqrt((double)count));
  for (int i = 0; i < count; i++) {
    GameObject *g = s.create("obj");
    g->set_local_position({(i % side - side * 0.5f) * spacing, 0, (i / side - side * 0.5f) * spacing});
    g->add<MeshFilter>()->mesh = mesh;
    g->add<MeshRenderer>();
  }
  return s;
}

/* Renders a scene once from a camera that frames the whole grid. */
struct Bench3D {
  Image img;
  RenderTarget rt;
  Renderer3D r3d;
  LightingEnv env;
  Bench3D(int w, int h) {
    img.resize(w, h);
    rt.attach(img, {0, 0, w, h});
    RenderLight sun;
    sun.direction = normalize(Vec3(-0.4f, -1.0f, 0.5f));
    env.lights.push_back(sun);
  }
  double render(const Scene &s, const RasterOptions &opt, float extent, int reps = 3) {
    Vec3 eye{0, extent * 0.9f, -extent * 1.1f};
    Mat4 v = Mat4::look_at(eye, {0, 0, 0}, {0, 1, 0});
    Mat4 p = Mat4::perspective(60 * kDeg2Rad, img.width / (float)img.height, 0.1f, 1000.0f);
    env.camera_pos = eye;
    auto frame = [&] {
      r3d.begin(&rt, v, p, env, opt);
      r3d.clear(0xFF303030);
      s.for_each([&](GameObject &g) {
        DrawItem it;
        it.mesh = &g.get<MeshFilter>()->mesh->render_mesh();
        it.model = g.world_matrix();
        it.id = (uint32_t)g.id;
        r3d.add(it);
      });
      r3d.flush();
    };
    frame();  // warm-up (caches, thread wake-up)
    return time_ms(frame, reps);
  }
};

/* ------------------------------------------------------------------ tests */

static void test_raster_scaling(Report &rep, const Options &o) {
  rep.title("Rasterizer: triangle throughput & limit",
            "Grid of icospheres (1,280 tris each) at 1280x720. Optimised = all cores + back-face + frustum culling + "
            "exact row spans + fast setup (AVX2 rejection of 8 triangles at a time, small-triangle cull, lazy vertex "
            "shading). Each optimisation is then disabled in turn. Limit = largest triangle count under the budget.");
  auto mesh = primitives::ico_sphere(0.5f, 3);
  size_t tris_per = mesh->render_mesh().tri_count();
  Bench3D b(1280, 720);
  struct Cfg { const char *name; RasterOptions opt; };
  RasterOptions best;
  RasterOptions single = best; single.multithreaded = false;
  RasterOptions nocull = best; nocull.backface_culling = false;
  RasterOptions nospan = best; nospan.span_rows = false;
  RasterOptions nofast = best; nofast.fast_setup = false;
  Cfg cfgs[] = {{"optimised", best}, {"single thread", single}, {"no backface cull", nocull}, {"no row spans", nospan},
                {"no fast setup", nofast}};
  rep.table({"objects", "triangles", "optimised ms", "1 thread ms", "no-cull ms", "no-span ms", "no fast setup ms", "Mtris/s (opt)"});
  std::vector<int> counts = o.quick ? std::vector<int>{16, 128, 512} : std::vector<int>{16, 64, 256, 1024, 2048, 4096, 8192, 16384};
  size_t limit_opt = 0, limit_single = 0;
  std::vector<std::vector<std::string>> phases;
  for (int n : counts) {
    Scene s = make_grid_scene(n, mesh, 1.3f);
    float extent = std::sqrt((float)n) * 0.65f + 2.0f;
    double ms[5];
    RasterStats st;
    for (int c = 0; c < 5; c++) {
      ms[c] = b.render(s, cfgs[c].opt, extent, n > 4096 ? 2 : 3);
      if (c == 0) st = b.r3d.stats();
    }
    phases.push_back({std::to_string(n), f2(st.ms_vertex), f2(st.ms_setup), f2(st.ms_raster), f2(st.ms_total),
                      f1(100.0 * st.tris_rasterized / std::max<size_t>(1, st.tris_submitted)) + "%"});
    size_t tris = (size_t)n * tris_per;
    if (ms[0] <= o.budget) limit_opt = tris;
    if (ms[1] <= o.budget) limit_single = tris;
    rep.row({std::to_string(n), num((double)tris), f2(ms[0]), f2(ms[1]), f2(ms[2]), f2(ms[3]), f2(ms[4]), f1(tris / ms[0] / 1000.0)});
    if (ms[1] > 2000) break;
  }
  rep.note(strprintf("60 FPS limit at 1280x720: ~%s triangles optimised vs ~%s single-threaded (%d threads available).",
                     num((double)limit_opt).c_str(), num((double)limit_single).c_str(), JobSystem::global().thread_count()));
  rep.table({"objects", "vertex ms", "assembly + binning ms", "raster ms", "total ms", "triangles kept"});
  for (auto &r : phases) rep.row(r);
}

static void test_tile_size(Report &rep, const Options &o) {
  rep.title("Rasterizer: tile size sweep", "Same scene (1,024 icospheres, 1.3M tris), varying the binning tile size.");
  auto mesh = primitives::ico_sphere(0.5f, 3);
  Scene s = make_grid_scene(o.quick ? 256 : 1024, mesh, 1.3f);
  Bench3D b(1280, 720);
  rep.table({"tile px", "ms/frame"});
  double best = 1e9;
  int best_t = 0;
  for (int t : {16, 32, 64, 128, 256}) {
    RasterOptions opt;
    opt.tile_size = t;
    double ms = b.render(s, opt, 22.0f, 4);
    if (ms < best) { best = ms; best_t = t; }
    rep.row({std::to_string(t), f2(ms)});
  }
  rep.note(strprintf("Fastest tile size on this machine: %d px.", best_t));
}

static void test_resolution(Report &rep, const Options &o) {
  rep.title("Rasterizer: resolution scaling (fill rate)", "256 icospheres, varying the viewport resolution.");
  auto mesh = primitives::ico_sphere(0.5f, 3);
  Scene s = make_grid_scene(256, mesh, 1.3f);
  rep.table({"resolution", "megapixels", "ms/frame", "Mpix/s"});
  std::vector<std::pair<int, int>> res = {{640, 360}, {1280, 720}, {1920, 1080}, {2560, 1440}};
  if (!o.quick) res.push_back({3840, 2160});
  for (auto [w, h] : res) {
    Bench3D b(w, h);
    double ms = b.render(s, RasterOptions(), 12.0f, 3);
    double mp = w * h / 1e6;
    rep.row({strprintf("%dx%d", w, h), f2(mp), f2(ms), f1(mp / ms * 1000.0)});
  }
}

static void test_hierarchy(Report &rep, const Options &o) {
  rep.title("Scene graph: world-matrix updates",
            "Move the root, then read every world matrix. Cached = dirty-flag propagation (GameObject::world_matrix). "
            "Uncached = walk the parent chain for every object (world_matrix_uncached).");
  rep.table({"shape", "objects", "cached ms", "uncached ms", "speed-up"});
  auto run = [&](const char *shape, int n, int fanout) {
    Scene s;
    std::vector<GameObject *> all;
    GameObject *root = s.create("root");
    all.push_back(root);
    for (int i = 1; i < n; i++) {
      GameObject *parent = fanout == 0 ? nullptr : (fanout == 1 ? all.back() : all[(i - 1) / fanout]);
      GameObject *g = s.create("n", parent);
      g->set_local_position({0.01f, 0.02f, 0.0f});
      all.push_back(g);
    }
    float acc = 0;
    double cached = time_ms([&] {
      root->set_local_position({acc += 0.001f, 0, 0});
      float sum = 0;
      for (GameObject *g : all) sum += g->world_matrix().m[12];
      if (sum == 12345.f) std::printf(" ");
    }, 3);
    double uncached = time_ms([&] {
      float sum = 0;
      for (GameObject *g : all) sum += g->world_matrix_uncached().m[12];
      if (sum == 12345.f) std::printf(" ");
    }, 1);
    rep.row({shape, std::to_string(n), f2(cached), f2(uncached), f1(uncached / std::max(cached, 1e-6)) + "x"});
  };
  for (int n : o.quick ? std::vector<int>{1000, 10000} : std::vector<int>{1000, 10000, 100000}) run("flat (all roots)", n, 0);
  for (int n : o.quick ? std::vector<int>{1000, 4000} : std::vector<int>{1000, 4000, 10000}) run("deep chain", n, 1);
  for (int n : o.quick ? std::vector<int>{1000, 10000} : std::vector<int>{1000, 10000, 100000}) run("tree (fan-out 4)", n, 4);
  rep.note("Dirty flags turn the deep-chain case from O(n^2) into O(n): every object reuses its parent's cached matrix.");
}

static void test_picking(Report &rep, const Options &o) {
  rep.title("Picking: ray casting vs id buffer",
            "Average cost of one mouse pick. Brute force tests every triangle of every object; AABB rejects objects "
            "first (FoCG 12.3); the id buffer reads one pixel written by the rasterizer (how Blendity and Blender's "
            "GPU selection work).");
  rep.table({"objects", "brute force us", "AABB first us", "id buffer us"});
  auto mesh = primitives::ico_sphere(0.5f, 2);
  for (int n : o.quick ? std::vector<int>{100, 1000} : std::vector<int>{100, 1000, 10000}) {
    Scene s = make_grid_scene(n, mesh, 1.3f);
    std::vector<GameObject *> objs;
    s.for_each([&](GameObject &g) { objs.push_back(&g); });
    const RenderMesh &rm = mesh->render_mesh();
    uint32_t seed = 7;
    auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
    const int rays = 64;
    std::vector<Ray> rs;
    float ext = std::sqrt((float)n) * 0.65f;
    for (int i = 0; i < rays; i++) rs.push_back({{(rnd() - 0.5f) * ext * 2, 10, (rnd() - 0.5f) * ext * 2}, {0, -1, 0}});
    auto cast = [&](bool aabb) {
      int hits = 0;
      for (const Ray &r : rs) {
        float best = 1e30f;
        for (GameObject *g : objs) {
          Mat4 inv = g->world_matrix().inverse();
          Ray lr{inv.point(r.origin), normalize(inv.dir(r.dir))};
          if (aabb && ray_aabb(lr, rm.bounds) < 0) continue;
          for (size_t t = 0; t < rm.tri_count(); t++) {
            float d = ray_triangle(lr, rm.positions[rm.indices[t * 3]], rm.positions[rm.indices[t * 3 + 1]], rm.positions[rm.indices[t * 3 + 2]]);
            if (d > 0 && d < best) best = d;
          }
        }
        hits += best < 1e30f;
      }
      return hits;
    };
    double brute = n <= 1000 ? time_ms([&] { cast(false); }) * 1000.0 / rays : -1;
    double aabb = time_ms([&] { cast(true); }) * 1000.0 / rays;
    Bench3D b(1280, 720);
    b.render(s, RasterOptions(), ext + 2, 1);
    volatile uint32_t sink = 0;
    double idb = time_ms([&] { for (int i = 0; i < 100000; i++) sink = sink + b.rt.id_at(i % 1280, (i * 7) % 720); }) * 1000.0 / 100000;
    rep.row({std::to_string(n), brute < 0 ? "(skipped)" : f1(brute), f1(aabb), strprintf("%.4f", idb)});
  }
  rep.note("The id buffer costs nothing extra per pick because the renderer already wrote it; ray casting scales with scene size.");
}

static void test_subdivision(Report &rep, const Options &o) {
  rep.title("Catmull-Clark subdivision: limit",
            "Repeatedly subdivide a cube until one level takes longer than 2 s or exceeds 25M faces.");
  rep.table({"level", "faces", "vertices", "ms", "mesh memory"});
  Mesh m = *primitives::cube();
  for (int level = 1; level <= (o.quick ? 6 : 12); level++) {
    if (m.face_count() * 4 > 25000000) { rep.note(strprintf("Stopped before level %d: would exceed 25M faces.", level)); break; }
    double ms = time_ms([&] { m = meshops::subdivide_catmull_clark(m); });
    rep.row({std::to_string(level), num((double)m.face_count()), num((double)m.vert_count()), f1(ms), format_bytes(m.memory_bytes())});
    if (ms > 2000) { rep.note(strprintf("Level %d exceeded 2 s - practical interactive limit reached.", level)); break; }
  }
  if (!meshops::subdiv_opensubdiv_available()) return;
  /* Blendity's Catmull-Clark vs OpenSubdiv (Blender's Subdivision Surface), all
   * levels at once from a 6-face cube and a 5k-face torus with UVs. */
  rep.table({"mesh", "levels", "faces", "Blendity ms", "OpenSubdiv ms", "OpenSubdiv speed-up"});
  for (auto [name, src] : {std::pair<const char *, MeshPtr>{"cube", primitives::cube()}, {"torus (UVs)", primitives::torus(0.5f, 0.2f, 64, 32)}}) {
    Mesh base = *src;
    base.seams.clear();
    for (int levels : o.quick ? std::vector<int>{2, 4} : std::vector<int>{2, 4, 6}) {
      double ms[2];
      size_t faces = 0;
      for (int k = 0; k < 2; k++) {
        meshops::set_subdiv_opensubdiv(k == 1);
        ms[k] = time_ms([&] { faces = meshops::subdivide(base, levels, true).face_count(); });
      }
      meshops::set_subdiv_opensubdiv(false);
      rep.row({name, std::to_string(levels), num((double)faces), f1(ms[0]), f1(ms[1]), f2(ms[0] / ms[1]) + "x"});
    }
  }
}

static void test_edge_building(Report &rep, const Options &o) {
  rep.title("Topology: building the edge table",
            "Subdivision, wireframes and smoothing all need unique edges. Compared: std::unordered_map keyed by vertex "
            "pair, the original sort-and-unique implementation, and the bucketed counting sort Blendity now uses "
            "(Mesh::edges, subdivide_impl).");
  rep.table({"faces", "hash map ms", "global sort ms", "bucket/CSR ms", "bucket vs sort"});
  for (int levels : o.quick ? std::vector<int>{4, 6} : std::vector<int>{4, 6, 8, 9}) {
    Mesh m = *primitives::cube();
    for (int i = 0; i < levels; i++) m = meshops::subdivide_simple(m);
    double hm = time_ms([&] {
      std::unordered_map<uint64_t, uint32_t> map;
      for (size_t f = 0; f < m.face_count(); f++)
        for (uint32_t k = 0; k < m.face_size(f); k++) {
          uint32_t a = m.face_verts(f)[k], b = m.face_verts(f)[(k + 1) % m.face_size(f)];
          uint64_t key = a < b ? ((uint64_t)a << 32) | b : ((uint64_t)b << 32) | a;
          map.emplace(key, (uint32_t)map.size());
        }
    });
    /* The first implementation of Mesh::edges: collect pairs, sort, unique. */
    double so = time_ms([&] {
      std::vector<std::pair<uint32_t, uint32_t>> e;
      e.reserve(m.corner_count());
      for (size_t f = 0; f < m.face_count(); f++)
        for (uint32_t k = 0; k < m.face_size(f); k++) {
          uint32_t a = m.face_verts(f)[k], b = m.face_verts(f)[(k + 1) % m.face_size(f)];
          e.push_back(a < b ? std::make_pair(a, b) : std::make_pair(b, a));
        }
      std::sort(e.begin(), e.end());
      e.erase(std::unique(e.begin(), e.end()), e.end());
    });
    double bu = time_ms([&] {
      std::vector<std::pair<uint32_t, uint32_t>> e;
      m.edges(e);
    }, 3);
    rep.row({num((double)m.face_count()), f1(hm), f1(so), f1(bu), f1(so / bu) + "x"});
  }
  rep.note("Bucketing edges by their lower vertex index (counting sort) is linear and cache-friendly; Mesh::edges now uses it.");
}

static void test_merge(Report &rep, const Options &o) {
  rep.title("Merge by Distance: spatial hash vs O(n^2)",
            "A grid where every vertex is duplicated (as after an import with split normals).");
  rep.table({"vertices", "naive ms", "spatial hash ms", "speed-up", "merged"});
  for (int g : o.quick ? std::vector<int>{40, 80} : std::vector<int>{40, 80, 160, 320, 640}) {
    Mesh base = *primitives::grid(10.0f, g, g);
    meshops::triangulate(base);
    /* Unweld: every face gets its own vertices. */
    Mesh m;
    for (size_t f = 0; f < base.face_count(); f++) {
      uint32_t v[3];
      for (int k = 0; k < 3; k++) v[k] = m.add_vert(base.positions[base.face_verts(f)[k]]);
      m.add_face(v, 3);
    }
    Mesh a = m, b = m;
    double naive = m.vert_count() <= 160000 ? time_ms([&] { meshops::merge_by_distance_naive(a, 1e-4f); }) : -1;
    size_t merged = 0;
    double hash = time_ms([&] { merged = meshops::merge_by_distance(b, 1e-4f); });
    rep.row({num((double)m.vert_count()), naive < 0 ? "(skipped: too slow)" : f1(naive), f1(hash), naive < 0 ? "-" : f1(naive / hash) + "x", num((double)merged)});
  }
}

static void test_serialization(Report &rep, const Options &o) {
  rep.title("Scene save / load (text format)", "Many small objects, then one huge mesh.");
  rep.table({"case", "file size", "save ms", "load ms", "load MB/s"});
  auto run = [&](const std::string &name, Scene &s) {
    std::string text;
    double save = time_ms([&] { text = save_scene_text(s); });
    Scene loaded;
    std::string err;
    double load = time_ms([&] { load_scene_text(text, loaded, err); });
    rep.row({name, format_bytes(text.size()), f1(save), f1(load), f1(text.size() / 1e6 / (load / 1000.0))});
    if (loaded.object_count() != s.object_count()) rep.note("ERROR: object count mismatch after reload: " + err);
  };
  for (int n : o.quick ? std::vector<int>{1000} : std::vector<int>{1000, 10000, 50000}) {
    Scene s = make_grid_scene(n, primitives::cube());
    run(strprintf("%d objects (shared cube)", n), s);
  }
  Scene big;
  GameObject *g = big.create("big");
  Mesh m = *primitives::cube();
  for (int i = 0; i < (o.quick ? 6 : 8); i++) m = meshops::subdivide_simple(m);
  g->add<MeshFilter>()->mesh = std::make_shared<Mesh>(m);
  g->add<MeshRenderer>();
  run(strprintf("1 mesh, %s verts", num((double)m.vert_count()).c_str()), big);
  /* Micro-benchmark behind the save-path optimisation. */
  std::vector<float> vals(1000000);
  for (size_t i = 0; i < vals.size(); i++) vals[i] = std::sin((float)i) * 123.456f;
  std::string sink;
  sink.reserve(vals.size() * 16);
  double pf = time_ms([&] {
    sink.clear();
    char b[32];
    for (float v : vals) sink.append(b, (size_t)std::snprintf(b, sizeof(b), "%.9g", v));
  });
  double tc = time_ms([&] {
    sink.clear();
    for (float v : vals) append_float(sink, v);
  });
  rep.note(strprintf("Formatting 1M floats: printf %%.9g %.1f ms vs to_chars %.1f ms (%.1fx). The writer now uses to_chars.", pf, tc, pf / tc));
  /* Blender's benchmark row (task 0178): a GLB export of the 256-icosphere scene (bpy.ops.export_scene.gltf in
   * tools/bench_blender.py). */
  {
    Scene s = make_grid_scene(256, primitives::ico_sphere(0.5f, 3), 1.3f);
    std::vector<ExportItem> items;
    std::vector<MaterialPtr> none;
    s.for_each([&](GameObject &g) {
      ExportItem it;
      it.name = g.name;
      it.mesh = g.get<MeshFilter>()->mesh.get();
      it.world = g.world_matrix();
      items.push_back(it);
    });
    std::error_code tmp_ec;
    const std::filesystem::path tmp = std::filesystem::temp_directory_path(tmp_ec);
    if (tmp_ec) {
      rep.note("GLB export skipped: no temp folder (" + tmp_ec.message() + ")");
      return;
    }
    const std::string path = (tmp / "blendity_stress_export.glb").string();
    const ExportOptions eo = export_defaults((int)ExportFormat::GLB);
    std::string err;
    bool ok = export_file(path, items, eo, &err);  // (warm, as Blender's first call is outside its timer)
    const double ms = time_ms([&] { ok = ok && export_file(path, items, eo, &err); }, 3);
    std::error_code size_ec;
    const uintmax_t bytes = ok ? std::filesystem::file_size(path, size_ec) : 0;
    rep.table({"GLB export (task 0178)", "objects", "triangles", "file size", "ms"});
    rep.row({"256 icospheres", std::to_string(items.size()), num(256.0 * (double)primitives::ico_sphere(0.5f, 3)->face_count()), format_bytes(size_ec ? 0 : (size_t)bytes), ok ? f1(ms) : "failed"});
    if (!ok) rep.note("export error: " + err);
    std::remove(path.c_str());
  }
}

static void test_undo(Report &rep, const Options &o) {
  rep.title("Undo snapshots: copy-on-write vs deep copy",
            "Cost of one undo step for scenes holding heavy meshes. CoW = Scene::clone() sharing meshes "
            "(Blender's implicit sharing); deep = also duplicating every mesh.");
  rep.table({"objects", "total verts", "CoW clone ms", "deep copy ms", "deep copy memory"});
  Mesh heavy = *primitives::cube();
  for (int i = 0; i < (o.quick ? 5 : 7); i++) heavy = meshops::subdivide_simple(heavy);
  for (int n : o.quick ? std::vector<int>{10, 100} : std::vector<int>{10, 100, 500}) {
    Scene s;
    for (int i = 0; i < n; i++) {
      GameObject *g = s.create("heavy");
      g->add<MeshFilter>()->mesh = std::make_shared<Mesh>(heavy);
      g->add<MeshRenderer>();
    }
    std::unique_ptr<Scene> c;
    double cow = time_ms([&] { c = s.clone(); });
    size_t bytes = 0;
    double deep = time_ms([&] {
      c = s.clone();
      c->for_each([&](GameObject &g) {
        auto *mf = g.get<MeshFilter>();
        mf->mesh = std::make_shared<Mesh>(*mf->mesh);
        bytes += mf->mesh->memory_bytes();
      });
    });
    rep.row({std::to_string(n), num((double)n * heavy.vert_count()), f2(cow), f1(deep), format_bytes(bytes)});
  }
  rep.note("Copy-on-write makes undo cost proportional to what changed, not to scene size.");
}

static void test_jobs(Report &rep, const Options &o) {
  rep.title("Job system: parallel scaling", "Transform 8M vertices by a matrix with 1..N threads.");
  rep.table({"threads", "ms", "speed-up", "efficiency"});
  size_t n = o.quick ? 2000000 : 8000000;
  std::vector<Vec3> in(n, Vec3(1, 2, 3)), out(n);
  Mat4 m = Mat4::trs({1, 2, 3}, Quat::euler({10, 20, 30}), {1, 2, 1});
  JobSystem &js = JobSystem::global();
  double base = 0;
  int maxt = js.thread_count();
  /* 1, 2, 3, 4, 8, 16... and always maxt last. (Stepping back to maxt / 2 inside the loop never
   * ended for 3 or 5 threads - CI's runners - and the job hung until GitHub's 6-hour limit.) */
  std::vector<int> counts;
  for (int t = 1; t < maxt; t = t < 4 ? t + 1 : t * 2) counts.push_back(t);
  counts.push_back(std::max(1, maxt));
  for (int t : counts) {
    js.set_max_threads(t);
    double ms = time_ms([&] {
      js.parallel_for((int64_t)n, 65536, [&](int64_t b, int64_t e) {
        for (int64_t i = b; i < e; i++) out[i] = m.point(in[i]);
      });
    }, 5);
    if (t == 1) base = ms;
    rep.row({std::to_string(t), f2(ms), f1(base / ms) + "x", strprintf("%.0f%%", base / ms / t * 100)});
  }
  js.set_max_threads(1 << 30);
  rep.note("Memory bandwidth, not core count, limits this kind of streaming kernel (GEA Vol. I 3.5 Memory Architectures).");
  if (!JobSystem::tbb_available()) return;
  /* Built-in pool vs oneTBB (what Blender uses), all threads. */
  rep.table({"workload", "built-in pool ms", "oneTBB ms", "TBB speed-up"});
  auto compare = [&](const char *name, const std::function<void()> &work, int reps) {
    double ms[2];
    for (int k = 0; k < 2; k++) {
      js.set_backend(k == 0 ? JobSystem::Backend::Builtin : JobSystem::Backend::TBB);
      work();  // warm-up (thread start, caches)
      ms[k] = time_ms(work, reps);
    }
    rep.row({name, f2(ms[0]), f2(ms[1]), f2(ms[0] / ms[1]) + "x"});
  };
  compare("stream 8M vertices", [&] {
    js.parallel_for((int64_t)n, 65536, [&](int64_t b, int64_t e) {
      for (int64_t i = b; i < e; i++) out[i] = m.point(in[i]);
    });
  }, 5);
  std::vector<double> acc(4096);
  compare("imbalanced compute (cost grows 64x)", [&] {
    js.parallel_for(4096, 16, [&](int64_t b, int64_t e) {
      for (int64_t i = b; i < e; i++) {
        double s = 0;
        int iters = 200 + (int)(i * 12600 / 4096);  // last items cost 64x the first
        for (int k = 0; k < iters; k++) s += std::sin(k * 0.001 + i);
        acc[i] = s;
      }
    });
  }, 3);
  compare("10,000 small parallel_for calls", [&] {
    for (int c = 0; c < 10000; c++)
      js.parallel_for(4096, 256, [&](int64_t b, int64_t e) {
        for (int64_t i = b; i < e; i++) out[i] = m.point(in[i]);
      });
  }, 1);
  compare("nested: 32 x parallel_for(250k)", [&] {
    js.parallel_for(32, 1, [&](int64_t b, int64_t e) {
      for (int64_t o = b; o < e; o++)
        js.parallel_for(250000, 4096, [&](int64_t b2, int64_t e2) {
          for (int64_t i = b2; i < e2; i++) out[(o * 250000 + i) % n] = m.point(in[i]);
        });
    });
  }, 3);
  js.set_backend(JobSystem::Backend::TBB);
  rep.note("TBB's clear win is dispatch cost: many small loops (typical of editor operators) start much faster. "
           "Streaming and imbalanced work are a wash: memory bandwidth limits the first, and the built-in pool already hands out "
           "small chunks dynamically. Nested loops gain a little because TBB runs the inner loops in parallel too.");
}

/* ------------------------------------------------------- camera filters */

/* Sets every field it visits to an odd value: NaN, infinities, huge, negative, zero (filter fuzzing). */
struct FuzzReflector : Reflector {
  std::function<float()> rnd;
  float odd() {
    static const float v[] = {0.0f, -1.0f, 1.0f, 0.5f, 1e-9f, 3.0f, 1e9f, -1e9f, std::numeric_limits<float>::quiet_NaN(),
                              std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
    return v[(int)(rnd() * 11) % 11];
  }
  void field(const char *, float &x, float, float, float) override { if (rnd() < 0.6f) x = odd(); }
  void field(const char *, int &x, int, int) override { if (rnd() < 0.6f) x = (int)(rnd() * 600) - 100; }
  void field(const char *, bool &x) override { if (rnd() < 0.5f) x = !x; }
  void field(const char *, Vec3 &x) override { if (rnd() < 0.6f) x = Vec3(odd(), odd(), odd()); }
  void color(const char *n, Vec3 &x) override { field(n, x); }
  void enumeration(const char *, int &x, const char *const *, int count) override { if (rnd() < 0.5f) x = (int)(rnd() * (count + 2)) - 1; }
  void text(const char *, std::string &) override {}
  void mesh(const char *, MeshPtr &) override {}
};

/* ADR 0007: what the PS1 filter costs, and odd settings (NaN, 1 x 1, huge) never crash. */
static void test_camera_filters(Report &rep, const Options &o) {
  rep.title("Camera filters: the PS1 look's cost, and odd settings",
            "256 textured icospheres (UV Grid, trilinear) at 1920x1080. Plain: no filter. PS1 raster stage at full size: "
            "vertex snap, affine UVs, nearest 256 px textures without mipmaps. PS1 complete: the same at 320x240, "
            "15-bit colour with the PS1 dither, scaled up nearest-neighbour.");
  auto mesh = primitives::ico_sphere(0.5f, 3);
  Scene s = make_grid_scene(256, mesh, 1.3f);
  MaterialPtr mat = make_material("grid", {1, 1, 1});
  mat->base_map.path = "generated:UV Grid";
  mat->touch();
  std::vector<MaterialPtr> mats = {mat};
  std::vector<DrawItem> items;
  s.for_each([&](GameObject &g) {
    DrawItem it;
    it.mesh = &g.get<MeshFilter>()->mesh->render_mesh_tangents();
    it.model = g.world_matrix();
    it.id = (uint32_t)g.id;
    it.materials = &mats;
    items.push_back(it);
  });
  const int W = 1920, H = 1080;
  Vec3 eye{0, 12 * 0.9f, -12 * 1.1f};
  Mat4 v = Mat4::look_at(eye, {0, 0, 0}, {0, 1, 0});
  Mat4 p = Mat4::perspective(60 * kDeg2Rad, W / (float)H, 0.1f, 1000.0f);
  LightingEnv env;
  RenderLight sun;
  sun.direction = normalize(Vec3(-0.4f, -1.0f, 0.5f));
  env.lights.push_back(sun);
  env.camera_pos = eye;
  FilterStack ps1;
  ps1.vertex_snap = 1.0f;
  ps1.affine_uv = true;
  ps1.tex.filter = (int)TexFilter::Closest;
  ps1.tex.max_size = 256;
  ps1.tex.mipmaps = false;
  ps1.width = 320;
  ps1.height = 240;
  RetroImageParams ip;
  ip.color_depth = RetroImageParams::Bits15;
  ip.dither = RetroImageParams::Ps1;
  ps1.passes.push_back([ip](RenderTarget &rt, const FilterFrame *f) { apply_retro_image(rt, ip, f); });
  Image full, small;
  full.resize(W, H);
  RenderTarget frt, srt;
  frt.attach(full, {0, 0, W, H});
  Renderer3D r3d;
  auto draw = [&](RenderTarget &rt, const FilterStack *fs, const Mat4 &proj) {
    RasterOptions opt;
    opt.shade = ShadeMode::Deferred;
    if (fs) fs->apply_raster(opt);
    r3d.begin(&rt, v, proj, env, opt);
    r3d.clear(0xFF303030);
    for (auto &it : items) r3d.add(it);
    r3d.flush();
  };
  const int reps = o.quick ? 3 : 8;
  const double plain = time_ms([&] { draw(frt, nullptr, p); }, reps);
  const double raster_only = time_ms([&] { draw(frt, &ps1, p); }, reps);
  int iw, ih;
  Recti dst;
  filter_layout(ps1, W, H, iw, ih, dst);
  small.resize(iw, ih);
  srt.attach(small, {0, 0, iw, ih});
  FilterFrame frame;
  frame.inv_view_proj = (p * v).inverse();
  frame.eye = eye;
  double pass_ms = 0, up_ms = 0;
  const double complete = time_ms([&] {
    draw(srt, &ps1, p);
    ScopedTimer tp;
    for (auto &pass : ps1.passes) pass(srt, &frame);
    pass_ms = tp.ms();
    ScopedTimer tu;
    upscale_nearest(small.pixels.data(), iw, ih, iw, full.pixels.data(), W, dst);
    up_ms = tu.ms();
  }, reps);
  rep.table({"render", "ms", "vs plain"});
  rep.row({"plain (no filter)", f2(plain), "1.0x"});
  rep.row({"PS1 raster stage, full size", f2(raster_only), f2(plain / std::max(1e-6, raster_only)) + "x"});
  rep.row({strprintf("PS1 complete (%dx%d, colour pass %.2f ms, upscale %.2f ms)", iw, ih, pass_ms, up_ms), f2(complete),
           f2(plain / std::max(1e-6, complete)) + "x"});
  /* Each Retro Console preset through a Camera Filters stack (task 0005), complete. */
  static const char *kConsoles[] = {"PS1", "N64", "Saturn", "DOS"};
  for (int c = 0; c < 4; c++) {
    CameraFilters cf;
    auto *e = static_cast<RetroConsoleFilter *>(cf.add(RetroConsoleFilter::kName));
    e->console = c;
    e->apply_preset(c);
    FilterStack st;
    cf.contribute(st);
    int pw, ph;
    Recti pd;
    filter_layout(st, W, H, pw, ph, pd);
    Image pi;
    pi.resize(pw, ph);
    RenderTarget prt;
    prt.attach(pi, {0, 0, pw, ph});
    const double ms = time_ms([&] {
      draw(prt, &st, p);
      for (auto &pass : st.passes) pass(prt, &frame);
      upscale_nearest(pi.pixels.data(), pw, ph, pw, full.pixels.data(), W, pd);
    }, reps);
    rep.row({strprintf("%s preset (%dx%d)", kConsoles[c], pw, ph), f2(ms), f2(plain / std::max(1e-6, ms)) + "x"});
  }
  /* Every channel of a 15-bit frame is a multiple of 8. */
  size_t off = 0;
  for (uint32_t c : small.pixels) off += ((c >> 16) & 7) || ((c >> 8) & 7) || (c & 7);
  rep.note(strprintf("15-bit check: %zu of %zu pixels with a channel off the 5-bit grid (must be 0)", off, small.pixels.size()));

  /* Odd settings: a small scene with every kind of extreme. Nothing may crash; images keep their size. */
  int problems = 0, runs = 0;
  uint32_t seed = 4321;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
  const float odd[] = {0.0f, -1.0f, 1e-9f, 0.5f, 1.0f, 3.0f, 1e9f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()};
  const int sizes[] = {-5, 0, 1, 2, 7, 240, 4096, 100000};
  std::vector<DrawItem> few(items.begin(), items.begin() + 16);
  for (int k = 0; k < (o.quick ? 60 : 300); k++) {
    FilterStack fs;
    fs.vertex_snap = odd[(int)(rnd() * 9) % 9];
    fs.affine_uv = rnd() < 0.5f;
    fs.tex.filter = (int)(rnd() * 5) - 1;
    fs.tex.max_size = sizes[(int)(rnd() * 8) % 8];
    fs.tex.mipmaps = rnd() < 0.5f;
    fs.width = sizes[(int)(rnd() * 8) % 8];
    fs.height = sizes[(int)(rnd() * 8) % 8];
    fs.fit = rnd() < 0.5f ? FilterStack::Fill : FilterStack::Letterbox;
    RetroImageParams q;
    q.color_depth = (int)(rnd() * 3) - (rnd() < 0.1f ? 5 : 0);
    q.dither = (int)(rnd() * 4) - 1;
    q.fog = rnd() < 0.5f;
    q.fog_start = odd[(int)(rnd() * 9) % 9];
    q.fog_end = odd[(int)(rnd() * 9) % 9];
    q.fog_color = Vec3(odd[(int)(rnd() * 9) % 9], 0.5f, 2.0f);
    const int vw = 1 + (int)(rnd() * 200), vh = 1 + (int)(rnd() * 120);
    filter_layout(fs, vw, vh, iw, ih, dst);
    /* (A view smaller than the stack's frame renders at the frame's size and is shrunk into it since task 0026, up
     * to 1920 x 1080: an internal image larger than the view is right; larger than that cap isn't.) */
    if (iw < 1 || ih < 1 || dst.w < 1 || dst.h < 1 || dst.x < 0 || dst.y < 0 || dst.right() > vw || dst.bottom() > vh || iw > std::max(vw, 1920) ||
        ih > std::max(vh, 1080)) {
      problems++;
      continue;
    }
    Image a;
    a.resize(iw, ih);
    RenderTarget art;
    art.attach(a, {0, 0, iw, ih});
    RasterOptions opt;
    opt.shade = ShadeMode::Deferred;
    fs.apply_raster(opt);
    r3d.begin(&art, v, Mat4::perspective(60 * kDeg2Rad, iw / (float)ih, 0.1f, 1000.0f), env, opt);
    r3d.clear(0xFF303030);
    for (auto &it : few) r3d.add(it);
    r3d.flush();
    apply_retro_image(art, q, rnd() < 0.5f ? &frame : nullptr);
    Image out;
    out.resize(vw, vh);
    upscale_nearest(a.pixels.data(), iw, ih, iw, out.pixels.data(), vw, dst);
    if (q.color_depth == RetroImageParams::Bits15)
      for (uint32_t c : a.pixels)
        if (((c >> 16) & 7) || ((c >> 8) & 7) || (c & 7)) { problems++; break; }
    runs++;
  }
  rep.note(strprintf("Odd settings (NaN / infinite snap and fog, 1x1 to 100000 px, unknown modes): %d runs, %d problems", runs, problems));

  /* Each Color / Lens / Stylize effect (task 0006) at its defaults on the 1080p frame. */
  rep.table({"effect (1920x1080, defaults)", "ms"});
  {
    full.resize(W, H);
    frt.attach(full, {0, 0, W, H});
    draw(frt, nullptr, p);
    const std::vector<uint32_t> pristine = full.pixels;
    for (const FilterEffectInfo &fi : filter_effect_infos()) {
      if (fi.category == "Retro Console") continue;
      auto e = fi.create();
      FilterStack st;
      e->contribute(st);
      const double ms = time_ms([&] {
        full.pixels = pristine;
        for (auto &pass : st.passes) pass(frt, &frame);
      }, reps);
      rep.row({fi.category + " > " + fi.name, f2(ms)});
    }
    /* Bloom reads linear light: the render's HDR plane costs this much on its own, and bloom on it. */
    const double no_hdr = time_ms([&] { draw(frt, nullptr, p); }, reps);
    frt.want_hdr = true;
    const double with_hdr = time_ms([&] { draw(frt, nullptr, p); }, reps);
    BloomParams bp;
    const std::vector<uint32_t> lit = full.pixels;
    const double bloom_ms = time_ms([&] {
      full.pixels = lit;
      apply_bloom(frt, bp);
    }, reps);
    frt.want_hdr = false;
    rep.row({strprintf("render without / with the HDR plane: %.2f / %.2f ms", no_hdr, with_hdr), f2(with_hdr - no_hdr)});
    rep.row({"Bloom & glow > Bloom (on the HDR plane)", f2(bloom_ms)});
  }

  /* Random stacks (task 0005): 0-4 Retro Console effects, random presets and odd fields, some off,
   * through the stack's own contribute, layout, render, passes and upscale; each stack's copy must
   * hash the same. A 256-colour frame must use only palette colours. */
  int sproblems = 0, sruns = 0;
  const uint32_t *pal = retro_palette();
  std::vector<uint32_t> palset(pal, pal + 256);
  std::sort(palset.begin(), palset.end());
  for (int k = 0; k < (o.quick ? 40 : 200); k++) {
    CameraFilters cf;
    const int n = (int)(rnd() * 5);
    for (int i = 0; i < n; i++) {
      auto *e = static_cast<RetroConsoleFilter *>(cf.add(RetroConsoleFilter::kName));
      e->console = (int)(rnd() * 4);
      e->apply_preset(e->console);
      e->enabled = rnd() < 0.8f;
      if (rnd() < 0.3f) e->width = sizes[(int)(rnd() * 8) % 8];
      if (rnd() < 0.3f) e->height = sizes[(int)(rnd() * 8) % 8];
      if (rnd() < 0.3f) e->snap_grid = odd[(int)(rnd() * 9) % 9];
      if (rnd() < 0.3f) e->texture_filter = (int)(rnd() * 7) - 1;
      if (rnd() < 0.3f) e->color_depth = (int)(rnd() * 4) - (rnd() < 0.2f ? 3 : 0);
      if (rnd() < 0.3f) e->dither = (int)(rnd() * 4) - 1;
      if (rnd() < 0.3f) e->fog_start = odd[(int)(rnd() * 9) % 9], e->fog_end = odd[(int)(rnd() * 9) % 9];
    }
    /* A copy (undo snapshots) must equal the original field by field: compare their hashes. */
    CameraFilters copy(cf);
    if (copy.effects.size() != cf.effects.size() || hash_component(copy) != hash_component(cf)) sproblems++;
    FilterStack st;
    cf.contribute(st);
    const int vw = 1 + (int)(rnd() * 240), vh = 1 + (int)(rnd() * 160);
    int sw2, sh2;
    Recti sd;
    filter_layout(st, vw, vh, sw2, sh2, sd);
    if (sw2 < 1 || sh2 < 1 || sd.right() > vw || sd.bottom() > vh) {
      sproblems++;
      continue;
    }
    Image a;
    a.resize(sw2, sh2);
    RenderTarget art;
    art.attach(a, {0, 0, sw2, sh2});
    RasterOptions opt;
    opt.shade = ShadeMode::Deferred;
    st.apply_raster(opt);
    r3d.begin(&art, v, Mat4::perspective(60 * kDeg2Rad, sw2 / (float)sh2, 0.1f, 1000.0f), env, opt);
    r3d.clear(0xFF303030);
    for (auto &it : few) r3d.add(it);
    r3d.flush();
    for (auto &pass : st.passes) pass(art, &frame);
    /* The last enabled 256-colour effect decides: every pixel a palette colour. */
    const RetroConsoleFilter *last = nullptr;
    for (auto &e : cf.effects)
      if (e->enabled) last = static_cast<const RetroConsoleFilter *>(e.get());
    if (last && last->color_depth == RetroImageParams::Palette256)
      for (uint32_t c : a.pixels)
        if (!std::binary_search(palset.begin(), palset.end(), c | 0xFF000000u)) { sproblems++; break; }
    Image out;
    out.resize(vw, vh);
    upscale_nearest(a.pixels.data(), sw2, sh2, sw2, out.pixels.data(), vw, sd);
    sruns++;
  }
  rep.note(strprintf("Random Camera Filters stacks (0-4 effects, random presets and odd fields): %d runs, %d problems", sruns, sproblems));

  /* Random stacks over every effect type (task 0006): 0-6 effects of any kind, every field fuzzed. */
  int aproblems = 0, aruns = 0;
  FuzzReflector fz;
  fz.rnd = rnd;
  const auto &infos = filter_effect_infos();
  for (int k = 0; k < (o.quick ? 60 : 300); k++) {
    CameraFilters cf;
    const int n = (int)(rnd() * 7);
    for (int i = 0; i < n; i++) {
      FilterEffect *e = cf.add(infos[(size_t)(rnd() * infos.size()) % infos.size()].name);
      if (!e) { aproblems++; continue; }
      e->enabled = rnd() < 0.85f;
      e->reflect(fz);
    }
    CameraFilters copy(cf);
    if (hash_component(copy) != hash_component(cf)) aproblems++;
    FilterStack st;
    cf.contribute(st);
    const int vw = 1 + (int)(rnd() * 200), vh = 1 + (int)(rnd() * 140);
    int aw, ah;
    Recti ad;
    filter_layout(st, vw, vh, aw, ah, ad);
    Image a;
    a.resize(aw, ah);
    RenderTarget art;
    art.attach(a, {0, 0, aw, ah});
    RasterOptions opt;
    opt.shade = ShadeMode::Deferred;
    st.apply_raster(opt);
    r3d.begin(&art, v, Mat4::perspective(60 * kDeg2Rad, aw / (float)ah, 0.1f, 1000.0f), env, opt);
    r3d.clear(0xFF303030);
    for (auto &it : few) r3d.add(it);
    r3d.flush();
    FilterFrame ff = frame;
    ff.animate = rnd() < 0.5f;
    ff.time = fz.odd();
    for (auto &pass : st.passes) pass(art, rnd() < 0.2f ? nullptr : &ff);
    if (a.width != aw || a.height != ah) aproblems++;
    aruns++;
  }
  rep.note(strprintf("Random stacks of every effect type (0-6 effects, every field fuzzed with NaN / infinite / huge values): %d runs, %d problems "
                     "(a problem: a crash, a changed image size, or a copy that hashes differently; the unit tests check the pictures)",
                     aruns, aproblems));
  /* Task 0039: each anime / manga pass at 1080p on 8 threads (budget: Edge Outline's cost), on a picture with a depth plane (a
   * tilted floor and a box, two ids) so Line Art does its whole work. */
  {
    const int W = 1920, H = 1080;
    Image img;
    img.resize(W, H);
    RenderTarget rt;
    rt.attach(img, {0, 0, W, H});
    const Mat4 vp = Mat4::perspective(60 * kDeg2Rad, W / (float)H, 0.1f, 100.0f) * Mat4::look_at({0, 3, -6}, {0, 0, 0}, {0, 1, 0});
    FilterFrame frame;
    frame.inv_view_proj = vp.inverse();
    frame.eye = {0, 3, -6};
    frame.forward = normalize(Vec3(0, -3, 6));
    frame.pixel_scale = 1.0f;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        const size_t i = (size_t)y * W + x;
        const int v = (x * 255) / W;
        img.pixels[i] = 0xFF000000u | (uint32_t)v << 16 | (uint32_t)((y * 255) / H) << 8 | 128u;
        rt.depth[i] = y > H / 3 ? 0.97f + 0.02f * (float)(H - y) / H : 1.0f;  // a floor (the sky above)
        rt.ids[i] = (x > W / 3 && x < 2 * W / 3 && y > H / 2) ? 2u : 1u;
      }
    const std::vector<uint32_t> base = img.pixels;
    JobSystem &js = JobSystem::global();
    js.set_max_threads(8);
    struct Item {
      const char *name;
      std::function<void()> run;
    };
    HalftoneParams hp;
    HatchingParams tp;
    LineArtParams lp;
    PaperParams pp;
    ColorRampParams cp;
    for (int k = 0; k < 3; k++) cp.color[k] = Vec3(k / 2.0f), cp.position[k] = k / 2.0f;
    const Item items[] = {{"Halftone", [&] { apply_halftone(rt, hp, &frame); }},
                          {"Hatching", [&] { apply_hatching(rt, tp, &frame); }},
                          {"Line Art", [&] { apply_line_art(rt, lp, &frame); }},
                          {"Paper", [&] { apply_paper(rt, pp, &frame); }},
                          {"Color Ramp", [&] { apply_color_ramp(rt, cp); }},
                          {"Edge Outline (an existing pass, for reference)", [&] { apply_edge_outline(rt, OutlineParams{}, &frame); }},
                          {"Posterize (an existing pass, for reference)", [&] { apply_posterize(rt, 6); }}};
    rep.table({"anime / manga pass (1920x1080, 8 threads)", "ms", "vs Edge Outline", "problems"});
    std::vector<double> ms;
    for (const Item &it : items) {
      double best = 1e30;
      for (int k = 0; k < 5; k++) {
        img.pixels = base;
        best = std::min(best, time_ms(it.run));
      }
      ms.push_back(best);
    }
    /* The budget (spec, as built): no more than Edge Outline, a neighbour-reading pass already in the stack (Line
     * Art, which also rebuilds positions and normals from the depth, 2.5 times it). A flat 4 ms was below what a
     * one-line pass such as Posterize costs at 1080p on 8 threads. */
    const double edge = ms[5];
    int problems = 0;
    for (size_t k = 0; k < ms.size(); k++) {
      const bool reference = std::strstr(items[k].name, "reference") != nullptr;
      const double limit = (std::strcmp(items[k].name, "Line Art") == 0 ? 2.5 : 1.0) * edge * 1.1;  // 10 % for timing noise
      const int pr = !reference && ms[k] > limit ? 1 : 0;
      problems += pr;
      rep.row({items[k].name, f2(ms[k]), f2(ms[k] / std::max(1e-6, edge)), reference ? "-" : std::to_string(pr)});
    }
    js.set_max_threads(1 << 30);
    std::printf("  -> Anime / manga passes at 1080p on 8 threads: %d over budget (Edge Outline %.2f ms)\n", problems, edge);
  }
}

static void test_editor(Report &rep, const Options &o) {
  rep.title("Editor UI: Hierarchy virtualisation & frame cost",
            "Full editor frames (headless, 1600x900) with N empty GameObjects expanded in the Hierarchy.");
  rep.table({"objects", "frame ms", "objects/ms"});
  for (int n : o.quick ? std::vector<int>{1000, 10000} : std::vector<int>{1000, 10000, 100000}) {
    Editor ed;
    Log::echo_stdout = false;
    ed.init_headless(1600, 900);
    ed.command("stress " + std::to_string(n) + " Empty");
    ed.command("select Empty");  // expands the parent so all rows are listed
    ed.step_frame_headless();
    double ms = time_ms([&] { ed.step_frame_headless(); }, 5);
    Log::echo_stdout = true;
    rep.row({std::to_string(n), f2(ms), f1(n / ms)});
  }
  rep.note("Only visible rows are drawn, so frame cost grows with the tree walk, not with drawing.");
  /* With meshes the views have something to draw: a frame that changes the scene renders it, an idle
   * one only checks (hashes) the scene and reuses the pictures. */
  rep.table({"mesh objects", "idle frame ms", "scene hash ms (memo)", "scene hash ms (from scratch)", "frame after a move ms"});
  for (int n : o.quick ? std::vector<int>{1000} : std::vector<int>{1000, 10000}) {
    Editor ed;
    Log::echo_stdout = false;
    ed.init_headless(1600, 900);
    if (!o.quality.empty()) ed.command("quality " + o.quality);
    ed.command("stress " + std::to_string(n) + " Cube");
    ed.step_frame_headless();
    ed.step_frame_headless();
    const double idle = time_ms([&] { ed.step_frame_headless(); }, 5);
    const double hash_memo = time_ms([&] { ed.render_hash_for_test(); }, 20);  // the view cache's key (ADR 0015's memo warm)
    const double hash_scratch = time_ms([&] { ed.render_hash_uncached_for_test(); }, 5);
    GameObject *g = ed.scene().find_by_name("Cube");
    int k = 0;
    const double moved = time_ms([&] {
      if (g) g->set_local_position({0.0f, 0.5f + 0.01f * ++k, 0.0f});
      ed.step_frame_headless();
    }, 5);
    Log::echo_stdout = true;
    rep.row({std::to_string(n), f2(idle), f2(hash_memo), f2(hash_scratch), f2(moved)});
  }
}

/* What a frame costs in an ordinary working scene: meshes, a sun with shadows, the Scene and Game views
 * side by side and a selected camera (so the Camera Preview shows), for the kinds of frame an editor
 * draws: nothing happening, the mouse moving over a panel, orbiting, moving an object, editing a
 * material, dragging a vertex of a big mesh in Edit Mode, and playing. */
static void test_editor_render(Report &rep, const Options &o) {
  rep.title("Editor frames in a working scene",
            "Headless 1600x1000, layout \"2 by 3\" (Scene + Game views), Shaded, 200 icospheres + a floor + a sun with shadows, the "
            "Main Camera selected (Camera Preview on). Milliseconds per frame, mean of N frames.");
  rep.table({"frame", "ms / frame", "shadow renders / frame", "view renders / frame", "Scene view 3D ms", "of it overlays ms", "Game view ms",
             "shadow map ms", "Camera Preview ms", "UI and the rest ms"});
  Editor ed;
  Log::echo_stdout = false;
  ed.init_headless(1600, 1000);
  if (!o.quality.empty()) ed.command("quality " + o.quality);
  ed.command("layout 2 by 3");
  ed.command("stress 200 Icosphere");
  ed.command("create Plane");
  if (GameObject *floor = ed.selected_object()) floor->set_local_scale({4, 1, 4});
  GameObject *big = ed.scene().create("Big Sphere");
  big->set_local_position({0, 2, -8});
  big->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 256, 196);  // about 50k faces
  big->add<MeshRenderer>();
  ed.command("select Main Camera");
  for (int i = 0; i < 4; i++) ed.step_frame_headless();
  const int n = o.quick ? 5 : 10;
  auto row = [&](const char *name, const std::function<void(int)> &step) {
    step(0);  // warm-up
    const FrameProfile before = ed.frame_profile_totals();
    int k = 1;
    const double ms = time_ms([&] { step(k++); }, n);
    const FrameProfile after = ed.frame_profile_totals();
    rep.row({name, f2(ms), f2((after.shadow_renders - before.shadow_renders) / (double)n),
             f2((after.view_renders - before.view_renders) / (double)n), f2((after.ms_scene3d - before.ms_scene3d) / n),
             f2((after.ms_overlays - before.ms_overlays) / n), f2((after.ms_game - before.ms_game) / n), f2((after.ms_shadow - before.ms_shadow) / n),
             f2((after.ms_preview - before.ms_preview) / n), f2((after.ms_ui - before.ms_ui) / n)});
  };
  using ET = platform::EventType;
  const Recti hier = ed.window_rect_for_test(WindowKind::Hierarchy);
  row("idle (nothing changed)", [&](int) { ed.step_frame_headless(); });
  row("mouse moving over the Hierarchy", [&](int k) {
    platform::Event e;
    e.type = ET::MouseMove;
    e.x = hier.x + 20 + (k % 7) * 9;
    e.y = hier.y + hier.h / 2 + (k % 5) * 3;
    ed.step_frame_headless({e});
  });
  row("orbiting the Scene view", [&](int k) { ed.command(strprintf("camera %d 20 14", 30 + k * 3)); ed.step_frame_headless(); });
  GameObject *mover = ed.scene().find_by_name("Icosphere");
  const FrameProfile mp0 = ed.frame_profile_totals();
  row("moving an object", [&](int k) {
    if (mover) mover->set_local_position({0.1f * k, 1.0f, 0.0f});
    ed.step_frame_headless();
  });
  {
    /* Task 0085: what the views' own setup costs around the rasterizer (n + 1 frames: the warm-up's too). */
    const FrameProfile p = ed.frame_profile_totals();
    const double f = n + 1;
    rep.note(strprintf("Moving an object, per frame: gathering the views' draw items %.2f ms, scene hashes %.2f ms (%.1f of them)",
                       (p.ms_collect - mp0.ms_collect) / f, (p.ms_hash - mp0.ms_hash) / f, (p.scene_hashes - mp0.scene_hashes) / f));
  }
  {
    /* Task 0091: the same moves with the 8-wide shader off and on again, back to back (the picture is the same). */
    auto moves = [&](int base) {
      return time_ms([&] {
        static int k = 0;
        if (mover) mover->set_local_position({0.1f * (base + (k++ % 9)), 1.0f, 0.0f});
        ed.step_frame_headless();
      }, n);
    };
    ed.command("raster simd off");
    const double off = moves(40);
    const RasterStats s_off = ed.scene_stats_for_test();
    ed.command("raster simd on");
    const double on = moves(60);
    const RasterStats s_on = ed.scene_stats_for_test();
    rep.note(strprintf("Moving an object with the 8-wide shader off / on: %.2f / %.2f ms a frame; the Scene view's shading %.2f / %.2f ms "
                       "(%zu pixels lit 8 at a time)",
                       off, on, s_off.ms_shade, s_on.ms_shade, s_on.pixels_simd));
  }
  {
    /* Task 0092: the same moves with the Game view and Camera Preview copying their full-size depth and ids again (as
     * before) and not, twice in turn so neither goes first only. They matter only below full resolution. */
    auto moves = [&](int base) {
      return time_ms([&] {
        static int k = 0;
        if (mover) mover->set_local_position({0.1f * (base + (k++ % 9)), 1.0f, 0.0f});
        ed.step_frame_headless();
      }, n);
    };
    double old_ms = 0, new_ms = 0;
    for (int r = 0; r < 2; r++) {
      ed.planes_always_for_test(true);
      old_ms += moves(80) / 2;
      ed.planes_always_for_test(false);
      new_ms += moves(100) / 2;
    }
    rep.note(strprintf("Moving an object with the Game view's full-size depth and ids copied / not (task 0092): %.2f / %.2f ms a frame",
                       old_ms, new_ms));
  }
  {
    /* Task 0096: the same moves with the views' 3D on the GPU (Viewport Device GPU, read back into the canvas). */
    ed.viewport_device_for_test(2);
    const FrameProfile g0 = ed.frame_profile_totals();
    row("moving an object, the views on the GPU (task 0096)", [&](int k) {
      if (mover) mover->set_local_position({0.1f * k + 0.05f, 1.0f, 0.0f});
      ed.step_frame_headless();
    });
    const FrameProfile g1 = ed.frame_profile_totals();
    rep.note(strprintf("The views on the GPU: %s (opened in %.0f ms, once: the editor opens it on a worker); %llu views drawn there, "
                       "%llu on the CPU instead, %.2f ms a frame in the GPU path (rendering and reading back).",
                       ed.gpu_view_status().c_str(), ed.gpu_view_open_ms(), (unsigned long long)(g1.gpu_views - g0.gpu_views),
                       (unsigned long long)(g1.gpu_fallbacks - g0.gpu_fallbacks), (g1.ms_gpu - g0.ms_gpu) / (n + 1)));
    /* Task 0159: of that path, what the card itself worked (its timestamps) and the read-back. */
    const double busy = (g1.gpu_busy_ms() - g0.gpu_busy_ms()) / (n + 1), path = (g1.ms_gpu - g0.ms_gpu) / (n + 1);
    const double readback = (g1.ms_gpu_readback - g0.ms_gpu_readback) / (n + 1);
    if (busy > 0.0) rep.note(strprintf("GPU busy (task 0159): the card worked %.2f ms of the %.2f ms GPU path a frame (%.0f %%; shadow %.2f, g-buffer %.2f, lighting %.2f), the copies out and the fence %.2f ms, the rest gathering and uploading.",
                                       busy, path, 100.0 * busy / std::max(1e-6, path), (g1.ms_gpu_shadow - g0.ms_gpu_shadow) / (n + 1), (g1.ms_gpu_gbuffer - g0.ms_gpu_gbuffer) / (n + 1), (g1.ms_gpu_lighting - g0.ms_gpu_lighting) / (n + 1), readback));
    else rep.note("GPU busy (task 0159): this card reports no timestamps.");
    ed.viewport_device_for_test(1);
  }
  {
    /* Where a moved frame's raster time goes, view by view (task 0050 profiled the minimum machine with this). */
    const RasterStats &s = ed.scene_stats_for_test(), &g = ed.game_stats_for_test();
    rep.note(strprintf("Moving an object, the last frame's rasterizer: Scene view %zu of %zu triangles, setup %.2f ms, raster %.2f ms, shade %.2f ms "
                       "(sky %.2f ms), %.2f ms in all; Game view %zu triangles, shade %.2f ms, %.2f ms in all",
                       s.tris_rasterized, s.tris_submitted, s.ms_setup, s.ms_raster, s.ms_shade, s.ms_clear, s.ms_total, g.tris_rasterized, g.ms_shade,
                       g.ms_total));
  }
  /* Task 0020: the same drag of a static (Contribute GI) object with Realtime GI on, in each lighting mode. */
  {
    ed.scene().for_each([&](GameObject &g) {
      if (auto *mr = g.get<MeshRenderer>()) mr->contribute_gi = true;
    });
    ed.commit_change("all static");
    ed.command("set Lighting.RealtimeGI true");
    ed.command("set Lighting.GIResolution 1");
    ed.preview_like_window_for_test(true);
    for (const char *mode : {"automatic", "manual"}) {
      ed.command(std::string("lighting mode ") + mode);
      ed.command("lighting update");
      for (int i = 0; i < 40; i++) ed.step_frame_headless();
      row(strprintf("dragging a static object, Realtime GI, %s", mode).c_str(), [&](int k) {
        if (mover) mover->set_local_position({0.1f * k, 1.0f, 0.3f});
        ed.step_frame_headless();
      });
    }
    ed.scene().render.device = gpu::available() ? 1 : 0;  // (the preview bakes where Generate Lighting does)
    ed.command("lighting preview on");
    row("dragging a static object, Manual + Preview Lighting (waits for the drag to stop)", [&](int k) {
      if (mover) mover->set_local_position({0.1f * k, 1.0f, 0.6f});
      ed.step_frame_headless();
    });
    /* After the drag: how long until the first preview, and until 256 samples. */
    ScopedTimer tp;
    double first = -1, full = -1;
    while (tp.ms() < 60000.0) {
      ed.step_frame_headless();
      if (first < 0 && ed.preview_samples_for_test() > 0) first = tp.ms();
      if (ed.preview_samples_for_test() == 256 && !ed.preview_running_for_test()) {
        full = tp.ms();
        break;
      }
    }
    rep.note(strprintf("Preview Lighting after the drag stops (0.5 s wait, 8 ms a frame, %s): the first preview (16 samples) after %.2f s, "
                       "256 samples after %.2f s.",
                       ed.scene().render.device == 1 ? "GPU" : "CPU", first / 1000.0, full / 1000.0));
    ed.command("lighting preview off");
    ed.command("set Lighting.RealtimeGI false");
    ed.command("lighting mode automatic");
    ed.scene().render.device = 0;
    ed.scene().for_each([&](GameObject &g) {
      if (auto *mr = g.get<MeshRenderer>()) mr->contribute_gi = false;
    });
    ed.commit_change("as before");
    ed.preview_like_window_for_test(false);
    ed.step_frame_headless();
  }
  MaterialPtr mat = mover && mover->get<MeshRenderer>() ? mover->get<MeshRenderer>()->material(0) : nullptr;
  row("editing a material colour", [&](int k) {
    if (mat) {
      mat->base_color = {0.2f + 0.05f * (k % 10), 0.5f, 0.5f};
      mat->touch();
    }
    ed.step_frame_headless();
  });
  ed.command("select Big Sphere");
  ed.command("edit vertex");
  ed.step_frame_headless();
  row("Edit Mode: a 50k-face mesh changes every frame (not a drag: the overlap check runs too)", [&](int k) {
    if (auto *mf = big->get<MeshFilter>()) {
      Mesh &m = *mesh_make_mutable(mf->mesh);
      m.positions[0].y = 1.0f + 0.01f * k;
      m.touch();
    }
    ed.step_frame_headless();
  });
  /* Where an Edit Mode drag goes (task 0011 measures it; making it cheaper is a follow-up): the mesh's
   * render data, its tangents and its edge table are rebuilt after every move. */
  if (auto *mf = big->get<MeshFilter>()) {
    Mesh &m = *mesh_make_mutable(mf->mesh);
    double rm = 0, tg = 0, ec = 0;
    for (int i = 0; i < n; i++) {
      m.positions[1].y += 0.001f;
      m.touch();
      rm += time_ms([&] { (void)m.render_mesh(); });
      tg += time_ms([&] { (void)m.render_mesh_tangents(); });
      ec += time_ms([&] { (void)m.edge_cache(); });
    }
    rep.note(strprintf("Edit Mode drag on the 50k-face mesh, per move: render mesh rebuilt %.1f ms, tangents %.1f ms, edge table %.1f ms.",
                       rm / n, tg / n, ec / n));
  }
  /* Task 0083: real drags on the 50k-face mesh, through the mouse and keys as a person makes them - the Move gizmo
   * on one vertex, and G (the modal transform) - with where each frame goes. */
  {
    const Mesh &m0 = *big->get<MeshFilter>()->mesh;
    size_t front = 0;  // the vertex facing the camera: the one furthest along +z
    for (size_t v = 1; v < m0.vert_count(); v++)
      if (m0.positions[v].z > m0.positions[front].z) front = v;
    const Vec3 wp = big->world_matrix().point(m0.positions[front]);
    ed.command(strprintf("vsel %zu", front));
    ed.command(strprintf("camera 0 10 4 %g %g %g", wp.x, wp.y, wp.z));
    ed.command("tool move");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    int px = 0, py = 0;
    const bool on_screen = ed.project_to_window(wp, px, py);
    auto mouse = [&](ET t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    auto key = [&](int k, int x, int y) {
      platform::Event d = mouse(ET::KeyDown, x, y), u = mouse(ET::KeyUp, x, y);
      d.key = u.key = k;
      ed.step_frame_headless({d, u});
    };
    /* What a row's frames did beyond the table's columns: the drag's parts and the mesh caches' work. */
    auto drag_note = [&](const char *what, const FrameProfile &p0, const MeshCounts &m0c, int frames) {
      const FrameProfile p = ed.frame_profile_totals();
      const MeshCounts mc = mesh_counts() - m0c;
      const double f = frames;
      rep.note(strprintf("%s, per frame: mesh writes %.2f ms, overlap check %.2f ms (%.1f), lighting key %.2f ms, snapping %.2f ms, "
                         "draw items %.2f ms, scene hashes %.2f ms (%.1f); mesh copies %.1f (%.2f ms), render meshes built %.1f (%.2f ms), "
                         "moved in place %.1f (%.2f ms), tangents %.1f (%.2f ms), edge tables %.1f (%.2f ms).",
                         what, (p.ms_edit_apply - p0.ms_edit_apply) / f, (p.ms_overlap - p0.ms_overlap) / f, (p.overlap_checks - p0.overlap_checks) / f,
                         (p.ms_lighting_key - p0.ms_lighting_key) / f, (p.ms_snap_pick - p0.ms_snap_pick) / f, (p.ms_collect - p0.ms_collect) / f,
                         (p.ms_hash - p0.ms_hash) / f, (p.scene_hashes - p0.scene_hashes) / f, mc.copies / f, mc.ms_copies / f, mc.full_builds / f,
                         mc.ms_full_builds / f, mc.in_place / f, mc.ms_in_place / f, mc.tangent_builds / f, mc.ms_tangents / f, mc.edge_builds / f,
                         mc.ms_edges / f));
    };
    const Vec3 before = m0.positions[front];
    FrameProfile p0 = ed.frame_profile_totals();
    MeshCounts c0 = mesh_counts();
    row("Edit Mode: dragging a vertex of the 50k-face mesh with the Move gizmo", [&](int k) {
      if (k == 0) {  // (the warm-up frame presses the gizmo's X arm)
        ed.step_frame_headless({mouse(ET::MouseMove, px + 55, py)});
        ed.step_frame_headless({mouse(ET::MouseDown, px + 55, py)});
        p0 = ed.frame_profile_totals(), c0 = mesh_counts();
        return;
      }
      ed.step_frame_headless({mouse(ET::MouseMove, px + 55 + 2 * k, py)});
    });
    drag_note("The Move gizmo drag", p0, c0, n);
    ed.step_frame_headless({mouse(ET::MouseUp, px + 55 + 2 * n, py)});
    const Vec3 after = big->get<MeshFilter>()->mesh->positions[front];
    rep.note(strprintf("(The gizmo drag %s: vertex %zu %s.)", on_screen ? "started on screen" : "did NOT find the vertex on screen", front,
                       length(after - before) > 1e-5f ? "moved" : "did NOT move"));
    if (length(after - before) > 1e-5f) ed.command("undo");  // (only the drag's own step: a missed drag made none)
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    row("Edit Mode: G (moving a vertex of the 50k-face mesh with the mouse)", [&](int k) {
      if (k == 0) {
        ed.step_frame_headless({mouse(ET::MouseMove, px + 40, py)});
        key(platform::KEY_G, px + 40, py);
        p0 = ed.frame_profile_totals(), c0 = mesh_counts();
        return;
      }
      ed.step_frame_headless({mouse(ET::MouseMove, px + 40 + 2 * k, py + k)});
    });
    drag_note("G", p0, c0, n);
    rep.note(strprintf("(G %s.)", ed.transform_active_for_test() ? "was running" : "was NOT running"));
    key(platform::KEY_ESCAPE, px + 40 + 2 * n, py + n);
    ed.step_frame_headless();
    /* Task 0096: the gizmo drag again with the views on the GPU. */
    ed.viewport_device_for_test(2);
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    FrameProfile g0 = ed.frame_profile_totals();
    row("Edit Mode: the same Move gizmo drag, the views on the GPU (task 0096)", [&](int k) {
      if (k == 0) {
        ed.step_frame_headless({mouse(ET::MouseMove, px + 55, py)});
        ed.step_frame_headless({mouse(ET::MouseDown, px + 55, py)});
        g0 = p0 = ed.frame_profile_totals(), c0 = mesh_counts();
        return;
      }
      ed.step_frame_headless({mouse(ET::MouseMove, px + 55 + 2 * k, py)});
    });
    const FrameProfile g1 = ed.frame_profile_totals();
    /* Task 0098: where the GPU drag's frame goes (the baseline of pass 11). */
    drag_note("The Move gizmo drag on the GPU", p0, c0, n);
    rep.note(strprintf("The GPU drag, per frame: the GPU path %.2f ms (its meshes sent up, rendered, read back), %.1f KB sent to the card.",
                       (g1.ms_gpu - g0.ms_gpu) / n, (g1.gpu_upload_bytes - g0.gpu_upload_bytes) / (n * 1024.0)));
    ed.step_frame_headless({mouse(ET::MouseUp, px + 55 + 2 * n, py)});
    rep.note(strprintf("The gizmo drag on the GPU, from the mouse press on: %s; %llu views there, %llu on the CPU instead; meshes updated in place %llu, sent whole %llu.",
                       ed.gpu_view_status().c_str(), (unsigned long long)(g1.gpu_views - g0.gpu_views),
                       (unsigned long long)(g1.gpu_fallbacks - g0.gpu_fallbacks), (unsigned long long)(g1.gpu_mesh_updates - g0.gpu_mesh_updates),
                       (unsigned long long)(g1.gpu_mesh_uploads - g0.gpu_mesh_uploads)));
    /* (The first drag's undo restored the scene from its snapshot: `big` is gone, the sphere is found again by name.) */
    const GameObject *big_now = ed.scene().find_by_name("Big Sphere");
    if (big_now && length(big_now->get<MeshFilter>()->mesh->positions[front] - before) > 1e-5f) ed.command("undo");
    ed.viewport_device_for_test(1);
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
  }
  /* Task 0107 (pass 12's baseline): the frames that aren't drags - entering Edit Mode with the mesh's caches cold, an
   * operator, an undo - each frame's parts: the overlap check, the mesh's builds, the uploads to the card. */
  auto edit_frame = [&](const char *what, int reps, const std::function<void()> &before, const std::function<void()> &act) {
    double total = 0, overlap = 0, builds = 0, edges = 0, next = 0, op = 0, copies = 0;
    FrameProfile parts;  // (task 0185: where the frame went - the restore, each view, the UI)
    uint64_t checks = 0, nbuilds = 0, uploads = 0, ncopies = 0;
    for (int r = 0; r < reps; r++) {
      before();
      const FrameProfile p0 = ed.frame_profile_totals();
      const MeshCounts c0 = mesh_counts();
      total += time_ms([&] {
        act();
        ed.step_frame_headless();
      });
      const FrameProfile p1 = ed.frame_profile_totals();
      const MeshCounts c1 = mesh_counts() - c0;
      next += time_ms([&] { ed.step_frame_headless(); });
      overlap += p1.ms_overlap - p0.ms_overlap;
      checks += p1.overlap_checks - p0.overlap_checks;
      builds += c1.ms_full_builds;
      nbuilds += c1.full_builds;
      edges += c1.ms_edges;
      uploads += p1.gpu_mesh_uploads - p0.gpu_mesh_uploads;
      op += p1.ms_edit_op - p0.ms_edit_op;
      copies += c1.ms_copies;
      ncopies += c1.copies;
      parts.ms_undo += p1.ms_undo - p0.ms_undo, parts.ms_scene3d += p1.ms_scene3d - p0.ms_scene3d;
      parts.ms_overlays += p1.ms_overlays - p0.ms_overlays, parts.ms_game += p1.ms_game - p0.ms_game;
      parts.ms_shadow += p1.ms_shadow - p0.ms_shadow, parts.ms_collect += p1.ms_collect - p0.ms_collect;
      parts.ms_hash += p1.ms_hash - p0.ms_hash, parts.ms_ui += p1.ms_ui - p0.ms_ui, parts.ms_present += p1.ms_present - p0.ms_present;
      parts.ms_lighting_key += p1.ms_lighting_key - p0.ms_lighting_key, parts.ms_gpu += p1.ms_gpu - p0.ms_gpu;
      parts.view_renders += p1.view_renders - p0.view_renders;
    }
    const double r = reps;
    rep.note(strprintf("%s: %.1f ms (the operator itself %.1f ms; mesh copies in the frame %.1f of %.1f ms; the overlap check %.1f ms, %.1f of them; render meshes built %.1f ms, %.1f of them; edge table %.1f ms; "
                       "meshes sent to the card whole %.1f); the frame after %.1f ms.",
                       what, total / r, op / r, ncopies / r, copies / r, overlap / r, checks / r, builds / r, nbuilds / r, edges / r, uploads / r, next / r));
    rep.note(strprintf("  its parts: the undo's restore %.1f ms; the Scene view %.1f (inside it: its overlays %.1f), the Game view %.1f; inside the views: shadows %.1f, "
                       "gathering the draw items %.1f, scene hashes %.1f, the lighting key %.1f, the GPU path %.1f; the UI %.1f, presenting %.1f; %.1f views rendered.",
                       parts.ms_undo / r, parts.ms_scene3d / r, parts.ms_overlays / r, parts.ms_game / r, parts.ms_shadow / r, parts.ms_collect / r,
                       parts.ms_hash / r, parts.ms_lighting_key / r, parts.ms_gpu / r, parts.ms_ui / r, parts.ms_present / r, parts.view_renders / r));
  };
  for (int device : {1, 2}) {
    ed.viewport_device_for_test(device);
    const std::string on = device == 2 ? ", the views on the GPU" : ", the views on the CPU";
    edit_frame(("Entering Edit Mode on the 50k-face mesh, its caches cold" + on).c_str(), 3,
               [&] {
                 ed.command("edit off");
                 if (GameObject *b = ed.scene().find_by_name("Big Sphere"))
                   if (auto *mf = b->get<MeshFilter>()) {  // (a mesh never edited: a copy without its caches)
                     MeshPtr fresh = std::make_shared<Mesh>(*mf->mesh);
                     fresh->forget_caches();
                     ed.overlap_forget_for_test();  // (and no answer known for it: the first entry checks it whole)
                     mf->mesh = fresh;
                   }
                 ed.command("select Big Sphere");
                 for (int i = 0; i < 3; i++) ed.step_frame_headless();  // (Object Mode draws it first: its smooth cache)
               },
               [&] { ed.command("edit vertex"); });
    edit_frame(("Entering Edit Mode again, nothing changed" + on).c_str(), 3,
               [&] {
                 ed.command("edit off");
                 for (int i = 0; i < 2; i++) ed.step_frame_headless();
               },
               [&] { ed.command("edit vertex"); });
    edit_frame(("An operator: extrude three faces" + on).c_str(), 3,
               [&] {
                 ed.command("fsel 100 101 102");
                 ed.step_frame_headless();
               },
               [&] { ed.command("editop extrude"); });
    /* (Task 0167: each rep undoes one extrude it made itself; before, three undos in a row undid the extrude, the
     * selection step and the Edit Mode entry - three different frames.) */
    edit_frame(("Undo of an extrude" + on).c_str(), 3,
               [&] {
                 ed.command("fsel 100 101 102");
                 ed.step_frame_headless();
                 ed.command("editop extrude");
                 for (int i = 0; i < 2; i++) ed.step_frame_headless();
               },
               [&] { ed.command("undo"); });
    edit_frame(("Redo of it" + on).c_str(), 3,
               [&] {
                 ed.command("fsel 100 101 102");
                 ed.step_frame_headless();
                 ed.command("editop extrude");
                 for (int i = 0; i < 2; i++) ed.step_frame_headless();
                 ed.command("undo");
                 for (int i = 0; i < 2; i++) ed.step_frame_headless();
               },
               [&] { ed.command("redo"); });
    ed.command("undo");  // (back to the sphere as it was, for the selection row)
    ed.step_frame_headless();
    edit_frame(("A selection operator after the undo (Select More)" + on).c_str(), 2, [&] {}, [&] { ed.command("edittool select_more"); });
  }
  ed.viewport_device_for_test(1);
  ed.command("edit off");
  ed.command("select Main Camera");
  ed.step_frame_headless();
  ed.command("play");
  row("playing", [&](int) { ed.step_frame_headless(); });
  ed.viewport_device_for_test(2);
  row("playing, the views on the GPU (task 0096)", [&](int) { ed.step_frame_headless(); });
  ed.viewport_device_for_test(1);
  ed.command("stop");
  {
    /* Task 0098: a scene as people make them - a textured (procedural) material on the icospheres and a Sky world -
     * with the views on the GPU: what still draws on the CPU, and why. */
    MaterialPtr checker = make_material("Checker", {0.8f, 0.8f, 0.8f});
    checker->procedural = (int)Procedural::Checker;
    ed.scene().for_each([&](GameObject &g) {
      if (g.name.rfind("Icosphere", 0) == 0)
        if (MeshRenderer *mr = g.get<MeshRenderer>()) mr->materials = {checker};
    });
    ed.scene().environment.mode = 1;  // Sky
    ed.viewport_device_for_test(2);
    /* (The Edit Mode drag's undo restored the scene from its snapshot: the mover is found again by name.) */
    GameObject *moved = ed.scene().find_by_name("Icosphere");
    if (!moved) rep.note("The textured scene has no Icosphere: its row measures a still scene.");
    const FrameProfile t0 = ed.frame_profile_totals();
    row("moving an object, a textured scene with a Sky world, the views on the GPU (task 0098)", [&](int k) {
      if (moved) moved->set_local_position({0.1f * k + 0.07f, 1.0f, 0.0f});
      ed.step_frame_headless();
    });
    const FrameProfile t1 = ed.frame_profile_totals();
    rep.note(strprintf("The textured scene: %llu views on the GPU, %llu on the CPU instead (%s).", (unsigned long long)(t1.gpu_views - t0.gpu_views),
                       (unsigned long long)(t1.gpu_fallbacks - t0.gpu_fallbacks), ed.gpu_view_status().c_str()));
    /* Task 0101: the same with a Gradient world - the textures alone - and on the CPU for comparison (the scene still
     * holds the 50k-face sphere of the Edit Mode rows, in both). */
    ed.scene().environment.mode = 0;  // Gradient
    for (int device : {2, 1}) {
      ed.viewport_device_for_test(device);
      const FrameProfile g0 = ed.frame_profile_totals();
      row(device == 2 ? "moving an object, the textured scene with a Gradient world, the views on the GPU (task 0101)"
                      : "moving an object, the textured scene with a Gradient world, the views on the CPU",
          [&](int k) {
            if (moved) moved->set_local_position({0.1f * k + 0.05f, 1.0f, 0.0f});
            ed.step_frame_headless();
          });
      const FrameProfile g1 = ed.frame_profile_totals();
      if (device == 2)
        rep.note(strprintf("The textured scene with a Gradient world: %llu views on the GPU, %llu on the CPU instead (%s); the GPU path %.2f ms a frame, gathering draw items %.2f ms.",
                           (unsigned long long)(g1.gpu_views - g0.gpu_views), (unsigned long long)(g1.gpu_fallbacks - g0.gpu_fallbacks),
                           ed.gpu_view_status().c_str(), (g1.ms_gpu - g0.ms_gpu) / (n + 1.0), (g1.ms_collect - g0.ms_collect) / (n + 1.0)));
    }
    ed.viewport_device_for_test(1);
  }
  {
    /* Task 0195: the fallbacks it removed - glass, transparent and axis materials on the icospheres, in Shaded and in
     * Solid shading - with the views on the GPU (none on the CPU now) and on the CPU. */
    MaterialPtr glass = make_material("Glass", {0.8f, 0.9f, 0.95f}), veil = make_material("Veil", {0.9f, 0.4f, 0.3f}), axis = make_material("Axis", {0.6f, 0.6f, 0.6f});
    glass->surface = (int)MaterialSurface::Glass;
    veil->surface = (int)MaterialSurface::Transparent;
    veil->alpha = 0.5f;
    axis->axis_mode = 1;
    axis->axis_noise = 0.5f;
    int k = 0;
    ed.scene().for_each([&](GameObject &g) {
      if (g.name.rfind("Icosphere", 0) != 0) return;
      if (MeshRenderer *mr = g.get<MeshRenderer>()) mr->materials = {k % 3 == 0 ? glass : k % 3 == 1 ? veil : axis};
      k++;
    });
    GameObject *moved = ed.scene().find_by_name("Icosphere");
    for (const char *mode : {"shaded", "solid"}) {
      ed.command(std::string("shading ") + mode);
      for (int device : {2, 1}) {
        ed.viewport_device_for_test(device);
        const FrameProfile f0 = ed.frame_profile_totals();
        const std::string name = strprintf("moving an object, glass, transparent and axis materials, %s shading, the views on the %s (task 0195)", mode, device == 2 ? "GPU" : "CPU");
        row(name.c_str(), [&](int i) {
          if (moved) moved->set_local_position({0.1f * i + 0.03f, 1.0f, 0.0f});
          ed.step_frame_headless();
        });
        const FrameProfile f1 = ed.frame_profile_totals();
        if (device == 2)
          rep.note(strprintf("Task 0195's scene, %s shading: %llu views on the GPU, %llu on the CPU instead (%s).", mode, (unsigned long long)(f1.gpu_views - f0.gpu_views),
                             (unsigned long long)(f1.gpu_fallbacks - f0.gpu_fallbacks), ed.gpu_view_status().c_str()));
      }
    }
    ed.command("shading shaded");
    ed.viewport_device_for_test(1);
  }
  {
    /* Task 0196: toon materials with painted maps (a shade map, inner lines, a specular mask, the hair's highlight) on
     * the icospheres, the views on the GPU (none on the CPU now) and on the CPU. */
    MaterialPtr toon = make_material("Painted Toon", {0.9f, 0.7f, 0.6f});
    toon->shading_model = 1;
    toon->toon_bands = 2;
    toon->shade_map.path = "generated:UV Grid";
    toon->line_map.path = "generated:UV Grid";
    toon->line_only_shadow = true;
    toon->toon_specular_size = 0.5f;
    toon->toon_specular_map.path = "generated:UV Grid";
    toon->toon_hair_highlight = true;
    ed.scene().for_each([&](GameObject &g) {
      if (g.name.rfind("Icosphere", 0) != 0) return;
      if (MeshRenderer *mr = g.get<MeshRenderer>()) mr->materials = {toon};
    });
    GameObject *moved = ed.scene().find_by_name("Icosphere");
    for (int device : {2, 1}) {
      ed.viewport_device_for_test(device);
      const FrameProfile f0 = ed.frame_profile_totals();
      const std::string name = strprintf("moving an object, toon materials with painted maps, the views on the %s (task 0196)", device == 2 ? "GPU" : "CPU");
      row(name.c_str(), [&](int i) {
        if (moved) moved->set_local_position({0.1f * i + 0.04f, 1.0f, 0.0f});
        ed.step_frame_headless();
      });
      const FrameProfile f1 = ed.frame_profile_totals();
      if (device == 2)
        rep.note(strprintf("Task 0196's scene: %llu views on the GPU, %llu on the CPU instead (%s).", (unsigned long long)(f1.gpu_views - f0.gpu_views),
                           (unsigned long long)(f1.gpu_fallbacks - f0.gpu_fallbacks), ed.gpu_view_status().c_str()));
    }
    ed.viewport_device_for_test(1);
  }
  {
    /* Task 0197: camera filters (colour grading, bloom, edge outline) on the Main Camera: its views' 3D on the card,
     * the passes over its picture, against all on the CPU. */
    ed.command("select Main Camera");
    for (const char *f : {"Color Grading", "Bloom", "Edge Outline"}) ed.command(std::string("filter add ") + f);
    GameObject *moved = ed.scene().find_by_name("Icosphere");
    for (int device : {2, 1}) {
      ed.viewport_device_for_test(device);
      const FrameProfile f0 = ed.frame_profile_totals();
      const std::string name = strprintf("moving an object, camera filters on the Main Camera, the views on the %s (task 0197)", device == 2 ? "GPU" : "CPU");
      row(name.c_str(), [&](int i) {
        if (moved) moved->set_local_position({0.1f * i + 0.06f, 1.0f, 0.0f});
        ed.step_frame_headless();
      });
      const FrameProfile f1 = ed.frame_profile_totals();
      if (device == 2)
        rep.note(strprintf("Task 0197's filtered scene: %llu views on the GPU, %llu on the CPU instead (%s).", (unsigned long long)(f1.gpu_views - f0.gpu_views),
                           (unsigned long long)(f1.gpu_fallbacks - f0.gpu_fallbacks), ed.gpu_view_status().c_str()));
    }
    for (int k = 0; k < 3; k++) ed.command("filter remove 0");
    ed.viewport_device_for_test(1);
  }
  Log::echo_stdout = true;
  rep.note("Idle and panel-only frames should cost a copy of each view, and the shadow map should be rendered only when "
           "casters or the light change (task 0011).");
}

/* Task 0198's measurement (ADR 0061: the UI's 2D on the card only if it pays): the frames that change the UI most,
 * at 1080p and 4K - the canvas drawn on the CPU (the Profiler's UI time), the rows that then differ (Editor's own
 * changed_rows, as presenting finds them) and what taking those rows up to the card costs at its measured upload
 * rate. Go only if scrolling or resizing at 4K costs over 4 ms a frame. */
static void test_ui_2d(Report &rep, const Options &o) {
  rep.title("The UI's 2D (task 0198): what the canvas costs a frame, and what the card would take up",
            "Headless editor frames with 2,000 objects in the Hierarchy, at 1920 x 1080 and 3840 x 2160 (UI scale 1). The canvas time is "
            "the Profiler's UI part; changed rows are the canvas rows that differ from the frame before (16-row bands, as presenting "
            "finds them); their upload is priced at the card's upload rate, measured below.");
  /* The card's upload rate: a 4K RGBA8 image taken up whole (the staging copy, the transfer, the wait). */
  double mb_per_ms = 0.0;
  {
    std::string err;
    const std::vector<gpu::DeviceInfo> devs = gpu::devices();
    std::unique_ptr<gpu::Raster> r = devs.empty() ? nullptr : gpu::Raster::create(devs[0].index, &err);
    if (r) {
      Texture t;
      t.srgb = false, t.width = 3840, t.height = 2160;
      Texture::Level l;
      l.w = 3840, l.h = 2160;
      l.px8.assign((size_t)l.w * l.h, 0xFF808080u);
      t.levels.push_back(std::move(l));
      int id = r->add_texture(t, &err);
      if (id >= 0) r->remove_texture(id);
      const double ms = time_ms([&] {
        const int k = r->add_texture(t, &err);
        if (k >= 0) r->remove_texture(k);
      }, o.quick ? 3 : 8);
      mb_per_ms = 3840.0 * 2160.0 * 4.0 / 1e6 / std::max(ms, 1e-6);
      rep.note(strprintf("The card's upload rate (%s): a 4K RGBA8 image (33.2 MB) in %.2f ms, %.1f MB a millisecond.", devs[0].name.c_str(), ms, mb_per_ms));
      /* The presenting path itself (task 0193's upload_ui and compose): a whole canvas taken up, composed and read back -
       * an upper bound on presenting it (no read-back there). */
      for (const auto &sz : {std::pair<int, int>{1920, 1080}, {3840, 2160}}) {
        std::vector<uint32_t> ui((size_t)sz.first * sz.second, 0xFF404040u), out(ui.size());
        r->compose_read(ui.data(), sz.first, sz.second, {}, out.data(), &err);
        const double cms = time_ms([&] { r->compose_read(ui.data(), sz.first, sz.second, {}, out.data(), &err); }, o.quick ? 3 : 8);
        rep.note(strprintf("A whole %dx%d canvas through the presenting path (taken up, composed, read back): %.2f ms.", sz.first, sz.second, cms));
      }
    }
    else rep.note("No card: the upload column is left out.");
  }
  /* The presenting path's own rate (task 0198's pipelined presents), from the windowed check on this machine: a whole
   * 2560 x 1369 canvas presented took 2.91 ms a frame against 1.66 idle - 14.0 MB in 1.25 ms. */
  const double present_mb_per_ms = 14.0 / 1.25;
  rep.note(strprintf("The presenting path's rate (Blendity --windowed-check, a whole 2560 x 1369 canvas against an idle one): %.1f MB a millisecond.", present_mb_per_ms));
  rep.table({"size", "frame", "canvas ms", "rows changed", "finding them ms", "upload ms (priced)", "UI total ms (rows)", "tiles changed",
             "finding them ms", "UI total ms (rects, the card)"});
  for (const auto &sz : {std::pair<int, int>{1920, 1080}, {3840, 2160}}) {
    Editor ed;
    Log::echo_stdout = false;
    ed.init_headless(sz.first, sz.second);
    for (int i = 0; i < 2000; i++) ed.scene().create(strprintf("Item %04d", i));  // (top level: a list 2,000 rows long)
    ed.mark_changed_for_test("items");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    std::vector<uint64_t> bands;
    const Image &fb0 = ed.main_fb_for_test();
    Editor::changed_rows(fb0.pixels.data(), fb0.width, fb0.height, bands, true);
    using ET = platform::EventType;
    const Recti hier = ed.window_rect_for_test(WindowKind::Hierarchy);
    auto row = [&](const char *name, const std::function<void(int)> &step, bool everything = false) {
      step(0);
      const Image &f = ed.main_fb_for_test();
      Editor::changed_rows(f.pixels.data(), f.width, f.height, bands, true);
      const int n = o.quick ? 8 : 24;
      std::vector<uint64_t> tiles;
      Editor::changed_rects(f.pixels.data(), f.width, f.height, tiles, true);
      double canvas = 0, find = 0, rows = 0, total_rows = 0, rect_px = 0, find_rects = 0;
      for (int k = 1; k <= n; k++) {
        const FrameProfile a = ed.frame_profile_totals();
        step(k);
        const FrameProfile b = ed.frame_profile_totals();
        canvas += b.ms_ui - a.ms_ui;
        const Image &fb = ed.main_fb_for_test();
        std::vector<std::pair<int, int>> runs;
        find += time_ms([&] { runs = Editor::changed_rows(fb.pixels.data(), fb.width, fb.height, bands, everything); }, 1);
        for (const auto &r : runs) rows += r.second - r.first;
        total_rows += fb.height;
        std::vector<gpu::Raster::PresentRect> rects;
        find_rects += time_ms([&] { rects = Editor::changed_rects(fb.pixels.data(), fb.width, fb.height, tiles, everything); }, 1);
        for (const auto &r : rects) rect_px += (double)(r.x1 - r.x0) * (r.y1 - r.y0);
      }
      const double share = total_rows > 0 ? rows / total_rows : 0.0;
      const double bytes_mb = rows / n * sz.first * 4.0 / 1e6;
      const double upload = mb_per_ms > 0 ? bytes_mb / mb_per_ms : 0.0;
      const double rect_mb = rect_px / n * 4.0 / 1e6, rect_upload = present_mb_per_ms > 0 ? rect_mb / present_mb_per_ms : 0.0;
      rep.row({strprintf("%dx%d", sz.first, sz.second), name, f2(canvas / n), strprintf("%.0f %%", share * 100.0), f2(find / n),
               mb_per_ms > 0 ? f2(upload) : "-", f2(canvas / n + find / n + upload),
               strprintf("%.0f %%", rect_px / n / ((double)sz.first * sz.second) * 100.0), f2(find_rects / n),
               present_mb_per_ms > 0 ? f2(canvas / n + find_rects / n + rect_upload) : "-"});
    };
    row("idle", [&](int) { ed.step_frame_headless(); });
    row("the mouse over the Hierarchy", [&](int k) {
      platform::Event e;
      e.type = ET::MouseMove;
      e.x = hier.x + 20 + (k % 7) * 9;
      e.y = hier.y + 40 + (k % 13) * 18;
      ed.step_frame_headless({e});
    });
    row("scrolling the Hierarchy", [&](int k) {
      platform::Event m;
      m.type = ET::MouseMove;
      m.x = hier.x + 40, m.y = hier.y + hier.h / 2;
      platform::Event w = m;
      w.type = ET::Wheel;
      w.wheel_y = -2.0f;  // (down, the whole way: 2,000 rows)
      ed.step_frame_headless({m, w});
    });
    /* A resize: the window presents everything again (Editor's present_all_ on Resize), the canvas drawn whole - as
     * headless frames can't change size, priced as a hover frame's canvas with every row taken up. */
    row("resizing the window (every row again)", [&](int k) {
      platform::Event e;
      e.type = ET::MouseMove;
      e.x = hier.x + 20 + (k % 7) * 9;
      e.y = hier.y + 40 + (k % 13) * 18;
      ed.step_frame_headless({e});
    }, true);
    Log::echo_stdout = true;
  }
  rep.note("Go (the UI drawn on the card) only if scrolling or resizing at 4K costs over 4 ms a frame; otherwise the canvas stays "
           "the CPU's, its changed rows uploaded (task 0193).");
}

/* Draw items with their meshes and materials kept alive (as the unit tests' scenes). */
struct CfScene {
  std::vector<MeshPtr> meshes;
  std::vector<std::vector<MaterialPtr>> mats;
  std::vector<DrawItem> items;
  void add(MeshPtr m, const Mat4 &model, uint32_t id, MaterialPtr mat) {
    meshes.push_back(m);
    mats.push_back({mat});
    DrawItem it;
    it.mesh = &m->render_mesh();
    it.model = model;
    it.id = id;
    items.push_back(it);
  }
  void seal() {
    for (size_t i = 0; i < items.size(); i++) items[i].materials = &mats[i];
  }
};

/* Task 0015's go / no-go spike for a GPU viewport: what a rasterized view costs on the CPU today against
 * the same picture's work on the GPU through the existing Vulkan path tracer (one sample, no bounces: a
 * primary ray, the sun's light and its shadow ray per pixel, then the read-back and resolve). The real
 * viewport would rasterize instead of tracing primary rays, so the GPU column is an upper bound. */
static void test_gpu_viewport(Report &rep, const Options &o) {
  rep.title("GPU viewport spike (task 0015): a 1080p view on the CPU vs the GPU",
            "256 icospheres and a floor, a sun with shadows, the camera orbiting each frame. CPU: deferred PBR with the sun's "
            "shadow map (cached, as in the editor). GPU: the Vulkan path tracer at 1 sample and no bounces (primary hit, sun "
            "light, shadow ray), read back and tone mapped, so it includes upload of the camera, the render, the fence wait, "
            "the read-back and the resolve.");
  rep.note(gpu::status(true));
  const int W = 1920, H = 1080, frames = o.quick ? 4 : 12;
  auto mesh = primitives::ico_sphere(0.5f, 3);
  Scene s = make_grid_scene(256, mesh, 1.3f);
  auto floor = primitives::plane(40.0f, 1);
  std::vector<MaterialPtr> mats = {make_material("bench", {0.7f, 0.5f, 0.3f})}, mfloor = {make_material("floor", {0.8f, 0.8f, 0.8f})};
  std::vector<DrawItem> items;
  std::vector<PTObject> objs;
  {
    DrawItem it;
    it.mesh = &floor->render_mesh();
    it.model = Mat4::translate({0, -0.6f, 0});
    it.id = 1;
    it.materials = &mfloor;
    items.push_back(it);
    objs.push_back({&floor->render_mesh_tangents(), it.model, &mfloor});
  }
  s.for_each([&](GameObject &g) {
    DrawItem it;
    it.mesh = &g.get<MeshFilter>()->mesh->render_mesh();
    it.model = g.world_matrix();
    it.id = (uint32_t)g.id + 2;
    it.materials = &mats;
    items.push_back(it);
    objs.push_back({&g.get<MeshFilter>()->mesh->render_mesh_tangents(), it.model, &mats});
  });
  AABB bounds;
  for (auto &it : items) bounds.add(it.mesh->bounds.transformed(it.model));
  Bench3D b(W, H);
  ShadowMap sm;
  render_shadow_map(sm, items, b.env.lights[0].direction, bounds, 2048);
  auto camera = [&](int f, Mat4 &v, Mat4 &p, Vec3 &eye) {
    const float a = 0.15f * (float)f;
    eye = Vec3(std::sin(a) * 16.0f, 10.0f, -std::cos(a) * 16.0f);
    v = Mat4::look_at(eye, {0, 0, 0}, {0, 1, 0});
    p = Mat4::perspective(60 * kDeg2Rad, W / (float)H, 0.1f, 1000.0f);
  };
  auto cpu_frame = [&](int f) {
    Mat4 v, p;
    Vec3 eye;
    camera(f, v, p, eye);
    RasterOptions opt;
    opt.shade = ShadeMode::Deferred;
    LightingEnv env = b.env;
    env.camera_pos = eye;
    env.shadow = &sm;
    env.shadow_light = 0;
    b.r3d.begin(&b.rt, v, p, env, opt);
    b.r3d.clear(0xFF303030);
    for (auto &it : items) b.r3d.add(it);
    b.r3d.flush();
  };
  cpu_frame(0);
  ScopedTimer tc;
  for (int f = 1; f <= frames; f++) cpu_frame(f);
  const double cpu_ms = tc.ms() / frames;
  rep.table({"device", "scene upload ms", "1 view end to end ms", "of it render + read-back ms", "2 views, GPU work vs CPU", "verdict"});
  rep.row({"CPU (deferred + shadow map)", "-", f2(cpu_ms), "-", "1.00x", "-"});
  if (!gpu::available()) {
    rep.note("No Vulkan GPU here: the spike needs one (the verdict is measured on the developer's machine).");
    return;
  }
  std::vector<uint32_t> out((size_t)W * H);
  for (const gpu::DeviceInfo &d : gpu::devices()) {
    for (int hw = 0; hw < (d.hardware_rt ? 2 : 1); hw++) {
      PathTracer pt;
      PTSettings st;
      st.use_cpu = false;
      st.gpus = {d.index};
      st.gpu_hardware_rt = hw == 1;
      st.max_bounces = 0;
      st.denoise = false;
      st.use_guiding = false;
      st.merge_interval_ms = 0.0;
      pt.set_settings(st);
      Environment env;
      RenderLight sun = b.env.lights[0];
      pt.build(objs, {sun}, env);  // warm-up: kernel compile and first upload
      ScopedTimer tu;
      pt.build(objs, {sun}, env);
      const double upload_ms = tu.ms();
      double part[3] = {0, 0, 0};  // camera (and buffer clears), render + read-back, resolve
      auto gpu_frame = [&](int f) {
        Mat4 v, p;
        Vec3 eye;
        camera(f, v, p, eye);
        ScopedTimer t0;
        pt.set_camera(v, p, W, H);
        part[0] += t0.ms();
        ScopedTimer t1;
        pt.render(1e9, 1);
        part[1] += t1.ms();
        ScopedTimer t2;
        pt.resolve(out.data(), W, false);
        part[2] += t2.ms();
      };
      gpu_frame(0);
      part[0] = part[1] = part[2] = 0;
      ScopedTimer tg;
      for (int f = 1; f <= frames; f++) gpu_frame(f);
      const double gpu_ms = tg.ms() / frames;
      rep.note(strprintf("%s%s: camera + clears %.2f ms, render + read-back %.2f ms, resolve %.2f ms a frame.", d.name.c_str(),
                         hw ? " (ray tracing hardware)" : " (compute)", part[0] / frames, part[1] / frames, part[2] / frames));
      if (!pt.gpu_error().empty()) rep.note("GPU error: " + pt.gpu_error());
      /* The verdict on the GPU's own work: the path tracer's host side (clearing its float buffers on every
       * camera change, tone mapping on the CPU) is not what a viewport would do. */
      const double work = part[1] / frames, ratio = work / std::max(cpu_ms, 1e-9);
      rep.row({d.name + (hw ? " (ray tracing hardware)" : " (compute)"), f2(upload_ms), f2(gpu_ms), f2(work), f2(ratio) + "x",
               ratio <= 0.5 ? "go (<= 0.50x)" : "no-go (> 0.50x)"});
    }
  }
  rep.note("Go / no-go (ADR 0013): a GPU viewport is worth building if two views cost at most half the CPU's time. The verdict "
           "uses the GPU's render + read-back, which traces primary rays (a rasterizing viewport would not) and reads back 16 "
           "bytes a pixel of float colour (a viewport would read back about 12: colour, depth, ids). End to end through the "
           "path tracer it is slower than the CPU: its host side clears float buffers on each camera change and tone maps on "
           "the CPU, which a viewport would do on the GPU.");
}

/* Task 0018's spike: voxel GI's gathers on the GPU against the CPU, end to end (the points up, the samples
 * back), and how far apart their answers are. A piece moves to the GPU only at 2x or better. */
static void test_gpu_gi(Report &rep, const Options &o) {
  rep.title("GPU voxel GI gathers (task 0018): CPU vs Vulkan compute",
            "The vgi scene (256 spheres and cubes on a 40 m floor, a 128 grid, the sun's RSM). Points on its surfaces gather 16 rays "
            "each, as realtime lightmap texels do (a probe gathers six times). CPU: every thread; GPU: the points up, the kernel, the "
            "samples back, timed together. The grid, RSM and world upload once (shown apart).");
  rep.note(gpu::status(true));
  CfScene sc;
  auto white = make_material("White", {0.8f, 0.8f, 0.8f});
  auto red = make_material("Red", {0.8f, 0.1f, 0.1f});
  sc.add(primitives::plane(40.0f), Mat4::identity(), 1, white);
  auto sphere = primitives::uv_sphere(0.5f, 24, 12);
  auto cube = primitives::cube();
  for (int i = 0; i < 256; i++)
    sc.add(i % 2 ? sphere : cube, Mat4::translate({(i % 16 - 8) * 2.2f, 0.5f, (i / 16 - 8) * 2.2f}), (uint32_t)i + 2, i % 7 ? white : red);
  sc.seal();
  AABB bounds;
  for (const DrawItem &it : sc.items) bounds.add(it.mesh->bounds.transformed(it.model));
  VoxelGrid grid;
  voxel_grid_fit(grid, bounds, 128);
  std::vector<std::vector<VoxelSpan>> spans(sc.items.size());
  std::vector<const std::vector<VoxelSpan> *> ptrs;
  for (size_t i = 0; i < sc.items.size(); i++) {
    voxelize_mesh(grid, *sc.items[i].mesh, sc.items[i].model, spans[i]);
    ptrs.push_back(&spans[i]);
  }
  voxel_grid_build(grid, ptrs);
  RenderLight sun;
  sun.direction = normalize(Vec3(-0.4f, -1.0f, 0.3f));
  Rsm rsm;
  render_rsm(rsm, sc.items, sun, bounds, 256);
  Environment env;
  GiParams prm;
  prm.rays = 16;
  prm.radius = 4.0f;
  prm = gi_params_sanitized(prm);
  /* Points: random spots on the floor and on the objects' tops and sides. */
  uint32_t seed = 5;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
  std::vector<GiQuery> all(o.quick ? 65536 : 1000000);
  for (size_t i = 0; i < all.size(); i++) {
    GiQuery &g = all[i];
    const int obj = (int)(rnd() * 256);
    const Vec3 c((obj % 16 - 8) * 2.2f, 0.5f, (obj / 16 - 8) * 2.2f);
    const float a = rnd() * 6.2831853f;
    if (rnd() < 0.5f) g.position = Vec3(-20 + 40 * rnd(), 0.0f, -20 + 40 * rnd()), g.normal = Vec3(0, 1, 0);
    else g.position = c + Vec3(0.5f * std::cos(a), 0.4f * rnd() - 0.2f, 0.5f * std::sin(a)), g.normal = Vec3(std::cos(a), 0, std::sin(a));
    g.set = (int)(i & 15);
  }
  auto cpu = [&](size_t n, std::vector<GiSample> &out) {
    out.resize(n);
    JobSystem::global().parallel_for((int64_t)n, 64, [&](int64_t a, int64_t b) {
      for (int64_t i = a; i < b; i++)
        out[(size_t)i] = voxel_gi_gather(grid, &rsm, env, all[(size_t)i].position, all[(size_t)i].normal, prm, all[(size_t)i].set, all[(size_t)i].offset_voxels);
    });
  };
  const std::vector<size_t> sizes = o.quick ? std::vector<size_t>{9377, 65536} : std::vector<size_t>{9377, 230000, 1000000};
  rep.table({"device", "points", "ms (end to end)", "of it up / kernel / back ms", "vs CPU", "largest sky difference", "largest bounce difference", "verdict"});
  std::vector<double> cpu_ms(sizes.size());
  std::vector<std::vector<GiSample>> ref(sizes.size());
  for (size_t k = 0; k < sizes.size(); k++) {
    cpu(sizes[k], ref[k]);  // warm
    cpu_ms[k] = time_ms([&] { cpu(sizes[k], ref[k]); }, 3);
    rep.row({"CPU (32 threads)", std::to_string(sizes[k]), f2(cpu_ms[k]), "-", "1.00x", "-", "-", "-"});
  }
  if (!gpu::available()) {
    rep.note("No Vulkan GPU here: the verdict is measured on the developer's machine.");
    return;
  }
  for (const gpu::DeviceInfo &d : gpu::devices()) {
    VoxelGiGpu g;
    std::string err;
    ScopedTimer tinit;
    if (!g.init(d.index, &err)) {
      rep.note(d.name + ": " + err);
      continue;
    }
    const double init_ms = tinit.ms();
    ScopedTimer tup;
    const bool up = g.set_grid(grid, 1, &err) && g.set_rsm(&rsm, 1, &err) && g.set_environment(env, 1, &err);
    const double up_ms = tup.ms();
    if (!up) {
      rep.note(d.name + ": " + err);
      continue;
    }
    /* Again, as when the sun moves (a new RSM) or an object does (a new grid): buffers exist by now. */
    const double rsm_again = time_ms([&] { static uint64_t k = 2; g.set_rsm(&rsm, ++k, &err); }, 3);
    const double grid_again = time_ms([&] { static uint64_t k = 2; g.set_grid(grid, ++k, &err); }, 3);
    rep.note(strprintf("%s: kernel ready in %.0f ms (compiled once, then cached); grid + RSM + world first uploaded in %.2f ms; "
                       "again: the RSM %.2f ms, the grid %.2f ms.",
                       d.name.c_str(), init_ms, up_ms, rsm_again, grid_again));
    for (size_t k = 0; k < sizes.size(); k++) {
      std::vector<GiQuery> qs(all.begin(), all.begin() + (std::ptrdiff_t)sizes[k]);
      std::vector<GiSample> out;
      g.gather(qs, prm, out, &err);  // warm
      double best = 1e30, upm = 0, runm = 0, backm = 0;
      for (int rep_i = 0; rep_i < 3; rep_i++) {
        ScopedTimer t;
        if (!g.gather(qs, prm, out, &err)) break;
        const double ms = t.ms();
        if (ms < best) best = ms, upm = g.last_upload_ms, runm = g.last_run_ms, backm = g.last_read_ms;
      }
      if (out.size() != qs.size()) {
        rep.note(d.name + ": " + err);
        break;
      }
      double dsky = 0, dbounce = 0;
      for (size_t i = 0; i < out.size(); i++) {
        dsky = std::max(dsky, (double)std::fabs(out[i].sky - ref[k][i].sky));
        dbounce = std::max(dbounce, (double)length(out[i].bounce - ref[k][i].bounce));
      }
      const double speed = cpu_ms[k] / std::max(best, 1e-9);
      rep.row({d.name, std::to_string(sizes[k]), f2(best), strprintf("%.2f / %.2f / %.2f", upm, runm, backm), f2(speed) + "x", strprintf("%.4f", dsky),
               strprintf("%.4f", dbounce), speed >= 2.0 ? "go (>= 2x)" : "no-go (< 2x)"});
    }
  }
  rep.note("Differences: the GPU's sin, cos and sqrt round differently, so a ray that grazes a voxel corner can go the other way; "
           "the sky share is a ratio of 16 rays (one ray is 1/16).");
  /* Generate Lighting: the same scene's lightmaps (every object static, 8 texels / m, 512 paths a texel,
   * 2 bounces, a Baked sun) on the CPU and on each GPU, from begin() to the finished maps. */
  rep.table({"Generate Lighting on", "texels", "layout s", "tracing s", "tracing vs CPU", "lightmap total (CPU = 100%)", "verdict"});
  std::vector<BakeObject> objs;
  for (size_t i = 0; i < sc.items.size(); i++) {
    BakeObject bo;
    bo.id = sc.items[i].id;
    bo.mesh = sc.meshes[i];
    bo.model = sc.items[i].model;
    bo.materials = sc.mats[i];
    bo.hash = i + 1;
    objs.push_back(bo);
  }
  BakeSettings bs;
  bs.texels_per_unit = o.quick ? 4.0f : 8.0f;
  bs.indirect_samples = o.quick ? 32 : 512;
  bs.bounces = 2;
  bs.denoise = false;
  std::vector<BakeLight> lights = {{sun, 2, 99}};
  double cpu_s = 0, cpu_total = 0, lay_s = 0;
  auto bake = [&](int device, double &secs, double &total, size_t &texels, std::string &err) {
    Lightmapper lm;
    BakeSettings b = bs;
    b.gpu_device = device;
    ScopedTimer tl;
    lm.begin(objs, lights, env, b);
    lay_s = tl.ms() / 1000.0;
    ScopedTimer t;
    while (!lm.step(1e9)) {}
    secs = t.ms() / 1000.0;  // the texels' tracing (and the filter at the end)
    texels = lm.texel_count();
    err = lm.gpu_error();
    LightingData d = lm.take_result();
    total = 0;
    for (const Lightmap &pg : d.pages)
      for (const Vec3 &v : pg.texels) total += v.x + v.y + v.z;
    return device < 0 || lm.gpu_texels() > 0;
  };
  size_t texels = 0;
  std::string berr;
  {
    /* Where a GPU bake's time goes: one gather of 65,536 points at 1 and at 128 paths. */
    PathTracer pt;
    PTSettings ps;
    ps.max_bounces = 1;
    ps.denoise = false;
    pt.set_settings(ps);
    std::vector<PTObject> pobjs;
    for (size_t i = 0; i < sc.items.size(); i++) pobjs.push_back({&sc.meshes[i]->render_mesh_tangents(), sc.items[i].model, &sc.mats[i]});
    pt.build(pobjs, {sun}, env);
    std::vector<Vec3> org(65536), nrm(65536, Vec3(0, 1, 0)), out;
    for (size_t i = 0; i < org.size(); i++) org[i] = Vec3(-20 + 40 * rnd(), 0.001f, -20 + 40 * rnd());
    if (gpu::available()) {
      std::string e;
      ScopedTimer t0;
      pt.gpu_gather(0, 1, org, nrm, 1, out, nullptr, &e);
      const double first = t0.ms();
      ScopedTimer t1;
      pt.gpu_gather(0, 1, org, nrm, 1, out, nullptr, &e);
      const double one = t1.ms();
      ScopedTimer t2;
      pt.gpu_gather(0, 1, org, nrm, 128, out, nullptr, &e);
      const double many = t2.ms();
      rep.note(strprintf("GPU gather of 65,536 points: first call %.1f ms (opens the device, uploads the scene), then 1 path %.1f ms, 128 paths %.1f ms %s",
                         first, one, many, e.c_str()));
    }
  }
  bake(-1, cpu_s, cpu_total, texels, berr);
  rep.row({"CPU (32 threads)", std::to_string(texels), f2(lay_s), f2(cpu_s), "1.00x", "100.00%", "-"});
  for (const gpu::DeviceInfo &d : gpu::devices()) {
    double secs = 0, total = 0;
    if (!bake(d.index, secs, total, texels, berr)) {
      rep.note(d.name + ": " + berr);
      continue;
    }
    const double speed = cpu_s / std::max(1e-9, secs);
    rep.row({d.name, std::to_string(texels), f2(lay_s), f2(secs), f2(speed) + "x", strprintf("%.2f%%", 100.0 * total / std::max(1e-9, cpu_total)),
             speed >= 2.0 ? "go (>= 2x)" : "no-go (< 2x)"});
  }
  rep.note("The GPU traces each texel's indirect paths (the path tracer's kernel, from the texels instead of a camera); the Baked "
           "lights' direct light is added on the CPU. The first GPU bake also uploads the scene.");
}

/* Voxel GI (task 0013): the paper's pieces timed one by one, then what it adds to a frame. */
static void test_vgi(Report &rep, const Options &o) {
  rep.title("Voxel-based global illumination (Thiedemann et al. 2011)",
            "256 spheres (24 x 12) and cubes on a 40 m floor. Voxelization, the hierarchical ray test against a level-0 column walk, "
            "the sun's RSM, and the per-pixel pass's cost in a deferred frame.");
  std::vector<MeshPtr> keep;
  CfScene sc;
  auto white = make_material("White", {0.8f, 0.8f, 0.8f});
  auto red = make_material("Red", {0.8f, 0.1f, 0.1f});
  sc.add(primitives::plane(40.0f), Mat4::identity(), 1, white);
  auto sphere = primitives::uv_sphere(0.5f, 24, 12);
  auto cube = primitives::cube();
  for (int i = 0; i < 256; i++)
    sc.add(i % 2 ? sphere : cube, Mat4::translate({(i % 16 - 8) * 2.2f, 0.5f, (i / 16 - 8) * 2.2f}), (uint32_t)i + 2, i % 7 ? white : red);
  sc.seal();
  AABB bounds;
  for (const DrawItem &it : sc.items) bounds.add(it.mesh->bounds.transformed(it.model));
  rep.table({"voxel resolution", "voxelize all ms", "re-voxelize one object ms", "build hierarchy ms", "spans"});
  VoxelGrid grid128;
  for (int n : {64, 128, 256}) {
    VoxelGrid g;
    voxel_grid_fit(g, bounds, n);
    std::vector<std::vector<VoxelSpan>> spans(sc.items.size());
    ScopedTimer t;
    JobSystem::global().parallel_for((int64_t)sc.items.size(), 4, [&](int64_t a, int64_t b) {
      for (int64_t i = a; i < b; i++) voxelize_mesh(g, *sc.items[(size_t)i].mesh, sc.items[(size_t)i].model, spans[(size_t)i]);
    });
    const double all = t.ms();
    const double one = time_ms([&] { voxelize_mesh(g, *sc.items[5].mesh, sc.items[5].model, spans[5]); }, 10);
    std::vector<const std::vector<VoxelSpan> *> ptrs;
    size_t total = 0;
    for (auto &s : spans) ptrs.push_back(&s), total += s.size();
    const double build = time_ms([&] { voxel_grid_build(g, ptrs); }, 5);
    rep.row({std::to_string(n), f2(all), f2(one), f2(build), std::to_string(total)});
    if (n == 128) grid128 = g;
  }
  /* The hierarchical test against the level-0 walk on the same random rays (and that they agree). */
  {
    const int N = o.quick ? 50000 : 200000;
    std::vector<Vec3> org(N), dir(N);
    uint32_t seed = 9;
    auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
    for (int i = 0; i < N; i++) {
      org[i] = Vec3(rnd() * 36 - 18, rnd() * 2.0f + 0.05f, rnd() * 36 - 18);
      dir[i] = normalize(Vec3(rnd() * 2 - 1, rnd() * 2 - 1, rnd() * 2 - 1));
    }
    int agree = 0;
    std::vector<VoxelHit> a(N), b(N);
    std::vector<uint8_t> ha(N), hb(N);
    ScopedTimer t1;
    for (int i = 0; i < N; i++) ha[i] = voxel_trace(grid128, org[i], dir[i], 4.0f, a[i]);
    const double ms_h = t1.ms();
    ScopedTimer t2;
    for (int i = 0; i < N; i++) hb[i] = voxel_trace_columns(grid128, org[i], dir[i], 4.0f, b[i]);
    const double ms_c = t2.ms();
    for (int i = 0; i < N; i++) agree += ha[i] == hb[i] && (!ha[i] || (a[i].x == b[i].x && a[i].y == b[i].y && a[i].z == b[i].z));
    rep.note(strprintf("Rays of 4 m, 1 thread: hierarchical %.1f Mrays/s, level-0 column walk %.1f Mrays/s; they agree on %d of %d rays.",
                       N / ms_h / 1000.0, N / ms_c / 1000.0, agree, N));
    /* Long rays across the scene: where skipping empty columns pays. */
    for (int i = 0; i < N; i++) org[i].y += 1.5f;
    ScopedTimer t3;
    int hits_h = 0, hits_c = 0;
    for (int i = 0; i < N; i++) hits_h += voxel_trace(grid128, org[i], dir[i], 40.0f, a[i]);
    const double ms_h2 = t3.ms();
    ScopedTimer t4;
    for (int i = 0; i < N; i++) hits_c += voxel_trace_columns(grid128, org[i], dir[i], 40.0f, b[i]);
    const double ms_c2 = t4.ms();
    rep.note(strprintf("Rays of 40 m, 1 thread: hierarchical %.1f Mrays/s, level-0 column walk %.1f Mrays/s (%d / %d hits).", N / ms_h2 / 1000.0,
                       N / ms_c2 / 1000.0, hits_h, hits_c));
  }
  /* The RSM and the per-pixel pass. */
  RenderLight sun;
  sun.direction = normalize(Vec3(-0.4f, -1.0f, 0.3f));
  Rsm rsm;
  const double rsm_ms = time_ms([&] { render_rsm(rsm, sc.items, sun, bounds, 256); }, 3);
  rep.note(strprintf("RSM 256 x 256 of %zu objects: %.2f ms (rendered only when the casters or the sun change).", sc.items.size(), rsm_ms));
  rep.table({"frame", "rays", "GI resolution", "deferred ms", "with voxel GI ms", "GI adds ms"});
  for (auto [w, h] : o.quick ? std::vector<std::pair<int, int>>{{1280, 720}} : std::vector<std::pair<int, int>>{{1280, 720}, {1920, 1080}, {3840, 2160}})
    for (int rays : {4, 8, 16})
      for (int dsv : {2, 4}) {
        if (o.quick && rays != 8) continue;
        Image img;
        img.resize(w, h);
        RenderTarget rt;
        rt.attach(img, {0, 0, w, h});
        Renderer3D r3d;
        Environment env;
        VoxelGIFrame fr;
        fr.grid = &grid128;
        fr.rsm = &rsm;
        GiParams p;
        p.rays = rays;
        p.downsample = dsv;
        fr.params = gi_params_sanitized(p);
        auto frame = [&](bool with) {
          LightingEnv le;
          le.lights.push_back(sun);
          le.environment = &env;
          le.gi = with ? &fr : nullptr;
          RasterOptions opt;
          opt.shade = ShadeMode::Deferred;
          r3d.begin(&rt, Mat4::look_at({0, 8, -22}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(50 * kDeg2Rad, w / (float)h, 0.1f, 200.0f), le, opt);
          r3d.clear(0xFF303030u);
          for (const DrawItem &it : sc.items) r3d.add(it);
          r3d.flush();
        };
        frame(true);
        const double plain = time_ms([&] { frame(false); }, 3), with = time_ms([&] { frame(true); }, 3);
        rep.row({strprintf("%dx%d", w, h), std::to_string(rays), dsv == 2 ? "Half" : "Quarter", f2(plain), f2(with), f2(with - plain)});
      }
  /* Realtime lightmaps (task 0016): every object reads a map instead of being traced per pixel. */
  {
    std::vector<BakeObject> objs;
    for (size_t i = 0; i < sc.items.size(); i++) {
      BakeObject bo;
      bo.id = sc.items[i].id;
      bo.mesh = sc.meshes[i];
      bo.model = sc.items[i].model;
      objs.push_back(bo);
    }
    RealtimeLightmaps rl;
    const double lay_ms = time_ms([&] { realtime_lightmap_layout(rl, objs, 2.0f, 1); }, 1);
    const double relay_ms = time_ms([&] { realtime_lightmap_layout(rl, objs, 2.0f, 2); }, 1);  // UVs cached: objects moved
    GiParams p;
    p.rays = 8;
    p.downsample = 4;
    p = gi_params_sanitized(p);
    Environment env;
    uint64_t gk = 10;
    const double pass_ms = time_ms([&] {
      rl.gather_key = 0;
      while (!realtime_lightmap_update(rl, grid128, &rsm, env, p, ++gk, 1u << 30)) {}
    }, 1);
    std::vector<DrawItem> mapped = sc.items;
    for (DrawItem &it : mapped) {
      auto e = rl.shown.entries.find(it.id);
      if (e == rl.shown.entries.end() || e->second.tri_uv.size() != it.mesh->tri_count() * 3) continue;
      it.rt_bounce = &rl.shown.bounce[(size_t)e->second.page];
      it.rt_sky = &rl.shown.sky[(size_t)e->second.page];
      it.rt_uv = &e->second.tri_uv;
    }
    Image img;
    img.resize(1920, 1080);
    RenderTarget rt;
    rt.attach(img, {0, 0, 1920, 1080});
    Renderer3D r3d;
    VoxelGIFrame fr;
    fr.grid = &grid128;
    fr.rsm = &rsm;
    fr.params = p;
    auto frame = [&](int mode) {  // 0 no GI, 1 per pixel, 2 realtime lightmaps
      LightingEnv le;
      le.lights.push_back(sun);
      le.environment = &env;
      le.gi = mode ? &fr : nullptr;
      RasterOptions opt;
      opt.shade = ShadeMode::Deferred;
      r3d.begin(&rt, Mat4::look_at({0, 8, -22}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(50 * kDeg2Rad, 16.0f / 9.0f, 0.1f, 200.0f), le, opt);
      r3d.clear(0xFF303030u);
      for (const DrawItem &it : mode == 2 ? mapped : sc.items) r3d.add(it);
      r3d.flush();
    };
    frame(2);
    const double f0 = time_ms([&] { frame(0); }, 3), f1 = time_ms([&] { frame(1); }, 3), f2v = time_ms([&] { frame(2); }, 3);
    rep.note(strprintf("Realtime lightmaps at 2 texels / m: %zu texels on %zu pages; layout %.1f ms (%.1f ms again with the UVs kept), a whole "
                       "pass %.1f ms (16 rays a texel).",
                       rl.texel_count(), rl.shown.bounce.size(), lay_ms, relay_ms, pass_ms));
    rep.note(strprintf("A 1080p deferred frame (8 rays, Quarter): %.2f ms without GI, %.2f ms traced per pixel (+%.2f), %.2f ms reading realtime "
                       "lightmaps (+%.2f): what an orbit costs.",
                       f0, f1, f1 - f0, f2v, f2v - f0));
  }
  /* Odd settings and grids never crash. */
  int problems = 0, runs = 0;
  uint32_t seed = 31;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
  const float odd[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0f, 0.0f, 1e9f, 1e-9f, 3.0f};
  for (int i = 0; i < (o.quick ? 40 : 200); i++) {
    GiParams p;
    p.rays = (int)(rnd() * 80) - 10;
    p.radius = odd[(int)(rnd() * 7) % 7];
    p.intensity = odd[(int)(rnd() * 7) % 7];
    p.downsample = (int)(rnd() * 10) - 2;
    p.specular_occlusion = odd[(int)(rnd() * 7) % 7];
    p = gi_params_sanitized(p);
    AABB b;
    b.add(Vec3(odd[(int)(rnd() * 7) % 7], 0, 0));
    b.add(Vec3(rnd() * 1e6f, odd[(int)(rnd() * 7) % 7], 1));
    VoxelGrid g;
    voxel_grid_fit(g, rnd() < 0.5f ? b : bounds, (int)(rnd() * 400));
    const GiSample s = voxel_gi_gather(g.valid() ? g : grid128, &rsm, Environment{}, Vec3(odd[(int)(rnd() * 7) % 7], 0.5f, 0), normalize(Vec3(0, 1, rnd())), p,
                                       (int)(rnd() * 100));
    if (!(s.sky >= 0.0f && s.sky <= 1.0f) || !(s.bounce.x >= 0.0f) || !std::isfinite(s.bounce.x + s.bounce.y + s.bounce.z)) problems++;
    runs++;
  }
  rep.note(strprintf("Odd settings, bounds and points (NaN / infinite / negative / huge): %d runs, %d problems (a problem: a crash or a sky ratio "
                     "outside 0..1 or a non-finite bounce)",
                     runs, problems));
}

/* Probe volumes (task 0014): placement, bake, live updates and per-pixel sampling. */
static void probe_file_damage_row(Report &rep, const ProbeVolumeData &d) {
/* A saved ProbeVolume.bin cut at every point of its header and corrupted 150 ways: refused, or loaded and safe to
 * sample (task 0177: the unit test keeps every 8th cut and 30 corruptions). */
  std::error_code tmp_ec;
  const std::string path = (std::filesystem::temp_directory_path(tmp_ec) / "blendity_stress_probes.bin").string();
  std::string err, good;
  if (d.save(path, err) && fs::read_file(path, good) && good.size() > 200) {
    ProbeVolumeData x;
    int accepted = 0, cuts = 0, loaded = 0, refused = 0, bad_samples = 0;
    ScopedTimer t;
    for (size_t len = 1; len < good.size(); len += (len < 400 ? 1 : 997)) {
      fs::write_file(path, good.substr(0, len));
      cuts++;
      if (x.load(path, err)) accepted++;
    }
    uint32_t rng = 31u;
    auto f01 = [&] { rng = rng * 1664525u + 1013904223u; return (rng >> 8) * (1.0f / 16777216.0f); };
    for (int i = 0; i < 150; i++) {
      std::string bad = good;
      for (int k = 0; k < 1 + (i % 4); k++) bad[(size_t)(f01() * (float)(bad.size() - 1))] = (char)(int)(f01() * 255.0f);
      fs::write_file(path, bad);
      if (!x.load(path, err)) {
        refused++;
        continue;
      }
      loaded++;
      for (int k = 0; k < 40; k++) {
        Vec3 o;
        const Vec3 p(f01() * 12.0f - 6.0f, f01() * 7.0f - 3.0f, f01() * 12.0f - 6.0f);
        if (x.sample(p, Vec3(0, 1, 0), Vec3(0.3f), k & 1, o) && !std::isfinite(o.x + o.y + o.z)) bad_samples++;
      }
    }
    rep.table({"damaged ProbeVolume.bin", "truncations", "accepted", "corruptions refused", "loaded and sampled", "bad samples", "ms"});
    rep.row({format_bytes(good.size()), std::to_string(cuts), std::to_string(accepted), std::to_string(refused), std::to_string(loaded), std::to_string(bad_samples), f1(t.ms())});
    std::remove(path.c_str());
  }
}

static void test_probes(Report &rep, const Options &o) {
  rep.title("Probe volumes (Adaptive Probe Volume style)",
            "Spheres and cubes on a 40 m floor under the sky with a Baked sun; probes 1 m apart near geometry, up to 27 m in open space.");
  CfScene sc;
  auto white = make_material("White", {0.8f, 0.8f, 0.8f});
  sc.add(primitives::plane(40.0f), Mat4::identity(), 1, white);
  auto sphere = primitives::uv_sphere(0.5f, 24, 12);
  auto cube = primitives::cube();
  const int count = o.quick ? 32 : 128;
  for (int i = 0; i < count; i++)
    sc.add(i % 2 ? sphere : cube, Mat4::translate({(i % 12 - 6) * 2.5f, 0.5f, (i / 12 - 6) * 2.5f}), (uint32_t)i + 2, white);
  sc.seal();
  std::vector<AABB> tris;
  AABB vol;
  std::vector<PTObject> objs;
  for (const DrawItem &it : sc.items) {
    const RenderMesh &rm = *it.mesh;
    for (size_t k = 0; k < rm.tri_count(); k++) {
      AABB b;
      for (int c = 0; c < 3; c++) b.add(it.model.point(rm.positions[rm.indices[k * 3 + c]]));
      tris.push_back(b);
      vol.add(b.min), vol.add(b.max);
    }
    objs.push_back({&rm, it.model, it.materials});
  }
  vol.min = vol.min - Vec3(1.0f), vol.max = vol.max + Vec3(4.0f);
  ProbeVolumeData d;
  const double place_ms = time_ms([&] { probe_place(d, vol, tris, 1.0f, 27.0f); });
  BakeLight sun;
  sun.light.direction = normalize(Vec3(-0.4f, -1.0f, 0.3f));
  sun.mode = 2;
  PathTracer pt;
  PTSettings ps;
  ps.max_bounces = 1;
  ps.denoise = false;
  pt.set_settings(ps);
  Environment env;
  pt.build(objs, {sun.light}, env);
  const double validate_ms = time_ms([&] { probe_validate(d, pt, 64); });
  const double bake_ms = time_ms([&] { probe_bake(d, pt, {sun}, 64, 2); });
  size_t invalid = 0;
  for (uint8_t v : d.valid) invalid += !v;
  rep.table({"probes", "bricks", "inside geometry", "place ms", "validate ms", "bake ms (64 rays)", "bytes per probe"});
  rep.row({std::to_string(d.probe_count()), std::to_string(d.bricks.size()), std::to_string(invalid), f2(place_ms), f2(validate_ms), f2(bake_ms),
           std::to_string(sizeof(Vec3) + 1 + 2 * sizeof(ProbeCube) + 1)});
  /* The same volume with nothing in it: the count follows the geometry, not the size. */
  ProbeVolumeData empty_d;
  probe_place(empty_d, vol, {}, 1.0f, 27.0f);
  rep.note(strprintf("The same volume without geometry: %zu probes (with geometry: %zu).", empty_d.probe_count(), d.probe_count()));
  /* Live updates through voxel GI. */
  VoxelGrid g;
  voxel_grid_fit(g, vol, 128);
  std::vector<std::vector<VoxelSpan>> spans(sc.items.size());
  std::vector<const std::vector<VoxelSpan> *> ptrs;
  for (size_t i = 0; i < sc.items.size(); i++) voxelize_mesh(g, *sc.items[i].mesh, sc.items[i].model, spans[i]), ptrs.push_back(&spans[i]);
  voxel_grid_build(g, ptrs);
  GiParams prm = gi_params_sanitized(GiParams{});
  const size_t slice = std::min<size_t>(4096, d.probe_count());
  const double live_ms = time_ms([&] { probe_live_update(d, g, nullptr, env, prm, 0, slice); }, 3);
  rep.note(strprintf("Live update by voxel GI: %.2f ms for a slice of %zu probes (six gathers each); the whole volume in %zu frames.", live_ms, slice,
                     (d.probe_count() + slice - 1) / std::max<size_t>(1, slice)));
  /* One sample's cost, single-threaded, along rows of neighbouring points (2 cm apart, as pixels arrive):
   * the brick lookup alone, then the whole sample with the caller's brick hint. */
  {
    const int N = o.quick ? 200000 : 1000000;
    std::vector<Vec3> rows((size_t)N);
    for (int i = 0; i < N; i++) rows[(size_t)i] = Vec3(-18.0f + 0.02f * (i % 1800), 0.3f, -18.0f + 0.02f * (i / 1800));
    double sink = 0;
    ScopedTimer tf;
    for (const Vec3 &q : rows) sink += d.find_brick(q);
    const double ns_find = tf.ms() * 1e6 / N;
    int hint = -1;
    Vec3 out;
    ScopedTimer ts;
    for (const Vec3 &q : rows) sink += d.sample(q, Vec3(0, 1, 0), Vec3(0.3f), false, out, true, &hint) ? out.x : 0.0f;
    rep.note(strprintf("One sample, 1 thread: brick lookup %.0f ns; a whole sample with leak reduction %.0f ns (checksum %.0f).", ns_find,
                       ts.ms() * 1e6 / N, sink));
  }
  /* Sampling per pixel: a 1080p deferred frame with every object probe-lit, against none. */
  {
    Image img;
    img.resize(1920, 1080);
    RenderTarget rt;
    rt.attach(img, {0, 0, 1920, 1080});
    Renderer3D r3d;
    ProbeFrame pf;
    pf.data = &d;
    auto frame = [&](bool probes) {
      LightingEnv le;
      le.lights.push_back(sun.light);
      le.environment = &env;
      le.probes = probes ? &pf : nullptr;
      RasterOptions opt;
      opt.shade = ShadeMode::Deferred;
      r3d.begin(&rt, Mat4::look_at({0, 8, -22}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(50 * kDeg2Rad, 16.0f / 9.0f, 0.1f, 200.0f), le, opt);
      r3d.clear(0xFF303030u);
      for (DrawItem it : sc.items) {
        it.use_probes = true;
        r3d.add(it);
      }
      r3d.flush();
    };
    frame(true);
    const double plain = time_ms([&] { frame(false); }, 3), with = time_ms([&] { frame(true); }, 3);
    pf.quad_reuse = false;
    const double every = time_ms([&] { frame(true); }, 3);
    rep.note(strprintf("Deferred shading at 1080p: %.2f ms without probes, %.2f ms with every object probe-lit (one sample per 2 x 2 pixels; "
                       "%.2f ms sampling every pixel).", plain, with, every));
  }
  /* Odd settings never crash. */
  int problems = 0, runs = 0;
  uint32_t seed = 13;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
  const float odd[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0f, 0.0f, 1e9f, 1e-6f, 2.0f};
  for (int i = 0; i < (o.quick ? 20 : 100); i++) {
    ProbeVolumeData x;
    AABB b = vol;
    if (rnd() < 0.3f) b.max = b.min;  // zero size
    if (rnd() < 0.2f) b.max.x = odd[(int)(rnd() * 7) % 7];
    probe_place(x, b, tris, odd[(int)(rnd() * 7) % 7], odd[(int)(rnd() * 7) % 7], 100000);
    Vec3 out;
    const bool ok = x.sample(Vec3(rnd() * 40 - 20, rnd() * 4, rnd() * 40 - 20), normalize(Vec3(rnd() - 0.5f, 1, rnd() - 0.5f)), Vec3(0.3f), false, out);
    if (x.probe_count() > 100000 + 64 || (ok && !std::isfinite(out.x + out.y + out.z))) problems++;
    runs++;
  }
  rep.note(strprintf("Odd volumes and spacings (NaN / infinite / negative / zero / huge): %d runs, %d problems.", runs, problems));
  probe_file_damage_row(rep, d);
}

/* Baked lighting (task 0012): what a bake costs as the scene grows, and what a lightmap costs to shade. */
/* A BakeObject with its fields set by name (task 0178: a positional initialiser had been giving want_lightmap the 0
 * meant for the hash since the field came, and the bake rows baked nothing). */
static BakeObject bake_object(uint64_t id, MeshPtr mesh, const Mat4 &model, const std::vector<MaterialPtr> &materials, float scale = 1.0f, bool generate_uvs = true) {
  BakeObject o;
  o.id = id;
  o.mesh = mesh;
  o.model = model;
  o.materials = materials;
  o.scale = scale;
  o.generate_uvs = generate_uvs;
  return o;
}

static void test_bake(Report &rep, const Options &o) {
  rep.title("Baked lighting (Generate Lighting)",
            "Static spheres and cubes on a floor under the sky with a Baked sun, Lightmap Resolution 10, 64 indirect samples, "
            "2 bounces; then random odd settings.");
  rep.table({"static objects", "texels", "lightmaps", "bake s", "texels/s", "Mrays/s", "filter + dilate ms"});
  std::vector<int> counts = o.quick ? std::vector<int>{10, 100} : std::vector<int>{10, 100, 1000};
  for (int n : counts) {
    std::vector<MeshPtr> keep;
    std::vector<BakeObject> objs;
    auto floor = primitives::plane(std::max(10.0f, std::sqrt((float)n) * 3.0f));
    keep.push_back(floor);
    std::vector<MaterialPtr> white = {make_material("White", {0.8f, 0.8f, 0.8f})};
    objs.push_back(bake_object(1, floor, Mat4::identity(), white));
    const int side = (int)std::ceil(std::sqrt((double)n));
    auto sphere = primitives::uv_sphere(0.5f, 24, 12);
    auto cube = primitives::cube();
    for (int i = 0; i < n; i++) {
      const float x = (i % side - side * 0.5f) * 2.5f, z = (i / side - side * 0.5f) * 2.5f;
      objs.push_back(bake_object((uint64_t)i + 2, i % 2 ? sphere : cube, Mat4::translate({x, 0.5f, z}), white));
    }
    BakeLight sun;
    sun.light.direction = normalize(Vec3(-0.4f, -1.0f, 0.3f));
    sun.mode = 2;
    sun.id = 999999;
    Environment env;
    env.mode = Environment::Gradient;
    BakeSettings bs;
    bs.texels_per_unit = 10.0f;
    bs.indirect_samples = 64;
    bs.bounces = 2;
    bs.max_size = 1024;
    Lightmapper lm;
    ScopedTimer t;
    lm.begin(objs, {sun}, env, bs);
    while (!lm.step(1e9)) {
    }
    const double s = t.ms() / 1000.0;
    const LightingData d = lm.take_result();
    rep.row({std::to_string(n), std::to_string(lm.texel_count()), std::to_string(d.pages.size()), f2(s), f1(lm.texel_count() / std::max(1e-6, s)),
             f2(lm.rays() / std::max(1e-6, s) / 1e6), f2(lm.finish_ms())});
  }
  /* Shading cost: the same 1080p render with and without lightmaps on every object. */
  {
    std::vector<BakeObject> objs;
    auto sphere = primitives::uv_sphere(0.5f, 32, 16);
    auto floor = primitives::plane(20.0f);
    std::vector<MaterialPtr> white = {make_material("White", {0.8f, 0.8f, 0.8f})};
    objs.push_back(bake_object(1, floor, Mat4::identity(), white));
    for (int i = 0; i < 64; i++) objs.push_back(bake_object((uint64_t)i + 2, sphere, Mat4::translate({(i % 8 - 4) * 1.5f, 0.5f, (i / 8 - 4) * 1.5f}), white));
    Lightmapper lm;
    BakeSettings bs;
    bs.texels_per_unit = 8.0f;
    bs.indirect_samples = 16;
    lm.begin(objs, {}, Environment{}, bs);
    while (!lm.step(1e9)) {
    }
    const LightingData d = lm.take_result();
    Image img;
    img.resize(1920, 1080);
    RenderTarget rt;
    rt.attach(img, {0, 0, 1920, 1080});
    Renderer3D r3d;
    const Mat4 v = Mat4::look_at({0, 6, -14}, {0, 0, 0}, {0, 1, 0}), p = Mat4::perspective(50 * kDeg2Rad, 16.0f / 9.0f, 0.1f, 200.0f);
    auto frame = [&](bool lightmaps) {
      LightingEnv env;
      RenderLight sun;
      sun.direction = normalize(Vec3(-0.4f, -1.0f, 0.3f));
      env.lights.push_back(sun);
      RasterOptions opt;
      opt.shade = ShadeMode::Deferred;
      r3d.begin(&rt, v, p, env, opt);
      r3d.clear(0xFF303030u);
      for (const BakeObject &o : objs) {
        DrawItem it;
        it.mesh = &o.mesh->render_mesh();
        it.model = o.model;
        it.materials = &o.materials;
        it.id = (uint32_t)o.id;
        auto e = d.entries.find(o.id);
        if (lightmaps && e != d.entries.end()) it.lightmap = &d.pages[(size_t)e->second.page], it.lightmap_uv = &e->second.tri_uv;
        r3d.add(it);
      }
      r3d.flush();
      return r3d.stats().ms_shade;
    };
    frame(true);
    double plain = 0, lit = 0;
    for (int i = 0; i < 3; i++) plain += frame(false), lit += frame(true);
    rep.note(strprintf("Deferred shading at 1080p, 65 objects: %.2f ms without lightmaps, %.2f ms with (bilinear lookup per pixel).", plain / 3, lit / 3));
  }
  /* Odd settings never crash and keep the result well formed. */
  int problems = 0, runs = 0;
  uint32_t seed = 77;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
  const float odd[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0f, 0.0f, 1e9f, 0.5f};
  auto cube = primitives::cube();
  auto empty = std::make_shared<Mesh>();
  for (int i = 0; i < (o.quick ? 8 : 30); i++) {
    BakeSettings bs;
    bs.texels_per_unit = odd[(int)(rnd() * 6) % 6];
    bs.max_size = (int)(rnd() * 20000) - 100;
    bs.padding = (int)(rnd() * 100) - 10;
    bs.indirect_samples = (int)(rnd() * 8);
    bs.direct_samples = (int)(rnd() * 8);
    bs.bounces = (int)(rnd() * 30) - 5;
    bs.indirect_intensity = odd[(int)(rnd() * 6) % 6];
    if (std::isfinite(bs.texels_per_unit) && bs.texels_per_unit > 50.0f) bs.texels_per_unit = 50.0f;  // keep the run short
    std::vector<MaterialPtr> none;
    std::vector<BakeObject> objs = {bake_object(1, cube, Mat4::identity(), none, odd[(int)(rnd() * 6) % 6], rnd() < 0.5f),
                                    bake_object(2, empty, Mat4::identity(), none)};
    Lightmapper lm;
    lm.begin(objs, {}, Environment{}, bs);
    int guard = 0;
    while (!lm.step(50.0) && ++guard < 100000) {
    }
    const LightingData d = lm.take_result();
    for (const Lightmap &p : d.pages)
      for (const Vec3 &t : p.texels)
        if (!std::isfinite(t.x) || !std::isfinite(t.y) || !std::isfinite(t.z) || t.x < 0 || t.y < 0 || t.z < 0) {
          problems++;
          break;
        }
    runs++;
  }
  rep.note(strprintf("Odd settings (NaN / infinite / negative / huge resolution, padding, samples, bounces, scale; an empty mesh): %d runs, %d problems",
                     runs, problems));
}

/* Round 445 (task 0421): each subsystem's bytes, "name 12.3 MB, ...", and what the process holds that no account names. */
static std::string soak_accounts(const Editor &ed) {
  std::string s;
  double named = 0.0;
  for (const Editor::MemoryAccount &a : ed.memory_accounts()) {
    const double mb = (double)a.bytes / 1048576.0;
    named += mb;
    s += strprintf("%s%s %.1f MB", s.empty() ? "" : ", ", a.name, mb);
  }
  const double ws = (double)sys::working_set_bytes() / 1048576.0;
  return s + strprintf(", unaccounted %.1f MB", ws - named);
}

/* Round 433: a soak's frame that grew the process by more than 20 MB (round 445: was 100), printed with that frame's events - what to
 * replay (the same seed) to find which window or job took the memory. */
static void report_soak_jump(Editor &ed, int frame, const std::vector<platform::Event> &ev, double &prev_mb) {
  const double mb = (double)sys::working_set_bytes() / 1048576.0;
  const double grew = mb - prev_mb;
  prev_mb = mb;
  if (grew < 20.0 || frame == 0) return;
  std::printf("soak: frame %d grew the working set by %.0f MB to %.0f MB (%s); edit mode %d; jobs:", frame, grew, mb, soak_accounts(ed).c_str(), (int)ed.in_edit_mode());
  for (const Editor::JobView &j : ed.jobs_for_test()) std::printf(" [%s]", j.label.c_str());
  std::printf("; %s; its events:", ed.perf_status_text().c_str());
  for (const platform::Event &e : ev) std::printf(" [type %d button %d key %d mods %d at %d,%d]", (int)e.type, e.button, e.key, e.mods, e.x, e.y);
  std::printf("\n");
  std::fflush(stdout);
}

static void test_fuzz(Report &rep, const Options &o) {
  rep.title("Editor robustness: random input fuzzing",
            "Random clicks, drags, wheel and key presses across the whole window (monkey testing).");
  rep.table({"frames", "events", "objects at end", "avg frame ms", "result"});
  Editor ed;
  /* BLENDITY_FUZZ_TRACE=1 prints every frame's events and the editor log, to
   * replay a crash the fuzzer finds. */
  const bool trace = std::getenv("BLENDITY_FUZZ_TRACE") != nullptr;
  Log::echo_stdout = trace;
  ed.init_headless(1280, 720);
  /* Verify mode: every picture a render cache would reuse is rendered anyway and compared (ADR 0009). */
  ed.set_render_cache_verify(true);
  uint32_t seed = std::getenv("BLENDITY_FUZZ_SEED") ? (uint32_t)std::strtoul(std::getenv("BLENDITY_FUZZ_SEED"), nullptr, 10) : 12345u;
  auto rnd = [&](int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 8) % (uint32_t)n); };
  int frames = o.quick ? 1500 : 6000, events = 0;
  /* Round 433: BLENDITY_FUZZ_MINUTES=N - a soak: fuzzing for N minutes, the process's memory printed each minute
   * ("soak: minute M ...") and the growth from the first minute to the last in the report. */
  const double soak_min = std::getenv("BLENDITY_FUZZ_MINUTES") ? std::atof(std::getenv("BLENDITY_FUZZ_MINUTES")) : 0.0;
  if (soak_min > 0.0) frames = std::numeric_limits<int>::max();
  double next_sample = 60000.0, first_mb = 0.0, last_mb = 0.0, step_mb = 0.0;
  std::string soak_end;  // (round 445: what each subsystem held when the soak ended)
  int mx = 640, my = 360;
  bool down[3] = {};
  ScopedTimer t;
  for (int f = 0; f < frames; f++) {
    if (soak_min > 0.0 && t.ms() >= next_sample) {
      last_mb = (double)sys::working_set_bytes() / 1048576.0;
      if (first_mb == 0.0) first_mb = last_mb;
      std::printf("soak: minute %.0f, %d frames, working set %.1f MB, peak %.1f MB, %zu objects (%.1f MB), undo %zu steps %.1f MB, "
                  "textures %.1f MB\n",
                  next_sample / 60000.0, f, last_mb, (double)sys::peak_working_set_bytes() / 1048576.0, ed.scene().object_count(),
                  (double)ed.scene().memory_bytes() / 1048576.0, ed.undo_steps_for_test(), (double)ed.undo_bytes() / 1048576.0,
                  (double)texture_cache_bytes() / 1048576.0);
      std::printf("soak: minute %.0f holds: %s\n", next_sample / 60000.0, soak_accounts(ed).c_str());
      std::fflush(stdout);
      next_sample += 60000.0;
    }
    if (soak_min > 0.0 && t.ms() >= soak_min * 60000.0) {  // (on time, not at the next whole minute)
      last_mb = (double)sys::working_set_bytes() / 1048576.0;
      if (first_mb == 0.0) first_mb = last_mb;
      soak_end = soak_accounts(ed);
      frames = f;
      break;
    }
    std::vector<platform::Event> ev;
    int k = rnd(4);
    for (int i = 0; i < k; i++) {
      platform::Event e;
      int r = rnd(100);
      if (r < 40) {
        e.type = platform::EventType::MouseMove;
        mx = std::max(0, std::min(1279, mx + rnd(161) - 80));
        my = std::max(0, std::min(719, my + rnd(161) - 80));
      }
      else if (r < 65) {
        e.button = rnd(10) < 7 ? 0 : rnd(3);
        e.type = down[e.button] ? platform::EventType::MouseUp : platform::EventType::MouseDown;
        down[e.button] = !down[e.button];
      }
      else if (r < 75) {
        e.type = platform::EventType::Wheel;
        e.wheel_y = (float)(rnd(3) - 1);
      }
      else if (r < 92) {
        /* Keys, but never Ctrl+S / F12 (no files written during fuzzing). */
        static const int keys[] = {platform::KEY_W, platform::KEY_E, platform::KEY_R, platform::KEY_Q, platform::KEY_F,
                                   platform::KEY_TAB, platform::KEY_DELETE, platform::KEY_1, platform::KEY_3,
                                   platform::KEY_ESCAPE, platform::KEY_ENTER, platform::KEY_A, platform::KEY_D,
                                   platform::KEY_Z, platform::KEY_Y, platform::KEY_P, platform::KEY_LEFT, platform::KEY_DOWN,
                                   /* phase 2: edge mode, proportional, merge, normals, UV Editor, render window */
                                   platform::KEY_2, platform::KEY_O, platform::KEY_M, platform::KEY_N, platform::KEY_U,
                                   platform::KEY_L, platform::KEY_9, platform::KEY_F11, platform::KEY_I,
                                   /* phase 7: modal G / S, axis X, bevel B, triangulate T */
                                   platform::KEY_G, platform::KEY_X, platform::KEY_S, platform::KEY_B, platform::KEY_T};
        e.type = platform::EventType::KeyDown;
        e.key = keys[rnd(sizeof(keys) / sizeof(keys[0]))];
        int mods = rnd(10);
        e.mods = mods == 0 ? platform::MOD_CTRL : (mods == 1 ? platform::MOD_ALT : (mods == 2 ? platform::MOD_SHIFT : 0));
        if (e.mods == platform::MOD_CTRL && (e.key == platform::KEY_S)) e.mods = 0;
        ev.push_back(e);
        e.type = platform::EventType::KeyUp;
      }
      else {
        e.type = platform::EventType::Text;
        e.codepoint = 'a' + rnd(26);
      }
      e.x = mx;
      e.y = my;
      ev.push_back(e);
    }
    events += (int)ev.size();
    if (trace) {
      std::fprintf(stderr, "frame %d:", f);
      for (auto &e : ev) std::fprintf(stderr, " [t%d b%d k%d m%d %d,%d]", (int)e.type, e.button, e.key, e.mods, e.x, e.y);
      std::fprintf(stderr, "\n");
      std::fflush(stderr);
    }
    ed.step_frame_headless(ev);
    if (soak_min > 0.0) report_soak_jump(ed, f, ev, step_mb);
  }
  double avg = t.ms() / std::max(1, frames);
  Log::echo_stdout = true;
  if (soak_min > 0.0)
    rep.note(strprintf("Soak (BLENDITY_FUZZ_MINUTES=%g): the working set %.1f MB after the first minute, %.1f MB at the end (%+.1f MB)", soak_min, first_mb, last_mb,
                       last_mb - first_mb));
  if (soak_min > 0.0) rep.note("Soak holds at the end (round 445): " + soak_end);
  const uint64_t stale = ed.frame_profile_totals().cache_mismatches;
  /* Round 435 (ADR 0115): the change counter checked every frame - a miss is a UI path that writes past every funnel. */
  const uint64_t missed = ed.scene_hash_misses_for_test();
  rep.row({std::to_string(frames), std::to_string(events), std::to_string(ed.scene().object_count()), f2(avg),
           strprintf("no crash, %llu stale pictures, %llu changes the counter missed", (unsigned long long)stale, (unsigned long long)missed)});
}

static void test_memory(Report &rep, const Options &o) {
  rep.title("Memory footprint", "Approximate bytes per element (Scene::memory_bytes / Mesh::memory_bytes).");
  rep.table({"item", "bytes"});
  Scene s;
  for (int i = 0; i < 10000; i++) s.create("GameObject");
  rep.row({"empty GameObject", f1(s.memory_bytes() / 10000.0)});
  Scene s2 = make_grid_scene(10000, primitives::cube());
  rep.row({"GameObject + MeshFilter + MeshRenderer (shared mesh)", f1(s2.memory_bytes() / 10000.0)});
  Mesh m = *primitives::cube();
  for (int i = 0; i < 6; i++) m = meshops::subdivide_simple(m);
  m.render_mesh();
  rep.row({"mesh vertex (incl. render cache)", f1(m.memory_bytes() / (double)m.vert_count())});
  /* Task 0050: the process on an 8 GB machine. The editor at 1600 x 1000 with the stress scene of editor_render
   * (200 icospheres, two views) plus 10,000 cubes, after 30 frames and 30 moves (each an undo step). */
  {
    Editor ed;
    Log::echo_stdout = false;
    ed.init_headless(1600, 1000);
    if (!o.quality.empty()) ed.command("quality " + o.quality);
    ed.command("layout 2 by 3");
    ed.command("stress 200 Icosphere");
    ed.command("stress 10000 Cube");
    for (int k = 0; k < 30; k++) ed.step_frame_headless();
    GameObject *mover = ed.scene().find_by_name("Icosphere");
    for (int k = 0; k < 30; k++) {
      if (mover) mover->set_local_position({0.1f * k, 1.0f, 0.0f});
      ed.mark_changed_for_test("move");
      ed.step_frame_headless();
    }
    Log::echo_stdout = true;
    const double now = sys::working_set_bytes() / (1024.0 * 1024.0), peak = sys::peak_working_set_bytes() / (1024.0 * 1024.0);
    rep.row({"process working set now / peak (MB), editor + 10,200 objects", strprintf("%.0f / %.0f", now, peak)});
    rep.note(strprintf("Task 0050's target: the editor's peak working set under 3 GB on the minimum machine's scenes: %.0f MB: %s; undo holds %zu steps, "
                       "%.1f MB of its own; the texture cache %.1f MB (budget %.0f MB)",
                       peak, peak < 3072.0 ? "met" : "NOT MET", ed.undo_steps_for_test(), ed.undo_bytes() / (1024.0 * 1024.0),
                       texture_cache_bytes() / (1024.0 * 1024.0), texture_cache_budget() / (1024.0 * 1024.0)));
  }
}

/* ------------------------------------------------- phase 2: render / UV / modeling */

/* Procedural textures (task 0027): what a big stack costs, and every layer field fuzzed. */
static void test_textures(Report &rep, const Options &o) {
  rep.title("Procedural textures: a stack's cost, and odd settings",
            "A Bricks preset plus Noise, Blur, Levels, Warp, Edge Wear, Height AO and Hue / Saturation (8 layers), evaluated to the four outputs.");
  rep.table({"size", "layers", "evaluate + outputs ms", "Mtexels / s"});
  for (int size : o.quick ? std::vector<int>{256} : std::vector<int>{256, 1024}) {
    ProceduralTexture t;
    apply_texture_preset(t, "Bricks");  // Brick, Noise, Edge Wear
    t.add("Blur");
    t.add("Levels");
    t.add("Warp");
    t.add("Height AO");
    t.add("Hue / Saturation");
    t.width = t.height = size;
    const double ms = time_ms([&] {
      TexPlanes p;
      t.evaluate(p);
      for (int k = 0; k < 4; k++) (void)t.output(k, p);
    }, o.quick ? 1 : 3);
    rep.row({std::to_string(size), std::to_string(t.layers.size()), f2(ms), f1((double)size * size / ms / 1000.0)});
    if (size == 1024) rep.note(strprintf("1024 x 1024, 8 layers: %.0f ms (task 0027's target: under 150 ms) %s", ms, ms < 150.0 ? "met" : "NOT MET"));
  }
  rep.note(strprintf("%d threads (JobSystem).", JobSystem::global().thread_count()));
  /* Live shading (task 0031): a point of a stack evaluated directly, one thread, and the albedo plus the normal
   * (four more points) as a close-up pixel needs them. */
  {
    rep.table({"live point evaluation (1 thread)", "layers", "ns / point", "with the normal ns"});
    for (int which = 0; which < 2; which++) {
      ProceduralTexture t;
      apply_texture_preset(t, "Bricks");
      if (which == 1) {
        t.add("Blur");
        t.add("Levels");
        t.add("Warp");
        t.add("Height AO");
        t.add("Hue / Saturation");
      }
      t.width = t.height = 1024;
      TexPlanes pl;
      std::vector<LayerAux> aux;
      t.evaluate(pl, &aux);
      const LiveTexture live(t, std::move(aux), pl.w, pl.h);
      const int N = o.quick ? 100000 : 400000;
      double sink = 0;
      const double a = time_ms([&] {
        for (int i = 0; i < N; i++) sink += live.at((i % 997) * 0.001003f, (i / 997) * 0.0017f).height;
      });
      const double b = time_ms([&] {
        for (int i = 0; i < N / 4; i++) sink += live.at((i % 997) * 0.001003f, (i / 997) * 0.0017f).height + live.normal((i % 997) * 0.001003f, (i / 997) * 0.0017f).z;
      });
      rep.row({which ? "Bricks + 5 filters" : "Bricks preset", std::to_string(t.layers.size()), f1(a * 1e6 / N), f1(b * 1e6 / (N / 4))});
      if (which == 0) rep.note(strprintf("Task 0031's target: the Bricks preset under 1 us a point: %s. (checksum %.1f)", a * 1e6 / N < 1000.0 ? "met" : "NOT MET", sink));
    }
  }
  /* A close-up view: a quad with the Bricks texture filling a 1920 x 1080 deferred frame, its texels larger
   * than the pixels, with Live Shading and without (the image). */
  {
    ProceduralTexture t;
    apply_texture_preset(t, "Bricks");
    t.width = t.height = 256;
    TexPlanes pl;
    std::vector<LayerAux> aux;
    t.evaluate(pl, &aux);
    auto live = std::make_shared<const LiveTexture>(t, std::move(aux), pl.w, pl.h);
    auto img = std::make_shared<Texture>();
    img->build(t.output(0, pl), true);
    auto nmap = std::make_shared<Texture>();
    nmap->build(t.output(1, pl), false);
    auto quad = primitives::quad(2.0f);
    rep.table({"close-up 1080p frame (deferred)", "ms", "vs the image"});
    double base = 0;
    for (int mode = 0; mode < 2; mode++) {
      /* The material's resolved maps set by hand (no asset file in the stress project). */
      MaterialPtr m = make_material("bricks", Vec3(1.0f));
      Material::Resolved &rs = const_cast<Material::Resolved &>(m->textures());
      rs.base = img;
      rs.normal = nmap;
      if (mode == 1) {
        rs.live[0] = live;
        rs.live_output[0] = 0;
        rs.live[3] = live;
        rs.live_output[3] = 1;
      }
      std::vector<MaterialPtr> mats = {m};
      Image fb;
      fb.resize(1920, 1080);
      RenderTarget rt;
      rt.attach(fb, {0, 0, 1920, 1080});
      Renderer3D r;
      RasterOptions opt;
      opt.shade = ShadeMode::Deferred;
      LightingEnv env;
      env.camera_pos = {0, 0, -0.4f};
      const double ms = time_ms([&] {
        r.begin(&rt, Mat4::look_at(env.camera_pos, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(60 * kDeg2Rad, 16.0f / 9, 0.01f, 10), env, opt);
        r.clear(0xFF000000);
        DrawItem it;
        it.mesh = &quad->render_mesh_tangents();
        it.materials = &mats;
        it.double_sided = true;
        r.add(it);
        r.flush();
      }, o.quick ? 1 : 3);
      if (mode == 0) base = ms;
      rep.row({mode ? "Live Shading" : "the image (Live Shading off)", f2(ms), f2(ms / std::max(1e-9, base)) + "x"});
      if (mode == 1) rep.note(strprintf("Task 0031's target: a close-up with Live Shading under 2x the image's frame: %s.", ms < 2.0 * base ? "met" : "NOT MET"));
    }
  }
  /* Fuzz: every layer type with every field at NaN, infinity, huge and negative values, at 64 x 64. */
  struct Fuzz : Reflector {
    int which = 0, n = 0;
    bool all_fields() const override { return true; }
    float pick() {
      static const float vals[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1e30f, 1e30f, -5.0f, 0.0f, 1e-30f};
      return vals[(which + n++) % 7];
    }
    void field(const char *, float &v, float, float, float) override { v = pick(); }
    void field(const char *, int &v, int, int) override { v = (int)(n++ % 3 == 0 ? -1000000 : n % 3 == 1 ? 2000000000 : 0); }
    void field(const char *, bool &v) override { v = (n++ & 1) != 0; }
    void field(const char *, Vec3 &v) override { v = Vec3(pick(), pick(), pick()); }
    void color(const char *n_, Vec3 &v) override { field(n_, v); }
    void enumeration(const char *, int &v, const char *const *, int) override { v = (n++ % 2) ? 1000 : -7; }
    void text(const char *, std::string &) override {}
    void mesh(const char *, MeshPtr &) override {}
  };
  int runs = 0, problems = 0;
  for (const TextureLayerInfo &info : texture_layer_infos())
    for (int which = 0; which < 7; which++) {
      ProceduralTexture t;
      t.width = t.height = 64;
      TextureLayer *l = t.add(info.name);
      if (!l) continue;
      Fuzz f;
      f.which = which;
      l->reflect(f);
      l->opacity = which == 3 ? std::numeric_limits<float>::quiet_NaN() : 1.0f;
      TexPlanes p;
      std::vector<LayerAux> aux;
      t.evaluate(p, &aux);
      bool bad = p.w != 64 || p.h != 64;
      for (size_t i = 0; i < p.size() && !bad; i++)
        bad = !finite_bits(p.height[i]) || !finite_bits(p.albedo[i].x) || !finite_bits(p.rough[i]) || !finite_bits(p.mask[i]);
      const Bitmap nm = t.output(1, p);
      bad = bad || nm.width != 64 || nm.rgba8.size() != (size_t)64 * 64 * 4;
      /* The live point evaluation of the same stack (task 0031), at ordinary and odd points. */
      const LiveTexture live(t, std::move(aux), p.w, p.h);
      for (float u : {0.3f, -7.25f, 1e9f, std::numeric_limits<float>::quiet_NaN()}) {
        const TexPoint q = live.at(u, 0.6f);
        const Vec3 nn = live.normal(u, 0.6f);
        bad = bad || !finite_bits(q.height) || !finite_bits(q.albedo.x) || !finite_bits(q.rough) || !finite_bits(nn.x) || !finite_bits(nn.z);
      }
      runs++;
      problems += bad;
      if (bad) std::printf("  [textures] problem: %s with fuzz set %d\n", info.name.c_str(), which);
    }
  rep.note(strprintf("Odd settings (NaN / infinite / huge / negative fields on every layer type): %d runs, %d problems (a problem: a NaN plane or a wrong size).", runs, problems));
}

static void test_shading_cost(Report &rep, const Options &o) {
  rep.title("Shading: Gouraud vs deferred PBR vs deferred + sun shadows",
            "256 icospheres with a material at each resolution. Deferred shades each visible pixel once from the "
            "visibility buffer (EEVEE-like); shadows add a 2048^2 depth-only pass plus a 3x3 PCF lookup per pixel.");
  auto mesh = primitives::ico_sphere(0.5f, 3);
  Scene s = make_grid_scene(256, mesh, 1.3f);
  std::vector<MaterialPtr> mats = {make_material("bench", {0.7f, 0.5f, 0.3f})};
  rep.table({"resolution", "Gouraud ms", "deferred ms", "deferred+shadow ms", "shadow pass ms", "shade ms"});
  std::vector<std::pair<int, int>> res = {{640, 360}, {1280, 720}, {1920, 1080}};
  if (!o.quick) res.push_back({3840, 2160});
  for (auto [w, h] : res) {
    Bench3D b(w, h);
    std::vector<DrawItem> items;
    s.for_each([&](GameObject &g) {
      DrawItem it;
      it.mesh = &g.get<MeshFilter>()->mesh->render_mesh();
      it.model = g.world_matrix();
      it.id = (uint32_t)g.id;
      it.materials = &mats;
      items.push_back(it);
    });
    AABB bounds;
    for (auto &it : items) bounds.add(it.model.translation());
    bounds.min = bounds.min - Vec3(1.0f);
    bounds.max = bounds.max + Vec3(1.0f);
    ShadowMap sm;
    double shadow_ms = time_ms([&] { render_shadow_map(sm, items, b.env.lights[0].direction, bounds, 2048); }, 3);
    Vec3 eye{0, 12 * 0.9f, -12 * 1.1f};
    Mat4 v = Mat4::look_at(eye, {0, 0, 0}, {0, 1, 0});
    Mat4 p = Mat4::perspective(60 * kDeg2Rad, w / (float)h, 0.1f, 1000.0f);
    b.env.camera_pos = eye;
    double shade_ms = 0;
    auto frame = [&](ShadeMode mode, bool shadows) {
      RasterOptions opt;
      opt.shade = mode;
      LightingEnv env = b.env;
      if (shadows) { env.shadow = &sm; env.shadow_light = 0; }
      b.r3d.begin(&b.rt, v, p, env, opt);
      b.r3d.clear(0xFF303030);
      for (auto &it : items) b.r3d.add(it);
      b.r3d.flush();
      shade_ms = b.r3d.stats().ms_shade;
    };
    frame(ShadeMode::Deferred, true);  // warm-up
    double g = time_ms([&] { frame(ShadeMode::Gouraud, false); }, 3);
    double d = time_ms([&] { frame(ShadeMode::Deferred, false); }, 3);
    double ds = time_ms([&] { frame(ShadeMode::Deferred, true); }, 3);
    rep.row({strprintf("%dx%d", w, h), f2(g), f2(d), f2(ds), f2(shadow_ms), f2(shade_ms)});
  }
  rep.note("The editor re-renders the shadow map only when its casters, their materials or the light change (task 0011: update_shadow_map keeps two maps).");
  /* Task 0038: a Toon material's shading against PBR's, the same scene and frame (spec: at most +15 %). */
  {
    const int w = 1920, h = 1080;
    Bench3D b(w, h);
    std::vector<MaterialPtr> pbr = {make_material("pbr", {0.7f, 0.5f, 0.3f})}, toon = {make_material_preset("Toon")};
    auto items_for = [&](std::vector<MaterialPtr> &m) {
      std::vector<DrawItem> items;
      s.for_each([&](GameObject &g) {
        DrawItem it;
        it.mesh = &g.get<MeshFilter>()->mesh->render_mesh();
        it.model = g.world_matrix();
        it.id = (uint32_t)g.id;
        it.materials = &m;
        items.push_back(it);
      });
      return items;
    };
    const std::vector<DrawItem> ip = items_for(pbr), it2 = items_for(toon);
    Vec3 eye{0, 12 * 0.9f, -12 * 1.1f};
    const Mat4 v = Mat4::look_at(eye, {0, 0, 0}, {0, 1, 0}), p = Mat4::perspective(60 * kDeg2Rad, w / (float)h, 0.1f, 1000.0f);
    b.env.camera_pos = eye;
    auto shade = [&](const std::vector<DrawItem> &items) {
      double best = 1e30;
      for (int k = 0; k < 5; k++) {
        RasterOptions opt;
        opt.shade = ShadeMode::Deferred;
        b.r3d.begin(&b.rt, v, p, b.env, opt);
        b.r3d.clear(0xFF303030);
        for (auto &i : items) b.r3d.add(i);
        b.r3d.flush();
        if (k > 0) best = std::min(best, b.r3d.stats().ms_shade);  // the first warms up
      }
      return best;
    };
    const double sp = shade(ip), st = shade(it2);
    const int problems = st > sp * 1.15 + 0.05 ? 1 : 0;
    rep.table({"material (1920x1080, deferred)", "shade ms", "vs PBR", "problems"});
    rep.row({"PBR", f2(sp), "1.00", "0"});
    rep.row({"Toon (2 tones, rim, highlight)", f2(st), f2(st / std::max(1e-6, sp)), std::to_string(problems)});
    std::printf("  -> Toon shading: %.2f ms vs PBR %.2f ms (%+.0f %%), %d problems\n", st, sp, (st / std::max(1e-6, sp) - 1.0) * 100.0, problems);
  }
  /* View transforms: per-frame cost of turning scene light into display pixels. */
  rep.table({"view transform (1920x1080)", "ms / frame", "Mpix/s"});
  std::vector<Vec3> hdr((size_t)1920 * 1080);
  uint32_t rng = 3;
  for (Vec3 &c : hdr) {
    rng = rng * 1664525u + 1013904223u;
    float l = std::exp2(((rng >> 8) & 0xFFFF) / 65536.0f * 14.0f - 8.0f);
    c = Vec3(l, l * 0.7f, l * 0.4f);
  }
  std::vector<uint32_t> outpx(hdr.size());
  auto run_vt = [&](const std::string &name, ViewTransform vt) {
    to_display_pixel(hdr[0], vt, 0.0f);  // bakes an OpenColorIO LUT on first use
    double ms = time_ms([&] {
      JobSystem::global().parallel_for((int64_t)hdr.size(), 8192, [&](int64_t b, int64_t e) {
        for (int64_t i = b; i < e; i++) outpx[i] = to_display_pixel(hdr[i], vt, 0.0f);
      });
    }, 5);
    rep.row({name, f2(ms), f1(hdr.size() / ms / 1000.0)});
  };
  run_vt("Filmic (built-in curve)", ViewTransform::Filmic);
  if (colormanagement::available()) {
    for (const char *name : {"AgX", "Filmic", "Khronos PBR Neutral"}) {
      int v = colormanagement::view_index(name);
      if (v >= 0) run_vt(std::string(name) + " (OCIO 97^3 LUT)", (ViewTransform)((int)ViewTransform::OcioView + v));
    }
    /* The exact OpenColorIO CPU processor on the same frame, for comparison. */
    int agx = colormanagement::view_index("AgX");
    std::vector<float> in(hdr.size() * 3), out(hdr.size() * 3);
    for (size_t i = 0; i < hdr.size(); i++)
      for (int k = 0; k < 3; k++) in[i * 3 + k] = hdr[i][k];
    double ms = time_ms([&] {
      JobSystem::global().parallel_for((int64_t)hdr.size(), 65536, [&](int64_t b, int64_t e) {
        colormanagement::reference(agx, &in[b * 3], &out[b * 3], (size_t)(e - b));
      });
    }, 2);
    rep.row({"AgX (OCIO CPU processor, exact)", f2(ms), f1(hdr.size() / ms / 1000.0)});
  }

  /* Hand-written display kernels (display.cpp) on one thread, against the
   * per-pixel pow() version Blendity used before. All give identical sRGB. */
  rep.table({"Filmic encode, 1 thread", "ms / 1080p frame", "Mpix/s", "vs pow()"});
  auto pow_pixel = [](Vec3 c) {
    c = tonemap(c, ViewTransform::Filmic, 0.0f);
    auto q = [](float v) { return (uint32_t)std::clamp((int)(linear_to_srgb(saturate(v)) * 255.0f + 0.5f), 0, 255); };
    return 0xFF000000u | (q(c.x) << 16) | (q(c.y) << 8) | q(c.z);
  };
  double pow_ms = time_ms([&] {
    for (size_t i = 0; i < hdr.size(); i++) outpx[i] = pow_pixel(hdr[i]);
  }, 2);
  rep.row({"scalar, pow() per channel", f2(pow_ms), f1(hdr.size() / pow_ms / 1000.0), "1.00x"});
  for (display::Kernel k : {display::Kernel::Scalar, display::Kernel::SSE41, display::Kernel::AVX2}) {
    display::set_kernel(k);
    if (display::active_kernel() != k) continue;  // CPU lacks it
    double ms = time_ms([&] { display::encode_span(&hdr[0].x, outpx.data(), hdr.size(), ViewTransform::Filmic, 0.0f); }, 5);
    rep.row({std::string(display::kernel_name(k)) + ", sRGB table", f2(ms), f1(hdr.size() / ms / 1000.0), f2(pow_ms / ms) + "x"});
  }
  display::set_kernel(display::Kernel::Auto);
  double par_ms = time_ms([&] {
    JobSystem::global().parallel_for((int64_t)hdr.size(), 16384, [&](int64_t b, int64_t e) {
      display::encode_span(&hdr[b].x, outpx.data() + b, (size_t)(e - b), ViewTransform::Filmic, 0.0f);
    });
  }, 5);
  rep.row({std::string(display::kernel_name(display::active_kernel())) + ", all threads", f2(par_ms), f1(hdr.size() / par_ms / 1000.0),
           f2(pow_ms / par_ms) + "x"});
  rep.note("CPU: " + cpu::describe() + ". The sRGB table is correctly rounded for every float in [0, 1] (checked in the unit tests).");
  /* Axis materials (task 0029): a material's evaluation against an axis material's, on normals spread over every
   * direction (about half the points at a transition, so two parts each), UV-grid textures on both. */
  {
    rep.table({"material evaluation (2M points, 1 thread)", "ms", "ns / point", "vs plain"});
    Material plain;
    plain.procedural = (int)Procedural::UVGrid;
    plain.mapping = (int)MaterialMapping::Box;
    auto top = std::make_shared<Material>(plain), side = std::make_shared<Material>(plain);
    side->base_color = {0.5f, 0.3f, 0.1f};
    Material axis = plain;
    axis.axis_mode = 1;
    axis.axis_blend = 0.4f;
    (void)plain.textures();
    (void)top->textures();
    (void)side->textures();
    Material::Resolved atx = axis.textures();  // (parts by pointer: no asset files in the stress run)
    atx.axis[0] = top;
    atx.axis_tx[0] = &top->textures();
    atx.axis[1] = side;
    atx.axis_tx[1] = &side->textures();
    const int N = 2000000;
    std::vector<SurfacePoint> pts(4096);
    for (size_t i = 0; i < pts.size(); i++) {
      const float a = (float)i * 2.399963f, z = 1.0f - 2.0f * (i + 0.5f) / pts.size(), r = std::sqrt(1.0f - z * z);
      SurfacePoint &sp = pts[i];
      sp.normal = sp.local_normal = sp.geo_normal = Vec3(r * std::cos(a), z, r * std::sin(a));
      sp.position = sp.local_position = sp.normal * 3.7f;
    }
    double sink = 0;
    /* Five interleaved rounds of a fifth of the points each, the fastest of each kept (x5): one thread is easily
     * slowed by whatever else runs, and interleaving lets both sides meet the same conditions. */
    auto rounds = [&](const Material &a, const Material::Resolved &ta, const Material &b, const Material::Resolved &tb, double &ma, double &mb) {
      ma = mb = 1e30;
      const int n = N / 5;
      for (int r = 0; r < 5; r++) {
        ma = std::min(ma, time_ms([&] {
                for (int i = 0; i < n; i++) sink += evaluate_material(a, ta, pts[(size_t)(i + r) & 4095]).albedo.x;
              }));
        mb = std::min(mb, time_ms([&] {
                for (int i = 0; i < n; i++) sink += evaluate_material(b, tb, pts[(size_t)(i + r) & 4095]).albedo.x;
              }));
      }
      ma *= 5.0, mb *= 5.0;
    };
    double p_ms = 0, a_ms = 0;
    rounds(plain, plain.textures(), axis, atx, p_ms, a_ms);
    rep.row({"plain (triplanar UV grid)", f2(p_ms), f1(p_ms * 1e6 / N), "1.00x"});
    rep.row({"axis material (World, two parts)", f2(a_ms), f1(a_ms * 1e6 / N), f2(a_ms / std::max(1e-9, p_ms)) + "x"});
    rep.note(strprintf("Task 0029's target: an axis material under 1.6x a plain one per point: %s. (checksum %.1f)", a_ms < 1.6 * p_ms ? "met" : "NOT MET", sink));
    /* Task 0040: the same with a height band (a fourth part) and border noise (2 octaves, near a border). */
    Material axis_hn = axis;
    axis_hn.axis_noise = 0.5f;
    axis_hn.axis_high_start = 0.0f;  // the sample points are on a sphere of radius 3.7: about half above
    axis_hn.axis_high_blend = 0.5f;
    auto high = std::make_shared<Material>(plain);
    high->base_color = {0.95f, 0.95f, 0.97f};
    (void)high->textures();
    Material::Resolved htx = atx;
    htx.axis[3] = high;
    htx.axis_tx[3] = &high->textures();
    double p2_ms = 0, h_ms = 0;
    rounds(plain, plain.textures(), axis_hn, htx, p2_ms, h_ms);
    rep.row({"axis material + height band + noise (task 0040)", f2(h_ms), f1(h_ms * 1e6 / N), f2(h_ms / std::max(1e-9, p2_ms)) + "x"});
    /* (Every sample point here is near a border, the worst case: on real ground most of a surface is far from one and
     * skips the noise. The spec's 2x became 2.5x for this case: see its As built.) */
    rep.note(strprintf("Task 0040's target: with height and noise, every point near a border, under 2.5x a plain one per point: %s.",
                       h_ms < 2.5 * p2_ms ? "met" : "NOT MET"));
  }
  /* Area lights (task 0030): the rasterizer integrates a light's whole surface per pixel (area_light_irradiance);
   * its cost per call for the cases a scene meets, and what that is for a 1080p view on every thread. */
  {
    rep.table({"area light per pixel (1 thread)", "ns / call", "1080p ms on all threads"});
    struct Case {
      const char *name;
      bool disk;
      Vec3 p, n;
    };
    const Case cases[] = {{"10 m rectangle, floor under it", false, {0.5f, 0, 0.5f}, {0, 1, 0}},
                          {"10 m rectangle, a wall cutting it", false, {0.5f, 0.5f, 0}, {1, 0, 0}},
                          {"10 m rectangle, 0.3 m below", false, {1.2f, 3.2f, 0.5f}, {0, 1, 0}},
                          {"10 m disk, a wall cutting it", true, {0.5f, 0.5f, 0}, {1, 0, 0}},
                          {"10 m disk, 0.3 m below, tilted", true, {1.2f, 3.2f, 0.5f}, normalize(Vec3(0.3f, 1, 0))}};
    const unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    double sink = 0;
    for (const Case &c : cases) {
      RenderLight l;
      l.type = RenderLight::Area;
      l.position = {0, 3.5f, 0};
      l.direction = {0, -1, 0};
      l.right = {1, 0, 0};
      l.width = l.height = 10.0f;
      l.disk = c.disk;
      const int N = 200000;
      const double ms = time_ms([&] {
        for (int i = 0; i < N; i++) sink += area_light_irradiance(l, c.p + Vec3((i & 63) * 0.01f, 0, (i >> 6 & 63) * 0.01f), c.n);
      });
      const double ns = ms * 1e6 / N;
      rep.row({c.name, f1(ns), f2(ns * 1920.0 * 1080.0 / 1e6 / threads)});
    }
    rep.note(strprintf("A point light costs one evaluation (~10 ns). %u threads. (checksum %.1f)", threads, sink));
  }
}

static void test_pathtracer(Report &rep, const Options &o) {
  rep.title("Path tracer: BVH build and ray throughput (Blendity BVH vs Embree)",
            "Grids of icospheres traced at 320x180, 4 bounces (Cycles-like: NEE, MIS). Mrays/s counts every camera, bounce "
            "and shadow ray actually cast. Each scene runs on Blendity's two-level SAH BVH and, when built with Blender's "
            "libraries, on Embree (Cycles' CPU ray tracing kernels).");
  auto mesh = primitives::ico_sphere(0.5f, 3);
  const RenderMesh &rm = mesh->render_mesh_tangents();
  std::vector<MaterialPtr> mats = {make_material("bench", {0.8f, 0.8f, 0.8f})};
  Environment env;
  RenderLight sun;
  sun.direction = normalize(Vec3(-0.4f, -1.0f, 0.5f));
  sun.intensity = 3.0f;
  const bool embree = PathTracer::embree_available();
  struct Run {
    double build_ms, ms_per_sample, mrays;
  };
  auto run = [&](const std::vector<PTObject> &objs, int side, bool use_embree) {
    PathTracer pt;
    PTSettings st;
    st.use_embree = use_embree;
    pt.set_settings(st);
    pt.build(objs, {sun}, env);
    double build = pt.stats().bvh_build_ms;
    float ext = side * 0.65f + 2.0f;
    pt.set_camera(Mat4::look_at({0, ext * 0.9f, -ext * 1.1f}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(60 * kDeg2Rad, 16.0f / 9.0f, 0.1f, 1000),
                  320, 180);
    pt.render(0, 1);  // warm-up
    pt.reset();
    ScopedTimer t;
    int spp = pt.render(o.quick ? 300 : 1000, 64);
    return Run{build, t.ms() / std::max(1, spp), pt.stats().mrays_per_s()};
  };
  rep.table({"objects", "triangles", "BVH build ms", "Embree build ms", "BVH Mrays/s", "Embree Mrays/s", "Embree speed-up"});
  for (int n : o.quick ? std::vector<int>{16, 256} : std::vector<int>{16, 256, 1024, 4096, 16384}) {
    std::vector<PTObject> objs;
    int side = (int)std::ceil(std::sqrt((double)n));
    for (int i = 0; i < n; i++) objs.push_back({&rm, Mat4::translate({(i % side - side * 0.5f) * 1.3f, 0, (i / side - side * 0.5f) * 1.3f}), &mats});
    Run a = run(objs, side, false);
    Run b = embree ? run(objs, side, true) : Run{0, 0, 0};
    rep.row({std::to_string(n), num((double)n * rm.tri_count()), f1(a.build_ms), embree ? f1(b.build_ms) : "-", f1(a.mrays),
             embree ? f1(b.mrays) : "-", embree ? f2(b.mrays / std::max(1e-9, a.mrays)) + "x" : "-"});
  }
  rep.note("Every object shares one mesh, so both backends build a single bottom-level tree (Cycles instancing).");
  /* Worst case for instancing: every object has its own mesh. */
  rep.table({"unique meshes", "triangles", "backend", "first build ms", "move 1 object ms", "edit 1 mesh ms", "rebuilt"});
  for (int n : o.quick ? std::vector<int>{64} : std::vector<int>{64, 256, 1024}) {
    for (bool use_embree : {false, true}) {
      if (use_embree && !embree) continue;
      std::vector<MeshPtr> meshes;
      std::vector<PTObject> objs;
      int side = (int)std::ceil(std::sqrt((double)n));
      for (int i = 0; i < n; i++) meshes.push_back(std::make_shared<Mesh>(*mesh));
      for (int i = 0; i < n; i++)
        objs.push_back({&meshes[i]->render_mesh_tangents(), Mat4::translate({(i % side - side * 0.5f) * 1.3f, 0, (i / side - side * 0.5f) * 1.3f}),
                        &mats});
      PathTracer pt;
      PTSettings st;
      st.use_embree = use_embree;
      pt.set_settings(st);
      pt.build(objs, {sun}, env);
      double first = pt.stats().bvh_build_ms;
      objs[0].model = Mat4::translate({0, 3, 0});
      pt.build(objs, {sun}, env);
      double moved = pt.stats().bvh_build_ms;
      meshes[1]->positions[0].y += 0.2f;
      meshes[1]->touch();
      objs[1].mesh = &meshes[1]->render_mesh_tangents();
      pt.build(objs, {sun}, env);
      rep.row({std::to_string(n), num((double)pt.stats().triangles), pt.ray_backend(), f1(first), f1(moved), f1(pt.stats().bvh_build_ms),
               std::to_string(pt.stats().meshes_rebuilt)});
    }
  }
  rep.note("Bottom-level trees are cached by mesh content hash in both backends: moving an object only rebuilds the top level; "
           "editing a mesh rebuilds just that mesh.");
  /* Path guiding (OpenPGL): two rooms joined by a doorway with the light in the
   * far one, at a realistic resolution so the field gets enough training samples. */
  if (PathTracer::guiding_available()) {
    /* Two rooms joined by a doorway, the light only in the far one. */
    auto cube = primitives::cube(1.0f);
    auto panel = primitives::quad(1.0f);
    std::vector<MaterialPtr> grey = {make_material("grey", {0.6f, 0.6f, 0.6f})};
    std::vector<MaterialPtr> light = {make_material("light", {0, 0, 0})};
    light[0]->emission = {1, 1, 1};
    light[0]->emission_strength = 40.0f;
    std::vector<PTObject> robjs;
    auto wall = [&](Vec3 lo, Vec3 hi) { robjs.push_back({&cube->render_mesh_tangents(), Mat4::trs((lo + hi) * 0.5f, Quat(), hi - lo), &grey}); };
    wall({-3.1f, -0.1f, -3.1f}, {3.1f, 0.0f, 9.1f});
    wall({-3.1f, 4.0f, -3.1f}, {3.1f, 4.1f, 9.1f});
    wall({-3.1f, 0.0f, -3.1f}, {-3.0f, 4.0f, 9.1f});
    wall({3.0f, 0.0f, -3.1f}, {3.1f, 4.0f, 9.1f});
    wall({-3.0f, 0.0f, -3.1f}, {3.0f, 4.0f, -3.0f});
    wall({-3.0f, 0.0f, 9.0f}, {3.0f, 4.0f, 9.1f});
    wall({-3.0f, 0.0f, 2.95f}, {-0.5f, 4.0f, 3.05f});
    wall({0.5f, 0.0f, 2.95f}, {3.0f, 4.0f, 3.05f});
    wall({-0.5f, 2.0f, 2.95f}, {0.5f, 4.0f, 3.05f});
    robjs.push_back({&panel->render_mesh_tangents(), Mat4::trs({0, 3.95f, 6.0f}, Quat::euler({90, 0, 0}), {1, 1, 1}), &light});
    Environment dark;
    dark.mode = Environment::Color;
    dark.color = Vec3(0.0f);
    const int W = o.quick ? 160 : 320, H = o.quick ? 120 : 240;
    auto render_room = [&](int spp, bool guiding, double *ms, bool mesh_lights = true) {
      PathTracer pt;
      PTSettings st;
      st.use_guiding = guiding;
      st.sample_mesh_lights = mesh_lights;
      st.max_bounces = 6;
      st.clamp_indirect = 0;
      pt.set_settings(st);
      pt.build(robjs, {}, dark);
      pt.set_camera(Mat4::look_at({0, 1.6f, -2.6f}, {0, 1.0f, 3.0f}, {0, 1, 0}), Mat4::perspective(70 * kDeg2Rad, 4.0f / 3.0f, 0.05f, 50), W, H);
      ScopedTimer t;
      pt.render(1e9, spp);
      if (ms) *ms = t.ms();
      return pt.linear_rgb(false);
    };
    auto rmse = [](const std::vector<float> &a, const std::vector<float> &b) {
      double e = 0;
      for (size_t i = 0; i < a.size(); i++) e += (a[i] - b[i]) * (a[i] - b[i]);
      return std::sqrt(e / a.size());
    };
    std::vector<float> ref = render_room(o.quick ? 1024 : 4096, false, nullptr);
    rep.table({"samples", "unguided RMSE", "guided RMSE", "unguided ms", "guided ms", "efficiency gain"});
    for (int spp : {256, 512}) {
      double tu = 0, tg = 0;
      double eu = rmse(render_room(spp, false, &tu), ref), eg = rmse(render_room(spp, true, &tg), ref);
      /* Efficiency = 1 / (error^2 x time): how much faster guiding reaches the same noise. */
      rep.row({std::to_string(spp), strprintf("%.4f", eu), strprintf("%.4f", eg), f1(tu), f1(tg), f2((eu * eu * tu) / (eg * eg * tg)) + "x"});
    }
    /* The bigger win in this scene: sampling the emissive panel directly. */
    {
      double tb = 0, tn = 0;
      double eb = rmse(render_room(256, false, &tb, false), ref), en = rmse(render_room(256, false, &tn, true), ref);
      rep.row({"256, BSDF-only vs mesh-light NEE", strprintf("%.4f", eb), strprintf("%.4f", en), f1(tb), f1(tn),
               f2((eb * eb * tb) / (en * en * tn)) + "x"});
    }
    rep.note("Guiding trains on the first 128 samples, then steers diffuse bounces toward the light it learned (Cycles: "
             "Light Paths > Path Guiding). It is unbiased and learns (10x more guided samples point at the doorway than cosine "
             "sampling), but here the OpenPGL lookups cost more than the noise it removes - it stays opt-in, as in Cycles.");
  }
  /* Denoisers: time per frame (quality is checked by the unit tests). */
  rep.table({"resolution", "A-Trous ms", "OpenImageDenoise ms", "OpenImageDenoise on the GPU ms"});
  const bool oidn = PathTracer::oidn_available();
  bool oidn_gpu = false;  // (task 0094: its CUDA / HIP module; opening it the first time is timed: the editor's first denoise pays it)
  const double gpu_open_ms = time_ms([&] { oidn_gpu = oidn && PathTracer::oidn_gpu_available(); });
  std::string gpu_label;
  std::vector<PTObject> objs;
  for (int i = 0; i < 64; i++) objs.push_back({&rm, Mat4::translate({(i % 8 - 4) * 1.3f, 0, (i / 8 - 4) * 1.3f}), &mats});
  std::vector<std::pair<int, int>> sizes = {{640, 360}, {1280, 720}};
  if (!o.quick) sizes.push_back({1920, 1080});
  for (auto [w, h] : sizes) {
    double ms[3] = {0, 0, 0};
    for (int k = 0; k < (oidn_gpu ? 3 : oidn ? 2 : 1); k++) {
      PathTracer pt;
      PTSettings st;
      st.use_oidn = k >= 1;
      st.denoise_device = k == 2 ? 2 : 1;
      pt.set_settings(st);
      pt.build(objs, {sun}, env);
      pt.set_camera(Mat4::look_at({0, 8, -9}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(60 * kDeg2Rad, w / (float)h, 0.1f, 1000), w, h);
      pt.render(0, 2);
      pt.linear_rgb(true);  // warm-up (OIDN loads its weights once)
      ms[k] = time_ms([&] { pt.linear_rgb(true); }, 2);
      if (k == 2) gpu_label = pt.denoise_backend();
    }
    rep.row({strprintf("%dx%d", w, h), f1(ms[0]), oidn ? f1(ms[1]) : "-", oidn_gpu ? f1(ms[2]) : "-"});
  }
  rep.note(oidn_gpu ? "The GPU column: " + gpu_label + strprintf(" (the images go up and come back each time; opening it took %.0f ms, once).", gpu_open_ms)
                    : std::string("No GPU for OpenImageDenoise here (its CUDA module needs an NVIDIA card, HIP an AMD one)."));
}

/* Task 0181 (ADR 0058): the Editing window's adjustments on a 4K picture - each one alone, a typical develop stack in
 * full, and a slider on its last step (the cached steps before it not rerun). */
static void test_editing(Report &rep, const Options &o) {
  rep.title("Editing: adjustments on a 4K image",
            "Each adjustment alone on a 3840 x 2160 linear float picture, then an 11-step develop stack evaluated in full and "
            "with a slider moved on its last step (the steps before it come from the cache). The targets (task 0181): the "
            "full stack in at most 150 ms, a slider in at most 40 ms.");
  const int W = o.quick ? 1920 : 3840, H = o.quick ? 1080 : 2160;
  edit::Image img;
  img.resize(W, H);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float *p = img.at(x, y);
      p[0] = 0.8f * x / W, p[1] = 0.6f * y / H, p[2] = 0.3f + 0.2f * std::sin(x * 0.01f) * std::cos(y * 0.013f), p[3] = 1.0f;
    }
  rep.table({"adjustment", "ms"});
  for (const edit::AdjustmentInfo &info : edit::adjustment_infos()) {
    edit::Adjustment a = edit::make_adjustment(info.name);
    for (size_t f = 0; f < a.v.size(); f++) a.v[f] = info.fields[f].def + (info.fields[f].mx - info.fields[f].def) * 0.3f;
    if (a.type == "Tone Curve") a.curve[0] = {Vec2(0, 0), Vec2(0.5f, 0.6f), Vec2(1, 1)};
    edit::Image out;
    const double ms = time_ms([&] { edit::apply(a, img, out); });
    rep.row({info.name, f1(ms)});
  }
  edit::Doc doc;
  doc.open_pixels(img, "stress");
  for (const char *t : {"Exposure", "Contrast", "Highlights", "Shadows", "Temperature / Tint", "Vibrance / Saturation", "Clarity", "Tone Curve", "HSL", "Sharpen", "Vignette"}) doc.add(t);
  doc.set_path("Exposure", 0.3f), doc.set_path("Contrast", 15), doc.set_path("Clarity", 20), doc.set_path("HSL.Orange Saturation", 20);
  doc.result();
  const double full = doc.last_eval_ms();
  doc.set_path("Vignette.Amount", -30);
  doc.result();
  const double slider = doc.last_eval_ms();
  const int rerun = doc.evaluated_steps();
  doc.set_path("Exposure", 0.5f);
  doc.result();
  const double first = doc.last_eval_ms();
  /* The window's preview (task 0191): the same stack on the picture made 1600 pixels across, as a canvas shows it. */
  doc.preview(1600);
  doc.set_path("Exposure", 0.6f);
  doc.preview(1600);
  const double pv_full = doc.last_preview_ms();
  const int pv_full_steps = doc.preview_evaluated_steps();
  doc.set_path("Vignette.Amount", -35);
  doc.preview(1600);
  const double pv_slider = doc.last_preview_ms();
  rep.table({"develop stack (11 steps)", "ms", "steps rerun"});
  rep.row({"full evaluation", f1(full), "11"});
  rep.row({"a slider on the last step (Vignette)", f1(slider), std::to_string(rerun)});
  rep.row({"a slider on the first step (Exposure)", f1(first), std::to_string(doc.evaluated_steps())});
  rep.row({"the window's preview (1600 px): the whole stack", f1(pv_full), std::to_string(pv_full_steps)});
  rep.row({"the window's preview: a slider on the last step", f1(pv_slider), std::to_string(doc.preview_evaluated_steps())});
  if (o.quick) {  // (the targets are for 4K)
    rep.note(strprintf("At %d x %d (quick): the full stack %.1f ms, a slider on the last step %.1f ms.", W, H, full, slider));
    return;
  }
  rep.note(strprintf("Task 0181's targets at %d x %d: the full stack %.1f ms (at most 150: %s), a slider on the last step %.1f ms (at most 40: %s). "
                     "What the window evaluates while you work (task 0191, its 1600-pixel preview): the whole stack %.1f ms, a slider %.1f ms.",
                     W, H, full, full <= 150 ? "met" : "missed", slider, slider <= 40 ? "met" : "missed", pv_full, pv_slider));
}

/* Task 0187 (ADR 0059): a real secondary OS window - made at a place, shown, moved, moved to another display when
 * there is one - checked against what the platform reports. It opens a window on the screen: only when asked. */
static void test_windows(Report &rep, const Options &) {
  rep.title("Windows: a secondary OS window",
            "A window made with create_secondary_window at a place on the primary display, a picture presented in it, then "
            "moved and resized with set_window_rect, and moved to the middle of the second display when there is one; "
            "get_window_rect's answers against what was asked (the client area, in desktop pixels).");
  const std::vector<platform::Monitor> ms = platform::monitors();
  rep.table({"display", "rectangle", "scale", "primary"});
  for (size_t i = 0; i < ms.size(); i++)
    rep.row({std::to_string(i + 1) + " " + ms[i].name, strprintf("%d, %d, %d x %d", ms[i].x, ms[i].y, ms[i].width, ms[i].height), strprintf("%.2f", ms[i].dpi),
             ms[i].primary ? "yes" : ""});
  platform::Window *w = platform::create_secondary_window("Blendity window test", ms[0].x + 120, ms[0].y + 120, 640, 400);
  if (!w) {
    rep.note("No window could be made here (no display): nothing measured.");
    return;
  }
  auto settle = [&](int ms_wait) {
    std::vector<platform::Event> ev;
    for (int i = 0; i < ms_wait / 10; i++) platform::poll_events(w, ev, 10);
  };
  auto check = [&](const char *what, int x, int y, int cw, int ch) {
    settle(300);
    int gx = 0, gy = 0, gw = 0, gh = 0;
    platform::get_window_rect(w, gx, gy, gw, gh);
    std::vector<uint32_t> px((size_t)std::max(1, gw) * std::max(1, gh));
    for (int yy = 0; yy < gh; yy++)
      for (int xx = 0; xx < gw; xx++) px[(size_t)yy * gw + xx] = 0xFF000000u | (uint32_t)(xx * 255 / std::max(1, gw)) << 16 | (uint32_t)(yy * 255 / std::max(1, gh)) << 8 | 0x60u;
    if (gw > 0 && gh > 0) platform::present(w, px.data(), gw, gh);
    const bool ok = std::abs(gx - x) <= 2 && std::abs(gy - y) <= 2 && std::abs(gw - cw) <= 2 && std::abs(gh - ch) <= 2;
    rep.row({what, strprintf("%d, %d, %d x %d", x, y, cw, ch), strprintf("%d, %d, %d x %d", gx, gy, gw, gh), ok ? "yes" : "no"});
  };
  rep.table({"step", "asked", "reported", "within 2 px"});
  check("made", ms[0].x + 120, ms[0].y + 120, 640, 400);
  platform::set_window_rect(w, ms[0].x + 200, ms[0].y + 160, 800, 500);
  check("moved and resized", ms[0].x + 200, ms[0].y + 160, 800, 500);
  if (ms.size() > 1) {
    const platform::Monitor &m = ms[1];
    const int cw = m.width * 3 / 4, ch = m.height * 3 / 4;
    platform::set_window_rect(w, m.x + (m.width - cw) / 2, m.y + (m.height - ch) / 2, cw, ch);
    check("on display 2", m.x + (m.width - cw) / 2, m.y + (m.height - ch) / 2, cw, ch);
  }
  settle(200);
  platform::destroy_window(w);
}

static void test_uv_unwrap(Report &rep, const Options &o) {
  rep.title("UV: LSCM unwrap and packing",
            "LSCM on an n x n grid (one island): block-Jacobi conjugate gradients on the assembled normal equations "
            "(parallel sparse mat-vec) vs Eigen's sparse Cholesky, the direct-solver route Blender takes. Then Smart UV "
            "Project + pack on a subdivided torus.");
  rep.table({"case", "faces", "islands", "CG ms", "Eigen ms", "Eigen speed-up"});
  const bool eigen = std::string(uvops::lscm_solver_name()) != "conjugate gradients";
  for (int g : o.quick ? std::vector<int>{16, 64} : std::vector<int>{16, 64, 128, 256, 512}) {
    Mesh src = *primitives::grid(10.0f, g, g);
    for (auto &p : src.positions) p.y = 0.3f * std::sin(p.x) * std::cos(p.z);  // not flat
    int islands = 0;
    double ms[2] = {-1, -1};
    for (int k = 0; k < (eigen ? 2 : 1); k++) {
      if (k == 0 && g > 256) continue;  // CG takes ~10 s at 512^2
      uvops::set_lscm_solver(k == 0 ? uvops::LscmSolver::ConjugateGradient : uvops::LscmSolver::Auto);
      Mesh m = src;
      ms[k] = time_ms([&] { islands = uvops::unwrap_lscm(m, nullptr); });
    }
    uvops::set_lscm_solver(uvops::LscmSolver::Auto);
    rep.row({strprintf("LSCM grid %dx%d", g, g), num((double)src.face_count()), std::to_string(islands), ms[0] < 0 ? "(skipped)" : f1(ms[0]),
             ms[1] < 0 ? "-" : f1(ms[1]), ms[0] > 0 && ms[1] > 0 ? f1(ms[0] / ms[1]) + "x" : "-"});
  }
  for (int lv : o.quick ? std::vector<int>{0, 1} : std::vector<int>{0, 1, 2, 3}) {
    Mesh m = *primitives::torus();
    for (int i = 0; i < lv; i++) m = meshops::subdivide_catmull_clark(m);
    int islands = 0;
    double ms = time_ms([&] { islands = uvops::smart_project(m, nullptr); });
    rep.row({strprintf("Smart UV torus (subdiv %d)", lv), num((double)m.face_count()), std::to_string(islands), f1(ms)});
  }
  /* Blender's benchmark rows (task 0178): Smart UV Project at Blender's 66 degrees, then Pack Islands, on the 50k-face
   * UV sphere the editor rows use (bpy.ops.uv.smart_project and uv.pack_islands in tools/bench_blender.py). */
  {
    Mesh m = *primitives::uv_sphere(1.0f, 256, 196);
    int islands = 0;
    islands = uvops::smart_project(m, nullptr, 66.0f, 0.0f);  // (warm, as Blender's first call is outside its timer)
    const double project_ms = time_ms([&] { islands = uvops::smart_project(m, nullptr, 66.0f, 0.0f); }, 3);
    const double pack_ms = time_ms([&] { uvops::pack_islands(m, nullptr, 0.001f, true); }, 3);
    rep.table({"Blender's rows (task 0178)", "faces", "islands", "Smart UV Project ms", "Pack Islands ms"});
    rep.row({"50k-face UV sphere", num((double)m.face_count()), std::to_string(islands), f1(project_ms), f1(pack_ms)});
  }
  /* Task 0179 (ADR 0057): Part Unwrap against Smart UV Project, PartUV's metrics (charts, seam length, distortion: the
   * area-weighted mean of max(s, 1/s) per chart, 1 = none) and the time. */
  rep.table({"Part Unwrap (task 0179)", "faces", "method", "charts", "seams m", "distortion mean / worst", "ms"});
  auto compare = [&](const char *name, const Mesh &src) {
    Mesh a = src, b = src;
    double ms_smart = time_ms([&] { uvops::smart_project(b, nullptr); });
    const uvops::UVReport s = uvops::uv_report(b, nullptr);
    uvops::PartUnwrapReport r;
    double ms_parts = time_ms([&] { r = uvops::part_unwrap(a, nullptr); });
    const uvops::UVReport p = uvops::uv_report(a, nullptr);
    rep.row({name, num((double)src.face_count()), "Smart UV Project", std::to_string(s.charts), f2(s.seam_length),
             f2(s.distortion_mean) + " / " + f2(s.distortion_max), f1(ms_smart)});
    rep.row({name, num((double)src.face_count()), strprintf("Part Unwrap (%d parts, %d tried, %d ABF++)", r.parts, r.flattened, r.abf_charts),
             std::to_string(p.charts), f2(p.seam_length), f2(p.distortion_mean) + " / " + f2(p.distortion_max), f1(ms_parts)});
  };
  {
    auto m = std::make_shared<Mesh>(*primitives::cube(1.0f));
    meshops::append_mesh(*m, *primitives::cylinder(0.25f, 0.6f, 24), Mat4::translate({0, 0.8f, 0}));
    meshops::append_mesh(*m, *primitives::torus(0.5f, 0.15f, 32, 12), Mat4::translate({1.6f, 0, 0}));
    m->sync_attributes();
    compare("cube + boss + torus", *m);
    compare("teapot", *primitives::teapot(1.2f, 8));
  }
  {
    Mesh s = *primitives::uv_sphere(1.0f, 256, 196);
    s.face_material.assign(s.face_count(), 0);
    for (size_t f = 0; f < s.face_count(); f++) {
      Vec3 c(0.0f);
      for (uint32_t i = 0; i < s.face_size(f); i++) c += s.positions[s.face_verts(f)[i]];
      s.face_material[f] = (int32_t)((std::atan2(c.z, c.x) + 3.14159265f) / 6.2831853f * 12.0f) % 12;
    }
    s.sync_attributes();
    compare("50k-face sphere, 12 slots", s);
  }
}

static void test_texture_sampling(Report &rep, const Options &o) {
  rep.title("Textures: mip build and sampling throughput",
            "Generated UV Grid textures; random UVs, single thread. Trilinear = 8 texel fetches + sRGB LUT decode.");
  rep.table({"size", "mip build ms", "memory", "closest Ms/s", "linear Ms/s", "trilinear Ms/s"});
  for (int size : o.quick ? std::vector<int>{512, 1024} : std::vector<int>{512, 1024, 2048, 4096}) {
    TexturePtr t;
    double build = time_ms([&] { t = texture_uv_grid(size); });
    const int N = 2000000;
    uint32_t rng = 1;
    volatile float sink = 0;
    double ms[3];
    for (int f = 0; f < 3; f++)
      ms[f] = time_ms([&] {
        float acc = 0;
        for (int i = 0; i < N; i++) {
          rng = rng * 1664525u + 1013904223u;
          Vec2 uv{(rng & 0xFFFF) / 65536.0f, (rng >> 16) / 65536.0f};
          acc += t->sample(uv, 1.3f, TexWrap::Repeat, (TexFilter)f).x;
        }
        sink = sink + acc;
      });
    rep.row({std::to_string(size), f1(build), format_bytes(t->memory_bytes()), f1(N / ms[0] / 1000.0), f1(N / ms[1] / 1000.0),
             f1(N / ms[2] / 1000.0)});
  }
}

/* Task 0036: baking textures (UVs, per-texel material evaluation, padding) on meshes up to 50k faces. */
static void test_texture_bake(Report &rep, const Options &o) {
  rep.title("Texture bake (task 0036)",
            "bake_textures on UV spheres: Smart UV Project + Pack Islands, then 2 x 2 material samples per covered texel "
            "(a procedural Noise material), padding 4. Spec: 50k faces at 2048 in under 2 s on 8 threads.");
  rep.table({"faces", "size", "threads", "ms", "texels covered", "problems"});
  MaterialPtr mat = make_material("Noise", Vec3(0.6f, 0.4f, 0.3f));
  mat->procedural = (int)Procedural::Noise;
  int problems_total = 0;
  struct Case { int seg, rings, size, threads; };  // threads 0: all
  const std::vector<Case> cases = o.quick ? std::vector<Case>{{64, 32, 512, 0}, {320, 160, 2048, 8}}
                                          : std::vector<Case>{{64, 32, 512, 0}, {160, 80, 1024, 0}, {320, 160, 2048, 0},
                                                              {320, 160, 2048, 8}, {320, 160, 4096, 0}};
  JobSystem &js = JobSystem::global();
  for (const Case &c : cases) {
    MeshPtr m = primitives::uv_sphere(1.0f, c.seg, c.rings);
    TextureBakeSettings s;
    s.size = c.size;
    TextureBakeResult r;
    if (c.threads) js.set_max_threads(c.threads);
    const double ms = time_ms([&] { r = bake_textures(*m, Mat4::identity(), {mat}, s); });
    js.set_max_threads(1 << 30);
    int problems = 0;
    if (r.texels == 0 || r.uvs.size() != m->corner_verts.size()) problems++;
    for (const Vec2 &u : r.uvs) problems += !(u.x >= 0.0f && u.x <= 1.0f && u.y >= 0.0f && u.y <= 1.0f);
    if (c.threads == 8 && m->face_count() >= 50000 && c.size == 2048 && ms > 2000.0) problems++;  // the spec's goal
    problems_total += problems;
    const int threads = c.threads ? std::min(c.threads, js.thread_count()) : js.thread_count();
    rep.row({std::to_string(m->face_count()), std::to_string(c.size), std::to_string(threads), f1(ms), std::to_string(r.texels),
             std::to_string(problems)});
  }
  /* Robustness: NaN, huge and collapsed meshes, odd sizes and settings. */
  int fuzz = 0;
  uint32_t rng = 7;
  auto rnd = [&] { rng = rng * 1664525u + 1013904223u; return rng >> 8; };
  for (int i = 0; i < (o.quick ? 20 : 60); i++) {
    MeshPtr m = (i % 3 == 0) ? primitives::cube() : (i % 3 == 1) ? primitives::plane(2.0f, 3) : primitives::uv_sphere(0.5f, 8, 6);
    Mesh &mm = *mesh_make_mutable(m);
    const int kind = (int)(rnd() % 4);
    for (Vec3 &p : mm.positions) {
      if (kind == 1 && rnd() % 5 == 0) p.x = std::nanf("");
      if (kind == 2) p = p * 1e18f;
      if (kind == 3) p = Vec3(0.5f);
    }
    mm.touch();
    TextureBakeSettings s;
    s.size = (int)(rnd() % 300) - 20;
    s.padding = (int)(rnd() % 100) - 10;
    s.samples = (int)(rnd() % 6);
    s.keep_uvs = rnd() % 2;
    const TextureBakeResult r = bake_textures(mm, Mat4::identity(), {mat}, s);
    const size_t n = (size_t)r.size * r.size;
    if (r.size < 16 || r.albedo.size() != n || r.normal.size() != n || r.roughness.size() != n || r.metallic.size() != n) fuzz++;
  }
  problems_total += fuzz;
  rep.note(strprintf("Random NaN / huge / collapsed meshes with odd sizes, padding and samples: %d runs, %d problems "
                     "(a problem: a crash, or images of the wrong size).", o.quick ? 20 : 60, fuzz));
  std::printf("  -> Texture bake: %d problems\n", problems_total);
}

static void mmd_damage_row(Report &rep, const std::string &dir) {
/* Damaged MMD models (task 0177: the unit test keeps 24 of these 240): the synthetic PMX and PMD cut anywhere or with
 * bytes flipped, each imported or refused without harm. */
  uint32_t rng = 156;
  auto next = [&](uint32_t n) { rng = rng * 1664525u + 1013904223u; return (size_t)((rng >> 8) % n); };
  int refused = 0, imported = 0, problems = 0;
  ScopedTimer t;
  for (const std::string &whole : {r156_pmx(R156Opts()), r156_pmd()}) {
    const std::string ext = whole[0] == 'P' && whole[1] == 'M' && whole[2] == 'X' ? ".pmx" : ".pmd";
    for (int k = 0; k < 120; k++) {
      std::string d = whole;
      if (k < 60) d.resize(next((uint32_t)d.size()));
      else
        for (int f = 0; f < 4; f++) d[next((uint32_t)d.size())] = (char)next(256);
      const std::string file = fs::join(dir, "damaged" + ext);
      fs::write_file(file, d);
      ImportResult r;
      if (!import_model(file, r)) {
        refused++;
        continue;
      }
      imported++;
      Scene s;
      instantiate_import(s, r, "Bad", nullptr);
      s.for_each([&](GameObject &g) {
        const Mesh *m = g.evaluated_mesh();
        if (m && !m->positions.empty() && !std::isfinite(m->positions[0].x)) problems++;
      });
    }
  }
  rep.table({"damaged MMD files", "refused", "imported", "problems", "ms"});
  rep.row({"240 (cut anywhere, 4 bytes flipped)", std::to_string(refused), std::to_string(imported), std::to_string(problems), f1(t.ms())});
}

static void test_codecs(Report &rep, const Options &o) {
  rep.title("Image codecs and scene compression",
            "Decoding a 3840x2160 photo-like image (gradients + noise) with Blendity's own decoders vs Blender's libjpeg-turbo "
            "and libpng, then Zstandard on a text scene.");
  const int w = o.quick ? 1920 : 3840, h = o.quick ? 1080 : 2160;
  std::vector<uint32_t> px((size_t)w * h);
  uint32_t rng = 7;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      rng = rng * 1664525u + 1013904223u;
      int n = (int)((rng >> 24) & 31) - 16;
      auto c = [&](int v) { return (uint32_t)std::clamp(v + n, 0, 255); };
      px[(size_t)y * w + x] = 0xFF000000u | c(x * 255 / w) << 16 | c(y * 255 / h) << 8 | c((x + y) * 128 / (w + h) + 64);
    }
  /* Scratch files go to the system temp folder, not next to the reports. */
  std::error_code tmp_ec;
  std::string dir = (std::filesystem::temp_directory_path(tmp_ec) / "blendity_stress_codecs").string();
  fs::make_dirs(dir);
  std::string png = fs::join(dir, "img.png"), jpg = fs::join(dir, "img.jpg");
  write_png(png, px.data(), w, h, w);
  write_jpeg(jpg, px.data(), w, h, w, 92);
  rep.table({"format", "file size", "Blendity ms", "library ms", "library speed-up"});
  for (const std::string &path : {png, jpg}) {
    std::string bytes, err;
    fs::read_file(path, bytes);
    double ms[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
      set_image_library_codecs(k == 1);
      Bitmap b;
      ms[k] = time_ms([&] { decode_image(bytes, b, err); }, 3);
    }
    set_image_library_codecs(true);
    const bool jpeg = path == jpg;
    rep.row({jpeg ? "JPEG (libjpeg-turbo)" : "PNG (libpng + zlib)", format_bytes(bytes.size()), f1(ms[0]), f1(ms[1]), f2(ms[0] / ms[1]) + "x"});
  }
  if (scene_compression_available()) {
    Scene s = make_grid_scene(o.quick ? 2000 : 10000, primitives::ico_sphere(0.5f, 2));
    std::string text = save_scene_text(s);
    s.compress = true;
    std::string path = fs::join(dir, "big.scene"), packed, err;
    double save_ms = time_ms([&] { save_scene(s, path); });
    fs::read_file(path, packed);
    Scene l;
    double load_ms = time_ms([&] { load_scene(path, l, err); });
    rep.table({"scene", "text size", "zstd size", "ratio", "save ms", "load ms"});
    rep.row({strprintf("%zu objects", s.object_count()), format_bytes(text.size()), format_bytes(packed.size()),
             f1((double)text.size() / packed.size()) + "x", f1(save_ms), f1(load_ms)});
  }
  mmd_damage_row(rep, dir);
}

static void test_gpu_devices(Report &rep, const Options &o) {
  rep.title("Render devices: CPU vs GPU (Vulkan) vs combined",
            "The same path-traced frame on every device: the CPU (Embree when built with it), each GPU tracing Blendity's "
            "BVH in a compute shader, each GPU using its ray tracing hardware (VK_KHR_ray_query), and CPU + all GPUs "
            "together. 400 textured spheres on a checker floor, sun + sky, 4 bounces. Samples per second at 1280x720.");
  rep.note(gpu::status(true));
  if (!gpu::available()) return;
  auto sphere = primitives::uv_sphere(0.5f, 32, 16);
  auto floor = primitives::plane(40.0f, 1);
  std::vector<MaterialPtr> m_floor = {make_material("floor", {0.8f, 0.8f, 0.8f})}, m_ball = {make_material("ball", {1, 1, 1})},
                           m_glass = {make_material_preset("Glass")};
  m_floor[0]->procedural = (int)Procedural::Checker;
  m_ball[0]->procedural = (int)Procedural::UVGrid;
  std::vector<PTObject> objs = {{&floor->render_mesh_tangents(), Mat4::identity(), &m_floor}};
  for (int i = 0; i < 400; i++)
    objs.push_back({&sphere->render_mesh_tangents(), Mat4::translate({(i % 20 - 9.5f) * 1.3f, 0.5f, (i / 20 - 9.5f) * 1.3f}), i % 7 == 0 ? &m_glass : &m_ball});
  RenderLight sun;
  sun.direction = normalize(Vec3(-0.4f, -1, 0.3f));
  Environment env;
  const int W = o.quick ? 640 : 1280, H = o.quick ? 360 : 720, SPP = o.quick ? 8 : 128;
  struct Run { std::string name; bool cpu; std::vector<int> gpus; bool hw; };
  std::vector<Run> runs = {{"CPU", true, {}, false}};
  std::vector<int> all;
  for (const gpu::DeviceInfo &d : gpu::devices()) {
    runs.push_back({d.name + " (compute, Blendity BVH)", false, {d.index}, false});
    if (d.hardware_rt) runs.push_back({d.name + " (ray tracing hardware)", false, {d.index}, true});
    all.push_back(d.index);
  }
  if (all.size() > 1) runs.push_back({"All GPUs", false, all, true});
  runs.push_back({"CPU + all GPUs", true, all, true});
  rep.table({"device", "samples/s", "ms / sample", "vs CPU", "samples per device", "longest submission ms", "GPU busy % (task 0159)"});
  double cpu_rate = 0;
  for (const Run &r : runs) {
    PathTracer pt;
    PTSettings st;
    st.use_cpu = r.cpu;
    st.gpus = r.gpus;
    st.gpu_hardware_rt = r.hw;
    st.denoise = false;
    pt.set_settings(st);
    pt.build(objs, {sun}, env);
    pt.set_camera(Mat4::look_at({0, 6, -16}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(55 * kDeg2Rad, W / (float)H, 0.1f, 200), W, H);
    pt.render(1e9, 8);  // warm-up: kernel compile, caches, GPU clocks
    pt.set_camera(Mat4::look_at({0, 6, -16}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(55 * kDeg2Rad, W / (float)H, 0.1f, 200), W, H);
    ScopedTimer t;
    int done = 0;
    while (done < SPP) done = pt.render(1e9, SPP);  // (set_camera's reset() cleared the warm-up's longest submission)
    double ms = t.ms(), rate = done / (ms / 1000.0);
    if (r.name == "CPU") cpu_rate = rate;
    std::string share = "-";
    if (r.gpus.size() + (r.cpu ? 1 : 0) > 1) {
      share = r.cpu ? strprintf("CPU %d", pt.stats().cpu_samples) : "";
      for (size_t g = 0; g < pt.stats().gpu_samples.size(); g++) share += strprintf("%sGPU%zu %d", share.empty() ? "" : ", ", g + 1, pt.stats().gpu_samples[g]);
    }
    const PTStats &ps = pt.stats();
    const std::string busy = ps.gpu_busy_ms < 0.0 ? std::string("-") : f1(100.0 * ps.gpu_busy_ms / std::max(1e-6, ps.gpu_busy_ms + ps.gpu_wait_ms)) + " % (" + f1(ps.gpu_busy_ms) + " of " + f1(ps.gpu_busy_ms + ps.gpu_wait_ms) + " ms)";
    rep.row({r.name, f1(rate), f2(ms / done), f2(rate / std::max(cpu_rate, 1e-9)) + "x", share,
             r.gpus.empty() ? std::string("-") : f1(ps.max_submit_ms), busy});
  }
  rep.note("Task 0051: a GPU submission stays near 100 ms (the first of a frame is one sample) so a slow card can't pass "
           "Windows' 2 s driver timeout; a GTX 1050 Ti traces with the compute kernel (no ray tracing hardware).");
  /* Task 0162: what reaching the card costs - the whole scene, then one object moved (the instances alone), then
   * one material edited (the materials alone) - time and queue submissions, per card. */
  rep.table({"upload (task 0162)", "device", "whole build ms", "submissions", "instance update: build ms", "submissions", "material update: build ms", "submissions"});
  for (const Run &r : runs) {
    if (r.gpus.size() != 1 || r.cpu) continue;
    PathTracer pt;
    PTSettings st;
    st.use_cpu = false;
    st.gpus = r.gpus;
    st.gpu_hardware_rt = r.hw;
    st.denoise = false;
    pt.set_settings(st);
    pt.build(objs, {sun}, env);  // (the device opens)
    if (!pt.gpu_async()) continue;
    std::vector<PTObject> moved = objs;
    auto submits = [&] { return pt.gpu_submits(); };
    uint64_t a = 0;
    /* A whole upload: a mesh added and taken away again changes the geometry both times. */
    auto extra = primitives::ico_sphere(0.3f, 2);
    std::vector<PTObject> more = objs;
    more.push_back({&extra->render_mesh_tangents(), Mat4::translate({0, 3, 0}), &m_ball});
    pt.build(more, {sun}, env);
    a = submits();
    const double whole_ms = time_ms([&] { pt.build(objs, {sun}, env); });
    const uint64_t whole_sub = submits() - a;
    moved[0].model = Mat4::translate({0.3f, 0.0f, 0.0f}) * moved[0].model;
    a = submits();
    const double inst_ms = time_ms([&] { pt.build(moved, {sun}, env); });
    const uint64_t inst_sub = submits() - a;
    m_ball[0]->base_color = Vec3(0.3f, 0.6f, 0.9f);
    m_ball[0]->touch();
    a = submits();
    const double mat_ms = time_ms([&] { pt.build(moved, {sun}, env); });
    const uint64_t mat_sub = submits() - a;
    m_ball[0]->base_color = Vec3(0.8f);
    m_ball[0]->touch();
    rep.row({"", r.name, f1(whole_ms), std::to_string(whole_sub), f1(inst_ms), std::to_string(inst_sub), f1(mat_ms), std::to_string(mat_sub)});
  }
  rep.note("Every device renders whole samples of the frame and the sums are averaged, so devices of any speed combine "
           "without seams (Cycles splits work across devices the same way). The unit tests check each device against the CPU.");
}

static void spring_chain_row(Report &rep) {
/* A hundred spring chains (a dense hairstyle: strands 4 cm apart with 2 cm radii, touching) of three bones, and of
 * ten: a frame's step plain, with collision, with separation too (task 0177: the unit test prints these, this row
 * keeps them). */
  auto bone = [](Scene &s, const std::string &name, GameObject *parent, Vec3 pos, Quat rot, float len) {
    GameObject *g = s.create(name, parent);
    g->set_local_position(pos);
    g->set_local_rotation(rot);
    Bone *b = g->add<Bone>();
    b->length = len;
    b->rest_position = pos;
    b->rest_rotation = rot;
    return g;
  };
  auto frame_ms = [&](int bones, double *plain, double *with_collision) {
    Scene s;
    GameObject *root = s.create("Rig");
    root->add<Armature>();
    GameObject *hip = bone(s, "Hips", root, {0, 1, 0}, Quat(), 0.2f);
    for (int c = 0; c < 100; c++) {
      GameObject *g = hip;
      for (int i = 1; i <= bones; i++)
        g = bone(s, "Strand" + std::to_string(c) + std::to_string(i), g, i == 1 ? Vec3(0.04f * (c % 10), 0.2f, 0.04f * (c / 10)) : Vec3(0, 0.05f, 0),
                 i == 1 ? Quat::euler({180, 0, 0}) : Quat(), 0.05f);
      spring::add(*s.find_by_name("Strand" + std::to_string(c) + "1"), 0);
    }
    auto run = [&](bool separate, bool collide) {
      for (const auto &o : s.objects())
        if (SpringBone *sb = o->get<SpringBone>()) sb->separate = separate, sb->collide = collide;
      for (int f = 0; f < 10; f++) spring::step(s, 1.0f / 60.0f);  // (warm)
      ScopedTimer t;
      for (int f = 0; f < 60; f++) {
        hip->set_local_position({0.01f * f, 1, 0});
        spring::step(s, 1.0f / 60.0f);
      }
      return t.ms() / 60.0;
    };
    *plain = run(false, false), *with_collision = run(false, true);
    return run(true, true);
  };
  rep.table({"spring chains (100)", "plain ms / frame", "with collision", "with separation too", "target"});
  for (int bones : {3, 10}) {
    double p = 0, c = 0;
    const double all = frame_ms(bones, &p, &c);
    rep.row({std::to_string(bones) + " bones", strprintf("%.3f", p), strprintf("%.3f", c), strprintf("%.3f", all), bones == 3 ? "1.0" : "5.0"});
  }
}

static void autophysics_row(Report &rep) {
/* AutoPhysics' centroidal solve (task 0118): a jump and a run as an animator keys them, 100 frames at 30 fps
 * (task 0177: the unit test checks the laws hold; the time is here). */
  auto smooth = [](float t) { t = std::min(1.0f, std::max(0.0f, t)); return t * t * (3.0f - 2.0f * t); };
  body::CentroidalInput jump, run;
  for (int k = 0; k < 100; k++) {
    float y = 1.0f, z = 0.0f;
    if (k < 40) y = 1.0f - 0.15f * std::sin(3.14159f * smooth((k - 25) / 15.0f)), z = 0.1f * smooth((k - 30) / 10.0f);
    else if (k < 60) y = std::max(0.95f, 0.95f + 0.35f * std::sin(3.14159f * (k - 40) / 20.0f)), z = 0.1f + 0.5f * (k - 40) / 20.0f;
    else y = 1.0f - 0.15f * std::sin(3.14159f * smooth((k - 60) / 25.0f)), z = 0.6f + 0.1f * smooth((k - 60) / 10.0f);
    jump.com.push_back({0.0f, y, z});
    run.com.push_back({0.0f, 0.95f + 0.03f * std::cos(2.0f * 3.14159f * k / 12.0f), 3.0f * k / 30.0f});
  }
  jump.contacts = {{{-0.12f, 0, 0.1f}, 0, 39}, {{0.12f, 0, 0.1f}, 0, 39}, {{-0.12f, 0, 0.7f}, 60, 99}, {{0.12f, 0, 0.7f}, 60, 99}};
  for (int s = 0; s * 12 < 100; s++) {
    const int from = s * 12, to = std::min(99, s * 12 + 7);
    run.contacts.push_back({{s % 2 ? 0.1f : -0.1f, 0.0f, 3.0f * (from + to) * 0.5f / 30.0f}, from, to});
  }
  rep.table({"AutoPhysics clip (100 frames)", "solved", "passes", "steps", "Newton residual (g)", "Euler residual (m g)", "ms", "target ms"});
  for (auto [name, in] : {std::pair<const char *, body::CentroidalInput *>{"a jump", &jump}, {"a run", &run}}) {
    const body::CentroidalResult r = body::solve_centroidal(*in);
    rep.row({name, r.solved ? "yes" : "no", std::to_string(r.passes), std::to_string(r.iterations), strprintf("%.1e", r.linear_residual), strprintf("%.1e", r.angular_residual), f1(r.ms), "1000"});
  }
}

static void test_physics(Report &rep, const Options &o) {
  rep.title("Physics: Blendity's sphere physics vs Jolt",
            "N rigid boxes dropped in a pile onto a plane; average ms per 60 Hz frame over 2 simulated seconds. Blendity's "
            "fallback tests every pair (O(n^2)); Jolt uses a broad phase, sleeping and a multithreaded solver.");
  rep.table({"bodies", "Blendity ms/frame", "Jolt ms/frame", "Jolt speed-up"});
  for (int n : o.quick ? std::vector<int>{100, 500} : std::vector<int>{100, 500, 2000, 5000}) {
    double ms[2] = {-1, -1};
    for (int k = 0; k < 2; k++) {
      if (k == 1 && !physics_jolt_available()) continue;
      if (k == 0 && n > 2000) continue;  // O(n^2): minutes
      Scene s;
      GameObject *ground = s.create("Ground");
      ground->add<MeshFilter>()->mesh = primitives::plane(200.0f, 1);
      ground->add<MeshRenderer>();
      ground->add<ColliderComponent>()->shape = 4;
      auto cube = primitives::cube();
      int side = (int)std::ceil(std::cbrt((double)n));
      for (int i = 0; i < n; i++) {
        GameObject *g = s.create("Box");
        g->add<MeshFilter>()->mesh = cube;
        g->add<MeshRenderer>();
        g->add<ColliderComponent>();
        g->add<Rigidbody>();
        g->set_local_position({(i % side) * 1.1f - side * 0.55f, 1.0f + (i / (side * side)) * 1.1f, ((i / side) % side) * 1.1f - side * 0.55f});
      }
      PlayContext ctx;
      ctx.dt = 1.0f / 60.0f;
      s.start(ctx);
      if (k == 1 && !s.physics) continue;
      // Scene::update can recreate Jolt after a body is re-enabled. Time
      // the two solvers directly so the fallback column stays independent.
      ScopedTimer t;
      for (int f = 0; f < 120; f++) {
        if (k == 0) physics_step(s, ctx.dt);
        else physics_world_step(*s.physics, ctx.dt);
      }
      ms[k] = t.ms() / 120.0;
    }
    rep.row({std::to_string(n), ms[0] < 0 ? "(skipped)" : f2(ms[0]), ms[1] < 0 ? "-" : f2(ms[1]),
             ms[0] > 0 && ms[1] > 0 ? f1(ms[0] / ms[1]) + "x" : "-"});
  }
  spring_chain_row(rep);
  autophysics_row(rep);
}

static void test_modeling_tools(Report &rep, const Options &o) {
  rep.title("Modeling tools at scale",
            "Edit-mode operators on large meshes (an n x n grid / subdivided cube). Interactive tools should stay "
            "under ~100 ms.");
  rep.table({"operator", "faces", "ms"});
  for (int g : o.quick ? std::vector<int>{128, 256} : std::vector<int>{128, 512, 1024}) {
    Mesh m = *primitives::grid(10.0f, g, g);
    uint32_t a = (uint32_t)(g / 2) * (g + 1) + 1, b = a + 1;
    size_t loop = 0;
    double el = time_ms([&] { loop = meshops::edge_loop(m, a, b).size(); });
    rep.row({strprintf("edge loop (%zu verts)", loop), num((double)m.face_count()), f1(el)});
    double lc = time_ms([&] { meshops::loop_cut(m, a, b, 1); });
    rep.row({"loop cut", num((double)m.face_count()), f1(lc)});
    Mesh s = m;
    double so = time_ms([&] { meshops::solidify(s, 0.1f, -1.0f, false, true); });
    rep.row({"solidify (+rim)", num((double)s.face_count()), f1(so)});
    double rn = time_ms([&] { meshops::recalc_normals_outside(s); });
    rep.row({"recalculate normals", num((double)s.face_count()), f1(rn)});
    Mesh mi = m;
    double mr = time_ms([&] { meshops::mirror(mi, true, false, false, 0.001f); });
    rep.row({"mirror X (merge)", num((double)mi.face_count()), f1(mr)});
  }
  /* The overlap check (task 0132): the fast check against the O(n^2)-ish reference on a 50k-face sphere whose seam
   * doubles its vertices (task 0177: the unit test checks they agree; the speed-up is here, about 15x on 32 threads). */
  {
    MeshPtr big = primitives::uv_sphere(1.0f, 256, 196);
    double fast_ms = 0, ref_ms = 0;
    size_t nv = 0, ne = 0;
    for (int k = 0; k < 2; k++) {
      ScopedTimer tf;
      nv = meshops::overlapping_vertices(*big).size(), ne = meshops::overlapping_edges(*big).size();
      fast_ms = tf.ms();
      ScopedTimer tr;
      (void)meshops::overlapping_vertices_reference(*big), (void)meshops::overlapping_edges_reference(*big);
      ref_ms = tr.ms();
    }
    rep.table({"overlap check", "faces", "doubled vertices", "doubled edges", "fast ms", "reference ms", "speed-up", "target"});
    rep.row({"50k-face UV sphere", num((double)big->face_count()), std::to_string(nv), std::to_string(ne), f1(fast_ms), f1(ref_ms), f1(ref_ms / std::max(1e-6, fast_ms)) + "x", "3x"});
  }
}

/* ------------------------------------------------------- Push/Pull stress */

namespace ppstress {

double signed_volume(const Mesh &m) {
  /* In double, relative to the first vertex: a mesh far from the origin
   * would otherwise lose everything to cancellation. */
  if (m.positions.empty()) return 0;
  const Vec3 o = m.positions[0];
  auto d3 = [&](uint32_t i, double *out) {
    out[0] = (double)m.positions[i].x - o.x;
    out[1] = (double)m.positions[i].y - o.y;
    out[2] = (double)m.positions[i].z - o.z;
  };
  double v = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *fv = m.face_verts(f);
    double a[3], b[3], c[3];
    d3(fv[0], a);
    for (uint32_t i = 1; i + 1 < m.face_size(f); i++) {
      d3(fv[i], b);
      d3(fv[i + 1], c);
      v += a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) + a[2] * (b[0] * c[1] - b[1] * c[0]);
    }
  }
  return v / 6.0;
}

/* Every edge used by exactly two faces, in opposite directions. */
bool closed_manifold(const Mesh &m) {
  std::unordered_map<uint64_t, int> dir;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    uint32_t n = m.face_size(f);
    for (uint32_t i = 0; i < n; i++) {
      uint32_t a = v[i], b = v[(i + 1) % n];
      dir[Mesh::edge_key(a, b)] += a < b ? 1 : 16;
    }
  }
  for (auto &[k, c] : dir)
    if (c != 17) return false;
  return true;
}

/* Structural problems: bad indices, short faces, repeated corners, NaN. */
std::string invalid(const Mesh &m) {
  for (Vec3 p : m.positions)
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return "non-finite position";
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t n = m.face_size(f), *v = m.face_verts(f);
    if (n < 3) return "face with < 3 corners";
    for (uint32_t i = 0; i < n; i++) {
      if (v[i] >= m.vert_count()) return "index out of range";
      if (v[i] == v[(i + 1) % n]) return "repeated corner";
    }
  }
  if (!m.uvs.empty() && m.uvs.size() != m.corner_verts.size()) return "UV count mismatch";
  return "";
}

size_t degenerate_faces(const Mesh &m, float scale) {
  size_t n = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    Vec3 an(0.0f);
    const Vec3 o = m.positions[v[0]];  // relative: far from the origin the products would cancel
    for (uint32_t i = 0; i < m.face_size(f); i++) an += cross(m.positions[v[i]] - o, m.positions[v[(i + 1) % m.face_size(f)]] - o);
    if (length(an) * 0.5f < 1e-9f * scale * scale) n++;
  }
  return n;
}

Mesh from(const MeshPtr &p) { return *p; }

void append(Mesh &m, const Mesh &b, const Mat4 &t) {
  uint32_t base = (uint32_t)m.vert_count();
  for (Vec3 p : b.positions) m.add_vert(t.point(p));
  for (size_t f = 0; f < b.face_count(); f++) {
    std::vector<uint32_t> v(b.face_verts(f), b.face_verts(f) + b.face_size(f));
    for (uint32_t &x : v) x += base;
    m.add_face(v.data(), v.size());
  }
}

/* A closed prism from a 2D outline (counter-clockwise seen from +Y). */
Mesh prism(const std::vector<Vec2> &outline, float h) {
  Mesh m;
  const uint32_t n = (uint32_t)outline.size();
  for (Vec2 p : outline) m.add_vert({p.x, 0, p.y});
  for (Vec2 p : outline) m.add_vert({p.x, h, p.y});
  std::vector<uint32_t> bottom, top;
  for (uint32_t i = 0; i < n; i++) {
    top.push_back(n + i);
    bottom.push_back(n - 1 - i);
  }
  m.add_face(top.data(), top.size());
  m.add_face(bottom.data(), bottom.size());
  for (uint32_t i = 0; i < n; i++) {
    uint32_t j = (i + 1) % n;
    m.add_face({i, j, n + j, n + i});
  }
  meshops::recalc_normals_outside(m);
  return m;
}

struct Case {
  std::string name;
  Mesh mesh;
};

std::vector<Case> cases() {
  std::vector<Case> c;
  c.push_back({"cube", from(primitives::cube())});
  {
    Mesh m = from(primitives::cube());
    std::vector<uint8_t> fs(m.face_count(), 0);
    for (size_t f = 0; f < m.face_count(); f++) fs[f] = dot(m.face_normal(f), Vec3(0, 1, 0)) > 0.99f;
    meshops::inset_faces(m, fs, 0.3f);
    c.push_back({"cube, inset top", m});
  }
  c.push_back({"cylinder (32-gon caps)", from(primitives::cylinder(0.5f, 2.0f, 32))});
  c.push_back({"cylinder (128-gon caps)", from(primitives::cylinder(0.5f, 1.0f, 128))});
  c.push_back({"cone (point apex)", from(primitives::cone(0.5f, 1.0f, 16))});
  c.push_back({"UV sphere (tris + quads)", from(primitives::uv_sphere(0.5f, 12, 8))});
  c.push_back({"icosphere (all tris)", from(primitives::ico_sphere(0.5f, 1))});
  c.push_back({"torus (genus 1)", from(primitives::torus(0.5f, 0.2f, 12, 8))});
  c.push_back({"single quad (open)", from(primitives::quad(1.0f))});
  c.push_back({"grid 6x6 (open surface)", from(primitives::grid(2.0f, 6, 6))});
  c.push_back({"L-prism (concave cap)", prism({{0, 0}, {2, 0}, {2, 1}, {1, 1}, {1, 2}, {0, 2}}, 1.0f)});
  {
    std::vector<Vec2> star;
    for (int i = 0; i < 10; i++) {
      float r = i % 2 ? 0.35f : 1.0f, a = i * kPi / 5;
      star.push_back({r * std::cos(a), r * std::sin(a)});
    }
    c.push_back({"star prism (very concave)", prism(star, 0.5f)});
  }
  {
    Mesh m = from(primitives::cube());
    for (Vec3 &p : m.positions)
      if (p.y > 0 && p.x > 0 && p.z > 0) p.y += 0.35f;  // one corner up: a non-planar top
    c.push_back({"cube, non-planar top", m});
  }
  {
    Mesh m = from(primitives::cube());
    for (Vec3 &p : m.positions) p.x += p.y * 0.8f;  // sheared: sides lean over
    c.push_back({"sheared box", m});
  }
  c.push_back({"wedge (slanted faces)", prism({{0, 0}, {2, 0}, {0, 1.2f}}, 1.0f)});
  {
    Mesh m = from(primitives::cube());
    meshops::flip_normals(m);
    c.push_back({"cube, inside-out normals", m});
  }
  {
    /* Every face with its own vertices: a cube that isn't connected. */
    Mesh src = from(primitives::cube()), m;
    for (size_t f = 0; f < src.face_count(); f++) {
      std::vector<uint32_t> v;
      for (uint32_t i = 0; i < src.face_size(f); i++) v.push_back(m.add_vert(src.positions[src.face_verts(f)[i]]));
      m.add_face(v.data(), v.size());
    }
    c.push_back({"cube, unwelded faces", m});
  }
  {
    /* A sliver face (zero area) and collinear corners on the top. */
    Mesh m = from(primitives::cube());
    std::vector<uint8_t> vs(m.vert_count(), 0);
    auto e = m.edge_cache()[0];
    vs[e.first] = vs[e.second] = 1;
    meshops::subdivide_edges(m, vs, 2);  // collinear corners on two faces
    uint32_t a = m.add_vert({-0.5f, 0.5f, -0.5f}), b = m.add_vert({0.5f, 0.5f, -0.5f}), d = m.add_vert({0.0f, 0.5f, -0.5f});
    m.add_face({a, d, b});  // zero area, floating
    c.push_back({"collinear corners + sliver", m});
  }
  {
    /* Non-manifold: a fin sharing an edge with the cube (three faces on one edge). */
    Mesh m = from(primitives::cube());
    auto e = m.edge_cache()[0];
    Vec3 pa = m.positions[e.first], pb = m.positions[e.second];
    Vec3 out = normalize((pa + pb) * 0.5f) * 0.8f;
    uint32_t c0 = m.add_vert(pb + out), c1 = m.add_vert(pa + out);
    m.add_face({e.first, e.second, c0, c1});
    c.push_back({"non-manifold fin", m});
  }
  {
    Mesh m = from(primitives::cube());
    for (Vec3 &p : m.positions) p = p * 1e-4f;
    c.push_back({"tiny cube (0.1 mm)", m});
  }
  {
    Mesh m = from(primitives::cube());
    for (Vec3 &p : m.positions) p = p * 1e4f;
    c.push_back({"huge cube (10 km)", m});
  }
  {
    Mesh m = from(primitives::cube());
    for (Vec3 &p : m.positions) p += Vec3(1e5f, -3e4f, 2e5f);
    c.push_back({"cube far from origin", m});
  }
  {
    Mesh m = from(primitives::cube());
    append(m, *primitives::cube(2.0f), Mat4::trs({2.6f, 0.3f, 0}, Quat::euler({0, 25, 15}), {1, 1, 1}));
    c.push_back({"two boxes, tilted target", m});
  }
  {
    Mesh m = from(primitives::cube());
    for (Vec3 &p : m.positions) p.z *= 0.02f;  // a 2 cm wall
    c.push_back({"thin wall", m});
  }
  c.push_back({"subdivided cube (curved quads)", meshops::subdivide(*primitives::cube(), 2, true)});
  {
    /* A cube with a tunnel through it (genus 1, faces inside the hole). */
    Mesh m = from(primitives::cube());
    std::vector<uint8_t> fs(m.face_count(), 0);
    for (size_t f = 0; f < m.face_count(); f++) fs[f] = dot(m.face_normal(f), Vec3(0, 0, -1)) > 0.99f;
    meshops::inset_faces(m, fs, 0.3f);
    meshops::push_through(m, fs, 1);
    c.push_back({"cube with a tunnel", m});
  }
  return c;
}

/* Connected face regions grown from a seed (random walk over shared edges). */
std::vector<uint8_t> grow_region(const Mesh &m, uint32_t seed, int faces, uint32_t &rng) {
  std::vector<uint8_t> sel(m.face_count(), 0);
  sel[seed] = 1;
  std::unordered_map<uint64_t, std::vector<uint32_t>> by_edge;
  for (size_t f = 0; f < m.face_count(); f++)
    for (uint32_t i = 0; i < m.face_size(f); i++)
      by_edge[Mesh::edge_key(m.face_verts(f)[i], m.face_verts(f)[(i + 1) % m.face_size(f)])].push_back((uint32_t)f);
  std::vector<uint32_t> in{seed};
  for (int k = 1; k < faces; k++) {
    std::vector<uint32_t> cand;
    for (uint32_t f : in)
      for (uint32_t i = 0; i < m.face_size(f); i++)
        for (uint32_t g : by_edge[Mesh::edge_key(m.face_verts(f)[i], m.face_verts(f)[(i + 1) % m.face_size(f)])])
          if (!sel[g]) cand.push_back(g);
    if (cand.empty()) break;
    rng = rng * 1664525u + 1013904223u;
    uint32_t g = cand[(rng >> 8) % cand.size()];
    sel[g] = 1;
    in.push_back(g);
  }
  return sel;
}

}  // namespace ppstress

static void test_pushpull_stress(Report &rep, const Options &o) {
  using namespace ppstress;
  using meshops::PushPullResult;
  rep.title("Push/Pull on odd meshes",
            "SketchUp-style Push/Pull (meshops::push_pull) on every face and on random face groups of 26 awkward meshes "
            "(n-gons, concave and non-planar caps, open surfaces, inside-out normals, unwelded and non-manifold "
            "geometry, slivers, 0.1 mm to 10 km scales, far from the origin), at distances from tiny to huge, "
            "exactly at the hole and join limits, and NaN / infinity. Every result is checked for broken structure, "
            "closed meshes for staying closed, and volume for moving the right way.");
  rep.table({"mesh", "ops", "applied / refused", "moved / walls / hole / join", "problems", "max ms"});
  const char *kinds[] = {"moved", "walls", "hole", "join"};
  size_t total_ops = 0, total_problems = 0, overlap_results = 0;
  size_t overlap_skipped = 0;
  std::vector<std::string> overlap_cases;
  std::vector<std::string> examples;
  std::map<std::string, int> refusals, problem_types;
  std::set<std::string> seen;
  for (Case &cs : cases()) {
    const Mesh &base = cs.mesh;
    AABB bb;
    for (Vec3 p : base.positions) bb.add(p);
    const float scale = std::max(1e-12f, length(bb.max - bb.min));
    const bool closed = closed_manifold(base);
    const double v0 = signed_volume(base);
    /* Volume in the solid's own terms: a pull along the face normal adds solid,
     * whichever way the normals point (an inside-out cube's solid is outside). */
    static const double csign = signed_volume(*primitives::cube()) >= 0 ? 1.0 : -1.0;
    /* Selections: every face (up to 48), then random groups of 2 - 6 faces. */
    std::vector<std::vector<uint8_t>> sels;
    uint32_t rng = 1234567u + (uint32_t)cs.name.size();
    const size_t nf = base.face_count();
    for (size_t f = 0; f < nf && sels.size() < (o.quick ? 12u : 48u); f++) {
      size_t pick = nf <= 48 ? f : (f * 7919u) % nf;
      std::vector<uint8_t> s(nf, 0);
      s[pick] = 1;
      sels.push_back(s);
    }
    for (int k = 0; k < (o.quick ? 4 : 16); k++) {
      rng = rng * 1664525u + 1013904223u;
      sels.push_back(grow_region(base, (rng >> 8) % (uint32_t)nf, 2 + k % 5, rng));
    }
    sels.push_back(std::vector<uint8_t>(nf, 1));  // everything: no outline, must refuse
    if (nf >= 4) {
      std::vector<uint8_t> two(nf, 0);  // two faces far apart: usually disconnected
      two[0] = two[nf - 1] = 1;
      sels.push_back(two);
    }
    size_t ops = 0, applied = 0, refused = 0, problems = 0;
    size_t kind_count[4] = {};
    double max_ms = 0;
    for (size_t selection = 0; selection < sels.size(); selection++) {
      const auto &sel0 = sels[selection];
      meshops::PushPullLimits lim = meshops::push_pull_limits(base, sel0);
      std::vector<float> ds = {0.0f, 1e-9f * scale, 0.01f * scale, -0.01f * scale, 0.2f * scale, -0.2f * scale, 0.6f * scale,
                               -0.6f * scale, 3.0f * scale, -3.0f * scale, 1e3f * scale,
                               std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()};
      if (lim.through > 0) for (float d : {-lim.through, -lim.through * 0.999f, -lim.through * 1.5f}) ds.push_back(d);
      if (lim.contact > 0) for (float d : {lim.contact, lim.contact * 0.999f, lim.contact * 1.5f}) ds.push_back(d);
      for (size_t sample = 0; sample < ds.size(); sample++)
        for (int keep = 0; keep < 2; keep++) {
          const float d = ds[sample];
          Mesh m = base;
          std::vector<uint8_t> sel = sel0;
          PushPullResult res = PushPullResult::Moved;
          std::string err;
          ScopedTimer t;
          bool ok = meshops::push_pull(m, sel, d, keep == 0, &res, &err);
          max_ms = std::max(max_ms, t.ms());
          ops++;
          auto problem = [&](const std::string &what) {
            problems++;
            const std::string type = what.substr(0, what.find(" ("));
            problem_types[type]++;
            if (const char *dbg = std::getenv("BLENDITY_PP_DEBUG")) {
              std::string q = dbg;
              size_t bar = q.find('|');
              static bool dumped = false;
              if (!dumped && cs.name.find(q.substr(0, bar)) != std::string::npos && what.find(q.substr(bar + 1)) != std::string::npos) {
                dumped = true;
                auto dump = [](const char *title, const Mesh &mm, const std::vector<uint8_t> &fs) {
                  std::printf("--- %s: %zu verts, %zu faces\n", title, mm.vert_count(), mm.face_count());
                  for (size_t i = 0; i < mm.vert_count(); i++) std::printf("v%zu %.5f %.5f %.5f\n", i, mm.positions[i].x, mm.positions[i].y, mm.positions[i].z);
                  for (size_t f = 0; f < mm.face_count(); f++) {
                    std::printf("f%zu%s n(%.2f %.2f %.2f):", f, f < fs.size() && fs[f] ? "*" : "", mm.face_normal(f).x, mm.face_normal(f).y, mm.face_normal(f).z);
                    for (uint32_t k = 0; k < mm.face_size(f); k++) std::printf(" %u", mm.face_verts(f)[k]);
                    std::printf("\n");
                  }
                };
                std::printf("=== %s: %s, d = %g, keep = %d\n", cs.name.c_str(), what.c_str(), d, keep);
                dump("before", base, sel0);
                dump("after", m, sel);
                {
                  std::vector<std::pair<uint32_t, uint32_t>> pairs;
                  meshops::overlapping_faces(m, 2e-3f * scale, &pairs);
                  for (auto &pr : pairs) std::printf("overlap f%u f%u\n", pr.first, pr.second);
                }
                std::fflush(stdout);
              }
            }
            if (seen.insert(cs.name + "|" + type).second && examples.size() < 150)
              examples.push_back(strprintf("%s: %s (d = %g, %s, %zu faces selected, result %s)", cs.name.c_str(), what.c_str(), d,
                                           keep ? "new face" : "merge", (size_t)std::count(sel0.begin(), sel0.end(), 1), kinds[(int)res]));
          };
          if (!ok) {
            refused++;
            refusals[err]++;
            if (base.positions != m.positions || base.corner_verts != m.corner_verts) problem("refused but changed the mesh");
            if (!std::isfinite(d) || std::count(sel0.begin(), sel0.end(), 1) == (long long)nf) continue;
            continue;
          }
          applied++;
          kind_count[(int)res]++;
          if (!std::isfinite(d)) { problem("accepted a non-finite distance"); continue; }
          std::string bad = invalid(m);
          if (!bad.empty()) { problem(bad); continue; }
          if (std::count(sel.begin(), sel.end(), 1) == 0 && std::fabs(d) > 1e-7f && res != PushPullResult::Hole && res != PushPullResult::Joined)
            problem("lost the selection");
          if (closed && !closed_manifold(m)) problem("a closed mesh came out open / non-manifold");
          if (closed && std::fabs(d) > 1e-6f * scale) {
            const double v1 = signed_volume(m), dv = (v1 - v0) * csign;
            double tol = 1e-4 * (double)scale * scale * scale;
            if (res == PushPullResult::Hole && dv > tol) problem("a hole added volume");
            else if (res == PushPullResult::Joined && dv < -tol) problem("a join removed volume");
            else if ((res == PushPullResult::Moved || res == PushPullResult::Extruded) && dv * d < -tol)
              problem(strprintf("volume moved the wrong way (%+.3g)", dv));
            if (v0 * v1 < 0 && std::fabs(v1) > tol) problem("turned inside out");
          }
          size_t degen = degenerate_faces(m, scale);
          if (degen > degenerate_faces(base, scale)) problem(strprintf("new zero-area faces (%zu)", degen - degenerate_faces(base, scale)));
          /* Faces on top of each other (or a hair apart): the z-fighting artifacts. */
          if (m.face_count() < 400) {
            const size_t ov = meshops::overlapping_faces(m, 2e-3f * scale), ov0 = meshops::overlapping_faces(base, 2e-3f * scale);
            if (ov > ov0) {
              overlap_results++;
              const float limit = d < 0 ? lim.through : lim.contact;
              const char *relation = limit <= 0 ? "none" : std::fabs(d) < limit ? "before" : std::fabs(d) == limit ? "at" : "past";
              std::string faces;
              for (size_t f = 0; f < sel0.size(); f++)
                if (sel0[f]) faces += strprintf(" %zu", f);
              overlap_cases.push_back(strprintf(
                  "%s seed=%u selection=%zu sample=%zu mode=%s scale=%.9g d=%.9g %s=%.9g relation=%s result=%s added=%zu faces:%s",
                  cs.name.c_str(), 1234567u + (uint32_t)cs.name.size(), selection, sample, keep ? "new" : "merge",
                  scale, d, d < 0 ? "through" : "contact", limit, relation, kinds[(int)res], ov - ov0, faces.c_str()));
              if (std::getenv("BLENDITY_PP_DEBUG")) problem(strprintf("new overlapping faces (%zu)", ov - ov0));
            }
          } else overlap_skipped++;
        }
    }
    total_ops += ops;
    total_problems += problems;
    rep.row({cs.name, num((double)ops), strprintf("%zu / %zu", applied, refused),
             strprintf("%zu / %zu / %zu / %zu", kind_count[0], kind_count[1], kind_count[2], kind_count[3]), num((double)problems), f2(max_ms)});
  }
  rep.note(strprintf("%zu Push/Pull operations, %zu problems", total_ops, total_problems));
  rep.note(strprintf("%zu results with faces newly on top of each other (z-fighting). Overlap check skipped for %zu results with 400 or more faces.",
                     overlap_results, overlap_skipped));
  for (const auto &entry : overlap_cases) rep.note("Push/Pull overlap " + entry);
  for (auto &[why, n] : refusals) rep.note(strprintf("refused %d x: %s", n, why.c_str()));
  for (auto &[type, n] : problem_types) rep.note(strprintf("problem %d x: %s", n, type.c_str()));
  for (const std::string &e : examples) rep.note(e);

  /* The interactive operator on the same meshes: P, the mouse swept back and
   * forth across the view (through the hole and join snaps), then a click,
   * Esc or a right-click; undo must give the mesh back exactly. */
  rep.table({"mesh (editor)", "faces tried", "confirmed", "cancelled", "undo exact", "avg frame ms"});
  Editor ed;
  ed.init_headless(1000, 700);
  ed.command("create Cube");
  ed.step_frame_headless();
  GameObject *obj = nullptr;
  ed.scene().for_each([&](GameObject &g) {
    if (g.name == "Cube" && (!obj || g.id > obj->id)) obj = &g;
  });
  if (!obj) return;
  const uint64_t id = obj->id;
  const Recti view = ed.scene_view_rect();
  const int cx = view.x + view.w / 2, cy = view.y + view.h / 2;
  auto ev = [](platform::EventType t, int x, int y, int key = 0, int button = 0) {
    platform::Event e;
    e.type = t;
    e.x = x;
    e.y = y;
    e.key = key;
    e.button = button;
    return e;
  };
  size_t total_bad = 0;
  for (Case &cs : cases()) {
    if (o.quick && cs.mesh.face_count() > 200) continue;
    ed.command("edit off");  // out of Edit Mode while the mesh is swapped
    GameObject *g = ed.scene().find(id);
    if (!g) break;
    g->get<MeshFilter>()->mesh = std::make_shared<Mesh>(cs.mesh);
    ed.commit_change("Push/Pull test mesh");  // one undo step, so undo comes back to this mesh
    ed.select_object(id);
    ed.command("edit face");
    const size_t nf = cs.mesh.face_count();
    int tried = 0, confirmed = 0, cancelled = 0, exact = 0;
    ScopedTimer t;
    int frames = 0;
    for (size_t k = 0; k < nf && tried < (o.quick ? 3 : 8); k += std::max<size_t>(1, nf / 8), tried++) {
      GameObject *cur = ed.scene().find(id);
      if (!cur) break;
      const std::vector<Vec3> before = cur->get<MeshFilter>()->mesh->positions;
      ed.command(strprintf("fsel %zu", k));
      ed.step_frame_headless({ev(platform::EventType::MouseMove, cx, cy)});
      ed.step_frame_headless({ev(platform::EventType::KeyDown, cx, cy, platform::KEY_P), ev(platform::EventType::KeyUp, cx, cy, platform::KEY_P)});
      for (int s = 0; s < 24; s++) {  // sweep: up past the join, down past the hole
        int y = cy + (int)(std::sin(s * 0.55f) * view.h * 0.45f);
        ed.step_frame_headless({ev(platform::EventType::MouseMove, cx + s * 3, y)});
        frames++;
      }
      const int how = tried % 3;  // click, Esc, right-click
      if (how == 0) {
        ed.step_frame_headless({ev(platform::EventType::MouseDown, cx, cy - 60, 0, 0)});
        ed.step_frame_headless({ev(platform::EventType::MouseUp, cx, cy - 60, 0, 0)});
        confirmed++;
        GameObject *after = ed.scene().find(id);
        if (!after || after->get<MeshFilter>()->mesh->positions == before) { frames += 2; exact++; continue; }  // refused: nothing to undo
        platform::Event z = ev(platform::EventType::KeyDown, cx, cy, platform::KEY_Z);
        z.mods = platform::MOD_CTRL;
        ed.step_frame_headless({z});
      }
      else if (how == 1) {
        ed.step_frame_headless({ev(platform::EventType::KeyDown, cx, cy, platform::KEY_ESCAPE)});
        cancelled++;
      }
      else {
        ed.step_frame_headless({ev(platform::EventType::MouseDown, cx, cy, 0, 1)});
        ed.step_frame_headless({ev(platform::EventType::MouseUp, cx, cy, 0, 1)});
        cancelled++;
      }
      frames += 4;
      GameObject *now = ed.scene().find(id);
      if (now && now->get<MeshFilter>()->mesh->positions == before) exact++;
    }
    total_bad += (size_t)(tried - exact);
    rep.row({cs.name, std::to_string(tried), std::to_string(confirmed), std::to_string(cancelled), strprintf("%d / %d", exact, tried),
             f2(t.ms() / std::max(1, frames))});
  }
  rep.note(total_bad ? strprintf("%zu interactive Push/Pulls did not restore exactly", total_bad)
                     : "every interactive Push/Pull was undone or cancelled back to the exact mesh");
}

/* The modifiers and tools added with the modifier stack (Bevel, Weld,
 * Triangulate, Wireframe, Displace, Simple Deform, Cast, Screw), vertex /
 * edge extrusion, Limited Dissolve, the knife's edge / face splits, Join and
 * Separate, and every parametric shape - on the same awkward meshes as
 * Push/Pull, with ordinary, zero, negative, huge and NaN settings. Nothing may
 * crash, and every result must be a structurally valid mesh. */
/* Task 0045 (ADR 0024): every Edit Mode operator, through the editor (so its undo commit carries the groups), on the
 * Push/Pull stress meshes with two vertex groups and random selections. Every group must keep one finite weight in
 * 0..1 per vertex, and a vertex left where an old one was must keep that vertex's weights. */
/* Skin weights by inpainting (task 0057, ADR 0028): automatic weights and transfer on tubes of 5k to 50k vertices,
 * and the editor's frames while a 50k bind solves on its worker thread. Target: 50k in at most 2 s on 8 threads. */
static void sw_tube(Mesh &m, float radius, int rings, int segs) {
  for (int r = 0; r <= rings; r++)
    for (int s = 0; s < segs; s++) {
      const float t = (float)r / (float)rings, a = 6.2831853f * (float)s / (float)segs;
      m.add_vert({radius * std::cos(a), 4.0f * t, radius * std::sin(a)});
    }
  for (int r = 0; r < rings; r++)
    for (int s = 0; s < segs; s++) {
      const uint32_t i0 = (uint32_t)(r * segs + s), i1 = (uint32_t)(r * segs + (s + 1) % segs);
      m.add_face({i0, i1, i1 + (uint32_t)segs, i0 + (uint32_t)segs});
    }
}

static void test_skin_weights_stress(Report &rep, const Options &o) {
  rep.title("Skin weights by inpainting (task 0057)",
            "A tube along Y with 12 bones: automatic weights (trusted vertices, then the inpainting solve), and transfer onto a "
            "5 % wider copy. Then the editor binds the 50k tube on its worker thread while frames go on.");
  rep.table({"vertices", "auto ms", "inpainted", "transfer ms", "solver", "partition error"});
  std::vector<BoneSegment> bones;
  for (int i = 0; i < 12; i++) bones.push_back({strprintf("B%d", i), {0, 4.0f * i / 12.0f, 0}, {0, 4.0f * (i + 1) / 12.0f, 0}});
  double ms50k = 0.0;
  for (int segs : {48, 96, 128}) {
    const int rings = segs == 48 ? 104 : segs == 96 ? 208 : 390;
    if (o.quick && segs > 48) break;
    Mesh body;
    sw_tube(body, 0.3f, rings, segs);
    InpaintReport ra, rt;
    std::string err;
    ScopedTimer ta;
    const bool ok_a = automatic_skin_weights(body, bones, InpaintOptions{}, &ra, &err);
    const double ms_a = ta.ms();
    Mesh cloth;
    sw_tube(cloth, 0.315f, rings, segs);
    ScopedTimer tt;
    const bool ok_t = transfer_skin_weights(body, cloth, InpaintOptions{}, &rt, &err);
    const double ms_t = tt.ms();
    float worst = 0.0f;
    for (size_t v = 0; v < cloth.vert_count(); v++) {
      float sum = 0.0f;
      for (const VertexGroup &g : cloth.vertex_groups) sum += g.weights[v];
      worst = std::max(worst, std::fabs(sum - 1.0f));
    }
    if (body.vert_count() > 45000) ms50k = ms_a;
    rep.row({num((double)body.vert_count()), ok_a ? f1(ms_a) : "failed", num((double)ra.inpainted), ok_t ? f1(ms_t) : "failed", ra.solver,
             strprintf("%.2g", worst)});
  }
  if (ms50k > 0.0)
    rep.note(strprintf("50k vertices: %.0f ms on %d threads (target: 2000 ms on 8). %s", ms50k, JobSystem::global().thread_count(),
                       ms50k <= 2000.0 ? "Within it." : "OVER the target."));
  if (o.quick) return;
  /* The editor: the bind runs on its worker thread; the frames meanwhile stay short. */
  Editor ed;
  ed.init_headless(1280, 720);
  ed.command("create Armature");
  GameObject *arm = ed.scene().find_by_name("Armature");
  GameObject *g = ed.scene().create("SkinBody");
  auto mesh = std::make_shared<Mesh>();
  sw_tube(*mesh, 0.3f, 390, 128);
  g->add<MeshFilter>()->mesh = mesh;
  g->add<MeshRenderer>();
  g->add<SkinModifier>()->object = arm ? arm->name : "Armature";
  ed.step_frame_headless();
  ScopedTimer whole;
  double worst_frame = 0.0;
  {
    ScopedTimer f;
    ed.command("skin bind SkinBody");
    ed.step_frame_headless();
    worst_frame = f.ms();
  }
  int frames = 1;
  while (ed.skin_job_running_for_test() && whole.ms() < 60000.0) {
    ScopedTimer f;
    ed.step_frame_headless();
    worst_frame = std::max(worst_frame, f.ms());
    frames++;
  }
  rep.note(strprintf("Editor, 50k-vertex bind on the worker thread: done in %.0f ms over %d frames; the slowest frame %.1f ms (the "
                     "responsiveness rule: nothing over 100 ms).",
                     whole.ms(), frames, worst_frame));
}

/* Keyframe animation (task 0059): sampling and applying a clip of 200 tracks (rotations of 67 bones, Auto keys) once a
 * frame. Target: at most 0.2 ms. */
static void locomotion_row(Report &rep) {
/* Locomotion in Play (task 0127): a person walking forward for 3 s under W, the component's own step time a frame
 * (task 0177: the unit test checks the walk; its budget of 0.2 ms is this row). */
  const bool was_live = Locomotion::live;
  Locomotion::live = true;
  Scene s;
  GameObject *rig = create_rig(s, false, Vec3(0.0f));
  Locomotion *lc = rig->add<Locomotion>();
  const GroundGrid ground = locomotion::ground_for(s);
  PlayContext start;
  s.start(start);
  const float dt = 1.0f / 60.0f;
  float t = 0.0f, cost = 0.0f, worst = 0.0f;
  int frames = 0;
  for (int i = 0; i < 180; i++) {
    PlayContext ctx;
    ctx.dt = dt, ctx.time = t, ctx.key_down = [](int k) { return k == platform::KEY_W; };
    s.update(ctx);
    locomotion::step(s, dt, ground);
    solve_constraints(s);
    t += dt, cost += lc->cost_ms_, worst = std::max(worst, lc->cost_ms_), frames++;
  }
  Locomotion::live = was_live;
  rep.table({"Locomotion (W for 3 s)", "frames", "ms / frame", "worst frame ms", "walked (m)", "target ms", "budget"});
  rep.row({"a humanoid rig", std::to_string(frames), strprintf("%.3f", cost / frames), strprintf("%.3f", worst), f2(rig->world_position().z), "0.2", cost / frames <= 0.2 ? "ok" : "OVER"});
}

static void test_animation_stress(Report &rep, const Options &o) {
  rep.title("Keyframe animation (task 0059)",
            "A chain of bones under a root, each turned by three Euler tracks with keys every 10 frames (Auto), applied with "
            "apply_clip at frames across the clip.");
  rep.table({"tracks", "keys", "ms per frame", "target", "budget"});  // (round 468: the last cell is ok / OVER by the row's own target)
  Scene s;
  GameObject *root = s.create("Root");
  GameObject *parent = root;
  AnimationClip clip;
  std::string path;
  for (int b = 0; b < 67; b++) {
    GameObject *g = s.create(strprintf("B%d", b), parent);
    path = path.empty() ? g->name : path + "/" + g->name;
    for (int a = 0; a < 3; a++)
      for (int f = 0; f <= 120; f += 10) clip.track(path, "Rotation", a).set_key((float)f, (float)((b * 7 + a * 13 + f) % 90));
    parent = g;
  }
  size_t keys = 0;
  for (const AnimTrack &t : clip.tracks) keys += t.keys.size();
  const int frames = o.quick ? 200 : 2000;
  ScopedTimer t;
  for (int i = 0; i < frames; i++) apply_clip(clip, *root, (float)(i % 120) + 0.5f);
  const double per = t.ms() / frames;
  rep.row({std::to_string(clip.tracks.size()), std::to_string(keys), strprintf("%.4f", per), "0.2", per <= 0.2 ? "ok" : "OVER"});
  rep.note(strprintf("%zu tracks: %.4f ms a frame (target 0.2 ms). %s", clip.tracks.size(), per, per <= 0.2 ? "Within it." : "OVER the target."));

  /* A sequence (task 0062): 4 tracks, each two copies of the clip overlapping by half (a crossfade all the way along
   * the overlap), sampled and applied once a frame. Target: at most 0.5 ms. */
  for (int k = 0; k < 4; k++) {
    const std::string cp = strprintf("Assets/Animations/StressSeq%d.anim", k);
    AnimationClipPtr c = create_clip_asset(cp, "");
    if (!c) return rep.note("Couldn't write the sequence's clips (BLENDITY_PROJECT)");
    c->tracks = clip.tracks;
    c->length = 120;
    c->touch();
  }
  Sequence seq;
  seq.tracks.resize(4);
  for (int k = 0; k < 4; k++)
    for (int n = 0; n < 2; n++) {
      SeqInstance i;
      i.clip = strprintf("Assets/Animations/StressSeq%d.anim", k), i.name = strprintf("C%d_%d", k, n), i.start = (float)(n * 60);
      seq.tracks[(size_t)k].items.push_back(i);
    }
  AnimValues vals;
  ScopedTimer ts;
  for (int i = 0; i < frames; i++) {
    vals.clear();
    sample_sequence(seq, (float)(60 + i % 60) + 0.5f, vals);  // (inside the overlap: both instances of each track sampled)
    apply_anim_values(vals, root);
  }
  const double per_seq = ts.ms() / frames;
  rep.row({"4 x 2 x " + std::to_string(clip.tracks.size()) + " (sequence)", std::to_string(keys * 8), strprintf("%.4f", per_seq), "0.5", per_seq <= 0.5 ? "ok" : "OVER"});
  rep.note(strprintf("A sequence of 4 tracks crossfading 201-track clips: %.4f ms a frame (target 0.5 ms). %s", per_seq,
                     per_seq <= 0.5 ? "Within it." : "OVER the target."));
  for (int k = 0; k < 4; k++) {
    const std::string cp = strprintf("Assets/Animations/StressSeq%d.anim", k);
    std::remove(resolve_asset_path(cp).c_str());
    forget_clip_assets(cp);
  }
  locomotion_row(rep);
}

/* Round 468: the two timing rows `vgroups` held, shared with the `posing` section that writes them now. */
struct SkinPoseTiming {
  size_t vertices = 0;
  double ms[2] = {1e30, 1e30};  // Linear, Dual Quaternion
};
static SkinPoseTiming skin_pose_timing() {
  /* Task 0047: posing a 50k-vertex mesh skinned to a 3-bone chain (automatic weights), Linear and Dual Quaternion. */
  SkinPoseTiming out;
  Scene sc;
  GameObject *rig = sc.create("Rig");
  Armature *arm = rig->add<Armature>();
  GameObject *b0 = sc.create("B0", rig);
  b0->add<Bone>()->length = 0.7f;
  b0->set_local_position({0, -1, 0});
  b0->get<Bone>()->rest_position = {0, -1, 0};
  GameObject *b1 = sc.create("B1", b0);
  b1->add<Bone>()->length = 0.7f;
  b1->set_local_position({0, 0.7f, 0});
  b1->get<Bone>()->rest_position = {0, 0.7f, 0};
  GameObject *b2 = sc.create("B2", b1);
  b2->add<Bone>()->length = 0.6f;
  b2->set_local_position({0, 0.7f, 0});
  b2->get<Bone>()->rest_position = {0, 0.7f, 0};
  GameObject *body = sc.create("Body");
  MeshPtr m = primitives::uv_sphere(1.0f, 256, 196);
  body->add<MeshFilter>()->mesh = m;
  auto *sk = body->add<SkinModifier>();
  sk->object = "Rig";
  skin_bind_automatic(*sk, *m);
  (void)body->evaluated_mesh()->render_mesh_tangents();
  out.vertices = m->vert_count();
  for (int dq = 0; dq < 2; dq++) {
    arm->deform = dq;
    for (int r = 0; r < 8; r++)
      out.ms[dq] = std::min(out.ms[dq], time_ms([&] {
                               b1->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.1f * (r + 1)));
                               (void)body->evaluated_mesh()->render_mesh_tangents();
                             }));
  }
  return out;
}

struct IkTiming {
  double moved = 1e30, still = 1e30, big = 1e30;
  float worst = 0.0f;
};
static IkTiming ik_timing() {
  /* Task 0048: a humanoid rig's four IK chains solved with every target moved, and with nothing moved (a hash each). */
  IkTiming out;
  Scene sc;
  create_rig(sc, false, {});
  GameObject *t[4] = {sc.find_by_name("LeftFootIK"), sc.find_by_name("RightFootIK"), sc.find_by_name("LeftHandIK"), sc.find_by_name("RightHandIK")};
  Vec3 home[4];
  for (int k = 0; k < 4; k++) home[k] = t[k]->world_position();
  for (int r = 0; r < 20; r++) {
    out.moved = std::min(out.moved, time_ms([&] {
                           for (int k = 0; k < 4; k++) t[k]->set_world_position(home[k] + Vec3(0.05f * std::sin(r * 0.7f + k), 0.2f, 0.05f * std::cos(r * 0.3f)));
                           solve_constraints(sc);
                         }));
    out.still = std::min(out.still, time_ms([&] { solve_constraints(sc); }));
    GameObject *shin = sc.find_by_name("LeftLowerLeg");
    out.worst = std::max(out.worst, length(shin->world_matrix().point({0, shin->get<Bone>()->length, 0}) - t[0]->world_position()));
  }
  /* The per-frame walk in a big scene: 20k other objects, nothing moved (the editor pays this every frame). */
  for (int k = 0; k < 20000; k++) sc.create(strprintf("Prop%d", k));
  for (int r = 0; r < 10; r++) out.big = std::min(out.big, time_ms([&] { solve_constraints(sc); }));
  return out;
}

static void test_vgroups_stress(Report &rep, const Options &o) {
  using namespace ppstress;
  rep.title("Vertex groups through every Edit Mode operator",
            "Two groups (a ramp along X and a random one) on each Push/Pull stress mesh; each operator on a random selection in "
            "the editor; then the groups are checked: sizes, finite weights in 0..1, and vertices that stayed keep theirs.");
  rep.table({"mesh", "ops", "size errors", "bad weights", "moved weights"});
  static const char *kOps[] = {"merge_distance", "delete", "dissolve_vertices", "dissolve_faces", "dissolve_limited", "subdivide_edges",
                               "loopcut", "bevel", "extrude", "extrude_individual", "extrude_edges", "inset", "triangulate_faces",
                               "tris_to_quads", "poke", "split", "duplicate", "collapse", "connect", "edge_split", "merge_center",
                               "fill", "smart_fill", "delete_loose", "flip_faces", "shrink_fatten", "to_sphere", "randomize",
                               "spin", "thicken", "shell", "recess", "taper", "grid", "array", "push_pull", "smooth"};
  size_t total_ops = 0, total_size = 0, total_bad = 0, total_moved = 0;
  uint32_t rng = 4242u;
  auto rnd = [&] { return rng = rng * 1664525u + 1013904223u; };
  int done = 0;
  for (Case &cs : cases()) {
    if (o.quick && done++ >= 6) break;
    size_t ops = 0, size_err = 0, bad = 0, moved = 0;
    for (const char *op : kOps) {
      Editor ed;
      ed.init_headless(800, 600);
      GameObject *g = ed.scene().create("VG");
      MeshPtr m = std::make_shared<Mesh>(cs.mesh);
      AABB b;
      for (Vec3 p : m->positions) b.add(p);
      VertexGroup ramp{"Ramp", {}}, noise{"Noise", {}};
      for (const Vec3 &p : m->positions) {
        ramp.weights.push_back(std::max(0.0f, std::min(1.0f, (p.x - b.min.x) / std::max(1e-6f, b.max.x - b.min.x))));
        noise.weights.push_back((rnd() >> 8) / 16777216.0f);
      }
      m->vertex_groups = {ramp, noise};
      m->touch();
      g->add<MeshFilter>()->mesh = m;
      ed.command("select VG");
      ed.mark_changed_for_test("vgroups stress");
      ed.step_frame_headless();
      const bool faces = (rnd() >> 16) % 2;
      ed.command(faces ? "edit face" : "edit vertex");
      std::string sel = faces ? "fsel" : "vsel";  // (the high bits: an LCG's low ones repeat)
      for (size_t k = 0, n = faces ? m->face_count() : m->vert_count(); k < n; k++)
        if ((rnd() >> 16) % 4 == 0) sel += " " + std::to_string(k);
      ed.command(sel);
      ed.step_frame_headless();
      ed.command(std::string("editop ") + op);
      ed.step_frame_headless();
      ed.step_frame_headless();
      ed.command("edit off");
      ed.step_frame_headless();
      ops++;
      GameObject *a = ed.scene().find_by_name("VG");
      const Mesh *r = a && a->mesh_filter() ? a->mesh_filter()->mesh.get() : nullptr;
      if (!r || !r->groups_fit() || r->vertex_groups.size() != 2) {
        size_err++;
        continue;
      }
      for (const VertexGroup &vg : r->vertex_groups)
        for (float w : vg.weights) bad += !(std::isfinite(w) && w >= -1e-6f && w <= 1.0f + 1e-6f);
      /* Vertices left exactly where an old one was keep its weights (the first old vertex there). */
      std::unordered_map<uint64_t, uint32_t> at;
      auto key = [](Vec3 p) {
        uint32_t k[3];
        std::memcpy(k, &p, sizeof(k));
        return ((uint64_t)k[0] * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)k[1] * 0xC2B2AE3D27D4EB4Full) ^ ((uint64_t)k[2] * 0x165667B19E3779F9ull);
      };
      std::unordered_map<uint64_t, int> count;
      for (uint32_t i = 0; i < (uint32_t)m->vert_count(); i++) at.emplace(key(m->positions[i]), i), count[key(m->positions[i])]++;
      for (size_t i = 0; i < r->vert_count(); i++) {
        auto it = at.find(key(r->positions[i]));
        if (it == at.end() || count[it->first] != 1) continue;  // new, or several old vertices there
        moved += r->vertex_groups[0].weights[i] != m->vertex_groups[0].weights[it->second];
      }
    }
    /* The modifiers too: each generative one after a group-limited Displace, on the mesh with groups. */
    {
      Scene sc;
      GameObject *g = sc.create("M");
      MeshPtr m = std::make_shared<Mesh>(cs.mesh);
      m->vertex_groups = {{"Ramp", std::vector<float>(m->vert_count(), 0.5f)}};
      g->add<MeshFilter>()->mesh = m;
      auto *d = g->add<DisplaceModifier>();
      d->vertex_group = "Ramp";
      for (const char *type : {"SubdivisionSurface", "MirrorModifier", "ArrayModifier", "SolidifyModifier", "BevelModifier", "TriangulateModifier",
                               "WeldModifier", "WireframeModifier", "ScrewModifier", "DecimateModifier"}) {
        Component *c = g->add_component(create_component(type));
        auto *d2 = g->add<DisplaceModifier>();  // after it: needs the groups to have come through
        d2->vertex_group = "Ramp";
        const Mesh *r = g->evaluated_mesh();
        ops++;
        if (!r || !r->groups_fit() || r->find_group("Ramp") < 0) size_err++;
        else
          for (float w : r->vertex_groups[0].weights) bad += !(std::isfinite(w) && w >= -1e-6f && w <= 1.0f + 1e-6f);
        g->remove_component(d2);
        g->remove_component(c);
      }
    }
    rep.row({cs.name, num((double)ops), num((double)size_err), num((double)bad), num((double)moved)});
    total_ops += ops, total_size += size_err, total_bad += bad, total_moved += moved;
  }
  rep.note(strprintf("%zu operations; %zu with groups the wrong size, %zu weights not finite or out of 0..1, %zu weights that moved off a "
                     "vertex that stayed (all should be 0)",
                     total_ops, total_size, total_bad, total_moved));
  /* Task 0046: a Weight Paint stroke on a 50k-vertex mesh, per dab (a 200-pixel drag at radius 40: a dab every 10). */
  {
    Editor ed;
    ed.init_headless(1200, 800);
    GameObject *g = ed.scene().create("Blob");
    MeshPtr m = primitives::uv_sphere(1.0f, 256, 196);
    m->vertex_groups = {{"G", std::vector<float>(m->vert_count(), 0.0f)}};
    g->add<MeshFilter>()->mesh = m;
    g->add<MeshRenderer>();
    g->set_world_position({0, 20, 0});
    ed.command("select Blob");
    ed.command("camera 0 30 4 0 20 0");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    ed.command("weightpaint on");
    ed.command("wpbrush add 40 0.1 1");
    ed.step_frame_headless();
    int x = 0, y = 0;
    ed.project_to_window({0, 20, 0}, x, y);
    /* A long stroke (201 dabs) and a one-dab stroke: their difference is 200 dabs; the one-dab stroke is the press and
     * release around them (the mesh copy, normals, neighbours, then touch and the undo step). */
    double long_ms = 1e30, one_ms = 1e30;
    for (int r = 0; r < 4; r++) {
      ed.command("wpbrush subtract 40 1 1");  // back to 0 first, so every stroke changes weights
      ed.command(strprintf("wpstroke %d %d %d %d", x - 100, y, x + 100, y));
      ed.command("wpbrush add 40 0.1 1");
      ed.step_frame_headless();
      std::string back_and_forth = "wpstroke";  // ten passes of 200 pixels: 201 dabs
      for (int k = 0; k <= 10; k++) back_and_forth += strprintf(" %d %d", k % 2 ? x + 100 : x - 100, y);
      long_ms = std::min(long_ms, time_ms([&] { ed.command(back_and_forth); }));
      ed.step_frame_headless();
      one_ms = std::min(one_ms, time_ms([&] { ed.command(strprintf("wpstroke %d %d", x + 30, y + 15)); }));
      ed.step_frame_headless();
    }
    float painted = 0.0f;
    for (float w : ed.scene().find_by_name("Blob")->mesh_filter()->mesh->vertex_groups[0].weights) painted = std::max(painted, w);
    const double dab = std::max(0.0, (long_ms - one_ms) / 200.0);
    rep.row({strprintf("Weight Paint on %zu vertices: a dab / a stroke's press and release (ms)", m->vert_count()), f2(dab), f2(one_ms), "-", "-"});
    rep.note(strprintf("Task 0046's target: a stroke step on a 50k-vertex mesh in at most 8 ms: %.2f ms a dab (press and release %.2f ms; "
                       "weights painted: %s): %s",
                       dab, one_ms, painted > 0.0f ? "yes" : "NO", dab <= 8.0 && painted > 0.0f ? "met" : "NOT MET"));
  }
  /* Round 468: the skin pose change and IK timing rows (tasks 0047 and 0048) are in the `posing` section now, under a
   * header with ms columns the comparison reads; this section keeps its robustness rows. */
  rep.note("Round 468: the skin pose change and IK timing rows moved to the `posing` section (blendity_stress --only posing).");
  /* The cost groups add to a stack that re-runs every frame (Edit Mode's cage, a deformer before a generative
   * modifier): a 25k-vertex mesh through Subdivision Surface, with and without two groups to carry. */
  {
    MeshPtr base = primitives::uv_sphere(1.0f, 180, 140);
    double ms[3] = {1e30, 1e30, 1e30};  // no groups, groups with the map kept, groups with the map built afresh
    for (int with = 0; with < 3; with++) {
      Scene sc;
      GameObject *g = sc.create("S");
      MeshPtr m = std::make_shared<Mesh>(*base);
      if (with) m->vertex_groups = {{"A", std::vector<float>(m->vert_count(), 0.3f)}, {"B", std::vector<float>(m->vert_count(), 0.7f)}};
      g->add<MeshFilter>()->mesh = m;
      auto *sub = g->add<SubdivisionSurface>();
      for (int r = 0; r < 4; r++)
        ms[with] = std::min(ms[with], time_ms([&] {
                     sub->levels = 1 + (r % 2);  // a change every time: a full evaluation
                     sub->levels = 1;
                     if (with == 2) sub->group_map.reset();
                     m->touch();
                     (void)g->evaluated_mesh();
                   }));
    }
    rep.row({strprintf("Subdivision of %zu vertices: no groups / two groups carried (ms)", base->vert_count()), f2(ms[0]), f2(ms[1]), "-", "-"});
    rep.note(strprintf("Carrying two groups through Subdivision Surface on %zu vertices costs %.1f ms on top of %.1f ms per re-run "
                       "(%.1f ms the first time, when the map is built)",
                       base->vert_count(), ms[1] - ms[0], ms[0], ms[2] - ms[0]));
  }
}

static void test_modifier_tools_stress(Report &rep, const Options &o) {
  using namespace ppstress;
  rep.title("Modifiers, n-gon tools and shapes on odd meshes",
            "Every new modifier with ordinary and hostile settings (0, negative, huge, NaN), vertex / edge extrusion on random "
            "selections, Limited Dissolve, random knife cuts, Join and Separate, on the 26 Push/Pull meshes; then every "
            "parametric shape with random and extreme settings. Each result is checked for broken structure.");
  rep.table({"mesh", "ops", "problems", "max ms"});
  const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
  size_t total_ops = 0, total_problems = 0;
  std::map<std::string, int> problem_types;
  std::vector<std::string> examples;
  for (Case &cs : cases()) {
    const Mesh &base = cs.mesh;
    AABB bb;
    for (Vec3 p : base.positions) bb.add(p);
    const float s = std::max(1e-6f, length(bb.max - bb.min));
    size_t ops = 0, problems = 0;
    double max_ms = 0;
    auto run = [&](const char *what, const std::function<void(Mesh &)> &fn) {
      Mesh m = base;
      ScopedTimer t;
      fn(m);
      max_ms = std::max(max_ms, t.ms());
      ops++;
      const std::string bad = invalid(m);
      if (!bad.empty()) {
        problems++;
        problem_types[bad]++;
        if (examples.size() < 60) examples.push_back(strprintf("%s: %s -> %s", cs.name.c_str(), what, bad.c_str()));
      }
    };
    // Paint each original face a distinct colour, including alpha. Every child corner must still identify its parent.
    {
      Mesh painted = base;
      auto layer = painted.make_color("Corner stress", ColorAttribute::Domain::Corner, {});
      for (size_t f = 0; f < painted.face_count(); ++f)
        for (uint32_t k = painted.face_offsets[f]; k < painted.face_offsets[f+1]; ++k) layer.rgba[k] = Vec4(1,0,0,float(f+1));
      painted.color_attributes.push_back(std::move(layer));
      const Mesh refined = meshops::subdivide_simple(painted);
      const int index = refined.find_color("Corner stress");
      bool ok = index >= 0 && refined.color_fits(refined.color_attributes[(size_t)index]) && refined.corner_count() == painted.corner_count()*4;
      for (size_t f = 0; ok && f < painted.face_count(); ++f)
        for (size_t k = size_t(painted.face_offsets[f])*4; k < size_t(painted.face_offsets[f+1])*4; ++k)
          if (std::fabs(refined.color_attributes[(size_t)index].rgba[k].w-float(f+1)) > 1e-3f) ok = false;
      ++ops;
      if (!ok) { ++problems; ++problem_types["subdivided corner colour lost its parent face"]; }
    }
    for (float w : {0.02f * s, 0.0f, -0.1f * s, 10.0f * s, nan})
      for (int seg : {1, 3}) run("bevel", [&](Mesh &m) { meshops::bevel_modifier(m, w, seg, 30.0f); });
    run("bevel all edges", [&](Mesh &m) { meshops::bevel_modifier(m, 0.01f * s, 2, -1.0f); });
    for (int mv : {3, 4, 5, 100}) run("triangulate", [&](Mesh &m) { meshops::triangulate_min(m, mv); });
    for (float d : {0.0f, 1e-4f * s, 0.5f * s, 10.0f * s}) run("weld", [&](Mesh &m) { meshops::merge_by_distance(m, d); });
    for (float th : {0.01f * s, 0.0f, 5.0f * s, nan})
      for (int keep = 0; keep < 2; keep++) run("wireframe", [&](Mesh &m) { meshops::wireframe(m, th, true, keep != 0); });
    for (float st : {0.1f * s, -1.0f * s, 0.0f, 1e6f, nan})
      for (int dir = 0; dir < 4; dir++) run("displace", [&](Mesh &m) { meshops::displace(m, st, 0.5f, 0.3f * s, dir, 3, 5); });
    for (int mode = 0; mode < 4; mode++)
      for (float amt : {45.0f, -720.0f, 0.0f, 1e-8f, nan})
        for (int axis = 0; axis < 3; axis++)
          run("simple deform", [&](Mesh &m) { meshops::simple_deform(m, mode, mode <= 1 ? amt : amt / 90.0f, axis, 0.2f, 0.8f); });
    run("simple deform, inverted limits", [&](Mesh &m) { meshops::simple_deform(m, 1, 90.0f, 2, 0.9f, 0.1f); });
    /* Task 0042: the Curve modifier along ordinary and hostile curves, every type and axis. */
    {
      Scene sc;
      GameObject *owner = sc.create("Owner");
      auto *cm = owner->add<CurveModifier>();
      cm->object = "Path";
      Curve *cv = sc.create("Path")->add<Curve>();
      const std::vector<std::vector<CurvePoint>> curves = {
          {{Vec3(0, 0, 0), 0, 1}, {Vec3(s, 0, s), 30, 1}, {Vec3(2 * s, s, 0), 0, 2}},
          {{Vec3(0, 0, 0), 0, 1}, {Vec3(0, 0, 0), 0, 1}},
          {{Vec3(0, 0, 0), nan, nan}, {Vec3(nan, 0, 0), 0, 1}, {Vec3(s, 0, 0), 0, 0}},
          {{Vec3(0, 0, 0), 0, 1}, {Vec3(1e30f, 0, 0), 0, 1e6f}, {Vec3(0, inf, 0), 0, 1}},
          {{Vec3(0, 0, 0), 0, 1}, {Vec3(0, s, 0), 0, 1}, {Vec3(0, 2 * s, 0), 0, 1}}};
      for (int type = 0; type < 3; type++)
        for (int closed = 0; closed < 2; closed++)
          for (int axis = 0; axis < 6; axis += (o.quick ? 2 : 1))
            for (const auto &pts : curves) {
              cv->type = type;
              cv->closed = closed != 0;
              cv->points = pts;
              cm->deform_axis = axis;
              run("curve modifier", [&](Mesh &m) { cm->modify(m); });
            }
    }
    /* Task 0043: the Lattice modifier, both interpolations, ordinary and hostile offsets and boxes. */
    {
      Scene sc;
      GameObject *owner = sc.create("Owner");
      auto *lm = owner->add<LatticeModifier>();
      lm->object = "Box";
      GameObject *box = sc.create("Box");
      Lattice *lt = box->add<Lattice>();
      box->set_local_scale(Vec3(s));
      for (int interp = 0; interp < 2; interp++)
        for (int res : {2, 4, 7})
          for (int kind = 0; kind < 4; kind++) {
            lt->interpolation = interp;
            lt->resample(res, res, res);
            for (int i = 0; i < lt->control_point_count(); i++) {
              const float k = (float)((i * 7919) % 13) / 13.0f - 0.5f;
              lt->offsets[(size_t)i] = kind == 0 ? Vec3(k * 0.3f, -k * 0.2f, k * 0.1f)
                                     : kind == 1 ? Vec3(i % 3 ? nan : 0.1f, 0, 0)
                                     : kind == 2 ? Vec3(1e30f, -1e30f, inf)
                                                 : Vec3(0.2f, 0, 0);
            }
            box->set_local_scale(kind == 3 ? Vec3(s, 0.0f, s) : Vec3(s));  // the last: a box flattened to nothing
            run("lattice modifier", [&](Mesh &m) { lm->modify(m); });
          }
    }
    /* Task 0044: the Mesh Deform modifier with ordinary and hostile cages (moved after Bind, NaN, huge, flat). */
    {
      Scene sc;
      GameObject *owner = sc.create("Owner");
      auto *md = owner->add<MeshDeformModifier>();
      md->object = "Cage";
      GameObject *cage = sc.create("Cage");
      auto *cmf = cage->add<MeshFilter>();
      for (int kind = 0; kind < 5; kind++) {
        MeshPtr c = kind % 2 ? primitives::ico_sphere(s, 1) : primitives::cube(2.0f * s);
        cmf->mesh = c;
        md->unbind();
        const bool bound = md->bind(nullptr);
        Mesh &cm = *mesh_make_mutable(cmf->mesh);
        for (size_t i = 0; i < cm.positions.size(); i++) {
          Vec3 &v = cm.positions[i];
          if (kind == 0) v = v * 1.2f + Vec3(0.1f * s, 0, 0);
          if (kind == 1) v.x += (i % 2 ? 0.3f : -0.2f) * s;
          if (kind == 2 && i == 3) v = Vec3(nan, 0, 0);
          if (kind == 3) v = v * 1e30f;
          if (kind == 4) v.y = 0.0f;  // flattened after Bind
        }
        cm.touch();
        if (bound) run("mesh deform", [&](Mesh &m) { md->modify(m); });
      }
    }
    for (int shape = 0; shape < 3; shape++)
      for (float f : {1.0f, -2.0f, 0.0f, nan}) run("cast", [&](Mesh &m) { meshops::cast(m, shape, f, 0.0f, 1); });
    for (float ang : {360.0f, 90.0f, -720.0f, 0.0f})
      for (int steps : {2, 16})
        run("screw", [&](Mesh &m) { meshops::screw(m, ang, steps, ang == 90.0f ? 0.5f * s : 0.0f, 1, ang == 0.0f ? 3 : 1, true, false); });
    /* Vertex / edge extrusion from random selections (wire edges included). */
    uint32_t rng = 99991u + (uint32_t)cs.name.size();
    for (int k = 0; k < (o.quick ? 4 : 12); k++)
      run("extrude verts / edges", [&](Mesh &m) {
        std::vector<uint8_t> sel(m.vert_count(), 0);
        for (size_t v = 0; v < sel.size(); v++) {
          rng = rng * 1664525u + 1013904223u;
          sel[v] = (rng >> 24) < (uint32_t)(k * 20 + 10);
        }
        meshops::extrude_verts_edges(m, sel);
        for (size_t v = 0; v < sel.size(); v++)
          if (sel[v]) m.positions[v] += Vec3(0.1f, 0.2f, 0.0f) * s;
        meshops::extrude_verts_edges(m, sel);  // again, from the new ends
      });
    run("limited dissolve", [&](Mesh &m) { meshops::dissolve_limited(m, 1.0f); });
    run("limited dissolve 30", [&](Mesh &m) { meshops::dissolve_limited(m, 30.0f); });
    /* Knife: split random edges and then their face, the way the tool does. */
    for (int k = 0; k < (o.quick ? 4 : 16); k++)
      run("knife", [&](Mesh &m) {
        if (!m.face_count()) return;
        rng = rng * 1664525u + 1013904223u;
        const size_t f = (rng >> 8) % m.face_count();
        const uint32_t n = m.face_size(f);
        if (n < 3) return;
        const uint32_t i = (rng >> 4) % n, j = (i + 1 + (rng >> 12) % std::max(1u, n - 1)) % n;
        const uint32_t a0 = m.face_verts(f)[i], a1 = m.face_verts(f)[(i + 1) % n];
        const uint32_t b0 = m.face_verts(f)[j], b1 = m.face_verts(f)[(j + 1) % n];
        const float ta = (float)((rng >> 16) % 100) / 100.0f, tb = (float)((rng >> 20) % 100) / 100.0f;
        const uint32_t va = meshops::split_edge(m, a0, a1, ta);
        const uint32_t vb = (Mesh::edge_key(a0, a1) == Mesh::edge_key(b0, b1)) ? va : meshops::split_edge(m, b0, b1, tb);
        meshops::split_face(m, f, va, vb);
      });
    run("join with itself", [&](Mesh &m) {
      const Mesh copy = m;
      meshops::append_mesh(m, copy, Mat4::trs({s, 0, 0}, Quat::euler({0, 30, 0}), {-1, 1, 1}), {0, 1});
    });
    /* This round's tools: Slice, Spin, Seams from Sharp, imprinting shapes and bent cuts. */
    for (int axis = 0; axis < 3; axis++)
      for (int clear = 0; clear < 3; clear++)
        run("slice", [&](Mesh &m) {
          Vec3 n(0.0f);
          n[axis] = 1.0f;
          meshops::slice(m, (bb.min + bb.max) * 0.5f + Vec3(0.013f, 0.017f, 0.011f) * s, n, clear);
        });
    run("slice, NaN plane", [&](Mesh &m) { meshops::slice(m, Vec3(nan), {0, 1, 0}, 0); });
    for (float ang : {360.0f, 90.0f, -45.0f})
      run("spin", [&](Mesh &m) {
        std::vector<uint8_t> sel(m.vert_count(), 0);
        for (size_t v = 0; v < sel.size(); v += 3) sel[v] = 1;
        meshops::spin(m, sel, (bb.min + bb.max) * 0.5f, {0, 1, 0}, ang, 6);
      });
    run("seams from sharp", [&](Mesh &m) { meshops::seams_from_sharp(m, 30.0f); });
    for (size_t f = 0; f < std::min<size_t>(base.face_count(), o.quick ? 3 : 8); f++)
      run("imprint a square", [&](Mesh &m) {
        const Vec3 c = m.face_center(f), n = normalize(m.face_normal(f));
        Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), v = cross(n, u);
        const float r = 0.02f * s;
        meshops::imprint_loop(m, f, {c - u * r - v * r, c + u * r - v * r, c + u * r + v * r, c - u * r + v * r});
      });
    run("bent cut", [&](Mesh &m) {
      if (!m.face_count() || m.face_size(0) < 4) return;
      const uint32_t *fv = m.face_verts(0);
      meshops::split_face_path(m, 0, fv[0], fv[2], {m.face_center(0)});
    });
    /* Plasticity tools and attaching drawn shapes to faces. */
    for (float th : {0.02f * s, 0.0f, 5.0f * s, nan})
      run("shell", [&](Mesh &m) {
        std::vector<uint8_t> open(m.face_count(), 0);
        if (!open.empty()) open[0] = 1;
        meshops::shell(m, open, th);
      });
    for (float ang : {5.0f, -30.0f, 89.0f, nan})
      run("draft", [&](Mesh &m) {
        std::vector<uint8_t> sel(m.face_count(), 1);
        meshops::draft(m, sel, ang, {0, 1, 0});
      });
    for (int count : {1, 3, 12}) run("radial array", [&](Mesh &m) { meshops::radial_array(m, count, 1, 360.0f, 1e-5f * s); });
    run("attach an arc to a face's side", [&](Mesh &m) {
      if (!m.face_count() || m.face_size(0) < 3) return;
      const uint32_t a = m.face_verts(0)[0], b = m.face_verts(0)[1];
      const Vec3 n = normalize(m.face_normal(0)), mid = (m.positions[a] + m.positions[b]) * 0.5f;
      Vec3 out = normalize(cross(m.positions[b] - m.positions[a], n));
      if (!std::isfinite(out.x)) return;
      if (meshops::point_in_face(m, 0, mid + out * 0.01f * s, 1e-4f * s)) out = out * -1.0f;
      meshops::attach_face(m, 0, a, b, {mid + out * 0.1f * s});
    });
    /* Shapes drawn across several faces: circles and squares of random size and
     * place over each face's plane, crossing its edges, corners and outline. */
    for (int k = 0; k < (o.quick ? 6 : 24); k++)
      run("imprint across faces", [&](Mesh &m) {
        if (!m.face_count()) return;
        rng = rng * 1664525u + 1013904223u;
        const size_t f = (rng >> 8) % m.face_count();
        const Vec3 n = normalize(m.face_normal(f));
        if (!std::isfinite(n.x)) return;
        Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), v = cross(n, u);
        const float r = (0.05f + 0.6f * (float)((rng >> 4) % 1000) / 1000.0f) * s;
        const Vec3 c = m.face_center(f) + u * (0.3f * s * ((float)((rng >> 12) % 100) / 100.0f - 0.5f));
        const int sides = k % 3 == 0 ? 4 : 5 + (int)((rng >> 20) % 20);
        std::vector<Vec3> loop;
        for (int i = 0; i < sides; i++) {
          const float a = 2.0f * kPi * i / sides + (k % 3 == 0 ? kPi / 4 : 0.1f * k);
          loop.push_back(c + (u * std::cos(a) + v * std::sin(a)) * r);
        }
        std::vector<size_t> inner;
        meshops::imprint_loop_across(m, loop, n, &inner);
        for (size_t g : inner)
          if (g >= m.face_count()) m.positions.assign(1, Vec3(nan));  // flag a bad index through the check
      });
    /* Smart Fill: holes from random deleted faces, cracks from unwelded copies, wire loops. */
    for (int k = 0; k < (o.quick ? 4 : 12); k++)
      run("smart fill holes", [&](Mesh &m) {
        if (m.face_count() < 2) return;
        std::vector<uint8_t> drop(m.face_count(), 0);
        for (int i = 0; i <= k % 3; i++) {
          rng = rng * 1664525u + 1013904223u;
          drop[(rng >> 8) % m.face_count()] = 1;
        }
        meshops::delete_faces(m, drop);
        meshops::smart_fill(m);
      });
    run("smart fill a crack", [&](Mesh &m) {
      if (!m.face_count() || m.face_size(0) < 3) return;
      const uint32_t a = m.face_verts(0)[0], a2 = m.add_vert(m.positions[a]);
      m.corner_verts[m.face_offsets[0]] = a2;  // face 0 lets go of one corner: a crack along two edges
      m.touch();
      meshops::smart_fill(m);
    });
    run("smart fill on wires and nothing", [&](Mesh &m) {
      const uint32_t a = m.add_vert(Vec3(0.0f)), b = m.add_vert(Vec3(s, 0, 0)), c = m.add_vert(Vec3(2 * s, 0, 0));
      m.add_loose_edge(a, b);
      m.add_loose_edge(b, c);
      m.add_loose_edge(c, a);  // a loop on a line: nothing to fill
      meshops::smart_fill(m);
      meshops::smart_fill(m);  // and again: nothing new
    });
    run("imprint across faces, degenerate loop", [&](Mesh &m) {
      if (!m.face_count()) return;
      const Vec3 c = m.face_center(0), n = m.face_normal(0);
      meshops::imprint_loop_across(m, {c, c, c, c}, n);
      meshops::imprint_loop_across(m, {c, c + Vec3(1, 0, 0) * s, c + Vec3(2, 0, 0) * s}, n);
      meshops::imprint_loop_across(m, {Vec3(nan), c, c + Vec3(0, 0, 1)}, n);
    });
    run("fillet a face's outline", [&](Mesh &m) {
      if (!m.face_count()) return;
      std::vector<Vec3> loop;
      for (uint32_t k = 0; k < m.face_size(0); k++) loop.push_back(m.positions[m.face_verts(0)[k]]);
      auto f = meshops::fillet_polygon(loop, true, 0.05f * s, 4, m.face_normal(0));
      std::vector<uint32_t> fv;
      for (const Vec3 &p : f) fv.push_back(m.add_vert(p + m.face_normal(0) * s));
      if (fv.size() >= 3) m.add_face(fv.data(), fv.size());
    });
    run("separate loose parts", [&](Mesh &m) {
      std::vector<int> part;
      const size_t n = meshops::loose_parts(m, part);
      for (size_t k = 0; k < n && k < 8; k++) {
        std::vector<uint8_t> sel(m.face_count(), 0);
        for (size_t f = 0; f < m.face_count(); f++) sel[f] = part[f] == (int)k;
        Mesh piece = meshops::extract_faces(m, sel);
        if (!invalid(piece).empty()) m.positions.assign(1, Vec3(nan));  // flag it through the check
      }
    });
    total_ops += ops;
    total_problems += problems;
    rep.row({cs.name, num((double)ops), num((double)problems), f2(max_ms)});
  }
  /* Parametric shapes: every shape with its defaults, random settings and extremes. */
  size_t shape_ops = 0, shape_problems = 0;
  double max_ms_shapes = 0.0;
  uint32_t rng = 4242u;
  auto rnd = [&](float lo, float hi) {
    rng = rng * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(rng >> 8) / 16777216.0f;
  };
  for (int k = 0; k < kShapeCount; k++)
    for (int trial = 0; trial < (o.quick ? 6 : 30); trial++) {
      ProceduralShape ps;
      ps.shape = k;
      if (trial > 0) {
        ps.size = {rnd(-2, 5), rnd(-2, 5), rnd(-2, 5)};
        ps.radius = rnd(0, 3);
        ps.radius2 = rnd(0, 3);
        ps.thickness = rnd(0, 4);
        ps.height = rnd(0, 4);
        ps.angle = rnd(-10, 400);
        ps.segments = (int)rnd(-3, 70);
        ps.rings = (int)rnd(-3, 40);
        ps.sides = (int)rnd(-3, 20);
        ps.steps = (int)rnd(-3, 60);
        ps.subdivisions = (int)rnd(-3, 9);
        ps.fill_under = trial % 2 == 0;
      }
      if (trial == 1) ps.radius = ps.height = ps.thickness = ps.radius2 = 0.0f, ps.size = {0, 0, 0};
      if (trial == 2) ps.radius = ps.height = 1e6f, ps.size = {1e6f, 1e6f, 1e6f};
      ScopedTimer t;
      MeshPtr m = ps.build();
      shape_ops++;
      const std::string bad = m ? invalid(*m) : "no mesh";
      if (!bad.empty() || !m->face_count()) {
        shape_problems++;
        problem_types[bad.empty() ? "a shape with no faces" : bad]++;
        if (examples.size() < 80) examples.push_back(strprintf("shape %s trial %d: %s", kShapeNames[k], trial, bad.empty() ? "no faces" : bad.c_str()));
      }
    }
  /* Round 480 (task 0456): a Blockout object built from the new shapes - a wedge, stairs, an arch, an outline and a box, with random and extreme numbers
   * (0, 1 and 257 steps, an angle of 0 and 720, an inner radius above the outer, an outline of three points in a line, of 256 and 300, crossing itself,
   * not a number) - snapshotted and built as the editor does, on the field path and, where the build has it, the exact one; closed, or refused by name. */
  {
    size_t blockout_ops = 0, blockout_problems = 0, blockout_skipped = 0;
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    for (int trial = 0; trial < (o.quick ? 12 : 60); trial++) {
      Scene sc;
      GameObject *bo = sc.create("Blockout");
      bo->add<Blockout>();
      auto piece = [&](int shape, int op, Vec3 at) {
        GameObject *g = sc.create("Piece", bo);
        BlockoutPiece *bp = g->add<BlockoutPiece>();
        bp->shape = shape, bp->operation = op;
        g->set_local_position(at);
        return bp;
      };
      BlockoutPiece *base = piece(0, 0, Vec3(0.0f));
      base->size = {4.0f, 3.0f, 4.0f};
      BlockoutPiece *wedge = piece(3, trial % 4 == 0 ? 1 : 0, Vec3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)));
      wedge->size = {rnd(0, 3), rnd(0, 3), rnd(0, 4)};
      BlockoutPiece *stairs = piece(4, 0, Vec3(rnd(-1, 1), -0.5f, rnd(-1, 1)));
      stairs->size = {rnd(0, 3), rnd(0, 3), rnd(0, 4)};
      stairs->steps = trial % 5 == 0 ? 0 : trial % 5 == 1 ? 1 : trial % 5 == 2 ? 257 : 2 + trial % 9;
      stairs->fill_under = trial % 2 == 0;
      BlockoutPiece *arch = piece(5, trial % 3 == 0 ? 1 : 0, Vec3(rnd(-1, 1), 0.0f, rnd(-1, 1)));
      arch->radius = rnd(0, 2), arch->inner_radius = trial % 4 == 1 ? 3.0f : rnd(0, 2), arch->height = rnd(0, 2);
      arch->angle = trial % 6 == 0 ? 0.0f : trial % 6 == 1 ? 720.0f : trial % 6 == 2 ? qnan : rnd(-10, 400);
      arch->segments = (int)rnd(-3, 40);
      BlockoutPiece *outline = piece(6, trial % 7 == 0 ? 1 : 0, Vec3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)));
      outline->height = rnd(0, 3);
      const float w = rnd(0.5f, 3.0f);
      const int what = trial % 7;
      if (what == 0) outline->outline = {{0, 0}, {w, 0}, {w, w}, {0, w}};
      else if (what == 1) outline->outline = {{0, 0}, {2 * w, 0}, {2 * w, w}, {w, w}, {w, 2 * w}, {0, 2 * w}};
      else if (what == 2) outline->outline = {{0, 0}, {w, 0}, {2 * w, 0}};
      else if (what == 3) outline->outline = {{0, 0}, {w, w}, {w, 0}, {0, w}};
      else if (what == 4) {
        for (int k = 0; k < (trial % 2 ? 256 : 300); k++) outline->outline.push_back({w * std::cos(2.0f * kPi * (float)k / 256.0f), w * std::sin(2.0f * kPi * (float)k / 256.0f)});
      }
      else if (what == 5) outline->outline = {{0, 0}, {w, 0}, {qnan, 0}, {0, w}};
      else outline->room = true, outline->outline = {{0, 0}, {w, 0}, {w, w}, {0, w}};
      for (blockout::Path path : {blockout::Path::Field, blockout::Path::Crisp}) {
        if (path == blockout::Path::Crisp && !blockout::crisp_available()) continue;
        std::vector<blockout::Piece> pieces;
        blockout::Settings settings;
        blockout_snapshot(*bo, pieces, settings);
        settings.path = path, settings.cell = 0.1f;
        Mesh built;
        blockout::Report report;
        ScopedTimer t;
        const bool ok = blockout::build(pieces, settings, built, nullptr, &report);
        max_ms_shapes = std::max(max_ms_shapes, t.ms());
        blockout_ops++;
        blockout_skipped += report.skipped.size();
        if (!ok) continue;  // (refused by name: not a problem)
        const std::string bad = invalid(built);
        if (bad.empty()) continue;
        blockout_problems++;
        problem_types[bad]++;
        if (examples.size() < 80) examples.push_back(strprintf("blockout from new shapes, trial %d, %s: %s", trial, path == blockout::Path::Crisp ? "exact" : "field", bad.c_str()));
      }
    }
    shape_ops += blockout_ops, shape_problems += blockout_problems;
    rep.row({strprintf("a Blockout object built from the new shapes (%zu builds, %zu pieces skipped by name)", blockout_ops, blockout_skipped), num((double)blockout_ops), num((double)blockout_problems), f2(max_ms_shapes)});
  }
  rep.row({"parametric shapes", num((double)shape_ops), num((double)shape_problems), "-"});
  rep.note(strprintf("%zu operations on odd meshes, %zu problems; %zu shapes built, %zu problems", total_ops, total_problems, shape_ops,
                     shape_problems));
  for (auto &[type, n] : problem_types) rep.note(strprintf("problem %d x: %s", n, type.c_str()));
  for (const std::string &e : examples) rep.note(e);
  (void)inf;

  /* Task 0041: a deforming modifier's field dragged on a 50k-face mesh. In place: the deformer, then the
   * render mesh's positions, normals and tangents. Full: the copy, the stack, the rebuild and MikkTSpace
   * (what every change cost before). The fastest of several rounds of each, interleaved. */
  {
    Scene sc;
    GameObject *g = sc.create("Twist");
    MeshPtr base = primitives::uv_sphere(1.0f, 256, 196);  // about 50k faces
    base->smooth = true;
    g->add<MeshFilter>()->mesh = base;
    auto *tw = g->add<SimpleDeformModifier>();
    (void)g->evaluated_mesh()->render_mesh_tangents();
    const uint64_t build = g->evaluated_mesh()->render_mesh().build_serial;
    double in_ms = 1e30, full_ms = 1e30;
    float angle = 10.0f;
    for (int r = 0; r < 8; r++) {
      in_ms = std::min(in_ms, time_ms([&] {
                tw->angle = (angle += 1.0f);
                (void)g->evaluated_mesh()->render_mesh_tangents();
              }));
      full_ms = std::min(full_ms, time_ms([&] {
                  Mesh m = *base;
                  tw->modify(m);
                  m.touch();
                  (void)m.render_mesh_tangents();
                }));
    }
    const bool kept = g->evaluated_mesh()->render_mesh().build_serial == build;
    rep.row({strprintf("Simple Deform angle on a %zu-face mesh, per change: in place%s", base->face_count(), kept ? "" : " (REBUILT)"), "1", "0",
             f2(in_ms)});
    rep.row({"  the same change evaluated in full (before task 0041)", "1", "0", f2(full_ms)});
    rep.note(strprintf("Task 0041's target: a deforming field's change on a 50k-face mesh in at most 10 ms: %.2f ms (full path %.2f ms, %.1fx): %s",
                       in_ms, full_ms, full_ms / std::max(1e-9, in_ms), in_ms <= 10.0 && kept ? "met" : "NOT MET"));
    /* The same with Shade Auto Smooth (sharp edges): the normals then go by smoothing fans, the slow kind. */
    MeshPtr sharp = std::make_shared<Mesh>(*base);
    meshops::shade_auto_smooth(*sharp, 30.0f);
    sharp->touch();
    g->get<MeshFilter>()->mesh = sharp;
    (void)g->evaluated_mesh()->render_mesh_tangents();
    const uint64_t build2 = g->evaluated_mesh()->render_mesh().build_serial;
    double in2_ms = 1e30;
    for (int r = 0; r < 8; r++)
      in2_ms = std::min(in2_ms, time_ms([&] {
                 tw->angle = (angle += 1.0f);
                 (void)g->evaluated_mesh()->render_mesh_tangents();
               }));
    const bool kept2 = g->evaluated_mesh()->render_mesh().build_serial == build2;
    rep.row({strprintf("  the same with Shade Auto Smooth (sharp edges)%s", kept2 ? "" : " (REBUILT)"), "1", "0", f2(in2_ms)});
    rep.note(strprintf("With sharp edges (smoothing fans): %.2f ms per change: %s", in2_ms, in2_ms <= 10.0 && kept2 ? "met" : "NOT MET"));
  }
  /* Task 0043: a B-Spline 4 x 4 x 4 lattice deforming a 50k-vertex mesh, the fastest of several runs. */
  {
    Scene sc;
    GameObject *g = sc.create("Blob");
    MeshPtr base = primitives::uv_sphere(1.0f, 256, 196);
    g->add<MeshFilter>()->mesh = base;
    auto *lm = g->add<LatticeModifier>();
    lm->object = "Box";
    GameObject *box = sc.create("Box");
    box->set_local_scale(Vec3(2.2f));
    Lattice *lt = box->add<Lattice>();
    lt->resample(4, 4, 4);
    for (int i = 0; i < lt->control_point_count(); i++) lt->offsets[(size_t)i] = Vec3(0.05f * (i % 3), 0.03f * (i % 5), -0.04f * (i % 2));
    double ms = 1e30;
    Mesh m = *base;
    for (int r = 0; r < 8; r++) {
      m.positions = base->positions;  // untimed: only the deform is measured
      ms = std::min(ms, time_ms([&] { lm->modify(m); }));
    }
    rep.row({strprintf("Lattice (B-Spline 4 x 4 x 4) on a %zu-vertex mesh", base->vert_count()), "1", "0", f2(ms)});
    rep.note(strprintf("Task 0043's target: a 50k-vertex mesh deformed in at most 3 ms: %.2f ms: %s", ms, ms <= 3.0 ? "met" : "NOT MET"));
  }
  /* Task 0044: binding a 20k-vertex mesh to a cage of about 1k triangles (mean value coordinates), then deforming it. */
  {
    Scene sc;
    GameObject *g = sc.create("Body");
    MeshPtr base = primitives::uv_sphere(0.8f, 160, 126);  // about 20k vertices
    g->add<MeshFilter>()->mesh = base;
    auto *md = g->add<MeshDeformModifier>();
    md->object = "Cage";
    GameObject *cage = sc.create("Cage");
    cage->add<MeshFilter>()->mesh = primitives::ico_sphere(1.0f, 3);  // 1,280 triangles
    const bool bound = md->bind(nullptr);
    Mesh m = *base;
    const double bind_ms = time_ms([&] { md->modify(m); });  // the first deform makes the weights
    {
      Mesh &cm = *mesh_make_mutable(cage->get<MeshFilter>()->mesh);
      for (Vec3 &v : cm.positions) v.y *= 1.3f;
      cm.touch();
    }
    double deform_ms = 1e30;
    for (int r = 0; r < 6; r++) {
      m.positions = base->positions;
      deform_ms = std::min(deform_ms, time_ms([&] { md->modify(m); }));
    }
    rep.row({strprintf("Mesh Deform: bind %zu vertices to a %zu-triangle cage", base->vert_count(), md->bind_tris.size() / 3), "1",
             bound ? "0" : "1", f2(bind_ms)});
    rep.row({"  then each deform", "1", "0", f2(deform_ms)});
    rep.note(strprintf("Task 0044's targets: bind in at most 200 ms (%.0f ms: %s), deform in at most 5 ms (%.2f ms: %s)", bind_ms,
                       bind_ms <= 200.0 ? "met" : "NOT MET", deform_ms, deform_ms <= 5.0 ? "met" : "NOT MET"));
  }
}
/* ------------------------------------------------------------------ main */

static void test_curved_surfaces(Report &rep, const Options &o);  // after main, with the crash handler

/* Task 0095 (spike, amends ADR 0013): a rasterising GPU view against the CPU's, both ways to the window. */
static std::vector<gpu::RasterVertex> raster_vertices(const RenderMesh &rm) {
  std::vector<gpu::RasterVertex> v(rm.positions.size());
  for (size_t i = 0; i < v.size(); i++) {
    const Vec3 p = rm.positions[i], n = i < rm.normals.size() ? rm.normals[i] : Vec3(0, 1, 0);
    v[i] = {{p.x, p.y, p.z}, {n.x, n.y, n.z}};
  }
  return v;
}

/* The spike's scene: editor_render's content, the CPU's view of it and the GPU's frame description. */
struct GpuRasterScene {
  static constexpr int W = 1920, H = 1080;
  MeshPtr ico = primitives::ico_sphere(0.5f, 3), floor_mesh = primitives::plane(40.0f, 1), big = primitives::uv_sphere(1.0f, 256, 196);
  std::vector<MaterialPtr> mats = {make_material("bench", {0.7f, 0.5f, 0.3f})}, mfloor = {make_material("floor", {0.8f, 0.8f, 0.8f})},
                           mbig = {make_material("big", {0.4f, 0.6f, 0.8f})};
  Scene grid = make_grid_scene(200, ico, 1.3f);
  std::vector<DrawItem> items;
  Bench3D b{W, H};
  ShadowMap sm;

  GpuRasterScene() {
    add(&floor_mesh->render_mesh(), Mat4::translate({0, -0.6f, 0}), 1, &mfloor);
    grid.for_each([&](GameObject &g) { add(&ico->render_mesh(), g.world_matrix(), (uint32_t)g.id + 3, &mats); });
    add(&big->render_mesh(), Mat4::translate({0, 2, -8}), 2, &mbig);  // (last: its instance is the big mesh's)
    AABB bounds;
    for (auto &it : items) bounds.add(it.mesh->bounds.transformed(it.model));
    render_shadow_map(sm, items, b.env.lights[0].direction, bounds, 2048);
  }
  void add(const RenderMesh *m, Mat4 model, uint32_t id, std::vector<MaterialPtr> *mm) {
    DrawItem it;
    it.mesh = m;
    it.model = model;
    it.id = id;
    it.materials = mm;
    items.push_back(it);
  }
  static void camera(int f, Mat4 &v, Mat4 &p, Vec3 &eye) {
    const float a = 0.15f * (float)f;
    eye = Vec3(std::sin(a) * 16.0f, 10.0f, -std::cos(a) * 16.0f);
    v = Mat4::look_at(eye, {0, 0, 0}, {0, 1, 0});
    p = Mat4::perspective(60 * kDeg2Rad, W / (float)H, 0.1f, 1000.0f);
  }
  void cpu_frame(int f) {
    Mat4 v, p;
    Vec3 eye;
    camera(f, v, p, eye);
    RasterOptions opt;
    opt.shade = ShadeMode::Deferred;
    LightingEnv env = b.env;
    env.camera_pos = eye;
    env.shadow = &sm;
    env.shadow_light = 0;
    b.r3d.begin(&b.rt, v, p, env, opt);
    b.r3d.clear(0xFF303030);
    for (auto &it : items) b.r3d.add(it);
    b.r3d.flush();
  }
  gpu::RasterFrame gpu_frame(int f) const {
    Mat4 v, p;
    Vec3 eye;
    camera(f, v, p, eye);
    gpu::RasterFrame fr;
    fr.width = W;
    fr.height = H;
    const Mat4 vp = p * v;
    std::memcpy(fr.view_proj, vp.m, 64);
    std::memcpy(fr.sun_view_proj, sm.view_proj.m, 64);
    fr.eye[0] = eye.x, fr.eye[1] = eye.y, fr.eye[2] = eye.z;
    fr.shadow_size = sm.size;
    fr.shadow_bias = sm.bias;
    for (const RenderLight &l : b.env.lights) fr.lights.push_back(light(l));
    const Vec3 sky = b.env.sky, eq = b.env.equator, gr = b.env.ground;
    fr.sky[0] = sky.x, fr.sky[1] = sky.y, fr.sky[2] = sky.z;
    fr.equator[0] = eq.x, fr.equator[1] = eq.y, fr.equator[2] = eq.z;
    fr.ground[0] = gr.x, fr.ground[1] = gr.y, fr.ground[2] = gr.z;
    return fr;
  }
  static gpu::RasterLight light(const RenderLight &l) {
    gpu::RasterLight g;
    g.type = (int)l.type;
    g.position[0] = l.position.x, g.position[1] = l.position.y, g.position[2] = l.position.z;
    g.direction[0] = l.direction.x, g.direction[1] = l.direction.y, g.direction[2] = l.direction.z;
    g.color[0] = l.color.x, g.color[1] = l.color.y, g.color[2] = l.color.z;
    g.intensity = l.intensity;
    g.range = l.range;
    g.spot_cos_outer = l.cos_outer;
    g.spot_cos_inner = l.cos_inner;
    return g;
  }
  static gpu::RasterInstance instance(const DrawItem &it, uint32_t mesh) {
    gpu::RasterInstance in;
    std::memcpy(in.model, it.model.m, 64);
    const Material &m = *(*it.materials)[0];
    in.albedo_rough[0] = m.base_color.x, in.albedo_rough[1] = m.base_color.y, in.albedo_rough[2] = m.base_color.z, in.albedo_rough[3] = m.roughness;
    in.metal_spec[0] = m.metallic;
    in.metal_spec[1] = m.specular;
    in.mesh = mesh;
    in.id = it.id;
    return in;
  }
  /* The meshes up and every object as an instance; false (with the reason) if the GPU refused any. */
  bool upload(gpu::Raster &r, std::vector<gpu::RasterInstance> &inst, int &m_big, std::string &err) {
    const int m_floor = r.add_mesh(raster_vertices(floor_mesh->render_mesh()), floor_mesh->render_mesh().indices, &err);
    const int m_ico = r.add_mesh(raster_vertices(ico->render_mesh()), ico->render_mesh().indices, &err);
    m_big = r.add_mesh(raster_vertices(big->render_mesh()), big->render_mesh().indices, &err);
    if (m_floor < 0 || m_ico < 0 || m_big < 0) return false;
    inst.clear();
    for (size_t i = 0; i < items.size(); i++)
      inst.push_back(instance(items[i], (uint32_t)(i == 0 ? m_floor : i + 1 == items.size() ? m_big : m_ico)));
    r.set_instances(inst);
    return true;
  }
};

/* One card's (A) row: frames rendered and read back; a moved object; the 50k sphere's vertices sent again (the CPU's
 * own mesh work for a drag is the same on both sides and left out); the picture at frame 0. False if anything failed. */
static bool gpu_raster_card(Report &rep, GpuRasterScene &sc, const gpu::DeviceInfo &d, int frames, double cpu_ms, const std::vector<uint32_t> &cpu_px,
                            const std::vector<uint32_t> &cpu_ids, double &ratio) {
  std::string err;
  auto failed = [&] {
    rep.row({d.name, "(" + (err.empty() ? std::string("failed") : err) + ")", "-", "-", "-", "-", "-", "-", "-"});
    return false;
  };
  std::unique_ptr<gpu::Raster> r = gpu::Raster::create(d.index, &err);
  std::vector<gpu::RasterInstance> inst;
  int m_big = -1;
  if (!r || !sc.upload(*r, inst, m_big, err) || !r->render(sc.gpu_frame(1), &err)) return failed();
  const int W = GpuRasterScene::W, H = GpuRasterScene::H;
  std::vector<uint32_t> px((size_t)W * H), ids((size_t)W * H);
  std::vector<float> depth((size_t)W * H);
  gpu::RasterTimes gt;
  double render_ms = 0, rb_ms = 0, moved_ms = 0, drag_ms = 0;
  bool ok = true;
  for (int f = 1; f <= frames && ok; f++) {
    ScopedTimer t;
    ok = r->render(sc.gpu_frame(f), &err);
    render_ms += t.ms();
    const gpu::RasterTimes ft = r->times();
    gt.shadow += ft.shadow, gt.gbuffer += ft.gbuffer, gt.lighting += ft.lighting, gt.total += ft.total;
    ScopedTimer tr;
    ok = ok && r->read_back(0, px.data(), depth.data(), ids.data(), &err);
    rb_ms += tr.ms();
  }
  for (int f = 1; f <= frames && ok; f++) {
    ScopedTimer t;
    inst[5].model[12] = 0.05f * (float)f;
    r->set_instances(inst);
    ok = r->render(sc.gpu_frame(0), &err) && r->read_back(0, px.data(), depth.data(), ids.data(), &err);
    moved_ms += t.ms();
  }
  std::vector<gpu::RasterVertex> big_v = raster_vertices(sc.big->render_mesh());
  for (int f = 1; f <= frames && ok; f++) {
    ScopedTimer t;
    big_v[24897].p[1] += 0.001f;
    ok = r->update_mesh(m_big, big_v, nullptr, &err) && r->render(sc.gpu_frame(0), &err) && r->read_back(0, px.data(), depth.data(), ids.data(), &err);
    drag_ms += t.ms();
  }
  /* The picture at frame 0, as the CPU drew it: the sphere and every instance back where they were. */
  big_v = raster_vertices(sc.big->render_mesh());
  for (size_t i = 0; i < sc.items.size(); i++) inst[i] = GpuRasterScene::instance(sc.items[i], inst[i].mesh);
  r->set_instances(inst);
  ok = ok && r->update_mesh(m_big, big_v, nullptr, &err) && r->render(sc.gpu_frame(0), &err) && r->read_back(0, px.data(), depth.data(), ids.data(), &err);
  if (!ok) return failed();
  render_ms /= frames, rb_ms /= frames, moved_ms /= frames, drag_ms /= frames;
  const gpu::RasterMatch m = gpu::raster_match(cpu_px.data(), cpu_ids.data(), px.data(), ids.data(), W, H);
  ratio = (render_ms + rb_ms) / cpu_ms;  // (two views each way: the ratio of one)
  rep.row({d.name, strprintf("%.2f (%.2f / %.2f / %.2f)", gt.total / frames, gt.shadow / frames, gt.gbuffer / frames, gt.lighting / frames), f2(render_ms),
           f2(render_ms + rb_ms), f2(moved_ms), f2(drag_ms), f2(ratio) + "x", strprintf("%.2f / %.1f %%", m.mean, 100.0 * m.within3),
           strprintf("%.2f %% of %zu", 100.0 * m.ids_same, m.pixels)});
  return true;
}

static void gpu_raster_stats(Report &rep, const std::string &what, std::vector<double> v, double *mean_out) {
  double mean = 0;
  for (double x : v) mean += x;
  mean /= (double)v.size();
  std::sort(v.begin(), v.end());
  rep.row({what, std::to_string(v.size()), f2(mean), f2(v[std::min(v.size() - 1, (size_t)std::ceil(0.95 * (double)v.size()) - 1)])});
  if (mean_out) *mean_out = mean;
}

/* (B) for one card: a window of its own, the view rendered and shown with the UI's changed rows each frame. */
static bool gpu_raster_window(Report &rep, GpuRasterScene &sc, const gpu::DeviceInfo &d, int frames, int vx, int vy, double &mean) {
  std::string err;
  std::unique_ptr<gpu::Raster> r = gpu::Raster::create(d.index, &err);
  platform::Window *w = r ? platform::create_window("Blendity stress: GPU view (swapchain)", 2400, 1300) : nullptr;
  std::vector<gpu::RasterInstance> inst;
  int m_big = -1;
  const int win = r && w ? r->attach_window(nullptr, platform::native_handle(w), &err) : -1;
  bool ok = win >= 0 && sc.upload(*r, inst, m_big, err);
  int fw = 0, fh = 0;
  if (w) platform::get_framebuffer_size(w, fw, fh);
  std::vector<uint32_t> canvas((size_t)std::max(fw, 1) * std::max(fh, 1), 0xFF2B2B2Bu);
  const gpu::RasterFrame first = sc.gpu_frame(0);
  for (int y = std::max(0, vy); y < std::min(fh, vy + first.height); y++)  // (transparent where the view shows: task 0193)
    for (int x = std::max(0, vx); x < std::min(fw, vx + first.width); x++) canvas[(size_t)y * fw + x] = 0;
  const std::vector<gpu::Raster::PresentView> shown = {{first.slot, vx, vy}};
  ok = ok && r->render(first, &err) && r->present_window(win, canvas.data(), fw, fh, {}, true, shown, &err) == gpu::Raster::Shown;
  std::vector<double> ms;
  std::vector<platform::Event> ev;
  for (int k = 0; k < frames && ok; k++) {
    ev.clear();
    platform::poll_events(w, ev, 0);
    ScopedTimer t;
    ok = r->render(sc.gpu_frame(k), &err);
    for (int y = fh - 24; y < fh; y++) canvas[(size_t)y * fw + (k * 13) % fw] = 0xFF000000u | (uint32_t)(k * 977 + y);
    ok = ok && r->present_window(win, canvas.data(), fw, fh, {{0, fh - 24, fw, fh}}, false, shown, &err) != gpu::Raster::Failed;  // (the bottom strip: x0, y0, x1, y1)
    ms.push_back(t.ms());
  }
  if (w) platform::destroy_window(w);
  if (!ok || ms.empty()) {
    rep.row({d.name + " (" + (err.empty() ? std::string("failed") : err) + ")", "-", "-", "-"});
    return false;
  }
  gpu_raster_stats(rep, d.name + ": the view rendered, the UI's rows up, shown", ms, &mean);
  return true;
}

static void test_gpu_raster(Report &rep, const Options &o) {
  rep.title("GPU viewport spike 2 (task 0095): a rasterising GPU view vs the CPU's, two ways to the window",
            "1080p, the editor_render scene's content: 200 icospheres, a floor and a 50k-face sphere, plain materials, a sun with "
            "its 2048 shadow map (3x3 PCF), the camera orbiting. CPU: the deferred view with the shadow map cached (as in the "
            "editor). GPU: Vulkan shadow pass (drawn every frame), G-buffer and full-screen lighting (the CPU's formulas), then (A) "
            "colour, depth and ids read back into CPU memory every frame, or (B) shown through a swapchain with the UI canvas's "
            "changed rows uploaded. Both are harder on the GPU than a viewport would be.");
  rep.note(gpu::status(true));
  const int frames = o.quick ? 6 : 30;
  GpuRasterScene sc;
  sc.cpu_frame(1);
  ScopedTimer tc;
  for (int f = 1; f <= frames; f++) sc.cpu_frame(f);
  const double cpu_ms = tc.ms() / frames;
  sc.cpu_frame(0);  // (the picture the GPU's is compared with)
  const std::vector<uint32_t> cpu_px(sc.b.img.pixels.begin(), sc.b.img.pixels.end()), cpu_ids(sc.b.rt.ids.begin(), sc.b.rt.ids.end());
  rep.table({"device", "GPU work ms (shadow / G-buffer / lighting)", "render, waited ms", "(A) + read-back ms", "moved object ms", "50k drag ms",
             "(A) vs CPU", "picture: mean / within 3 (of 255)", "ids (covered, away from edges)"});
  rep.row({"CPU (deferred + cached shadow map)", "-", f2(cpu_ms), "-", f2(cpu_ms), f2(cpu_ms), "1.00x", "-", "-"});
  if (!gpu::available()) {
    rep.note("No Vulkan GPU here: the spike needs one (the verdict is measured on the developer's machine).");
    return;
  }
  /* A verdict only when every card was measured: one that failed leaves it open. */
  double worst_a = 0;
  size_t measured = 0;
  for (const gpu::DeviceInfo &d : gpu::devices()) {
    double ratio = 0;
    if (!gpu_raster_card(rep, sc, d, frames, cpu_ms, cpu_px, cpu_ids, ratio)) continue;
    measured++;
    worst_a = std::max(worst_a, ratio);
  }
  if (measured < gpu::devices().size()) rep.note("(A) verdict: none - not every card could be measured.");
  else rep.note(strprintf("(A) verdict (ADR 0013: go at or under 0.50x on every card): the slowest card %.2fx, %s.", worst_a, worst_a <= 0.5 ? "go" : "no-go"));
  /* (B): a real window. The CPU's way first (the view drawn, its rows presented), then each card's swapchain on a window
   * of its own (a window shown through GDI and Vulkan at once would measure neither). */
  platform::Window *w = platform::create_window("Blendity stress: GPU view (CPU present)", 2400, 1300);
  if (!w || !platform::native_handle(w)) {
    if (w) platform::destroy_window(w);
    rep.note("(B) not measured: no native window here (the swapchain spike is Windows only).");
    return;
  }
  const int W = GpuRasterScene::W, H = GpuRasterScene::H;
  int fw = 0, fh = 0;
  platform::get_framebuffer_size(w, fw, fh);
  const int vx = std::max(0, (fw - W) / 2), vy = std::max(0, (fh - H) / 2);
  std::vector<uint32_t> canvas((size_t)fw * fh, 0xFF2B2B2Bu);
  std::vector<platform::Event> ev;
  rep.table({"(B) device", "frames", "view + present, mean ms", "95% within ms"});
  std::vector<double> cpu_b;
  platform::present(w, canvas.data(), fw, fh);
  for (int k = 0; k < frames * 2; k++) {
    ev.clear();
    platform::poll_events(w, ev, 0);
    ScopedTimer t;
    sc.cpu_frame(k);
    for (int y = 0; y < H && vy + y < fh; y++)
      std::memcpy(&canvas[(size_t)(vy + y) * fw + vx], &sc.b.img.pixels[(size_t)y * W], (size_t)std::min(W, fw - vx) * 4);
    for (int y = fh - 24; y < fh; y++) canvas[(size_t)y * fw + (k * 13) % fw] = 0xFF000000u | (uint32_t)(k * 977 + y);
    platform::present_rows(w, canvas.data(), fw, fh, {{vy, std::min(fh, vy + H)}, {fh - 24, fh}});
    cpu_b.push_back(t.ms());
  }
  platform::destroy_window(w);
  double cpu_b_ms = 1.0, worst_b = 0;
  gpu_raster_stats(rep, "CPU: the view drawn, its rows presented", cpu_b, &cpu_b_ms);
  measured = 0;
  for (const gpu::DeviceInfo &d : gpu::devices()) {
    double g = 0;
    if (!gpu_raster_window(rep, sc, d, frames * 2, vx, vy, g)) continue;
    measured++;
    worst_b = std::max(worst_b, g / cpu_b_ms);
  }
  if (measured < gpu::devices().size()) rep.note("(B) verdict: none - not every card could be measured.");
  else
    rep.note(strprintf("(B) verdict: GPU vs CPU, the slowest card %.2fx, %s (go at or under 0.50x on every card). Each GPU frame is rendered, "
                       "presented and its copies waited for, one at a time (a viewport would overlap them); the system's own work after "
                       "the present (the compositor's blit, a copy to the display's card) isn't timed, where the CPU row's GDI copy is.",
                       worst_b, worst_b <= 0.5 ? "go" : "no-go"));
  rep.note("Laptop (Iris Xe, estimated, not measured): about 1/7 of the RTX 3060 Ti's FP32 rate and 1/6 of its memory bandwidth, so "
           "about 7x its GPU work; (A)'s read-back there is a copy within shared memory. Run with --laptop for the CPU row's laptop "
           "setting.");
}

/* Task 0170 (ADR 0054; task 0097's spike before it): the OptiX device against GPU Compute (Vulkan with ray tracing
 * hardware) - the same scene through PathTracer on each card, each backend in turn, samples a second at 1080p, the
 * scene's upload, and how far the two pictures differ (one integrator: they should be the same). */
static void set_backend_env(const char *b) {
#ifdef _WIN32
  _putenv_s("BLENDITY_GPU_BACKEND", b);
#else
  setenv("BLENDITY_GPU_BACKEND", b, 1);
#endif
}
static void test_gpu_optix(Report &rep, const Options &o) {
  rep.title("OptiX device (task 0170): OptiX vs GPU Compute (Vulkan, ray tracing hardware)",
            "1920x1080, 256 icospheres and a floor (principled materials), a sun, 4 bounces. Samples a second over 64 samples, each "
            "backend's best of two runs on each card; the scene's upload (build) time; the pictures' mean difference. Both run the "
            "same integrator (gpu_kernel.h's GLSL; OptiX's translated to CUDA).");
  const int W = 1920, H = 1080, spp = o.quick ? 16 : 64, bounces = 4;
  auto mesh = primitives::ico_sphere(0.5f, 3);
  Scene s = make_grid_scene(256, mesh, 1.3f);
  auto floor = primitives::plane(40.0f, 1);
  MaterialPtr bench = make_material("bench", {0.7f, 0.5f, 0.3f}), mfl = make_material("floor", {0.8f, 0.8f, 0.8f});
  std::vector<MaterialPtr> mats = {bench}, mfloor = {mfl};
  std::vector<PTObject> objs;
  objs.push_back({&floor->render_mesh_tangents(), Mat4::translate({0, -0.6f, 0}), &mfloor});
  s.for_each([&](GameObject &g) { objs.push_back({&g.get<MeshFilter>()->mesh->render_mesh_tangents(), g.world_matrix(), &mats}); });
  RenderLight sun;
  sun.direction = normalize(Vec3(-0.4f, -1.0f, 0.5f));
  Environment env;
  const Vec3 eye(10.0f, 8.0f, -14.0f);
  const Mat4 v = Mat4::look_at(eye, {0, 0, 0}, {0, 1, 0}), p = Mat4::perspective(60 * kDeg2Rad, W / (float)H, 0.1f, 1000.0f);
  rep.table({"device", "first open + upload ms", "samples / s", "ms per sample", "vs GPU Compute", "picture difference"});
  const char *user_backend = std::getenv("BLENDITY_GPU_BACKEND");
  const std::string restore = user_backend ? user_backend : "vulkan";
  if (!gpu::available()) {
    rep.note("No Vulkan GPU here: nothing to compare.");
    return;
  }
  if (!gpu::optix_compiled_in()) rep.note("This build has no OptiX (its headers weren't there): GPU Compute only.");
  double worst = 1e30;
  for (const gpu::DeviceInfo &d : gpu::devices()) {
    double sps[2] = {0, 0};
    std::vector<float> rgb[2];
    for (int k = 0; k < 2; k++) {
      if (k == 1 && gpu::optix_device_of(d.index) < 0) continue;
      set_backend_env(k ? "optix" : "vulkan");
      PathTracer pt;
      PTSettings st;
      st.use_cpu = false;
      st.gpus = {d.index};
      st.gpu_hardware_rt = true;
      st.max_bounces = bounces;
      st.denoise = false;
      st.use_guiding = false;
      st.merge_interval_ms = 1e9;
      pt.set_settings(st);
      pt.set_camera(v, p, W, H);
      ScopedTimer tb;  // (the card opens in build(): its pipeline - for OptiX the PTX's compile, cold about 20 s - is in this time)
      pt.build(objs, {sun}, env);
      pt.set_camera(v, p, W, H);
      pt.render(1e9, 1);
      const double build_ms = tb.ms();
      double best = 1e30;
      for (int run = 0; run < 2; run++) {
        pt.set_camera(v, p, W, H);
        ScopedTimer t;
        pt.render(1e9, spp);
        best = std::min(best, t.ms());
      }
      if (!pt.gpu_error().empty()) rep.note(d.name + ": " + pt.gpu_error());
      sps[k] = spp / (best / 1000.0);
      rgb[k] = pt.linear_rgb(false);
      std::string diff = "-";
      const bool is_optix = pt.device_summary().find("(OptiX)") != std::string::npos;
      if (k == 1 && !is_optix) {
        rep.row({d.name + " - OptiX asked for, GPU Compute opened (" + pt.device_summary() + ")", f1(build_ms), f1(sps[k]), f2(best / spp), "-", "-"});
        continue;
      }
      if (k == 1) {
        double sum = 0;
        for (size_t i = 0; i < rgb[0].size() && i < rgb[1].size(); i++) sum += std::fabs(rgb[0][i] - rgb[1][i]);
        diff = strprintf("%.5f", sum / std::max<size_t>(1, rgb[0].size()));
        worst = std::min(worst, sps[1] / std::max(1e-9, sps[0]));
      }
      rep.row({d.name + (k ? " - OptiX (" : " - GPU Compute (") + pt.device_summary() + ")", f1(build_ms), f1(sps[k]), f2(best / spp),
               k ? f2(sps[1] / std::max(1e-9, sps[0])) + "x" : "1.00x", diff});
    }
  }
  set_backend_env(restore.c_str());
  if (worst > 1e29) rep.note("Verdict: none - no card has OptiX here.");
  else rep.note(strprintf("OptiX vs GPU Compute, the slowest card: %.2fx (task 0170's target: 1.4x on the 4070 SUPER, 1.8x on the 3060 Ti).", worst));
}

/* Round 534 (task 0514): Gaussian splats on the card - a cloud of 100k and 1M splats (SH degree 3) over a floor: the
 * flatten onto the card's buffers (gsplat_gpu_append), the first build (upload, BLAS / GAS), and samples a second on
 * each card device, against the CPU path tracer at the same samples. A measurement, never a check (ADR 0056). */
static void test_splats_gpu(Report &rep, const Options &o) {
  rep.title("Gaussian splats on the card (round 534)",
            "256x256, a cloud of N splats of SH degree 3 over a floor, a sun, 4 bounces, 16 samples (8 quick). Flatten: the "
            "splats onto the card's buffers alone; build: PathTracer::build with the card opening and uploading (BVH / BLAS / "
            "GAS); samples a second: the best of two runs. The CPU path tracer at the same scene for scale.");
  const int W = 256, H = 256, spp = o.quick ? 8 : 16;
  auto floor = primitives::plane(40.0f, 1);
  MaterialPtr mfl = make_material("floor", {0.7f, 0.7f, 0.7f});
  std::vector<MaterialPtr> mfloor = {mfl};
  std::vector<PTObject> objs = {{&floor->render_mesh_tangents(), Mat4::translate({0, -1.2f, 0}), &mfloor}};
  RenderLight sun;
  sun.direction = normalize(Vec3(-0.4f, -1.0f, 0.5f));
  Environment env;
  const Mat4 v = Mat4::look_at({0, 1.5f, -4.0f}, {0, 0, 0}, {0, 1, 0}), p = Mat4::perspective(50 * kDeg2Rad, 1.0f, 0.1f, 100.0f);
  const char *user_backend = std::getenv("BLENDITY_GPU_BACKEND");
  const std::string restore = user_backend ? user_backend : "vulkan";
  /* Round 558 (task 0540): OptiX's kernel compile a card - cold (OptiX's disk cache off: the first render after an
   * update) and warm (the cache answering: every later open; measured on the second cached compile, since the first
   * fills the cache when it is empty). */
  if (gpu::optix_compiled_in()) {
    rep.table({"card", "OptiX kernel compile, cold ms", "warm ms"});
    for (const gpu::DeviceInfo &d : gpu::devices()) {
      if (gpu::optix_device_of(d.index) < 0) continue;
      std::string err;
      const double cold = gpu::optix_compile_kernel(d.index, false, &err);
      gpu::optix_compile_kernel(d.index, true, &err);  // (fills the cache if it was empty)
      const double warm = gpu::optix_compile_kernel(d.index, true, &err);
      rep.row({d.name, cold < 0 ? err : f1(cold), warm < 0 ? err : f1(warm)});
    }
  }
  rep.table({"splats", "device", "flatten ms", "build ms", "samples / s", "card MB"});
  for (size_t n : {(size_t)100000, (size_t)1000000}) {
    const PointCloudPtr pc = pointcloud_random(PointCloudType::GaussianSplats, n, 3, 5, 1.0f);
    if (!pc) continue;
    const SplatCloudView view = splat_view_of(pc, Mat4(), 1);
    gpu::Scene flat;
    gpu::SplatAppend st;
    ScopedTimer tf;
    gpu::gsplat_gpu_append(flat, view, &st);
    const double flatten_ms = tf.ms();
    /* devices: -1 the CPU, then each card with GPU Compute (ray queries), its BVH walk, and OptiX where it has it */
    struct Dev { int card; int kind; std::string name; };
    std::vector<Dev> devs = {{-1, 0, "CPU"}};
    for (const gpu::DeviceInfo &d : gpu::devices()) {
      if (d.hardware_rt) devs.push_back({d.index, 1, d.name + " - ray queries"});
      devs.push_back({d.index, 2, d.name + " - BVH walk"});
      if (gpu::optix_compiled_in() && gpu::optix_device_of(d.index) >= 0) devs.push_back({d.index, 3, d.name + " - OptiX"});
    }
    for (const Dev &d : devs) {
      set_backend_env(d.kind == 3 ? "optix" : "vulkan");
      PathTracer pt;
      PTSettings ps;
      ps.use_cpu = d.card < 0;
      if (d.card >= 0) ps.gpus = {d.card};
      ps.gpu_hardware_rt = d.kind != 2;
      ps.max_bounces = 4;
      ps.denoise = false;
      ps.use_guiding = false;
      ps.merge_interval_ms = 1e9;
      ps.splats = {view};
      pt.set_settings(ps);
      pt.set_camera(v, p, W, H);
      ScopedTimer tb;
      pt.build(objs, {sun}, env);
      pt.render(1e9, 1);
      const double build_ms = tb.ms();
      double best = 1e30;
      for (int run = 0; run < 2; run++) {
        pt.set_camera(v, p, W, H);
        ScopedTimer t;
        pt.render(1e9, spp);
        best = std::min(best, t.ms());
      }
      if (!pt.gpu_error().empty()) rep.note(d.name + ": " + pt.gpu_error());
      rep.row({strprintf("%zu", n), d.name + " (" + pt.device_summary() + ")", d.card < 0 ? "-" : f1(flatten_ms), f1(build_ms),
               f1(spp / (best / 1000.0)), d.card < 0 ? "-" : f1(st.bytes / 1048576.0)});
    }
  }
  set_backend_env(restore.c_str());
}

/* Task 0172 (ADR 0055): what Live Link costs the editor's frame - the link off, on with nobody listening, one and two
 * clients draining as fast as they can, while 1,000 objects move every frame; a 50k-face mesh built for a client
 * (on the worker: the frames meanwhile), its vertices moved every frame (deforms), and a client that leaves mid-send. */
struct LinkReader {
  net::LineClient c;
  std::thread th;
  std::atomic<bool> stop{false};
  std::atomic<uint64_t> messages{0}, bytes{0};
  bool open(int port) {
    if (!c.connect(port)) return false;
    th = std::thread([this] {
      std::string line, bin;
      while (!stop)
        if (c.read(line, bin, 50)) messages++, bytes += line.size() + 1 + bin.size();
    });
    return true;
  }
  void close() {
    stop = true;
    if (th.joinable()) th.join();
    c.close();
  }
  ~LinkReader() { close(); }
};

/* Round 517 (ADR 0056): the time the unit test "Live Link never pauses the editor (round 382)" asserted and no longer does -
 * the link's tick with four clients, 200 objects, a 100,000-vertex mesh deformed, a 50-bone rig posed and a clip keyed every
 * frame - recorded here, where a number is read and compared rather than failing a run on a busy machine. */
static void livelink_heavy_tick_row(Report &rep, const Options &o) {
  Editor ed;
  ed.init_headless(800, 600);
  ed.command("stress 200 Cube");
  GameObject *dense = ed.scene().create("Dense");
  dense->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 400, 250);
  dense->add<MeshRenderer>();
  GameObject *rig = ed.scene().create("Rig");
  rig->add<Armature>();
  std::vector<GameObject *> bones;
  GameObject *parent = rig;
  for (int b = 0; b < 50; b++) {
    parent = ed.scene().create(strprintf("Bone %d", b), parent);
    parent->add<Bone>();
    bones.push_back(parent);
  }
  const std::string clip_path = "Assets/Animations/stress_r517_clip.anim";
  AnimationClipPtr clip = create_clip_asset(clip_path, "Stress");
  if (!clip) {
    rep.note("The heavy tick row: the clip asset could not be written.");
    return;
  }
  for (int b = 0; b < 50; b++)
    for (int f = 0; f <= 600; f += 10) clip->track(strprintf("Bone %d", b), "Rotation", 2).set_key((float)f, (float)(f % 90));
  clip->touch();
  rig->add<Animation>()->clip = clip_path;
  auto forget = [&] {
    forget_clip_assets(clip_path);
    std::remove(resolve_asset_path(clip_path).c_str());
  };
  if (!ed.livelink_start(0) || !ed.livelink_for_test()->running()) {
    rep.note("The heavy tick row: the link didn't start (no sockets here).");
    forget();
    return;
  }
  livelink::Link *link = ed.livelink_for_test();
  link->set_interval_for_test(0);
  std::vector<std::unique_ptr<LinkReader>> rs;
  for (int k = 0; k < 4; k++) {
    rs.push_back(std::make_unique<LinkReader>());
    rs.back()->open(link->port());
  }
  for (int i = 0; i < 30; i++) ed.step_frame_headless();  // (the syncs)
  link->wait_meshes_for_test();
  const size_t verts = dense->mesh_filter()->mesh->vert_count();
  MeshPtr base = dense->mesh_filter()->mesh;
  const int frames = o.quick ? 40 : 120;
  double total = 0.0, worst = 0.0;
  for (int f = 0; f < frames; f++) {
    MeshPtr d = mesh_make_mutable(dense->mesh_filter()->mesh);
    const float sc = 1.0f + 0.001f * (float)(f % 10);
    for (size_t v = 0; v < verts; v++) d->positions[v] = base->positions[v] * sc;
    d->deform_version++;
    for (GameObject *b : bones) b->set_local_rotation(Quat::euler(Vec3(0, 0, (float)(f % 30))));
    clip->track("Bone 0", "Rotation", 2).set_key((float)(f % 600), (float)f);
    clip->touch();
    link->tick(ed.scene(), false, 1e7 + f / 60.0);
    const double ms = link->stats().tick_ms;
    total += ms;
    worst = std::max(worst, ms);
  }
  link->wait_meshes_for_test();
  const livelink::Stats st = link->stats();
  rep.row({strprintf("4 clients; a %zu-vertex mesh deformed, a 50-bone rig posed, a clip keyed - every frame (the link's tick alone)", verts),
           "-", strprintf("%.2f / %.2f", total / frames, worst), "-", "-",
           strprintf("%llu deforms, %llu poses, %llu clips sent over %d frames (the unit test checks they all go)", (unsigned long long)st.deforms,
                     (unsigned long long)st.poses, (unsigned long long)st.clips, frames)});
  for (auto &r : rs) r->close();
  ed.livelink_stop();
  forget();
}

static void livelink_frame_rows(Report &rep, const Options &o) {
  rep.title("Live Link (task 0172): what the link costs the editor's frame",
            "Headless editor at 1280x720, 1,000 cubes moved every frame (each one a transform message), 120 frames a case; the "
            "link compares the scene at most 60 times a second; the clients are threads reading as fast as they can on 127.0.0.1.");
  const int frames = o.quick ? 40 : 120;
  Editor ed;
  ed.init_headless(1280, 720);
  ed.command("stress 1000 Cube");
  std::vector<GameObject *> movers;
  ed.scene().for_each([&](GameObject &g) {
    if (g.mesh_filter()) movers.push_back(&g);
  });
  auto run = [&](int n) {
    double sum = 0, most = 0;
    for (int f = 0; f < n; f++) {
      for (size_t i = 0; i < movers.size(); i++) movers[i]->set_local_position(movers[i]->local().position + Vec3(0, 0.001f, 0));
      ScopedTimer t;
      ed.step_frame_headless();
      sum += t.ms();
      most = std::max(most, t.ms());
    }
    return std::make_pair(sum / n, most);
  };
  rep.table({"case", "frame ms (mean / most)", "comparing the scene ms (mean / most)", "messages", "MB sent", "note"});
  auto compare_ms = [&](const livelink::Stats &before) {
    const livelink::Stats &s = ed.livelink_for_test()->stats();
    const uint64_t n = s.ticks - before.ticks;
    return n ? strprintf("%.2f / %.2f", (s.tick_ms_total - before.tick_ms_total) / n, s.tick_ms_max) : std::string("-");
  };
  run(10);  // (warm: the views' caches)
  auto off = run(frames);
  rep.row({"link off", strprintf("%.2f / %.2f", off.first, off.second), "-", "-", "-", ""});
  ed.livelink_start(0);
  livelink::Link *link = ed.livelink_for_test();
  if (!link || !link->running()) {
    rep.note("The link didn't start (no sockets here): nothing to measure.");
    return;
  }
  auto idle = run(frames);
  rep.row({"link on, no client", strprintf("%.2f / %.2f", idle.first, idle.second), "-", "0", "0", "nothing is compared without a client"});
  auto with_clients = [&](int count, const char *label) {
    std::vector<std::unique_ptr<LinkReader>> rs;
    for (int i = 0; i < count; i++) {
      rs.push_back(std::make_unique<LinkReader>());
      rs.back()->open(link->port());
    }
    for (int i = 0; i < 30; i++) ed.step_frame_headless();  // (the syncs)
    link->wait_meshes_for_test();
    const livelink::Stats before = link->stats();
    const net::Server::Stats nb = link->net_stats();
    auto r = run(frames);
    const net::Server::Stats na = link->net_stats();
    rep.row({label, strprintf("%.2f / %.2f", r.first, r.second), compare_ms(before), strprintf("%llu", (unsigned long long)(na.messages - nb.messages)),
             strprintf("%.2f", (na.bytes - nb.bytes) / 1048576.0), strprintf("%llu replaced before sending", (unsigned long long)(na.coalesced - nb.coalesced))});
    for (auto &x : rs) x->close();
    for (int i = 0; i < 20 && link->clients() > 0; i++) {
      ed.step_frame_headless();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return r;
  };
  auto one = with_clients(1, "1 client");
  with_clients(2, "2 clients");
  /* A 50k-face mesh: built for a new client on the worker while the frames go on. */
  ed.command("create Sphere");
  ed.command("subdivide 4");
  GameObject *big = ed.active_object_for_test();
  for (int i = 0; i < 5; i++) ed.step_frame_headless();
  const size_t faces = big && big->evaluated_mesh(0) ? big->evaluated_mesh(0)->face_count() : 0;
  {
    LinkReader r;
    r.open(link->port());
    const double enc0 = link->stats().mesh_encode_ms;
    const uint64_t built0 = link->stats().meshes;
    double most = 0;
    ScopedTimer wall;
    for (int f = 0; f < 600 && link->stats().meshes < built0 + movers.size() + 3; f++) {
      ScopedTimer t;
      ed.step_frame_headless();
      most = std::max(most, t.ms());
    }
    link->wait_meshes_for_test();
    rep.row({strprintf("a client's sync with a %zu-face mesh", faces), strprintf("most %.2f", most), "-", "-", strprintf("%.2f", r.bytes / 1048576.0),
             strprintf("the worker built %llu glTF binaries in %.0f ms; the sync took %.0f ms of frames", (unsigned long long)(link->stats().meshes - built0),
                       link->stats().mesh_encode_ms - enc0, wall.ms())});
    /* Its vertices moved every frame: one deform a comparison. */
    const Mesh *em = big ? big->evaluated_mesh(0) : nullptr;
    if (em && big->mesh_filter()) {
      const livelink::Stats before = link->stats();
      const net::Server::Stats nb = link->net_stats();
      double sum = 0;
      for (int f = 0; f < frames; f++) {
        MeshPtr m = mesh_make_mutable(big->mesh_filter()->mesh);
        m->positions[f % m->positions.size()].y += 0.001f;
        m->touch();
        ScopedTimer t;
        ed.step_frame_headless();
        sum += t.ms();
      }
      const net::Server::Stats na = link->net_stats();
      rep.row({strprintf("a vertex of the %zu-face mesh moved every frame", faces), strprintf("%.2f", sum / frames), compare_ms(before),
               strprintf("%llu deforms", (unsigned long long)(link->stats().deforms - before.deforms)), strprintf("%.2f", (na.bytes - nb.bytes) / 1048576.0),
               strprintf("%zu vertices: %.2f MB a deform", em->positions.size(), em->positions.size() * 12 / 1048576.0)});
    }
    /* The client leaves while a big message is going out. */
    big->mesh_filter()->mesh = std::make_shared<Mesh>(*big->mesh_filter()->mesh);
    ed.command("subdivide 1");
    ed.step_frame_headless();
    r.close();
    double after = 0;
    for (int f = 0; f < 30; f++) {
      ScopedTimer t;
      ed.step_frame_headless();
      after = std::max(after, t.ms());
    }
    link->wait_meshes_for_test();
    rep.row({"a client leaves mid-send", strprintf("most %.2f over the next 30 frames", after), "-", "-", "-",
             strprintf("%d client(s) left connected", link->clients())});
  }
  rep.note(strprintf("One client cost the frame %.2f ms on average against the link off (%.2f vs %.2f ms; the views' rendering is most of a frame).",
                     one.first - off.first, one.first, off.first));
  ed.livelink_stop();
}

/* The section: the frame with the link on, then (round 517) the heavy tick row - in its own editor, after the first one is gone. */
static void test_livelink(Report &rep, const Options &o) {
  livelink_frame_rows(rep, o);
  livelink_heavy_tick_row(rep, o);
}

/* Task 0083: what headless runs can't see - putting a frame on a real window, and how evenly a frame-rate cap holds.
 * Opens a window, so it runs only when asked for by name (--only present); without a display it says so. */
static void test_present(Report &rep, const Options &o) {
  rep.title("Presenting frames in a window",
            "A real window, 1920 x 1080 logical (the desktop's scale makes it larger): the time to put one frame on it, and the time between frames when a 13 ms frame "
            "is paced to the editor's 60 fps cap the way the editor's loop waits (Windows' timer included).");
  platform::Window *w = platform::create_window("Blendity stress: present", 1920, 1080);
  if (!w) {
    rep.note("No window could be opened (no display): nothing measured.");
    return;
  }
  int fw = 1920, fh = 1080;
  platform::get_framebuffer_size(w, fw, fh);
  std::vector<uint32_t> px((size_t)fw * fh);
  std::vector<platform::Event> ev;
  auto paint = [&](int k) {  // (a changing picture, so nothing can skip it)
    for (int y = 0; y < fh; y += 4) std::fill(px.begin() + (size_t)y * fw, px.begin() + (size_t)y * fw + fw, 0xFF000000u | (uint32_t)(k * 2654435761u + y));
  };
  rep.table({"what", "frames", "mean ms", "95% within ms", "worst ms"});
  auto stats = [&](const char *what, std::vector<double> v) {
    double mean = 0;
    for (double x : v) mean += x;
    mean /= (double)v.size();
    std::sort(v.begin(), v.end());
    const size_t p95 = std::min(v.size() - 1, (size_t)std::ceil(0.95 * (double)v.size()) - 1);  // (nearest rank)
    rep.row({what, strprintf("%zu", v.size()), f2(mean), f2(v[p95]), f2(v.back())});
  };
  const int frames = o.quick ? 30 : 120;
  std::vector<double> present_ms;
  for (int k = 0; k < frames; k++) {
    ev.clear();
    platform::poll_events(w, ev, 0);
    paint(k);
    ScopedTimer t;
    platform::present(w, px.data(), fw, fh);
    present_ms.push_back(t.ms());
  }
  stats(strprintf("present, %d x %d", fw, fh).c_str(), present_ms);
  /* Task 0084: as the editor presents - only the bands of rows that changed (hashing them included). Here a view-sized
   * block of rows changes each frame, as while dragging in the Scene view; and then nothing (an idle redraw). */
  auto present_changed = [&](int y0, int y1, bool change) {
    std::vector<double> ms;
    std::vector<uint64_t> bands;
    Editor::changed_rows(px.data(), fw, fh, bands, true);
    platform::present(w, px.data(), fw, fh);
    for (int k = 0; k < frames; k++) {
      ev.clear();
      platform::poll_events(w, ev, 0);
      for (int y = y0; change && y < y1; y += 2) px[(size_t)y * fw + (k * 7) % fw] = 0xFF000000u | (uint32_t)(k * 977 + y);
      ScopedTimer t;
      platform::present_rows(w, px.data(), fw, fh, Editor::changed_rows(px.data(), fw, fh, bands, false));
      ms.push_back(t.ms());
    }
    return ms;
  };
  stats(strprintf("present, rows %d-%d changed (as a Scene view drag)", fh / 6, fh * 5 / 6).c_str(), present_changed(fh / 6, fh * 5 / 6, true));
  stats("present, nothing changed", present_changed(0, 0, false));
  /* A 60 fps cap over 13 ms frames, waited for two ways: blocking in poll_events until the frame's time (the editor's
   * loop before task 0084), and the editor's FramePacer (since). */
  const double cap = 60.0, work_ms = 13.0;
  auto paced = [&](bool pacer_on) {
    std::vector<double> gaps;
    FramePacer pacer;
    double last = now_seconds(), prev_start = -1;
    for (int k = 0; k < frames; k++) {
      if (pacer_on)
        pacer.wait_until(last + 1.0 / cap, now_seconds, [&](double s) {
          ev.clear();
          platform::poll_events_for(w, ev, s);
          if (s <= 0.0) std::this_thread::yield();
        });
      for (double wait = last + 1.0 / cap - now_seconds(); !pacer_on && wait > 0.0005; wait = last + 1.0 / cap - now_seconds()) {
        ev.clear();
        platform::poll_events(w, ev, std::max(1, (int)(wait * 1000.0)));
      }
      const double start = now_seconds();
      if (prev_start >= 0) gaps.push_back((start - prev_start) * 1000.0);
      prev_start = last = start;
      paint(k);
      platform::present(w, px.data(), fw, fh);
      while ((now_seconds() - start) * 1000.0 < work_ms) {}  // the rest of a 13 ms frame (a spin: no sleep to round)
    }
    return gaps;
  };
  stats("between frames, 60 fps cap, 13 ms frames, waits in poll_events (16.7 is on time)", paced(false));
  stats("between frames, 60 fps cap, 13 ms frames, the FramePacer", paced(true));
  platform::destroy_window(w);
  rep.note("Over 16.7 ms between frames means the cap made a frame late: the waits are rounded to the system timer. "
           "(No input arrives here; in the editor, input wakes the wait early.)");
}

/* ---------------------------------------------------------------------------------------------------------------------
 * Blender parity (task 0201): the editor's features on the scenes tools/bench_blender.py builds in Blender 5.2, row by
 * row under the same names, so tools/bench_table.py can put them side by side (PERFORMANCE.md's Pass 15). Each row's
 * "Blendity" is what the user waits for: an editor operator with the frame that shows it (less the frame after, so
 * the frame's fixed cost drops out), with the views on the GPU when there is one; "operator alone" is the command
 * without its frame. Headless Blender draws nothing, so its rows are the operator and the depsgraph update. */

namespace {

struct ParityRows {
  Report &rep;
  void row(const std::string &name, double value, const char *unit, double alone, const std::string &method) {
    rep.row({name, value < 0 ? "failed" : f2(value), unit, alone < 0 ? "-" : f2(alone), method});
  }
};

/* The 50k-face benchmark sphere (Pass 13's) and the 500k one: UV spheres of 256 x 196 and 1024 x 490 segments. */
MeshPtr parity_sphere(bool big) { return primitives::uv_sphere(1.0f, big ? 1024 : 256, big ? 490 : 196); }

/* An editor on a scene of its own, the views on the card when there is one. */
void parity_editor(Editor &ed) {
  Log::echo_stdout = false;
  ed.init_headless(1600, 1000);
  ed.viewport_device_for_test(gpu::available() ? 2 : 1);
  for (int i = 0; i < 3; i++) ed.step_frame_headless();
}

/* An editor command timed as the user waits for it: the command and the frame that shows it, less an idle frame
 * measured just before (the frame's fixed cost), and whatever the frame after costs beyond an idle one (work left
 * for it: a rebuild, a present one frame behind). */
struct Timed {
  double total = 0, alone = 0;
};
Timed parity_timed(Editor &ed, const std::function<void()> &act) {
  Timed t;
  const double idle = time_ms([&] { ed.step_frame_headless(); });
  t.alone = time_ms(act);
  const double frame = time_ms([&] { ed.step_frame_headless(); });
  const double next = time_ms([&] { ed.step_frame_headless(); });
  t.total = t.alone + std::max(0.0, frame - idle) + std::max(0.0, next - idle);
  return t;
}

/* The mean of `reps` timed runs, each set up by `before` (outside the timer) and put back by `after`. */
Timed parity_mean(Editor &ed, int reps, const std::function<void()> &before, const std::function<void()> &act, const std::function<void()> &after) {
  Timed sum;
  for (int r = 0; r < reps; r++) {
    before();
    const Timed t = parity_timed(ed, act);
    sum.total += t.total / reps;
    sum.alone += t.alone / reps;
    after();
  }
  return sum;
}

/* A vertical (meridian) edge of the UV sphere at the equator, at angle 0: a loop cut through it is the ring below. */
std::string parity_meridian_edge(int segments, int rings) {
  const int i = rings / 2;
  const uint32_t a = (uint32_t)(1 + (i - 1) * segments), b = (uint32_t)(1 + i * segments);
  return strprintf("%u %u", a, b);
}

void parity_files(ParityRows &out, const Options &o) {
  std::error_code ec;
  const std::filesystem::path tmp = std::filesystem::temp_directory_path(ec) / "blendity_parity";
  std::filesystem::create_directories(tmp, ec);
  if (ec) {
    out.rep.note("Files skipped: no temp folder (" + ec.message() + ")");
    return;
  }
  /* A scene saved and opened: 10,000 cubes sharing one mesh (Blender: linked duplicates), and one 500k-face mesh. */
  auto save_open = [&](const std::string &what, Scene &s, const std::string &file) {
    const std::string path = (tmp / file).string();
    std::string text;
    const double save = time_ms([&] {
      text = save_scene_text(s);
      fs::write_file(path, text);
    }, o.quick ? 1 : 3);
    std::string err;
    size_t objects = 0;
    const double open = time_ms([&] {
      Scene loaded;
      std::string read;
      fs::read_file(path, read);
      load_scene_text(read, loaded, err);
      objects = loaded.object_count();
    }, o.quick ? 1 : 3);
    const std::string note = strprintf("the scene's text written to a file (%s); Blendity's .scene", format_bytes(text.size()).c_str());
    out.row("Save a scene: " + what, save, "ms", -1, note);
    out.row("Open it: " + what, objects == s.object_count() ? open : -1, "ms", -1, "the file read and parsed into a scene (not swapped into an editor)");
    std::filesystem::remove(path, ec);
  };
  {
    Scene s = make_grid_scene(o.quick ? 1000 : 10000, primitives::cube());
    save_open(o.quick ? "1,000 cubes" : "10,000 cubes", s, "parity_cubes.scene");
  }
  {
    Scene s;
    GameObject *g = s.create("Sphere");
    g->add<MeshFilter>()->mesh = parity_sphere(!o.quick);
    g->add<MeshRenderer>();
    save_open(o.quick ? "a 50k-face mesh" : "a 500k-face mesh", s, "parity_big.scene");
  }
  /* The 50k sphere written and read in each format: export_file as File > Export does; import_model as the importer
   * reads it, objects made for its meshes (not copied into a project: Blender's importer copies nothing either). */
  MeshPtr sphere = parity_sphere(false);
  ExportItem item;
  item.name = "Sphere";
  item.mesh = sphere.get();
  item.world = Mat4::identity();
  const std::pair<const char *, ExportFormat> formats[] = {{"OBJ", ExportFormat::OBJ}, {"FBX", ExportFormat::FBX}, {"glTF (GLB)", ExportFormat::GLB},
                                                           {"STL", ExportFormat::STL}, {"PLY", ExportFormat::PLY}, {"USD (USDA)", ExportFormat::USD}};
  for (const auto &[label, fmt] : formats) {
    if (o.quick && fmt != ExportFormat::OBJ && fmt != ExportFormat::GLB) continue;  // (CI: two formats)
    const std::string path = (tmp / (std::string("parity_sphere") + export_format_extension((int)fmt))).string();
    const ExportOptions eo = export_defaults((int)fmt);
    std::string err;
    bool ok = export_file(path, {item}, eo, &err);  // (warm)
    const double ex = time_ms([&] { ok = ok && export_file(path, {item}, eo, &err); }, o.quick ? 1 : 3);
    std::error_code sec;
    const uintmax_t bytes = ok ? std::filesystem::file_size(path, sec) : 0;
    out.row(std::string("Export the 50k sphere as ") + label, ok ? ex : -1, "ms", -1, strprintf("export_file, %s written", format_bytes((size_t)bytes).c_str()));
    size_t faces = 0;
    const double im = time_ms([&] {
      ImportResult r;
      ok = ok && import_model(path, r);
      Scene s;
      faces = 0;
      for (const ImportedNode &node : r.nodes) {
        GameObject *g = s.create(node.name);
        g->set_local_position(node.position);
        if (!node.mesh) continue;
        g->add<MeshFilter>()->mesh = node.mesh;
        g->add<MeshRenderer>();
        faces += node.mesh->face_count();
      }
    }, o.quick ? 1 : 3);
    out.row(std::string("Import the 50k sphere from ") + label, ok && faces > 0 ? im : -1, "ms", -1,
            strprintf("import_model, an object made for each mesh (%s faces read)", num((double)faces).c_str()));
    std::filesystem::remove(path, ec);
  }
  std::filesystem::remove_all(tmp, ec);
}

void parity_objects(ParityRows &out, const Options &o) {
  Editor ed;
  parity_editor(ed);
  const int n = o.quick ? 1000 : 10000;
  ed.command(strprintf("stress %d Cube", n));
  for (int i = 0; i < 3; i++) ed.step_frame_headless();
  const std::string what = o.quick ? "1,000 objects" : "10,000 objects";
  const int reps = o.quick ? 1 : 3;
  auto nothing = [] {};
  const Timed sel = parity_mean(ed, reps, [&] { ed.command("select Main Camera"); }, [&] { ed.command("selectall"); }, nothing);
  out.row("Select all, " + what, sel.total, "ms", sel.alone, "selectall (every object with a mesh)");
  const Timed dup = parity_mean(ed, 1, [&] { ed.command("selectall"); }, [&] { ed.command("duplicate"); }, [&] {
    ed.command("undo");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
  });
  out.row("Duplicate " + what, dup.total, "ms", dup.alone,
          "duplicate on every object selected (Blendity's copies share their meshes, copy on write), one run; undone outside the timer");
  const Timed del = parity_mean(ed, reps, [&] { ed.command("selectall"); }, [&] { ed.command("delete"); }, [&] {
    ed.command("undo");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
  });
  out.row("Delete " + what, del.total, "ms", del.alone, "delete on every object selected; undone outside the timer");
  const Timed und = parity_mean(ed, reps, [&] {
    ed.command("selectall");
    ed.command("delete");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
  }, [&] { ed.command("undo"); }, nothing);
  out.row("Undo of the delete, " + what, und.total, "ms", und.alone, "undo of the delete (the scene's snapshot restored)");
  if (ed.scene().object_count() < (size_t)n) out.rep.note("ERROR: the undo did not bring the objects back");
}

/* Edit Mode on one sphere: the operators the user runs most, each undone outside its timer. */
void parity_edit_mode(ParityRows &out, const Options &o, bool big) {
  Editor ed;
  parity_editor(ed);
  const int segments = big ? 1024 : 256, rings = big ? 490 : 196;
  GameObject *g = ed.scene().create("Parity Sphere");  // (a name of its own: the starter scene may have a Sphere)
  g->add<MeshFilter>()->mesh = parity_sphere(big);
  g->add<MeshRenderer>();
  g->set_local_position({0, 0, -6});
  ed.mark_changed_for_test("Add Parity Sphere");  // (an undo step: an undo later must not take the sphere away)
  ed.command("select Parity Sphere");
  for (int i = 0; i < 3; i++) ed.step_frame_headless();
  const std::string on = big ? " (500k faces)" : " (50k faces)";
  const int reps = o.quick ? 1 : 3;
  auto settle = [&] {
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
  };
  auto undo = [&] {
    ed.command("undo");
    settle();
  };
  auto nothing = [] {};
  const Timed enter = parity_mean(ed, reps, [&] {
    ed.command("edit off");
    if (auto *mf = g->get<MeshFilter>()) {  // (a mesh never edited: its caches cold, as Blender builds its BMesh anew)
      MeshPtr fresh = std::make_shared<Mesh>(*mf->mesh);
      fresh->forget_caches();
      ed.overlap_forget_for_test();
      mf->mesh = fresh;
    }
    settle();
  }, [&] { ed.command("edit vertex"); }, nothing);
  out.row("Enter Edit Mode" + on, enter.total, "ms", enter.alone, "edit vertex, its caches cold (a fresh copy of the mesh)");
  /* (An undo can leave the sphere unselected: each setup selects it and enters Edit Mode again.) */
  auto in_edit = [&](const char *elem) {
    if (!ed.selected_object() || ed.selected_object()->name != "Parity Sphere") {
      ed.command("select Parity Sphere");
      settle();
    }
    ed.command(std::string("edit ") + elem);
  };
  auto faces = [&](const char *list) {
    return [&, list] {
      in_edit("face");
      ed.command(std::string("fsel ") + list);
      settle();
    };
  };
  const Timed all = parity_mean(ed, reps, [&] {
    in_edit("vertex");
    ed.command("vsel 0");
    settle();
  }, [&] { ed.run_action_for_test("edit.select_all"); }, nothing);
  out.row("Select all" + on, all.total, "ms", all.alone, "Edit Mode's Select All (its shortcut's action, Ctrl+A / A)");
  const Timed linked = parity_mean(ed, reps, faces("100"), [&] { ed.command("editop select_linked"); }, nothing);
  out.row("Select linked from one face" + on, linked.total, "ms", linked.alone, "editop select_linked from face 100 (the whole sphere)");
  const Timed ext = parity_mean(ed, reps, faces("100 101 102"), [&] { ed.command("editop extrude"); }, undo);
  out.row("Extrude three faces" + on, ext.total, "ms", ext.alone, "editop extrude on faces 100-102 (0.5 along their normal)");
  ed.command("insetmode region 0.01");
  const Timed ins = parity_mean(ed, reps, faces("100 101 102"), [&] { ed.command("editop inset"); }, undo);
  out.row("Inset three faces" + on, ins.total, "ms", ins.alone, "editop inset, region, thickness 0.01");
  if (!big) {
    /* Bevel's width and segments set once outside the timers, as its F9 panel would (redo keeps them for the next use). */
    faces("100 101 102")();
    ed.command("editop bevel");
    ed.command("redo amount 0.005");
    ed.command("redo segments 3");
    undo();
    const Timed bev = parity_mean(ed, reps, faces("100 101 102"), [&] { ed.command("editop bevel"); }, undo);
    out.row("Bevel three faces' edges" + on, bev.total, "ms", bev.alone, "editop bevel on faces 100-102's edges, width 0.005, 3 segments");
    const std::string edge = parity_meridian_edge(segments, rings);
    ed.command("loopcuts 1 0.5");
    const Timed cut = parity_mean(ed, reps, [&] {
      in_edit("edge");
      ed.command("esel " + edge);
      settle();
    }, [&] { ed.command("editop loopcut"); }, undo);
    out.row("Loop cut" + on, cut.total, "ms", cut.alone, "editop loopcut, 1 cut, through a meridian edge at the equator (a ring of 256 faces cut)");
  }
  auto every = [&](const char *elem) {
    return [&, elem] {
      in_edit(elem);
      ed.run_action_for_test("edit.select_all");
      settle();
    };
  };
  if (!big) {
    const Timed sub = parity_mean(ed, reps, every("edge"), [&] { ed.command("editop subdivide_edges"); }, undo);
    out.row("Subdivide every edge" + on, sub.total, "ms", sub.alone, "editop subdivide_edges, 1 cut, everything selected");
    const Timed undo_sub = parity_mean(ed, reps, [&] {
      every("edge")();
      ed.command("editop subdivide_edges");
      settle();
    }, [&] { ed.command("undo"); }, settle);
    out.row("Undo of the subdivide" + on, undo_sub.total, "ms", undo_sub.alone, "undo of subdivide_edges (the mesh before it restored)");
  }
  const Timed merge = parity_mean(ed, reps, every("vertex"), [&] { ed.command("editop merge_distance"); }, undo);
  out.row("Merge by distance, everything" + on, merge.total, "ms", merge.alone,
          "editop merge_distance, 0.001, everything selected (the rings beside the poles merge: their vertices are closer than 0.001)");
  const Timed tri = parity_mean(ed, reps, every("face"), [&] { ed.command("editop triangulate_faces"); }, undo);
  out.row("Triangulate every face" + on, tri.total, "ms", tri.alone, "editop triangulate_faces, everything selected");
  const Timed undo_tri = parity_mean(ed, reps, [&] {
    every("face")();
    ed.command("editop triangulate_faces");
    settle();
  }, [&] { ed.command("undo"); }, settle);
  out.row("Undo of the triangulate" + on, undo_tri.total, "ms", undo_tri.alone, "undo of triangulate_faces");
  const Timed exit = parity_mean(ed, reps, [&] {
    in_edit("vertex");
    settle();
  }, [&] { ed.command("edit off"); }, settle);
  out.row("Exit Edit Mode" + on, exit.total, "ms", exit.alone, "edit off");
}

/* The modifier stack evaluated on the 50k sphere: a fresh object each time, so nothing is cached. */
void parity_modifiers(ParityRows &out, const Options &o) {
  const int reps = o.quick ? 1 : 3;
  MeshPtr sphere = parity_sphere(false);
  auto eval = [&](const std::string &name, const std::function<void(Scene &, GameObject &)> &add, const std::string &method) {
    double total = 0;
    size_t faces = 0;
    for (int r = 0; r < reps; r++) {
      Scene s;
      GameObject *g = s.create("Sphere");
      g->add<MeshFilter>()->mesh = sphere;
      g->add<MeshRenderer>();
      add(s, *g);
      total += time_ms([&] { faces = g->evaluated_mesh() ? g->evaluated_mesh()->face_count() : 0; });
    }
    const bool changed = faces != sphere->face_count() || name == "Decimate 0.5" || name == "Bevel";  // (a Boolean that failed gives its input back)
    out.row("Modifier: " + name + " on the 50k sphere", faces && changed ? total / reps : -1, "ms", -1, strprintf("%s; %s faces out", method.c_str(), num((double)faces).c_str()));
  };
  eval("Subdivision level 1", [](Scene &, GameObject &g) { g.add<SubdivisionSurface>()->levels = 1; }, "SubdivisionSurface levels 1 (Blendity's own Catmull-Clark)");
  if (!o.quick) eval("Subdivision level 2", [](Scene &, GameObject &g) { g.add<SubdivisionSurface>()->levels = 2; }, "SubdivisionSurface levels 2");
  eval("Mirror", [](Scene &, GameObject &g) { g.add<MirrorModifier>(); }, "MirrorModifier on X, merging at 0.001");
  eval("Array x10", [](Scene &, GameObject &g) { g.add<ArrayModifier>()->count = 10; }, "ArrayModifier, 10 copies a mesh-size apart");
  eval("Solidify", [](Scene &, GameObject &g) { g.add<SolidifyModifier>()->thickness = 0.01f; }, "SolidifyModifier, 0.01 thick, rim filled");
  eval("Bevel", [](Scene &, GameObject &g) {
    auto *b = g.add<BevelModifier>();
    b->width = 0.001f;
    b->limit_method = 0;  // (every edge: the sphere's are all under the 30 degree limit)
  }, "BevelModifier, width 0.001, 1 segment, every edge (no angle limit)");
  eval("Decimate 0.5", [](Scene &, GameObject &g) { g.add<DecimateModifier>()->ratio = 0.5f; }, "DecimateModifier collapse, ratio 0.5 (meshoptimizer)");
  eval("Boolean union with a second 50k sphere", [&](Scene &s, GameObject &g) {
    GameObject *c = s.create("Cutter");
    c->add<MeshFilter>()->mesh = sphere;
    c->set_local_position({0.5f, 0.0f, 0.0f});
    auto *b = g.add<BooleanModifier>();
    b->object = "Cutter";
    b->operation = 1;
  }, "BooleanModifier union (Manifold, with Blender's libraries)");
  {
    /* Subdivision on a mesh of quads only (a cube cut into 24,576 faces): no poles of high valence. */
    Mesh quads = *primitives::cube();
    for (int i = 0; i < 6; i++) quads = meshops::subdivide_simple(quads);
    MeshPtr qp = std::make_shared<Mesh>(quads);
    double total = 0;
    size_t faces = 0;
    for (int r = 0; r < reps; r++) {
      Scene s;
      GameObject *g = s.create("Cube");
      g->add<MeshFilter>()->mesh = qp;
      g->add<MeshRenderer>();
      g->add<SubdivisionSurface>()->levels = 1;
      total += time_ms([&] { faces = g->evaluated_mesh() ? g->evaluated_mesh()->face_count() : 0; });
    }
    out.row("Modifier: Subdivision level 1 on a 24,576-quad cube", total / reps, "ms", -1,
            strprintf("SubdivisionSurface levels 1 on a cube cut 64 x 64 a side; %s faces out", num((double)faces).c_str()));
  }
  /* The stack again after one vertex moved (the user dragging in Edit Mode with the modifiers live). */
  {
    Scene s;
    GameObject *g = s.create("Sphere");
    g->add<MeshFilter>()->mesh = std::make_shared<Mesh>(*sphere);
    g->add<MeshRenderer>();
    g->add<SubdivisionSurface>()->levels = 1;
    g->add<MirrorModifier>();
    g->evaluated_mesh();
    double total = 0;
    for (int r = 0; r < reps; r++) {
      MeshPtr &mp = g->get<MeshFilter>()->mesh;
      mp = std::make_shared<Mesh>(*mp);
      mp->positions[1000].y += 0.001f;
      mp->forget_caches();
      mp->touch();
      total += time_ms([&] { g->evaluated_mesh(); });
    }
    out.row("Modifier stack again after a vertex moved (Subdivision 1 + Mirror)", total / reps, "ms", -1, "one vertex moved, the stack evaluated again");
  }
}

void parity_uv_anim_physics(ParityRows &out, const Options &o) {
  const int reps = o.quick ? 1 : 3;
  {
    double total = 0;
    int charts = 0;
    for (int r = 0; r < reps; r++) {
      Mesh m = *parity_sphere(false);
      /* A seam down the meridian at angle 0, pole to pole (a closed sphere has no disk to unwrap to): the top, each
       * ring's first vertex, the bottom. */
      const uint32_t top = 0, bottom = (uint32_t)m.vert_count() - 1;
      uint32_t prev = top;
      for (int i = 1; i <= 196; i++) {
        const uint32_t v = i < 196 ? (uint32_t)(1 + (i - 1) * 256) : bottom;
        m.seams.push_back(((uint64_t)std::min(prev, v) << 32) | std::max(prev, v));
        prev = v;
      }
      std::sort(m.seams.begin(), m.seams.end());
      total += time_ms([&] { charts = uvops::unwrap_lscm(m, nullptr, 0.02f); });
    }
    out.row("Unwrap the 50k sphere", total / reps, "ms", -1,
            strprintf("unwrap_lscm (Blender's Conformal), a seam down one meridian, margin 0.02 (%s; %d charts)", uvops::lscm_solver_name(), charts));
  }
  {
    /* 1,000 objects, each with Position keys on frames 1, 30 and 60: a frame of the clip applied. */
    Scene s;
    GameObject *root = s.create("Root");
    AnimationClip clip;
    const int n = o.quick ? 100 : 1000;
    for (int i = 0; i < n; i++) {
      GameObject *c = s.create(strprintf("Box %d", i));
      s.set_parent(c, root);
      c->add<MeshFilter>()->mesh = primitives::cube();
      c->add<MeshRenderer>();
      for (int axis = 0; axis < 3; axis++) {
        AnimTrack &t = clip.track(anim_path(*root, *c), "Position", axis);
        t.set_key(1.0f, 0.0f);
        t.set_key(30.0f, (float)(i % 7));
        t.set_key(60.0f, 0.0f);
      }
    }
    int f = 2;
    const double ms = time_ms([&] { apply_clip(clip, *root, (float)(f++ % 59 + 1)); }, o.quick ? 5 : 30);
    out.row(strprintf("A frame of %s keyframed objects", n == 1000 ? "1,000" : std::to_string(n).c_str()), ms, "ms", -1, "apply_clip at a new frame each time (3 Position tracks of 3 keys per object)");
  }
  {
    /* Ten shape keys on the 50k sphere, all at half weight: the positions they give. */
    Mesh m = *parity_sphere(false);
    MeshRenderer mr;
    for (int k = 0; k < 10; k++) {
      ShapeKey key;
      key.name = strprintf("Key %d", k);
      key.delta.resize(m.vert_count());
      for (size_t v = 0; v < key.delta.size(); v++) key.delta[v] = m.positions[v] * (0.01f * (float)(k + 1));
      m.shape_keys.push_back(std::move(key));
      mr.shape_weights.push_back({strprintf("Key %d", k), 0.5f});
    }
    std::vector<Vec3> p;
    const double ms = time_ms([&] {
      p = m.positions;  // (the basis the keys add to)
      apply_shape_keys(m, &mr, p);
    }, o.quick ? 3 : 20);
    out.row("Ten shape keys on the 50k sphere, evaluated", ms, "ms", -1, "the basis copied and apply_shape_keys, every key at 0.5");
  }
  {
    /* 1,000 rigid boxes falling onto a plane (Jolt; Blender: Bullet), a 60 Hz step's mean over 2 seconds. */
    const int n = o.quick ? 100 : 1000;
    Scene s;
    GameObject *ground = s.create("Ground");
    ground->add<MeshFilter>()->mesh = primitives::plane(200.0f, 1);
    ground->add<MeshRenderer>();
    ground->add<ColliderComponent>()->shape = 4;
    auto cube = primitives::cube();
    const int side = (int)std::ceil(std::cbrt((double)n));
    for (int i = 0; i < n; i++) {
      GameObject *b = s.create("Box");
      b->add<MeshFilter>()->mesh = cube;
      b->add<MeshRenderer>();
      b->add<ColliderComponent>();
      b->add<Rigidbody>();
      b->set_local_position({(i % side) * 1.1f - side * 0.55f, 1.0f + (i / (side * side)) * 1.1f, ((i / side) % side) * 1.1f - side * 0.55f});
    }
    PlayContext ctx;
    ctx.dt = 1.0f / 60.0f;
    s.start(ctx);
    const double ms = time_ms([&] { s.update(ctx); }, 30);  // (the first half second: falling and landing, before they sleep)
    out.row(strprintf("%s rigid boxes falling: a frame", n == 1000 ? "1,000" : std::to_string(n).c_str()), ms, "ms", -1,
            strprintf("Scene::update at 60 Hz, one step a frame, mean of the first 30 frames (%s)", physics_jolt_available() ? "Jolt" : "Blendity's own solver"));
  }
}

void parity_render(ParityRows &out, const Options &o) {
  if (o.quick) return;  // (two CPU renders at 1080p: not for CI)
  {
    /* F12 at 1920 x 1080 with the raster engine (Blender: EEVEE, one sample), the stress gpu scene's layout. */
    Editor ed;
    parity_editor(ed);
    ed.command("engine raster");
    ed.scene().render.width = 1920;
    ed.scene().render.height = 1080;
    ed.command("stress 400 Sphere");
    /* The Main Camera 20 m back and 6 m up, looking down 3 degrees at the grid (Blender's row places its camera there). */
    if (GameObject *cam = ed.scene().find_by_name("Main Camera")) {
      cam->set_local_position({0, 6, -20});
      cam->set_local_rotation(Quat::euler({3, 0, 0}));
      if (auto *c = cam->get<Camera>()) c->fov = 60.0f;
    }
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    ed.command("render");  // (warm)
    const double ms = time_ms([&] { ed.command("render"); }, o.quick ? 1 : 3);
    out.row("F12 at 1920x1080, 400 spheres (raster)", ms, "ms", -1,
            "render, engine raster (the CPU's reference raster, supersampled), stress 400 Sphere (an 8 x 8 x 7 grid of 24 x 16 spheres, 8 materials) under the starter scene's light");
  }
}

/* Run first: the resident set grows only when the heap does, and the other rows grow it and free it again. */
void parity_memory(ParityRows &out, const Options &o) {
  {
    /* What a scene costs in memory: the resident set before and after building it. */
    const uint64_t before = sys::working_set_bytes();
    if (before == 0) return;
    {
      Scene s = make_grid_scene(o.quick ? 1000 : 10000, primitives::cube());
      const uint64_t after = sys::working_set_bytes();
      out.row(o.quick ? "Memory: 1,000 cubes" : "Memory: 10,000 cubes", (double)(after - std::min(after, before)) / (1024.0 * 1024.0), "MB", -1,
              "the resident set's growth when the scene is made (one shared cube mesh; objects with transforms, no editor state; "
              "run first in the section, but after any section before it)");
    }
    const uint64_t b2 = sys::working_set_bytes();
    {
      Scene s;
      GameObject *g = s.create("Sphere");
      g->add<MeshFilter>()->mesh = parity_sphere(!o.quick);
      g->add<MeshRenderer>();
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      m.render_mesh();  // (what drawing it keeps: its triangles and normals)
      const uint64_t after = sys::working_set_bytes();
      out.row(o.quick ? "Memory: a 50k-face mesh" : "Memory: a 500k-face mesh", (double)(after - std::min(after, b2)) / (1024.0 * 1024.0), "MB", -1, "the resident set's growth for the mesh and its render mesh");
    }
  }
}

}  // namespace

/* ----------------------------------------------------------- round 411: the responsiveness budget (ADR 0105) */

/* One heavy operation driven headless with the views open: the longest frame while it ran, the mean frame, the frames
 * and the total; whether the job tray listed it. `running` says when it is still going (a job, a flag); the first frame
 * carries the command itself. */
struct StallRun {
  double longest = 0, mean = 0, total = 0;
  int frames = 0;
  bool tray = false;
  std::string label;
};

template<class Start, class Running>
static StallRun run_stall(Editor &ed, Start &&start, Running &&running, double timeout_ms = 120000.0) {
  StallRun r;
  ScopedTimer whole;
  double sum = 0;
  {
    ScopedTimer f;
    start();
    ed.step_frame_headless();
    r.longest = f.ms();
    sum += r.longest;
    r.frames = 1;
  }
  auto note_jobs = [&] {
    if (r.tray) return;
    for (const Editor::JobView &j : ed.jobs_for_test()) r.tray = true, r.label = j.label;
  };
  note_jobs();
  while (running() && whole.ms() < timeout_ms) {
    ScopedTimer f;
    ed.step_frame_headless();
    const double ms = f.ms();
    r.longest = std::max(r.longest, ms);
    sum += ms;
    r.frames++;
    note_jobs();
  }
  r.total = whole.ms();
  r.mean = sum / std::max(1, r.frames);
  return r;
}

static void stall_row(Report &rep, const std::string &what, const StallRun &r, double budget) {
  rep.row({what, f1(r.longest), f1(r.mean), f2(r.total / 1000.0), std::to_string(r.frames), r.tray ? r.label : "-",
           r.longest > budget ? "OVER" : "ok"});
}

/* Every heavy operation, each in a fresh headless editor on a scratch project: the rows the budget is judged by
 * (ADR 0105: nothing over 50 ms while a job runs, one frame of at most 100 ms for an operation that can't be split). */
static void test_responsiveness(Report &rep, const Options &o) {
  rep.title("Responsiveness", "Round 411 (ADR 0105): every heavy operation run headless with the views open, 1280 x 720: the longest frame while "
                              "it ran (the budget: 50 ms while a job runs; one frame of at most 100 ms for an operation that can't be split), the mean "
                              "frame, the total, the frames it took, and the job tray's label when it listed one. Rounds 412 and 413 move the OVER "
                              "rows onto workers.");
  rep.table({"operation", "longest frame ms", "mean frame ms", "total s", "frames", "in the tray", "budget"});
  const double budget = 50.0;
  const std::string tmp = fs::join(std::getenv("BLENDITY_PROJECT") ? std::getenv("BLENDITY_PROJECT") : ".", "stress_responsiveness");
  fs::make_dirs(tmp);
  auto fresh = [&](const char *scene, const char *select = nullptr) {
    auto ed = std::make_unique<Editor>();
    ed->init_headless(1280, 720);
    ed->set_async_jobs_for_test(true);  // (round 412: renders and bakes on workers, as the windowed editor runs them)
    if (scene && *scene) ed->command(scene);
    if (select) ed->command(std::string("select ") + select);
    ed->step_frame_headless();
    ed->step_frame_headless();
    return ed;
  };
  const int frames10 = o.quick ? 4 : 10;
  /* Rendering. */
  {
    auto ed = fresh("stress 400 Sphere");
    ed->scene().render.engine = 0, ed->scene().render.width = 1280, ed->scene().render.height = 720;
    ed->command("window Render");  // (round 412: the window's docking - every view drawn again at a new size - is the sweep's row, not the render's)
    ed->step_frame_headless();
    ed->step_frame_headless();
    stall_row(rep, "F12 rasterized, 400 spheres at 1280 x 720", run_stall(*ed, [&] { ed->command("render"); }, [&] { return ed->rendering_for_test(); }), budget);  // (round 412: a job)
  }
  {
    auto ed = fresh("stress 400 Sphere");
    ed->scene().render.engine = 1, ed->scene().render.samples = o.quick ? 4 : 16, ed->scene().render.width = 640, ed->scene().render.height = 360;
    ed->command("device cpu");
    ed->command("window Render");
    ed->step_frame_headless();
    ed->step_frame_headless();
    stall_row(rep, strprintf("F12 path traced on the CPU, 400 spheres, %d samples at 640 x 360", ed->scene().render.samples),
              run_stall(*ed, [&] { ed->command("render"); }, [&] { return ed->rendering_for_test(); }), budget);
  }
  {
    auto ed = fresh("benchscene keyed1k");
    ed->scene().render.engine = 0, ed->scene().render.width = 640, ed->scene().render.height = 360;
    stall_row(rep, strprintf("Render Animation, %d frames of 1,000 keyed boxes at 640 x 360", frames10),
              run_stall(*ed, [&] { ed->command(strprintf("renderanim 1 %d 24", frames10)); }, [&] { return ed->rendering_for_test(); }, 300000.0), budget);
  }
  {
    auto ed = fresh("stress 100 Cube");
    for (int i = 0; i < 3; i++) ed->command("create Camera");
    ed->scene().render.engine = 0, ed->scene().render.width = 640, ed->scene().render.height = 360;
    stall_row(rep, "Render Camera Sequence, 4 cameras at 640 x 360", run_stall(*ed, [&] { ed->command("rendersequence"); }, [&] { return ed->rendering_for_test(); }, 300000.0), budget);
  }
  /* Baking. */
  {
    auto ed = fresh("stress 50 Cube");
    ed->command("lighting markstatic");
    ed->scene().lighting.texels_per_unit = 4, ed->scene().lighting.indirect_samples = o.quick ? 8 : 32;
    stall_row(rep, "Generate Lighting, 50 cubes at 4 texels/m (lightmaps, then the probes)", run_stall(*ed, [&] { ed->command("bake start"); }, [&] { return ed->baking_for_test(); }, 600000.0), budget);
  }
  {
    auto ed = fresh("benchscene sphere50k", "Parity Sphere");
    stall_row(rep, "Bake Mesh Maps, the 50k sphere at 512", run_stall(*ed, [&] { ed->command("meshmaps 512 4"); }, [&] {
      for (const Editor::JobView &j : ed->jobs_for_test()) if (j.label == "Mesh Maps") return true;
      return false; }, 600000.0), budget);
  }
  {
    auto ed = fresh("benchscene worldlikequick", "Part 000");
    stall_row(rep, "Bake Textures, a textured part at 512", run_stall(*ed, [&] { ed->command("baketex 512"); }, [&] { return ed->texbake_running_for_test(); }, 600000.0), budget);  // (round 412: a worker)
  }
  {
    auto ed = fresh("benchscene sphere50k", "Parity Sphere");
    stall_row(rep, "A surface's first evaluation, the 50k sphere", run_stall(*ed, [&] { ed->command("surface new"); }, [&] {
      for (const Editor::JobView &j : ed->jobs_for_test()) if (j.label == "Surface") return true;
      return false; }, 600000.0), budget);
  }
  /* Geometry. */
  {
    auto ed = fresh("benchscene sphere50k");
    ed->command("create Cube");
    ed->command("select Parity Sphere");
    ed->command("selectadd Cube");
    stall_row(rep, "Boolean difference, the 50k sphere minus a cube", run_stall(*ed, [&] { ed->command("boolean difference"); }, [] { return false; }), 100.0);
  }
  {
    auto ed = fresh("benchscene sphere500k", "Parity Sphere");
    stall_row(rep, "Decimate modifier on the 500k sphere (its first evaluation)", run_stall(*ed, [&] { ed->command("component DecimateModifier"); }, [&] { return ed->eval_jobs_running_for_test(); }, 600000.0), budget);  // (round 413: a worker)
  }
  {
    auto ed = fresh("benchscene sphere50k", "Parity Sphere");
    stall_row(rep, "Subdivide, 2 levels on the 50k sphere", run_stall(*ed, [&] { ed->command("subdivide 2"); }, [&] { return ed->mesh_job_running_for_test(); }, 600000.0), budget);  // (round 413: a worker)
  }
  {
    auto ed = fresh("benchscene sphere50k", "Parity Sphere");
    ed->command("sculpt on");
    stall_row(rep, "DynaMesh at 128 on the 50k sphere", run_stall(*ed, [&] { ed->command("sculpt dynamesh 128"); }, [&] { return ed->mesh_job_running_for_test(); }, 600000.0), budget);  // (round 413: a worker)
  }
  {
    auto ed = fresh("benchscene sphere50k", "Parity Sphere");
    ed->command("sculpt on");
    if (!meshops::quad_remesh_available()) rep.row({"Quad Remesh to 4,000 faces, the 50k sphere", "-", "-", "-", "-", "not run here (needs Blender's Eigen)", "-"});
    else
      stall_row(rep, "Quad Remesh to 4,000 faces, the 50k sphere", run_stall(*ed, [&] { ed->command("sculpt remesh 4000"); }, [&] {
        for (const Editor::JobView &j : ed->jobs_for_test()) if (j.label == "Quad Remesh") return true;
        return false; }, 600000.0), budget);
  }
  {
    auto ed = fresh("");
    ed->command("create Armature");
    GameObject *arm = ed->scene().find_by_name("Armature");
    GameObject *g = ed->scene().create("SkinBody");
    auto mesh = std::make_shared<Mesh>();
    sw_tube(*mesh, 0.3f, 390, 128);
    g->add<MeshFilter>()->mesh = mesh;
    g->add<MeshRenderer>();
    g->add<SkinModifier>()->object = arm ? arm->name : "Armature";
    ed->step_frame_headless();
    stall_row(rep, "Skin bind, automatic weights on a 50k-vertex tube", run_stall(*ed, [&] { ed->command("skin bind SkinBody"); }, [&] { return ed->skin_job_running_for_test(); }, 600000.0), budget);
  }
  {
    auto ed = fresh("benchscene cubes10k");
    ed->command("selectall");
    stall_row(rep, "Join 10,000 cubes", run_stall(*ed, [&] { ed->command("join"); }, [] { return false; }), 100.0);
    stall_row(rep, "Separate the joined cubes by loose parts", run_stall(*ed, [&] { ed->command("separate loose"); }, [] { return false; }), 100.0);
  }
  {
    auto ed = fresh("benchscene sphere50k", "Parity Sphere");
    ed->command("component SubdivisionSurface");
    ed->step_frame_headless();
    stall_row(rep, "Apply Modifiers, a Subdivision Surface on the 50k sphere", run_stall(*ed, [&] { ed->command("applymods"); }, [] { return false; }), 100.0);
  }
  {
    auto ed = fresh("benchscene cubes10k");
    ed->command("selectall");
    ed->command("delete");
    ed->step_frame_headless();
    stall_row(rep, "Undo the delete of 10,000 cubes", run_stall(*ed, [&] { ed->command("undo"); }, [] { return false; }), 100.0);
  }
  {
    auto ed = fresh("benchscene sphere500k", "Parity Sphere");
    stall_row(rep, "Enter Edit Mode on the 500k sphere", run_stall(*ed, [&] { ed->command("edit"); }, [] { return false; }), 100.0);
  }
  /* Files. */
  const std::string big = fs::join(tmp, "big.scene"), cubes = fs::join(tmp, "cubes.scene");
  {
    auto ed = fresh("benchscene sphere500k");
    stall_row(rep, "Save the 500k sphere's scene", run_stall(*ed, [&] { ed->command("save " + big); }, [&] { return ed->save_job_running_for_test(); }, 600000.0), budget);  // (round 413: a worker)
    auto ed2 = fresh("benchscene cubes10k");
    stall_row(rep, "Save the 10,000 cubes' scene", run_stall(*ed2, [&] { ed2->command("save " + cubes); }, [&] { return ed2->save_job_running_for_test(); }, 600000.0), budget);
  }
  {
    auto ed = fresh("");
    stall_row(rep, "Open the 500k sphere's scene", run_stall(*ed, [&] { ed->command("open " + big); }, [&] { return ed->open_job_running_for_test(); }, 600000.0), budget);  // (round 413: a worker; the swap is the landing frame)
    auto ed2 = fresh("");
    stall_row(rep, "Open the 10,000 cubes' scene", run_stall(*ed2, [&] { ed2->command("open " + cubes); }, [&] { return ed2->open_job_running_for_test(); }, 600000.0), budget);
  }
  for (const char *fmt : {"obj", "fbx", "glb", "stl", "ply", "usda"}) {
    const std::string path = fs::join(tmp, std::string("sphere50k.") + fmt);
    auto ed = fresh("benchscene sphere50k", "Parity Sphere");
    stall_row(rep, strprintf("Export the 50k sphere as %s", fmt), run_stall(*ed, [&] { ed->command(strprintf("export %s %s", fmt, path.c_str())); }, [&] { return ed->file_export_running_for_test(); }, 600000.0), budget);  // (round 413: a worker)
    auto ed2 = fresh("");
    stall_row(rep, strprintf("Import the 50k sphere from %s", fmt), run_stall(*ed2, [&] { ed2->command("import " + path + " asis"); }, [&] { return ed2->import_job_running_for_test(); }, 600000.0), budget);
  }
  {
    auto ed = fresh("");
    stall_row(rep, "Build the worldlike stand-in (quick: 64 textures)", run_stall(*ed, [&] { ed->command("benchscene worldlikequick"); }, [] { return false; }), 100.0);
    ed->scene().lighting.texels_per_unit = 2, ed->scene().lighting.indirect_samples = o.quick ? 4 : 16;
    stall_row(rep, "Generate Lighting on worldlike (180 parts at 2 texels/m)", run_stall(*ed, [&] { ed->command("bake start"); }, [&] { return ed->baking_for_test(); }, 900000.0), budget);
    ed->scene().render.engine = 0, ed->scene().render.width = 1280, ed->scene().render.height = 720;
    ed->command("window Render");
    ed->step_frame_headless();
    ed->step_frame_headless();
    stall_row(rep, "F12 rasterized, worldlike at 1280 x 720", run_stall(*ed, [&] { ed->command("render"); }, [&] { return ed->rendering_for_test(); }), budget);
  }
  rep.row({"Puppet solve, AutoPhysics, AI inbetweening, MoonRay, Live Link with clients", "-", "-", "-", "-", "not run here (downloads, rigs or clients; stress physics / livelink have their rows)", "-"});
  rep.note("A row OVER its budget is a round 412 / 413 item: the operation goes to a worker with the tray's progress and Cancel, or is split over frames.");
}

/* ----------------------------------------------------------- round 411: the inventory sweep of every operation */

struct SweepCommand { const char *verb, *line, *why; };
#include "sweep_commands.inc"

struct SweepRow {
  std::string name, kind, scene;
  double op = 0, next = 0, longest = 0;
};

/* One row: a fresh headless editor (no window, dialog, theme, quality or scale a verb before it set survives; `open`
 * on a changed scene would only have asked about the unsaved changes), the saved scene opened, the first part selected. */
static void sweep_one(const std::string &saved, const std::string &select, std::vector<SweepRow> &rows, const std::string &scene_name,
                      const std::string &kind, const std::string &name, const std::function<void(Editor &)> &run) {
  {
    Editor ed;
    ed.init_headless(1280, 720);
    ed.open_scene_for_test(saved);  // (opened in place, before the workers go on: an open on a worker lands frames later)
    ed.set_async_jobs_for_test(true);  // (round 418: renders on workers, as the windowed editor runs them - the F12 rows had been the whole render)
    if (!select.empty()) ed.command("select " + select);
    ed.step_frame_headless();
    SweepRow r;
    r.name = name, r.kind = kind, r.scene = scene_name;
    ScopedTimer t;
    run(ed);
    r.op = t.ms();
    ScopedTimer f;
    ed.step_frame_headless();
    r.next = f.ms();
    r.longest = std::max(r.op, r.next);
    for (int i = 0; i < 2; i++) {
      ScopedTimer g;
      ed.step_frame_headless();
      r.longest = std::max(r.longest, g.ms());
    }
    ed.command("stop");
    rows.push_back(r);
  }
  JobSystem::global().set_thread_limit(0);  // (`threads 2` is process-wide: every row starts with all of them)
}

/* Every console verb (one real invocation each, from stress/sweep_commands.inc), every keymap action and every window,
 * on three scenes: the operation's time, the frame after it and the longest of three frames; ranked. */
static void test_operations(Report &rep, const Options &o) {
  rep.title("Operations", "Round 411 (ADR 0105): the inventory sweep - every console verb (one invocation each, tools/sweep_commands.py), every keymap "
                          "action and every window, each in a fresh headless editor on one of three saved scenes (the starter scene, its teapot selected; "
                          "the worldlike stand-in; 10,000 cubes) with the first part selected: the operation's own time, the frame after it, and the "
                          "longest of the three frames that follow. The table lists "
                          "the slowest 40 by longest frame and every one over 50 ms; the CSV has them all. A verb an example line can't drive on this "
                          "scene says so in its usage line and still costs what it costs.");
  rep.table({"operation", "kind", "scene", "op ms", "next frame ms", "longest ms"});
  const std::string tmp = fs::join(std::getenv("BLENDITY_PROJECT") ? std::getenv("BLENDITY_PROJECT") : ".", "stress_operations");
  fs::make_dirs(tmp);
  struct SceneDef { const char *name, *build, *select; };
  const SceneDef scenes[] = {{"starter", "", "Utah Teapot"}, {"worldlike", "benchscene worldlikequick", "Part 000"}, {"cubes10k", "benchscene cubes10k", "Cube 0"}};
  std::vector<SweepRow> rows;
  int skipped = 0;
  for (const SceneDef &sd : scenes) {
    if (o.quick && std::string(sd.name) == "cubes10k") continue;
    const std::string saved = fs::join(tmp, std::string(sd.name) + ".scene");
    {
      Editor ed;
      ed.init_headless(1280, 720);
      if (*sd.build) ed.command(sd.build);
      ed.step_frame_headless();
      ed.command("save " + saved);
      ed.step_frame_headless();
    }
    for (const SweepCommand &c : kSweepCommands) {
      if (!*c.line) { skipped++; continue; }
      const std::string line = c.line;
      sweep_one(saved, sd.select, rows, sd.name, "command", line, [&](Editor &ed) { ed.command(line); });
    }
    for (const ShortcutAction &a : shortcut_actions()) {
      const std::string id = a.id;
      if (id.rfind("file.", 0) == 0 || id == "play.toggle" || id.rfind("window.", 0) == 0) continue;  // (files, Play and windows below / elsewhere)
      sweep_one(saved, sd.select, rows, sd.name, "action", id, [&](Editor &ed) {
        if (a.context == 1 || a.context == 3) ed.command("edit");
        ed.run_action_for_test(id);
      });
    }
    for (int k = 0; k < (int)WindowKind::Count; k++) {
      const std::string title = module_of((WindowKind)k).name;
      sweep_one(saved, sd.select, rows, sd.name, "window", title, [&](Editor &ed) { ed.command("window " + title); });
    }
  }
  /* The CSV holds every row; the table the slowest 40 and every one over 50 ms. */
  std::vector<SweepRow> sorted = rows;
  std::sort(sorted.begin(), sorted.end(), [](const SweepRow &a, const SweepRow &b) { return a.longest > b.longest; });
  int over50 = 0, over100 = 0;
  for (const SweepRow &r : rows) over50 += r.longest > 50.0, over100 += r.longest > 100.0;
  for (size_t i = 0; i < sorted.size(); i++) {
    const SweepRow &r = sorted[i];
    if (i < 40 || r.longest > 50.0) rep.row({r.name, r.kind, r.scene, f1(r.op), f1(r.next), f1(r.longest)});
    else rep.csv += rep.section + "," + Report::csv_cell(r.name) + "," + r.kind + "," + r.scene + "," + f1(r.op) + "," + f1(r.next) + "," + f1(r.longest) + "\n";
  }
  rep.note(strprintf("%zu operations run (%d verbs not run here: tools/sweep_commands.py's SKIP list); %d over 50 ms, %d over 100 ms. The over-budget ones are round 418's list.",
                     rows.size(), skipped / (int)std::max<size_t>(1, sizeof(scenes) / sizeof(scenes[0]) - (o.quick ? 1 : 0)), over50, over100));
}

/* ----------------------------------------------------------- round 421: the bake's quality (task 0397, ADR 0113) */

namespace lmq {
inline float luminance(Vec3 c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }
inline std::string f3(double v) { return strprintf("%.3f", v); }
inline std::string f4(double v) { return strprintf("%.4f", v); }
/* A wall: primitives::plane (XZ, facing +Y) sized w x h, turned to face `euler` and placed at `at`. */
BakeObject wall(uint64_t id, Vec3 at, Vec3 euler, float w, float h, const MaterialPtr &m, std::vector<MeshPtr> &keep) {
  MeshPtr p = primitives::plane(1.0f, 8);
  keep.push_back(p);
  const bool about_z = std::fabs(euler.z) > 1.0f;
  const Vec3 s = about_z ? Vec3(h, 1.0f, w) : Vec3(w, 1.0f, h);  // (the plane's axis that turns upright takes the height)
  return bake_object(id, p, Mat4::trs(at, Quat::euler(euler), s), {m});
}
struct Scene {
  std::string name;
  std::vector<MeshPtr> keep;
  std::vector<BakeObject> objects;
  std::vector<BakeLight> lights;
  Environment env;
  float texels = 20.0f;
  uint64_t probe_object = 0;  // (the leak scene: the floor whose texels under the box are measured)
  float probe_half = 0.0f;    // (...and the box's half side, its footprint centred on the origin)
  /* Round 484: the reference keeps every Baked point and spot light at every texel (`lighting pick off`). More samples
   * never thin the picking's noise - a texel decides once which lights it keeps - so a reference that picks would carry
   * the very noise lamp_hall is there to measure. */
  bool exact_reference_lights = false;
};
/* A 4 x 3 x 4 room, red and green side walls, two white boxes, a 1 m area light under the ceiling (Baked). */
Scene room() {
  Scene s;
  s.name = "a room lit by a ceiling area light";
  const MaterialPtr white = make_material("White", {0.75f, 0.75f, 0.75f}), red = make_material("Red", {0.7f, 0.1f, 0.08f}),
                    green = make_material("Green", {0.1f, 0.6f, 0.12f});
  s.objects.push_back(wall(1, {0, 0, 0}, {0, 0, 0}, 4, 4, white, s.keep));          // floor
  s.objects.push_back(wall(2, {0, 3, 0}, {180, 0, 0}, 4, 4, white, s.keep));        // ceiling
  s.objects.push_back(wall(3, {0, 1.5f, 2}, {-90, 0, 0}, 4, 3, white, s.keep));     // back
  s.objects.push_back(wall(4, {0, 1.5f, -2}, {90, 0, 0}, 4, 3, white, s.keep));     // front
  s.objects.push_back(wall(5, {2, 1.5f, 0}, {0, 0, 90}, 4, 3, green, s.keep));      // right
  s.objects.push_back(wall(6, {-2, 1.5f, 0}, {0, 0, -90}, 4, 3, red, s.keep));      // left
  MeshPtr cube = primitives::cube();
  s.keep.push_back(cube);
  s.objects.push_back(bake_object(7, cube, Mat4::trs({-0.7f, 0.6f, 0.5f}, Quat::euler({0, 20, 0}), {1.0f, 1.2f, 1.0f}), {white}));
  s.objects.push_back(bake_object(8, cube, Mat4::trs({0.7f, 0.35f, -0.4f}, Quat::euler({0, -15, 0}), {0.7f, 0.7f, 0.7f}), {white}));
  BakeLight l;
  l.light.type = RenderLight::Area;
  l.light.position = {0, 2.95f, 0};
  l.light.direction = {0, -1, 0};
  l.light.right = {1, 0, 0};
  l.light.width = l.light.height = 1.0f;
  l.light.intensity = 6.0f;
  l.light.range = 20.0f;
  l.mode = 2, l.id = 900;
  s.lights.push_back(l);
  s.env.mode = Environment::Color;
  s.env.color = Vec3(0.0f);
  return s;
}
/* A 12 m corridor, 2.5 m wide and high, eight Baked point lights along it. */
Scene corridor() {
  Scene s;
  s.name = "a corridor lit by 8 point lights";
  const MaterialPtr white = make_material("White", {0.7f, 0.7f, 0.7f});
  s.objects.push_back(wall(1, {0, 0, 0}, {0, 0, 0}, 2.5f, 12, white, s.keep));
  s.objects.push_back(wall(2, {0, 2.5f, 0}, {180, 0, 0}, 2.5f, 12, white, s.keep));
  s.objects.push_back(wall(3, {1.25f, 1.25f, 0}, {0, 0, 90}, 12, 2.5f, white, s.keep));
  s.objects.push_back(wall(4, {-1.25f, 1.25f, 0}, {0, 0, -90}, 12, 2.5f, white, s.keep));
  for (int i = 0; i < 8; i++) {
    BakeLight l;
    l.light.type = RenderLight::Point;
    l.light.position = {(i % 2) ? 0.6f : -0.6f, 2.0f, -5.25f + 1.5f * i};
    l.light.intensity = 1.5f;
    l.light.range = 6.0f;
    l.light.color = (i % 3 == 0) ? Vec3(1.0f, 0.8f, 0.6f) : Vec3(0.9f, 0.95f, 1.0f);
    l.mode = 2, l.id = 900 + (uint64_t)i;
    s.lights.push_back(l);
  }
  s.env.mode = Environment::Color;
  s.env.color = Vec3(0.0f);
  s.texels = 16.0f;
  return s;
}
/* Round 463 (task 0439): a 24 m tunnel, 3 m wide and high - 16 m straight, then an L-bend and 8 m more (the bend's far end the
 * second leg's cap) - lit by 20 small emissive lamps along the foot of the walls and 10 Baked point lights of range 2 under
 * the ceiling, a black sky: many small sources, some hidden round the corner - SideRail's side tunnel in little. */
Scene tunnel_lamps() {
  Scene s;
  s.name = "a bent tunnel lit by lamps";
  const MaterialPtr white = make_material("White", {0.7f, 0.7f, 0.7f}), lamp = make_material("Lamp", {0.2f, 0.2f, 0.2f});
  lamp->emission = Vec3(1.0f, 0.85f, 0.6f);
  lamp->emission_strength = 6.0f;
  uint64_t id = 1;
  auto add = [&](Vec3 at, Vec3 euler, float w, float h) { s.objects.push_back(wall(id++, at, euler, w, h, white, s.keep)); };
  add({0, 0, 8}, {0, 0, 0}, 3, 16);                // floors: the first leg (z 0..16, x -1.5..1.5), the second (x 1.5..9.5, z 13..16)
  add({5.5f, 0, 14.5f}, {0, 0, 0}, 8, 3);
  add({0, 3, 8}, {180, 0, 0}, 3, 16);              // ceilings
  add({5.5f, 3, 14.5f}, {180, 0, 0}, 8, 3);
  add({-1.5f, 1.5f, 8}, {0, 0, -90}, 16, 3);       // the first leg's left wall
  add({1.5f, 1.5f, 6.5f}, {0, 0, 90}, 13, 3);      // its right wall, to where the second leg opens
  add({5.5f, 1.5f, 13}, {90, 0, 0}, 8, 3);         // the second leg's near wall
  add({4, 1.5f, 16}, {-90, 0, 0}, 11, 3);          // the far wall of both
  add({9.5f, 1.5f, 14.5f}, {0, 0, 90}, 3, 3);      // the second leg's cap
  add({0, 1.5f, 0}, {90, 0, 0}, 3, 3);             // the first leg's start
  MeshPtr cube = primitives::cube();
  s.keep.push_back(cube);
  auto lamp_at = [&](Vec3 at) { s.objects.push_back(bake_object(id++, cube, Mat4::trs(at, Quat(), {0.12f, 0.12f, 0.12f}), {lamp})); };
  for (int i = 0; i < 8; i++) lamp_at({-1.44f, 0.06f, 1.0f + 1.8f * (float)i});  // 20 lamps: 8 on the left wall's foot,
  for (int i = 0; i < 6; i++) lamp_at({1.44f, 0.06f, 1.5f + 2.0f * (float)i});   // 6 on the right wall's,
  for (int i = 0; i < 6; i++) lamp_at({2.5f + 1.2f * (float)i, 0.06f, 15.94f});  // 6 along the second leg's far wall
  for (int i = 0; i < 10; i++) {
    BakeLight l;
    l.light.type = RenderLight::Point;
    l.light.position = i < 6 ? Vec3((i % 2) ? 0.5f : -0.5f, 2.8f, 2.0f + 2.3f * (float)i) : Vec3(3.0f + 2.0f * (float)(i - 6), 2.8f, 14.5f);
    l.light.intensity = 1.5f;
    l.light.range = 2.0f;
    l.light.color = (i % 3 == 0) ? Vec3(1.0f, 0.8f, 0.6f) : Vec3(0.9f, 0.95f, 1.0f);
    l.mode = 2, l.id = 900 + (uint64_t)i;
    s.lights.push_back(l);
  }
  s.env.mode = Environment::Color;
  s.env.color = Vec3(0.0f);
  s.texels = 16.0f;
  return s;
}
/* Round 484 (task 0460): a hall 24 m long, 6 m wide and 3.2 m high with a side room off its right wall, six pillars and
 * a counter, lit by 72 Baked point and spot lights of mixed strength and colour - foot lights along the walls, spots
 * under the ceiling, lamps in the room and over the counter, strong spots at both ends - with Unity's baked falloff
 * under a black sky. A texel is reached by many of them and some are hidden behind the pillars and the room's wall, so
 * most of its direct light comes from lights the bake keeps by chance (light_pick.h): SideRail's 71 lamps in little.
 * tunnel_lamps' ten lights of range 2 reach a texel one or two at a time and cannot show that noise. */
Scene lamp_hall() {
  Scene s;
  s.name = "a hall lit by 72 lamps";
  s.exact_reference_lights = true;
  const MaterialPtr wall_m = make_material("Wall", {0.62f, 0.6f, 0.58f}), floor_m = make_material("Floor", {0.45f, 0.4f, 0.36f});
  uint64_t id = 1;
  auto add = [&](Vec3 at, Vec3 euler, float w, float h, const MaterialPtr &m) { s.objects.push_back(wall(id++, at, euler, w, h, m, s.keep)); };
  add({0, 0, 12}, {0, 0, 0}, 6, 24, floor_m);                 // the hall: x -3..3, z 0..24
  add({0, 3.2f, 12}, {180, 0, 0}, 6, 24, wall_m);
  add({-3, 1.6f, 12}, {0, 0, -90}, 24, 3.2f, wall_m);         // its left wall
  add({3, 1.6f, 4.75f}, {0, 0, 90}, 9.5f, 3.2f, wall_m);      // its right wall, up to the room's opening (z 9.5..12.5)
  add({3, 1.6f, 18.25f}, {0, 0, 90}, 11.5f, 3.2f, wall_m);    // and after it
  add({0, 1.6f, 0}, {90, 0, 0}, 6, 3.2f, wall_m);             // the near end
  add({0, 1.6f, 24}, {-90, 0, 0}, 6, 3.2f, wall_m);           // the far end
  add({7.05f, 0, 11}, {0, 0, 0}, 7.9f, 6, floor_m);           // the side room: x 3.1..11, z 8..14
  add({7.05f, 3.2f, 11}, {180, 0, 0}, 7.9f, 6, wall_m);
  add({7.05f, 1.6f, 8}, {90, 0, 0}, 7.9f, 3.2f, wall_m);
  add({7.05f, 1.6f, 14}, {-90, 0, 0}, 7.9f, 3.2f, wall_m);
  add({11, 1.6f, 11}, {0, 0, 90}, 6, 3.2f, wall_m);
  add({3.1f, 1.6f, 8.75f}, {0, 0, -90}, 1.5f, 3.2f, wall_m);  // the room's side of the wall it shares with the hall
  add({3.1f, 1.6f, 13.25f}, {0, 0, -90}, 1.5f, 3.2f, wall_m);
  MeshPtr cube = primitives::cube();
  s.keep.push_back(cube);
  auto box = [&](Vec3 at, Vec3 size) { s.objects.push_back(bake_object(id++, cube, Mat4::trs(at, Quat(), size), {wall_m})); };
  for (int i = 0; i < 6; i++) box({(i % 2) ? 1.6f : -1.6f, 1.6f, 4.0f + 6.0f * (float)(i / 2)}, {0.5f, 3.2f, 0.5f});  // six pillars
  box({-1.2f, 0.5f, 20.5f}, {0.6f, 1.0f, 5.0f});              // the counter
  auto light = [&](RenderLight::Type type, Vec3 at, Vec3 color, float intensity, float range) -> BakeLight & {
    BakeLight l;
    l.light.type = type;
    l.light.position = at;
    l.light.color = color;
    l.light.intensity = intensity;
    l.light.range = range;
    l.light.baked_falloff = true;  // (as a Unity scene's Baked lights fall off)
    l.mode = 2, l.id = 900 + (uint64_t)s.lights.size();
    s.lights.push_back(l);
    return s.lights.back();
  };
  auto spot = [&](Vec3 at, Vec3 dir, float outer_deg, float inner_deg, Vec3 color, float intensity, float range) {
    BakeLight &l = light(RenderLight::Spot, at, color, intensity, range);
    l.light.direction = normalize(dir);
    l.light.cos_outer = std::cos(outer_deg * 3.14159265f / 180.0f), l.light.cos_inner = std::cos(inner_deg * 3.14159265f / 180.0f);
  };
  for (int i = 0; i < 24; i++)  // 24 foot lights along the hall's walls
    light(RenderLight::Point, {(i % 2) ? 2.85f : -2.85f, 0.25f, 1.0f + 2.0f * (float)(i / 2)}, {1.0f, 0.75f, 0.5f}, 0.5f, 5.0f);
  for (int i = 0; i < 16; i++)  // 16 spots under its ceiling, pointing down
    spot({(i % 2) ? 1.2f : -1.2f, 3.1f, 1.5f + 3.0f * (float)(i / 2)}, {0, -1, 0}, 50.0f, 30.0f, {0.85f, 0.92f, 1.0f}, 1.6f, 7.0f);
  for (int i = 0; i < 4; i++)   // the room: a lamp in each corner
    light(RenderLight::Point, {(i % 2) ? 10.0f : 4.0f, 2.7f, (i / 2) ? 13.0f : 9.0f}, {1.0f, 0.6f, 0.3f}, 1.0f, 7.0f);
  for (int i = 0; i < 8; i++)   // and eight table lamps
    light(RenderLight::Point, {4.5f + 1.6f * (float)(i % 4), 0.9f, (i / 4) ? 12.4f : 9.6f}, {1.0f, 0.8f, 0.55f}, 0.4f, 3.5f);
  for (int i = 0; i < 12; i++)  // 12 small lights over the counter
    light(RenderLight::Point, {-1.2f, 1.25f, 18.2f + 0.42f * (float)i}, {0.35f, 0.5f, 1.0f}, 0.3f, 3.0f);
  for (int i = 0; i < 8; i++)   // four strong spots at each end, pointing down the hall
    spot({-2.1f + 1.4f * (float)(i % 4), 2.9f, (i / 4) ? 23.6f : 0.4f}, {0, -0.45f, (i / 4) ? -1.0f : 1.0f}, 35.0f, 20.0f, {1.0f, 1.0f, 1.0f}, 2.5f, 12.0f);
  s.env.mode = Environment::Color;
  s.env.color = Vec3(0.0f);
  s.texels = 5.0f;  // (about 21,000 texels, as the corridor and the courtyard: its reference sends every light's rays at every texel, 16 times over - at 10 a metre that one bake took half an hour)
  return s;
}
/* A courtyard open to the sky (the gradient), a Baked sun, a box in the middle. */
Scene courtyard() {
  Scene s;
  s.name = "a courtyard under a sun and the sky";
  const MaterialPtr stone = make_material("Stone", {0.6f, 0.55f, 0.5f});
  s.objects.push_back(wall(1, {0, 0, 0}, {0, 0, 0}, 8, 8, stone, s.keep));
  s.objects.push_back(wall(2, {0, 1.5f, 4}, {-90, 0, 0}, 8, 3, stone, s.keep));
  s.objects.push_back(wall(3, {0, 1.5f, -4}, {90, 0, 0}, 8, 3, stone, s.keep));
  s.objects.push_back(wall(4, {4, 1.5f, 0}, {0, 0, 90}, 8, 3, stone, s.keep));
  s.objects.push_back(wall(5, {-4, 1.5f, 0}, {0, 0, -90}, 8, 3, stone, s.keep));
  MeshPtr cube = primitives::cube();
  s.keep.push_back(cube);
  s.objects.push_back(bake_object(6, cube, Mat4::trs({0.5f, 0.75f, 0.5f}, Quat::euler({0, 30, 0}), {1.5f, 1.5f, 1.5f}), {stone}));
  BakeLight sun;
  sun.light.direction = normalize(Vec3(-0.5f, -1.0f, 0.35f));
  sun.light.intensity = 1.2f;
  sun.mode = 2, sun.id = 900;
  s.lights.push_back(sun);
  s.env.mode = Environment::Gradient;
  s.texels = 10.0f;
  return s;
}
/* A 1.5 m box sunk 0.5 m into a floor, lit by a sun: the floor's texels under the box should be dark (they are inside
 * it); any light there is a leak (Unity marks such texels invalid and fills them from outside). */
Scene leak() {
  Scene s;
  s.name = "a box sunk into a floor (leaks)";
  const MaterialPtr white = make_material("White", {0.7f, 0.7f, 0.7f});
  s.objects.push_back(wall(1, {0, 0, 0}, {0, 0, 0}, 6, 6, white, s.keep));
  MeshPtr cube = primitives::cube();
  s.keep.push_back(cube);
  s.objects.push_back(bake_object(2, cube, Mat4::trs({0, 0.25f, 0}, Quat(), {1.5f, 1.5f, 1.5f}), {white}));
  BakeLight sun;
  sun.light.direction = normalize(Vec3(-0.3f, -1.0f, 0.2f));
  sun.mode = 2, sun.id = 900;
  s.lights.push_back(sun);
  s.env.mode = Environment::Gradient;
  s.texels = 20.0f;
  s.probe_object = 1;
  s.probe_half = 0.75f;
  return s;
}

struct Result {
  LightingData data;
  double ms = 0.0;
  uint64_t rays = 0;
  double kept = 0.0, dropped = 0.0;  // (round 484: the lights a texel kept by chance and dropped, on average - 0 with no picking)
};
/* seed 1 for the references: their samples independent of the bake they score (seed 0, a bake's own) - with the same
 * seed the bake's samples would be the first of the reference's, and the error read too low. `pick` (round 484): about
 * how many Baked point and spot lights a texel keeps by chance (8 the bake's own; 0: every light, `lighting pick off`).
 * `variance_scale` (round 486): BakeSettings::variance_scale, -1 the bake's own. */
Result bake(const Scene &s, int indirect, int direct, bool denoise, uint32_t seed = 0, bool light_tree = true, bool sobol = true, float pick = 8.0f,
            int variance_scale = -1) {
  BakeSettings bs;
  if (variance_scale >= 0) bs.variance_scale = variance_scale;
  bs.seed = seed;
  bs.sobol = sobol;  // (round 465: off draws plain random numbers, for the comparison)
  bs.light_tree = light_tree;  // (round 464: off picks emitters by power alone, for the comparison)
  bs.pick_lights = pick > 0.0f;
  if (pick > 0.0f) bs.pick_rays = pick;
  bs.texels_per_unit = s.texels;
  bs.indirect_samples = indirect;
  bs.direct_samples = direct;
  bs.bounces = 2;
  bs.denoise = denoise;
  bs.max_size = 1024;
  Lightmapper lm;
  Result r;
  ScopedTimer t;
  lm.begin(s.objects, s.lights, s.env, bs);
  while (!lm.step(1e9)) {
  }
  r.data = lm.take_result();
  r.ms = t.ms();
  r.rays = lm.rays();
  if (lm.pick_texels()) r.kept = (double)lm.chance_kept() / (double)lm.pick_texels(), r.dropped = (double)lm.chance_dropped() / (double)lm.pick_texels();
  return r;
}
/* Over the texels both bakes hold (the layout is the same for the same scene and resolution - checked: every entry's
 * page and UVs, so a layout change fails loudly rather than comparing other texels): the RMSE of the luminance, the
 * relative RMSE (over the reference's mean), and the mean difference (a filter's bias). */
struct Error {
  double rmse = 0, rel = 0, bias = 0;
  size_t texels = 0;
  bool same_layout = true;
};
Error compare(const LightingData &a, const LightingData &ref) {
  Error e;
  e.same_layout = a.pages.size() == ref.pages.size() && a.entries.size() == ref.entries.size();
  for (const auto &kv : a.entries) {
    const auto it = ref.entries.find(kv.first);
    if (it == ref.entries.end() || it->second.page != kv.second.page || it->second.tri_uv.size() != kv.second.tri_uv.size()) e.same_layout = false;
    else
      for (size_t i = 0; i < kv.second.tri_uv.size() && e.same_layout; i++)
        e.same_layout = kv.second.tri_uv[i].x == it->second.tri_uv[i].x && kv.second.tri_uv[i].y == it->second.tri_uv[i].y;
  }
  if (!e.same_layout) return e;
  double sum2 = 0, sum = 0, mean = 0;
  for (size_t p = 0; p < a.pages.size() && p < ref.pages.size(); p++) {
    const Lightmap &x = a.pages[p], &y = ref.pages[p];
    if (x.width != y.width || x.height != y.height) continue;
    for (size_t i = 0; i < x.texels.size(); i++) {
      const float ly = luminance(y.texels[i]);
      if (!(ly > 0.0f)) continue;  // (not a covered texel)
      const double d = (double)luminance(x.texels[i]) - ly;
      sum2 += d * d, sum += d, mean += ly, e.texels++;
    }
  }
  if (!e.texels) return e;
  e.rmse = std::sqrt(sum2 / (double)e.texels), e.bias = sum / (double)e.texels;
  mean /= (double)e.texels;
  e.rel = mean > 0 ? e.rmse / mean : 0;
  return e;
}
/* The leak scene, over the floor's own texels (the layout's world points): how many lie inside the box (texels no
 * one sees: Unity marks them invalid), and how the bake's ring just outside the box - 0.8 to 1.0 m from its centre,
 * seen - compares with the reference's: under 1 is darkness bled out of the hidden texels by the filter and dilation. */
struct Leak {
  size_t floor_texels = 0, inside = 0;
  double ring = -1;  // bake ring mean / reference ring mean
};
Leak leak(const Scene &s, const LightingData &d, const LightingData &ref) {
  Leak r;
  BakeSettings bs;
  bs.texels_per_unit = s.texels;
  bs.max_size = 1024;
  LightmapLayout lay;
  lightmap_layout(s.objects, bs, lay);
  double a = 0, b = 0;
  for (const LightmapTexel &t : lay.texels) {
    if (s.objects[t.object].id != s.probe_object || t.page < 0 || (size_t)t.page >= d.pages.size() || (size_t)t.page >= ref.pages.size()) continue;
    r.floor_texels++;
    const Vec3 p = t.position;
    const float m = std::max(std::fabs(p.x), std::fabs(p.z)), h = s.probe_half;
    if (m < h) r.inside++;
    if (m < h + 0.05f || m > h + 0.25f) continue;
    const size_t i = (size_t)t.y * (size_t)d.pages[(size_t)t.page].width + (size_t)t.x;
    a += luminance(d.pages[(size_t)t.page].texels[i]), b += luminance(ref.pages[(size_t)t.page].texels[i]);
  }
  if (b > 0) r.ring = a / b;
  return r;
}
}  // namespace lmq

static void test_lightmap_quality(Report &rep, const Options &o) {
  rep.title("Bake quality (round 421, ADR 0113)",
            "Synthetic scenes baked at round 421's defaults (256 indirect, 32 direct samples, 2 bounces, the filter on - kept so the rows compare; Unity's 512 is the default since round 423) against a reference "
            "of the same scene and layout (16 times the samples - 4 in a quick run -, the filter off, its own random samples); the "
            "error is the luminance RMSE over the covered texels, relative to the reference's mean, and the mean difference (a "
            "filter's bias; round 463: and the bake's own grain and blotch, from a second bake at seed 1 - no reference needed, no bias seen). Then the samples against time on the room, and the leak under a sunk box. Unity's own bake is compared "
            "on real scenes by tools/unity_compare.py --blendity-bake. Round 484: a hall lit by 72 Baked lights, whose reference keeps every light at every texel, "
            "and its bake with about 8, 16 and 32 of them kept a texel by chance (`lighting pick`).");
  rep.table({"scene", "texels", "bake ms", "relative RMSE", "bias", "grain", "blotch", "reference ms"});
  const int ref_indirect = o.quick ? 1024 : 4096, ref_direct = o.quick ? 128 : 512;
  lmq::Result room_ref, tunnel_ref, hall_ref;
  const lmq::Scene room = lmq::room(), tunnel = lmq::tunnel_lamps(), hall = lmq::lamp_hall();
  const std::vector<lmq::Scene> scenes = {room, lmq::corridor(), tunnel, lmq::courtyard(), hall};
  std::vector<lmq::Result> refs;  // (round 465: kept for the sampler rows below)
  for (const lmq::Scene &s : scenes) {
    const lmq::Result ref = lmq::bake(s, ref_indirect, ref_direct, false, 1, true, true, s.exact_reference_lights ? 0.0f : 8.0f);
    refs.push_back(ref);
    const lmq::Result def = lmq::bake(s, 256, 32, true);
    const lmq::Error e = lmq::compare(def.data, ref.data);
    if (!e.same_layout) rep.note("**" + s.name + ": the bake's layout differs from the reference's (the layout must be deterministic): no error measured.**");
    /* Round 463: the grain and blotch from a second bake of the same settings at seed 1 (no reference needed). */
    const lmq::Result again = lmq::bake(s, 256, 32, true, 1);
    const LightmapNoise nz = lightmap_noise(def.data, again.data);
    rep.row({s.name, std::to_string(e.texels), f1(def.ms), lmq::f3(e.rel), lmq::f4(e.bias), nz.ok ? lmq::f4(nz.all.grain) : "-", nz.ok ? lmq::f4(nz.all.blotch) : "-", f1(ref.ms)});
    if (s.name == room.name) room_ref = ref;
    if (s.name == tunnel.name) tunnel_ref = ref;
    if (s.name == hall.name) hall_ref = ref;
  }
  /* Round 484 (task 0460): the hall's 72 Baked lights kept by chance (`lighting pick off | 8 | 16 | 32`) - what the
   * picking costs in noise and saves in time, against a reference that keeps every light; then the same without the
   * filter, to tell the noise the picking makes from what the filter does with it. */
  rep.table({"lamp_hall: Baked lights a texel keeps by chance", "filter", "bake ms", "relative RMSE", "bias", "grain", "blotch", "kept a texel", "dropped a texel"});
  double hall_blotch_off = 0.0, hall_blotch_8 = 0.0;
  for (const bool filter : {true, false})
    for (const float pick : {0.0f, 8.0f, 16.0f, 32.0f}) {
      if (!filter && pick > 8.0f) continue;  // (unfiltered: every light and the bake's own number say enough)
      const lmq::Result r = lmq::bake(hall, 256, 32, filter, 0, true, true, pick), r1 = lmq::bake(hall, 256, 32, filter, 1, true, true, pick);
      const lmq::Error e = lmq::compare(r.data, hall_ref.data);
      const LightmapNoise nz = lightmap_noise(r.data, r1.data);
      if (filter && nz.ok && pick == 0.0f) hall_blotch_off = nz.all.blotch;
      if (filter && nz.ok && pick == 8.0f) hall_blotch_8 = nz.all.blotch;
      rep.row({pick > 0.0f ? strprintf("about %g%s", pick, pick == 8.0f ? " (the bake's own)" : "") : std::string("every light (pick off)"), filter ? "on" : "off", f1(r.ms),
               lmq::f3(e.rel), lmq::f4(e.bias), nz.ok ? lmq::f4(nz.all.grain) : "-", nz.ok ? lmq::f4(nz.all.blotch) : "-", lmq::f3(r.kept), lmq::f3(r.dropped)});
    }
  if (hall_blotch_off > 0.0)
    rep.note(strprintf("lamp_hall: keeping about 8 lights a texel by chance leaves %.1f times the blotch of keeping every light (%.4f against %.4f, the filter on).",
                       hall_blotch_8 / hall_blotch_off, hall_blotch_8, hall_blotch_off));
  /* Round 464 (ADR 0121): the tunnel's emitters picked by the light tree against by power alone, at the same samples -
   * the error at equal time is what task 0440 asks to fall by 40 %. */
  rep.table({"tunnel_lamps: emitters picked", "bake ms", "relative RMSE", "bias", "grain", "blotch"});
  for (bool tree : {false, true}) {
    const lmq::Result r = lmq::bake(tunnel, 256, 32, true, 0, tree), r1 = lmq::bake(tunnel, 256, 32, true, 1, tree);
    const lmq::Error e = lmq::compare(r.data, tunnel_ref.data);
    const LightmapNoise nz = lightmap_noise(r.data, r1.data);
    rep.row({tree ? "by the light tree" : "by power (the old way)", f1(r.ms), lmq::f3(e.rel), lmq::f4(e.bias), nz.ok ? lmq::f4(nz.all.grain) : "-", nz.ok ? lmq::f4(nz.all.blotch) : "-"});
  }
  /* Round 465 (task 0441): the samples from an Owen-scrambled Sobol sequence against plain random numbers, at the same samples
   * on every scene - the error should fall, the bake time and the bias stay. */
  rep.table({"sampler (256 samples, filter on)", "scene", "bake ms", "relative RMSE", "bias", "grain", "blotch"});
  for (size_t i = 0; i < scenes.size(); i++)
    for (bool sobol : {false, true}) {
      const lmq::Scene &s = scenes[i];
      const lmq::Result r = lmq::bake(s, 256, 32, true, 0, true, sobol), r1 = lmq::bake(s, 256, 32, true, 1, true, sobol);
      const lmq::Error e = lmq::compare(r.data, refs[i].data);
      const LightmapNoise nz = lightmap_noise(r.data, r1.data);
      rep.row({sobol ? "sobol" : "random", s.name, f1(r.ms), lmq::f3(e.rel), lmq::f4(e.bias), nz.ok ? lmq::f4(nz.all.grain) : "-", nz.ok ? lmq::f4(nz.all.blotch) : "-"});
    }
  /* Round 486 (task 0462): where the gather's measured noise takes round 465's scale for Sobol samples - everywhere
   * (rounds 465 to 485), or only as far as a texel's samples carry its light (the bake's own since) - on every scene at
   * 256 samples (the scale is a quarter there) and on the room and the tunnel at 1024 (an eighth). The round's other
   * candidates (2: nowhere, 4: a step at 16 such samples) are in the task's tables. */
  rep.table({"the gather's measured noise scaled for Sobol samples", "scene", "samples", "bake ms", "relative RMSE", "bias", "grain", "blotch"});
  for (size_t i = 0; i < scenes.size(); i++)
    for (const int samples : {256, 1024}) {
      const lmq::Scene &s = scenes[i];
      if (samples == 1024 && s.name != room.name && s.name != tunnel.name) continue;
      for (const int mode : {0, 3}) {
        const lmq::Result r = lmq::bake(s, samples, 32, true, 0, true, true, 8.0f, mode), r1 = lmq::bake(s, samples, 32, true, 1, true, true, 8.0f, mode);
        const lmq::Error e = lmq::compare(r.data, refs[i].data);
        const LightmapNoise nz = lightmap_noise(r.data, r1.data);
        rep.row({mode == 0 ? "everywhere (rounds 465 to 485)" : "by the samples that carry the light", s.name,
                 std::to_string(samples), f1(r.ms), strprintf("%.4f", e.rel), lmq::f4(e.bias), nz.ok ? lmq::f4(nz.all.grain) : "-", nz.ok ? lmq::f4(nz.all.blotch) : "-"});
      }
    }
  rep.table({"room: indirect samples", "filter", "bake ms", "relative RMSE", "bias"});
  for (int n : {64, 256, 1024})
    for (bool f : {false, true}) {
      const lmq::Result r = lmq::bake(room, n, 32, f);
      const lmq::Error e = lmq::compare(r.data, room_ref.data);
      rep.row({std::to_string(n), f ? "on" : "off", f1(r.ms), lmq::f3(e.rel), lmq::f4(e.bias)});
    }
  rep.note(strprintf("The reference holds %d indirect samples: against the 1024-sample rows its own noise adds about %.0f %% to the error "
                     "read (the two noises add), so those rows are an upper bound.", ref_indirect, (std::sqrt(1.0 + 1024.0 / ref_indirect) - 1.0) * 100.0));
  {
    const lmq::Scene s = lmq::leak();
    const lmq::Result ref = lmq::bake(s, ref_indirect, ref_direct, false, 1);
    const lmq::Result r = lmq::bake(s, 256, 32, true);
    const lmq::Leak l = lmq::leak(s, r.data, ref.data);
    rep.table({"a box sunk into a floor", "floor texels", "inside the box", "the ring outside: bake / reference"});
    rep.row({s.name, std::to_string(l.floor_texels), std::to_string(l.inside), lmq::f3(l.ring)});
    rep.note(strprintf("%zu of the floor's %zu texels lie inside the sunk box (nobody sees them; Unity marks them invalid and fills them from "
                       "outside); the visible ring just outside holds %.0f %% of the reference's light (under 100 %%: the hidden texels' "
                       "darkness bled out by the filter - round 425).", l.inside, l.floor_texels, l.ring * 100.0));
  }
}

/* ----------------------------------------------------------- round 411: the Unity-world stand-in's frames */

static void test_world_like(Report &rep, const Options &o) {
  rep.title("Unity world (stand-in)", "Round 411: `benchscene worldlike` (600 parts, 180 Contribute GI, 70 lights, 4 reflection probes, 300 textures, see-through "
                                      "toon, glass, a mirror, cloth, fog, the camera's filters) - a frame of the Scene view and of the Game view with the "
                                      "views on the CPU and on the card, 1280 x 720, headless; the hashing, gathering and GPU-path parts; the card's refusals. "
                                      "tools/bench_world.py runs the same rows on a real VRChat world (SideRail) and avatar (Shinano).");
  rep.table({"row", "frame ms (mean)", "longest ms", "hashing ms", "gathering ms", "gpu path ms", "views"});
  Editor ed;
  ed.init_headless(1280, 720);
  ScopedTimer build;
  ed.command(o.quick ? "benchscene worldlikequick" : "benchscene worldlike");
  ed.step_frame_headless();
  rep.note(strprintf("Built in %.0f ms.", build.ms()));
  auto measure = [&](const char *row, const char *device) {
    ed.command(std::string("viewport device ") + device);
    ed.command("shading shaded");
    for (int i = 0; i < 5; i++) ed.step_frame_headless();
    const int n = o.quick ? 20 : 60;
    const FrameProfile p0 = ed.frame_profile_totals();
    double sum = 0, longest = 0;
    for (int i = 0; i < n; i++) {
      ed.scene_cache_reset_for_test();
      ScopedTimer f;
      ed.step_frame_headless();
      sum += f.ms(), longest = std::max(longest, f.ms());
    }
    const FrameProfile p1 = ed.frame_profile_totals();
    rep.row({row, f1(sum / n), f1(longest), f2((p1.ms_hash - p0.ms_hash) / n), f2((p1.ms_collect - p0.ms_collect) / n), f2((p1.ms_gpu - p0.ms_gpu) / n), ed.gpu_view_status()});
  };
  measure("Scene view, views on the CPU", "cpu");
  measure("Scene view, views on the card (or the CPU when refused)", "gpu");
  ed.command("window Game");
  ed.step_frame_headless();
  measure("Scene + Game view (the camera's Bloom, Vignette, Grading), views on the CPU", "cpu");
  measure("Scene + Game view, views on the card", "gpu");
  rep.note("perf status: " + ed.perf_status_text());
}

#include "stress_posing.inc"

static void test_blender_parity(Report &rep, const Options &o) {
  rep.title("Blender parity (task 0201)",
            "Every row has a twin in tools/bench_blender.py, under the same name; tools/bench_table.py puts the two side by side "
            "(PERFORMANCE.md's Pass 15). Editor rows: the command and the frame that shows it and the frame after, each less an "
            "idle frame (the views on the GPU when there is one); \"operator alone\" is the command without its frames.");
  rep.table({"row", "Blendity", "unit", "operator alone", "method"});
  ParityRows out{rep};
  parity_memory(out, o);
  parity_files(out, o);
  parity_objects(out, o);
  parity_edit_mode(out, o, false);
  if (!o.quick) parity_edit_mode(out, o, true);
  parity_modifiers(out, o);
  parity_uv_anim_physics(out, o);
  parity_render(out, o);
}

/* ---- Round 537 (task 0517): LoopTools on long loops ---- */
#include "../src/scene/mesh_tools_loop.h"

namespace lt537 {
/* What is wrong with a mesh after an operator: non-finite positions, arrays that disagree, or a topology that changed. */
static size_t problems(const Mesh &m, const Mesh &base) {
  size_t bad = 0;
  for (const Vec3 &p : m.positions)
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) bad++;
  if (m.positions.size() != base.positions.size() || m.face_offsets != base.face_offsets || m.corner_verts != base.corner_verts ||
      m.loose_edges != base.loose_edges)
    bad++;
  for (uint32_t c : m.corner_verts)
    if (c >= m.vert_count()) bad++;
  if (m.face_offsets.empty() || m.face_offsets.back() != m.corner_verts.size()) bad++;
  return bad;
}

static size_t moved(const Mesh &a, const Mesh &b) {
  size_t n = 0;
  for (size_t i = 0; i < a.positions.size() && i < b.positions.size(); i++)
    if (std::memcmp(&a.positions[i], &b.positions[i], sizeof(Vec3)) != 0) n++;
  return n;
}

/* A loop of n wire vertices: a wobbly circle with uneven spacing (closed) or a wavy line (open). */
static Mesh loop(int n, bool closed) {
  Mesh m;
  for (int i = 0; i < n; i++) {
    const float t = (float)i / (float)n;
    const float a = 6.2831853f * (t + 0.15f * t * t);  // (uneven steps)
    const float r = 100.0f * (1.0f + 0.05f * std::sin(37.0f * a));
    if (closed) m.add_vert({r * std::cos(a), 3.0f * std::sin(5.0f * a), r * std::sin(a)});
    else m.add_vert({1000.0f * t * (1.0f + 0.3f * t), 5.0f * std::sin(60.0f * t), 2.0f * std::cos(23.0f * t)});
  }
  for (int i = 0; i + 1 < n; i++) m.add_loose_edge((uint32_t)i, (uint32_t)i + 1);
  if (closed) m.add_loose_edge((uint32_t)n - 1, 0);
  return m;
}

static Mesh grid(int n) {
  Mesh m;
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) m.add_vert({(float)i, 2.0f * std::sin(0.3f * (float)i) * std::cos(0.2f * (float)j) + 0.05f * (float)i, (float)j});
  for (int j = 0; j + 1 < n; j++)
    for (int i = 0; i + 1 < n; i++) {
      const uint32_t a = (uint32_t)(j * n + i);
      m.add_face({a, a + (uint32_t)n, a + (uint32_t)n + 1, a + 1});
    }
  return m;
}
}  // namespace lt537

static void test_looptools_stress(Report &rep, const Options &o) {
  rep.title("LoopTools on long loops",
            "Relax, Space, To Circle, Flatten and Curve (meshops, round 537) on a closed ring and an open chain of 10,000 wire vertices, "
            "and Flatten on a 100 x 100 grid patch. A time per operator (a row, never asserted) and the problems found: a NaN or "
            "infinite position, arrays that disagree, a changed topology.");
  rep.table({"operator", "mesh", "vertices", "moved", "ms", "problems"});
  const int n = o.quick ? 2000 : 10000;
  struct Op {
    const char *name;
    std::function<int(Mesh &, const std::vector<uint8_t> &)> run;
  };
  const Op ops[] = {
      {"relax_loops", [](Mesh &m, const std::vector<uint8_t> &s) { return meshops::relax_loops(m, s, 3, 0, true); }},
      {"space_loops", [](Mesh &m, const std::vector<uint8_t> &s) { return meshops::space_loops(m, s, 1.0f, 0, nullptr); }},
      {"circularize", [](Mesh &m, const std::vector<uint8_t> &s) { return meshops::circularize(m, s, 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr); }},
      {"flatten_loops", [](Mesh &m, const std::vector<uint8_t> &s) { return meshops::flatten_loops(m, s, 1.0f, 0, Vec3(0, 0, 1), nullptr); }},
      {"curve_loops", [](Mesh &m, const std::vector<uint8_t> &s) { return meshops::curve_loops(m, s, 1.0f, 0, 0, false, true, nullptr); }},
  };
  size_t total_problems = 0;
  auto run_one = [&](const Op &op, const char *what, const Mesh &base) {
    Mesh m = base;
    const std::vector<uint8_t> sel(m.vert_count(), 1);
    int ret = 0;
    const double ms = time_ms([&] { ret = op.run(m, sel); });
    size_t bad = lt537::problems(m, base);
    /* -1 is a refusal (Curve with every vertex selected has no unselected ones to move) and 0 a run that moved nothing:
     * neither touches the mesh; a positive count must be the number of vertices that really moved. */
    if (ret < 0 && lt537::moved(m, base) != 0) bad++;
    if ((ret > 0) != (lt537::moved(m, base) > 0)) bad++;
    total_problems += bad;
    rep.row({op.name, what, num((double)m.vert_count()), num((double)std::max(ret, 0)), f2(ms), std::to_string(bad)});
  };
  const Mesh ring = lt537::loop(n, true), chain = lt537::loop(n, false);
  for (const Op &op : ops) run_one(op, "closed ring", ring);
  for (const Op &op : ops) run_one(op, "open chain", chain);
  run_one(ops[3], "100 x 100 grid", lt537::grid(100));
  rep.note(strprintf("LoopTools problems in all rows: %zu (must stay 0).", total_problems));
}

#include "stress_decals.inc"
#include "stress_blockout.inc"  // (round 476: test_blockout)
#include "stress_blockout_modifiers.inc"  // (round 502: test_blockout_modifiers)
#include "stress_blockout_join.inc"  // (round 501: test_blockout_join)
#include "stress_survey.inc"    // (round 504: the performance survey's seven sections)
#include "stress_blockout_piece_modifiers.inc"  // (round 514: test_blockout_piece_modifiers)
#include "stress_splat_raster.inc"  // (round 532: test_splat_raster)
#include "stress_splats.inc"  // (round 531: test_splats - the splat / point cloud readers on damaged files)
#include "stress_blockout_opening_modifiers.inc"  // (round 546: test_blockout_opening_modifiers)

#if __has_include("vg124/stress_vg124.cpp")
int run_vg124_stress();
#endif
#if __has_include("ac123/stress_ac123.cpp")
int run_ac123_stress();
#endif

int main(int argc, char **argv) {
  install_crash_handler();
  /* Round 558: OptiX's kernel cache of the stress run's own (never the user's), kept between runs - as the tests'. */
  if (!std::getenv("OPTIX_CACHE_PATH")) {
    const std::string optix_cache = fs::join(fs::temp_dir(), "blendity_stress_optix_cache");
    fs::make_dirs(optix_cache);
#if defined(_WIN32)
    _putenv_s("OPTIX_CACHE_PATH", optix_cache.c_str());
#else
    setenv("OPTIX_CACHE_PATH", optix_cache.c_str(), 1);
#endif
  }
  Options o;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--quick") o.quick = true;
    else if (a == "--only" && i + 1 < argc) o.only = argv[++i];
    else if (a == "--out" && i + 1 < argc) o.out = argv[++i];
    else if (a == "--budget" && i + 1 < argc) o.budget = std::atof(argv[++i]);
    else if (a == "--threads" && i + 1 < argc) JobSystem::global().set_thread_limit(std::atoi(argv[++i]));
    else if (a == "--min-spec") JobSystem::global().set_thread_limit(8);  // task 0050: a 4-core / 8-thread machine
    else if (a == "--laptop") {
      /* Task 0075: an i7-1165G7 laptop (the HP Envy 13.3" 2-in-1). Its 4 cores' 8 threads do about the work of 5 full
       * cores, and its sustained clock under load is about 1 / 1.4 of a desktop's: multiply the times by 1.4. */
      JobSystem::global().set_thread_limit(5);
      std::printf("--laptop: 5 threads; multiply the times by about 1.4 for the laptop's sustained clock\n");
    }
    else if (a == "--quality" && i + 1 < argc) o.quality = argv[++i];
    else if (a == "--help") {
      std::printf("blendity_stress [--quick] [--only NAME] [--out DIR] [--budget MS] [--threads N | --min-spec | --laptop]\n");
      return 0;
    }
  }
  register_builtin_components();
  Log::echo_stdout = true;
  {
    /* The editor fuzzer clicks and types at random, and the Project window can move,
     * rename and delete files: it works in a scratch project, never the real Assets. */
    std::error_code ec;
    const std::string tmp = (std::filesystem::temp_directory_path(ec) / "blendity_stress").string();
    const std::string proj = fs::join(tmp, "project"), trash = fs::join(tmp, "trash");
    fs::make_dirs(fs::join(proj, "Assets/Scenes"));
    fs::make_dirs(fs::join(proj, "research/papers"));
#ifdef _WIN32
    _putenv_s("BLENDITY_PROJECT", proj.c_str());
    _putenv_s("BLENDITY_TRASH", trash.c_str());
#else
    setenv("BLENDITY_PROJECT", proj.c_str(), 1);
    setenv("BLENDITY_TRASH", trash.c_str(), 1);
#endif
    /* The editor sections measure the CPU's views, as every pass before (task 0096's GPU views are measured by
     * name, with Viewport Device GPU asked for). */
    if (!std::getenv("BLENDITY_GPU_BACKEND")) {  // (task 0170: GPU Compute's numbers stay GPU Compute's; gpu_optix asks for OptiX)
#ifdef _WIN32
      _putenv_s("BLENDITY_GPU_BACKEND", "vulkan");
#else
      setenv("BLENDITY_GPU_BACKEND", "vulkan", 1);
#endif
    }
    if (!std::getenv("BLENDITY_VIEWPORT_DEVICE")) {
#ifdef _WIN32
      _putenv_s("BLENDITY_VIEWPORT_DEVICE", "cpu");
#else
      setenv("BLENDITY_VIEWPORT_DEVICE", "cpu", 1);
#endif
    }
    if (!std::getenv("BLENDITY_CACHE_DIR")) {  // (round 557: the cards' caches never the user's - as the tests')
      const std::string cache =
          fs::join(fs::temp_dir(), strprintf("blendity_test_cache_%016llx", (unsigned long long)std::hash<std::string>{}(fs::executable_dir())));  // (557b: per build)
#ifdef _WIN32
      _putenv_s("BLENDITY_CACHE_DIR", cache.c_str());
#else
      setenv("BLENDITY_CACHE_DIR", cache.c_str(), 1);
#endif
    }
    set_asset_root(proj);  // (assets made before an editor exists: here too, never the real Assets - task 0081)
  }
  std::printf("Blendity stress test - %d hardware threads, budget %.1f ms%s\n", JobSystem::global().thread_count(),
              o.budget, o.quick ? " (quick)" : "");
  Report rep;
  std::time_t now = std::time(nullptr);
  char stamp[64];
  std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M", std::localtime(&now));
  rep.md = strprintf("# Blendity stress test report\n\nDate: %s  \nThreads: %d  \nMode: %s  \nFrame budget: %.1f ms\n",
                     stamp, JobSystem::global().thread_count(), o.quick ? "quick" : "full", o.budget);
  struct T { const char *name; std::function<void(Report &, const Options &)> fn; };
  int decal_problems = 0;
  int ac123_problems = 0;
  auto test_ac123 = [&](Report &report, const Options &) {
#if __has_include("ac123/stress_ac123.cpp")
    report.title("ac123", "Auto Collider sessions");
    ac123_problems = run_ac123_stress();
    report.table({"Problems"});
    report.row({std::to_string(ac123_problems)});
#else
    report.title("ac123", "Auto Collider stress provider unavailable");
    ac123_problems = 1;
#endif
  };
  int vg124_problems = 0;
  auto test_vg124 = [&](Report &report, const Options &) {
#if __has_include("vg124/stress_vg124.cpp")
    report.title("vg124", "Volume Group sessions");
    vg124_problems = run_vg124_stress();
    report.table({"Problems"});
    report.row({std::to_string(vg124_problems)});
#else
    report.title("vg124", "Volume Group stress provider unavailable");
    vg124_problems = 1;
#endif
  };
  T tests[] = {{"raster", test_raster_scaling}, {"raster_tiles", test_tile_size}, {"raster_resolution", test_resolution},
               {"hierarchy", test_hierarchy},    {"picking", test_picking},       {"subdivision", test_subdivision},
               {"edges", test_edge_building},    {"merge", test_merge},           {"serialization", test_serialization},
               {"undo", test_undo},              {"jobs", test_jobs},             {"editor_ui", test_editor},  {"editor_render", test_editor_render}, {"ui_2d", test_ui_2d}, {"bake", test_bake}, {"procedural_textures", test_textures}, {"vgi", test_vgi}, {"probes", test_probes},
               {"editor_fuzz", test_fuzz},       {"memory", test_memory},         {"shading", test_shading_cost},
               {"pathtracer", test_pathtracer},  {"uv", test_uv_unwrap},         {"textures", test_texture_sampling}, {"texbake", test_texture_bake},
               {"modeling", test_modeling_tools}, {"codecs", test_codecs},      {"physics", test_physics},
               {"gpu", test_gpu_devices}, {"gpu_viewport", test_gpu_viewport}, {"gpu_gi", test_gpu_gi},        {"pushpull", test_pushpull_stress}, {"modifiers_ngon", test_modifier_tools_stress}, {"vgroups", test_vgroups_stress}, {"skin_weights", test_skin_weights_stress}, {"animation", test_animation_stress},
               {"curved", test_curved_surfaces},  {"filters", test_camera_filters}, {"present", test_present},
               {"gpu_raster", test_gpu_raster},  {"gpu_optix", test_gpu_optix}, {"splats_gpu", test_splats_gpu}, {"livelink", test_livelink}, {"editing", test_editing}, {"windows", test_windows}, {"blender_parity", test_blender_parity},
               {"responsiveness", test_responsiveness}, {"operations", test_operations}, {"world_like", test_world_like}, {"posing", test_posing},
               {"lightmap_quality", test_lightmap_quality}, {"blockout", test_blockout}, {"blockout_modifiers", test_blockout_modifiers},
               {"blockout_join", test_blockout_join}, {"blockout_piece_modifiers", test_blockout_piece_modifiers}, {"splats", test_splats}, {"blockout_opening_modifiers", test_blockout_opening_modifiers},
               {"image_edit", test_image_edit}, {"sculpt_paint", test_sculpt_paint}, {"sequencer", test_sequencer}, {"importers", test_importers},
               {"unity_export", test_unity_export}, {"asset_windows", test_asset_windows}, {"cold_first_use", test_cold_first_use}, {"scene_views", test_scene_views},
               {"looptools", test_looptools_stress},
               {"decals", [&](Report &r, const Options &options) { decal_problems = test_decals(r, options); }},
               {"ac123", test_ac123},
               {"vg124", test_vg124},
               {"splat_raster", test_splat_raster}};
  // The full sweep needs one fresh project per section. Keep normal --only substring matching.
  const char *selector = std::getenv("BLENDITY_STRESS_EXACT");
  const bool exact = selector && std::string(selector) == "1";
  if (exact) {
    bool found = false;
    for (const auto &t : tests)
      if (o.only == t.name) found = true;
    if (!found) {
      std::fprintf(stderr, "BLENDITY_STRESS_EXACT=1 needs --only with a registered section name\n");
      return 2;
    }
  }
  ScopedTimer total;
  for (auto &t : tests) {
    if (exact && o.only != t.name) continue;
    if (!exact && !o.only.empty() && std::string(t.name).find(o.only) == std::string::npos) continue;
    if (std::string(t.name) == "decals" && o.only != "decals") continue;
    if (std::string(t.name) == "vg124" && o.only != "vg124") continue;
    if (std::string(t.name) == "ac123" && o.only != "ac123") continue;
    if (std::string(t.name) == "present" && o.only != "present") continue;  // (it opens a window: only when asked for)
    if (std::string(t.name) == "gpu_raster" && o.only != "gpu_raster") continue;  // (a spike with windows: only when asked for)
    if (std::string(t.name) == "gpu_optix" && o.only != "gpu_optix") continue;  // (a spike: only when asked for)
    if (std::string(t.name) == "splats_gpu" && o.only != "splats_gpu") continue;  // (round 534: the card, timed - only when asked for)
    if (std::string(t.name) == "windows" && o.only != "windows") continue;  // (it opens a window: only when asked for)
    if (std::string(t.name) == "asset_windows" && o.only == "windows") continue;  // (round 504: `--only windows` is the OS-window section alone)
    if ((std::string(t.name) == "operations" || std::string(t.name) == "responsiveness" || std::string(t.name) == "world_like" ||
         std::string(t.name) == "posing" || std::string(t.name) == "lightmap_quality" || std::string(t.name) == "splat_raster" || survey_named_only(t.name)) && o.only.empty()) continue;  // (round 411: minutes each - named, or tools/perf_suite.py; round 532: splat_raster)
    /* Progress on stderr (unbuffered): a run killed by a CI timeout still shows where it was. */
    std::fprintf(stderr, "[stress] %s started at %.1f s\n", t.name, total.ms() / 1000.0);
    std::fflush(stdout);
    t.fn(rep, o);
    std::fprintf(stderr, "[stress] %s done at %.1f s\n", t.name, total.ms() / 1000.0);
  }
  rep.md += strprintf("\n---\nTotal run time: %.1f s\n", total.ms() / 1000.0);
  fs::make_dirs(o.out);
  char fname[64];
  std::strftime(fname, sizeof(fname), "%Y%m%d_%H%M%S", std::localtime(&now));
  std::string md = fs::join(o.out, std::string("report_") + fname + ".md");
  std::string csv = fs::join(o.out, std::string("report_") + fname + ".csv");
  fs::write_file(md, rep.md);
  fs::write_file(csv, "section,values...\n" + rep.csv);
  fs::write_file(fs::join(o.out, "latest.md"), rep.md);
  std::printf("\nReport written to %s (and latest.md)\nTotal %.1f s\n", md.c_str(), total.ms() / 1000.0);
  return decal_problems == 0 && ac123_problems == 0 && vg124_problems == 0 ? 0 : 1;
}

/* -------------------------------------------------- crash reports */

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <crtdbg.h>
#  include <dbghelp.h>
#  pragma comment(lib, "dbghelp.lib")
/* Crash reports for the fuzzer: print a symbolised stack (DbgHelp ships with
 * Windows) instead of dying silently. Most useful with `build.bat debug stress`. */
static LONG WINAPI crash_handler(EXCEPTION_POINTERS *ep) {
  HANDLE proc = GetCurrentProcess(), thread = GetCurrentThread();
  SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
  SymInitialize(proc, nullptr, TRUE);
  std::fprintf(stderr, "\n*** crash: exception 0x%08lx at %p\n", ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
  CONTEXT ctx = *ep->ContextRecord;
  STACKFRAME64 sf = {};
  sf.AddrPC.Offset = ctx.Rip;
  sf.AddrFrame.Offset = ctx.Rbp;
  sf.AddrStack.Offset = ctx.Rsp;
  sf.AddrPC.Mode = sf.AddrFrame.Mode = sf.AddrStack.Mode = AddrModeFlat;
  for (int i = 0; i < 40 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, thread, &sf, &ctx, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr); i++) {
    char buf[sizeof(SYMBOL_INFO) + 256] = {};
    auto *sym = reinterpret_cast<SYMBOL_INFO *>(buf);
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    DWORD64 disp = 0;
    IMAGEHLP_LINE64 line = {};
    line.SizeOfStruct = sizeof(line);
    DWORD ldisp = 0;
    bool has_sym = SymFromAddr(proc, sf.AddrPC.Offset, &disp, sym);
    bool has_line = SymGetLineFromAddr64(proc, sf.AddrPC.Offset, &ldisp, &line);
    std::fprintf(stderr, "  #%02d %s", i, has_sym ? sym->Name : "?");
    if (has_line) std::fprintf(stderr, "  %s:%lu", line.FileName, line.LineNumber);
    std::fprintf(stderr, "\n");
  }
  std::fflush(stderr);
  return EXCEPTION_EXECUTE_HANDLER;
}
#  ifdef _DEBUG
/* Round 433: a debug build's failed assertion (an empty vector's back(), an index out of range) breaks into the handler
 * above, so the soak's report has the stack where it failed instead of a bare message. */
static int assert_to_crash(int type, char *message, int *ret) {
  if (type != _CRT_ASSERT && type != _CRT_ERROR) return FALSE;
  std::fprintf(stderr, "\n*** assertion: %s", message ? message : "?");
  *ret = 0;
  __debugbreak();
  return TRUE;
}
#  endif
#endif

/* Round 461 (task 0437): shapes projected onto the curved meshes (meshops::imprint_projected), along the view and to
 * the closest point, from several directions and at two sizes. Refusals are their own row (they must fall, never rise);
 * a cut must leave a valid mesh, closed if it was, with every new vertex on the old surface. */
static float curved_surface_distance(const Mesh &base, Vec3 p) {
  const RenderMesh &rm = base.render_mesh(true);
  float best = 1e30f;
  for (size_t t = 0; t < rm.tri_count(); t++) {
    const Vec3 a = rm.positions[rm.indices[t * 3]], b = rm.positions[rm.indices[t * 3 + 1]], c = rm.positions[rm.indices[t * 3 + 2]];
    /* The closest point of the triangle: inside it, else on one of its sides. */
    const Vec3 n = cross(b - a, c - a);
    if (length(n) < 1e-20f) continue;
    const Vec3 nn = normalize(n), q = p - nn * dot(p - a, nn);
    const bool inside = dot(cross(b - a, q - a), n) >= 0 && dot(cross(c - b, q - b), n) >= 0 && dot(cross(a - c, q - c), n) >= 0;
    float d = inside ? std::fabs(dot(p - a, nn)) : 1e30f;
    for (const auto &e : {std::make_pair(a, b), std::make_pair(b, c), std::make_pair(c, a)}) d = std::min(d, length(closest_on_segment(p, e.first, e.second) - p));
    best = std::min(best, d);
  }
  return best;
}

/* One projected circle on a curved mesh and what came of it. */
struct ProjectedDraw {
  bool skipped = false, ok = false;
  std::string err, bad;
  float off = 0.0f;    // the furthest new vertex from the old surface, over the mesh's size
  bool overlaps = false;  // faces newly on top of each other (after Draw's cleanup)
  size_t doubles_raw = 0, doubles = 0;  // new doubled vertices + doubled edges: as the cut left them, and after Draw's cleanup
  double ms = 0, ms_cleanup = 0, ms_guard = 0;  // the cut; Draw's cleanup after it; Draw's overlap guard after that (round 462)
  double gain = 0;  // the guard's measure: the area newly lying on another face
};

/* Doubled vertices and doubled edges of a mesh (the overlap checks' pairs). */
static size_t curved_doubles(const Mesh &m) { return meshops::overlapping_vertices(m).size() + meshops::overlapping_edges(m).size(); }

/* kind: 0 along the view (orthographic), 1 to the closest point, 2 along the view in perspective. The circle faces the
 * view in front of the mesh; Closest gets it just off the surface where the view meets it. */
static ProjectedDraw curved_projected_draw(const Mesh &base, Vec3 d, float frac, int kind, size_t ov0, bool count_overlaps) {
  using namespace ppstress;
  ProjectedDraw r;
  AABB bb;
  for (Vec3 p : base.positions) bb.add(p);
  const float s = std::max(1e-6f, length(bb.max - bb.min));
  const Vec3 mid = (bb.min + bb.max) * 0.5f;
  const Vec3 ax = normalize(cross(std::fabs(d.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), d)), ay = cross(d, ax);
  Vec3 c = mid - d * s;
  if (kind == 1) {
    const RenderMesh &rm = base.render_mesh(true);
    const Ray ray{mid - d * 2.0f * s, d};
    float best = 1e30f;
    for (size_t t = 0; t < rm.tri_count(); t++) {
      const float h = ray_triangle(ray, rm.positions[rm.indices[t * 3]], rm.positions[rm.indices[t * 3 + 1]], rm.positions[rm.indices[t * 3 + 2]]);
      if (h > 0 && h < best) best = h;
    }
    r.skipped = best > 1e29f;
    if (r.skipped) return r;
    c = ray.origin + d * (best - 0.01f * s);
  }
  std::vector<Vec3> circle;
  for (int i = 0; i < 20; i++) {
    const float a = 2.0f * kPi * (float)i / 20.0f;
    circle.push_back(c + (ax * std::cos(a) + ay * std::sin(a)) * (frac * s));
  }
  meshops::ProjectView view;
  view.dir = d;
  view.perspective = kind == 2;
  view.eye = mid - d * 3.0f * s;
  Mesh m = base;
  ScopedTimer t;
  std::vector<size_t> inner;
  r.ok = meshops::imprint_projected(m, circle, true, kind == 1 ? meshops::ProjectMode::Closest : meshops::ProjectMode::View, view, &inner, &r.err);
  r.ms = t.ms();
  if (!r.ok) return r;
  /* Draw's cleanup after the cut (round 462): what is left doubled, and whether its guard would refuse the result. */
  const size_t doubles0 = count_overlaps ? curved_doubles(base) : 0;
  if (count_overlaps) r.doubles_raw = curved_doubles(m) > doubles0 ? curved_doubles(m) - doubles0 : 0;
  {
    std::vector<uint8_t> sel(m.face_count(), 0);
    for (size_t f : inner) sel[f] = 1;
    ScopedTimer tc;
    meshops::cleanup_after_draw(m, base, sel, std::min(meshops::relative_eps(m, 5e-4f), 0.1f * 2.0f * kPi * frac * s / 20.0f));
    r.ms_cleanup = tc.ms();
    ScopedTimer tg;
    r.gain = meshops::draw_overlap_gain(base, m, meshops::relative_eps(m));
    r.ms_guard = tg.ms();
  }
  if (count_overlaps) r.doubles = curved_doubles(m) > doubles0 ? curved_doubles(m) - doubles0 : 0;
  r.bad = invalid(m);
  if (r.bad.empty() && closed_manifold(base) && !closed_manifold(m)) r.bad = "a closed mesh came out open";
  if (r.bad.empty() && degenerate_faces(m, s) > degenerate_faces(base, s)) r.bad = "new zero-area faces";
  for (size_t v = base.vert_count(); v < m.vert_count(); v++) r.off = std::max(r.off, curved_surface_distance(base, m.positions[v]) / s);
  r.overlaps = count_overlaps && meshops::overlapping_faces(m, 1e-3f * s) > ov0;
  return r;
}

template <class Curved>
static void curved_projected_draws(Report &rep, const Options &o, const std::vector<Curved> &meshes) {
  rep.table({"mesh (projected draw)", "draws", "cut", "curved draws refused", "problems", "new overlaps", "doubles after drawing", "furthest off the surface / size", "max ms (cut)", "max ms (cleanup)", "max ms (guard)"});
  static const char *const kKinds[] = {"view", "closest", "view, perspective"};
  size_t total = 0, total_refused = 0, total_problems = 0, total_overlaps = 0, total_doubles = 0, total_doubles_raw = 0;
  float total_off = 0.0f;
  std::map<std::string, int> reasons;
  std::vector<std::string> examples;
  const float r2 = std::sqrt(0.5f);
  std::vector<Vec3> dirs = {{0, 0, -1}, {-r2, 0, -r2}, {0, -r2, -r2}};
  if (!o.quick) dirs.push_back({r2, -0.5f, -0.5f});
  for (const Curved &cv : meshes) {
    const Mesh &base = cv.mesh;
    AABB bb;
    for (Vec3 p : base.positions) bb.add(p);
    const bool count_overlaps = base.face_count() < 2000;
    const size_t ov0 = count_overlaps ? meshops::overlapping_faces(base, 1e-3f * length(bb.max - bb.min)) : 0;
    size_t draws = 0, cut = 0, refused = 0, problems = 0, overlaps = 0, doubles = 0, doubles_raw = 0;
    float off = 0.0f;
    double max_ms = 0, max_cleanup = 0, max_guard = 0;
    for (Vec3 d : dirs)
      for (float frac : {0.08f, 0.2f})
        for (int kind = 0; kind < 3; kind++) {
          const ProjectedDraw r = curved_projected_draw(base, normalize(d), frac, kind, ov0, count_overlaps);
          if (r.skipped) continue;
          const Vec3 n = normalize(d);
          const std::string what = strprintf("%s, view (%.2f %.2f %.2f), radius %.0f%%, %s", cv.name.c_str(), n.x, n.y, n.z, frac * 100, kKinds[kind]);
          draws++;
          max_ms = std::max(max_ms, r.ms);
          max_cleanup = std::max(max_cleanup, r.ms_cleanup);
          max_guard = std::max(max_guard, r.ms_guard);
          if (!r.ok) {
            refused++;
            reasons[r.err]++;
            if (examples.size() < 60) examples.push_back(what + ": " + r.err);
            continue;
          }
          cut++;
          off = std::max(off, r.off);
          overlaps += r.overlaps ? 1 : 0;
          doubles += r.doubles;
          doubles_raw += r.doubles_raw;
          if (r.overlaps) examples.push_back(what + ": faces newly on top of each other");
          if (r.doubles) examples.push_back(what + strprintf(": %zu doubled vertices / edges after drawing (%zu before the cleanup)", r.doubles, r.doubles_raw));
          if (r.bad.empty()) continue;
          problems++;
          reasons["problem: " + r.bad]++;
          examples.push_back(what + ": " + r.bad);
        }
    total += draws;
    total_refused += refused;
    total_problems += problems;
    total_overlaps += overlaps;
    total_doubles += doubles;
    total_doubles_raw += doubles_raw;
    total_off = std::max(total_off, off);
    rep.row({cv.name, num((double)draws), num((double)cut), num((double)refused), num((double)problems), num((double)overlaps), strprintf("%zu (%zu raw)", doubles, doubles_raw),
             strprintf("%.1e", off), f2(max_ms), f2(max_cleanup), f2(max_guard)});
  }
  /* The cost on a big mesh (ADR 0056: printed, never asserted): the teapot at about 51k faces, one draw of each kind. */
  {
    const Mesh big = *primitives::teapot(1.2f, 40);
    double worst = 0, worst_cleanup = 0, worst_guard = 0;
    size_t big_cut = 0;
    for (int kind = 0; kind < 3; kind++) {
      const ProjectedDraw r = curved_projected_draw(big, Vec3(0, 0, -1), 0.08f, kind, 0, false);
      worst = std::max(worst, r.ms);
      worst_cleanup = std::max(worst_cleanup, r.ms_cleanup);
      worst_guard = std::max(worst_guard, r.ms_guard);
      big_cut += r.ok ? 1 : 0;
    }
    rep.row({strprintf("Utah teapot, %zu faces (cost)", big.face_count()), "3", num((double)big_cut), num((double)(3 - big_cut)), "-", "-", "-", "-", f2(worst), f2(worst_cleanup), f2(worst_guard)});
  }
  rep.note(strprintf("%zu projected draws on curved meshes, %zu refused, %zu problems, %zu with faces newly on top of each other, furthest new vertex "
                     "%.1e of the size off the surface; doubled vertices / edges after drawing (Draw's cleanup run on the cut): %zu, %zu before it",
                     total, total_refused, total_problems, total_overlaps, total_off, total_doubles, total_doubles_raw));
  for (auto &[why, n] : reasons) rep.note(strprintf("projected draw %d x: %s", n, why.c_str()));
  for (const std::string &e : examples) rep.note("projected draw: " + e);
}

/* Curved surfaces: Push/Pull and the other modeling tools on meshes whose faces
 * all lean against each other (spheres, a torus, Catmull-Clark and bevelled
 * boxes, a bumpy blob, the Utah teapot, a cut-open hemisphere). Regions there are
 * never flat, which is where outlines, walls and rings go wrong. Every result
 * must be a valid mesh; closed meshes must stay closed; faces newly lying on top
 * of each other are counted. */
static void test_curved_surfaces(Report &rep, const Options &o) {
  using namespace ppstress;
  rep.title("Curved surfaces",
            "Push/Pull (single faces, curved regions, through and onto the far side), Inset (individual and region), Extrude, "
            "Bevel, Poke, Triangulate, drawing shapes on and across curved faces then turning them, Follow, Smart Fill of holes, "
            "Bridge, Push Through, Delete Loose, Merge by Distance and Auto Smooth on 10 curved meshes.");
  rep.table({"mesh", "faces", "ops", "refused", "problems", "new overlaps", "max ms"});
  struct Curved {
    std::string name;
    Mesh mesh;
  };
  std::vector<Curved> meshes;
  meshes.push_back({"UV sphere 24 x 16", from(primitives::uv_sphere(0.5f, 24, 16))});
  meshes.push_back({"icosphere (3 subdivisions)", from(primitives::ico_sphere(0.5f, 3))});
  meshes.push_back({"torus 32 x 16", from(primitives::torus(0.5f, 0.2f, 32, 16))});
  meshes.push_back({"cylinder 48", from(primitives::cylinder(0.5f, 1.0f, 48))});
  meshes.push_back({"cone 32", from(primitives::cone(0.5f, 1.0f, 32))});
  meshes.push_back({"Catmull-Clark cube (level 3)", meshops::subdivide(*primitives::cube(), 3, true)});
  {
    Mesh m = from(primitives::cube());
    meshops::bevel_modifier(m, 0.15f, 4, -1.0f);
    meshes.push_back({"rounded box (bevel 4)", m});
  }
  {
    Mesh m = from(primitives::uv_sphere(0.5f, 20, 12));
    meshops::randomize(m, 0.04f, 7);
    meshes.push_back({"bumpy blob", m});
  }
  meshes.push_back({"Utah teapot", from(primitives::teapot(1.2f, 4))});
  {
    Mesh m = from(primitives::uv_sphere(0.5f, 24, 12));
    meshops::slice(m, {0, 0.013f, 0}, {0, 1, 0}, 1);  // the top half removed: an open bowl
    meshes.push_back({"open hemisphere", m});
  }
  size_t total_ops = 0, total_problems = 0, total_overlaps = 0;
  std::map<std::string, int> problem_types, overlap_types;
  std::vector<std::string> examples, overlap_examples;
  /* "push/pull face 12 by -0.3" -> "push/pull face": the kind of operation. */
  auto kind_of = [](const std::string &what) {
    size_t i = what.find_first_of("0123456789(-");
    std::string k = what.substr(0, i);
    while (!k.empty() && k.back() == ' ') k.pop_back();
    return k;
  };
  for (Curved &cv : meshes) {
    const Mesh &base = cv.mesh;
    AABB bb;
    for (Vec3 p : base.positions) bb.add(p);
    const float s = std::max(1e-6f, length(bb.max - bb.min));
    const bool closed = closed_manifold(base);
    const size_t ov0 = base.face_count() < 2000 ? meshops::overlapping_faces(base, 1e-3f * s) : 0;
    const size_t nf = base.face_count();
    size_t ops = 0, refused = 0, problems = 0, overlaps = 0;
    double max_ms = 0;
    uint32_t rng = 4242u + (uint32_t)cv.name.size() * 31u;
    auto next = [&] {
      rng = rng * 1664525u + 1013904223u;
      return rng >> 8;
    };
    auto check = [&](const std::string &what, const Mesh &m, bool must_stay_closed) {
      std::string bad = invalid(m);
      if (bad.empty() && must_stay_closed && closed && !closed_manifold(m)) bad = "a closed mesh came out open";
      if (bad.empty() && degenerate_faces(m, s) > degenerate_faces(base, s)) bad = "new zero-area faces";
      if (!bad.empty()) {
        problems++;
        problem_types[bad + " (" + kind_of(what) + ")"]++;
        if (const char *dbg = std::getenv("BLENDITY_CURVED_DEBUG"))
          if ((cv.name + ": " + what).find(dbg) != std::string::npos) {
            for (size_t f = 0; f < m.face_count(); f++) {
              const uint32_t *v = m.face_verts(f);
              Vec3 an(0.0f);
              const Vec3 o = m.positions[v[0]];
              for (uint32_t i = 0; i < m.face_size(f); i++) an += cross(m.positions[v[i]] - o, m.positions[v[(i + 1) % m.face_size(f)]] - o);
              if (length(an) * 0.5f < 1e-9f * s * s) {
                std::printf("  zero-area f%zu:", f);
                for (uint32_t i = 0; i < m.face_size(f); i++)
                  std::printf(" %u(%.4f %.4f %.4f)", v[i], m.positions[v[i]].x, m.positions[v[i]].y, m.positions[v[i]].z);
                std::printf("\n");
              }
            }
            std::unordered_map<uint64_t, int> dir;
            for (size_t f = 0; f < m.face_count(); f++)
              for (uint32_t i = 0; i < m.face_size(f); i++) {
                const uint32_t a = m.face_verts(f)[i], b = m.face_verts(f)[(i + 1) % m.face_size(f)];
                dir[Mesh::edge_key(a, b)] += a < b ? 1 : 16;
              }
            std::printf("=== %s: %s: %s\n", cv.name.c_str(), what.c_str(), bad.c_str());
            for (auto &[k, c] : dir)
              if (c != 17) {
                const uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xFFFFFFFF);
                std::printf("  edge %u-%u uses %d fwd %d back: (%.3f %.3f %.3f) (%.3f %.3f %.3f)\n", a, b, c % 16, c / 16, m.positions[a].x, m.positions[a].y,
                            m.positions[a].z, m.positions[b].x, m.positions[b].y, m.positions[b].z);
              }
          }
        if (examples.size() < 80) examples.push_back(strprintf("%s: %s -> %s", cv.name.c_str(), what.c_str(), bad.c_str()));
      }
      if (m.face_count() < 2500 && meshops::overlapping_faces(m, 1e-3f * s) > ov0) {
        overlaps++;
        overlap_types[kind_of(what)]++;
        if (const char *dbg = std::getenv("BLENDITY_CURVED_DEBUG"))
          if ((cv.name + ": " + what).find(dbg) != std::string::npos) {
            std::vector<std::pair<uint32_t, uint32_t>> pairs;
            meshops::overlapping_faces(m, 1e-3f * s, &pairs);
            std::printf("=== %s: %s: %zu pair(s)\n", cv.name.c_str(), what.c_str(), pairs.size());
            for (size_t k = 0; k < pairs.size() && k < 6; k++)
              for (uint32_t f : {pairs[k].first, pairs[k].second}) {
                std::printf("  f%u n(%.3f %.3f %.3f):", f, m.face_normal(f).x, m.face_normal(f).y, m.face_normal(f).z);
                for (uint32_t q = 0; q < m.face_size(f); q++) {
                  const Vec3 p = m.positions[m.face_verts(f)[q]];
                  std::printf(" %u(%.4f %.4f %.4f)", m.face_verts(f)[q], p.x, p.y, p.z);
                }
                std::printf("\n");
              }
          }
        if (overlap_examples.size() < 40) overlap_examples.push_back(strprintf("%s: %s", cv.name.c_str(), what.c_str()));
      }
    };
    auto run = [&](const std::string &what, bool must_stay_closed, const std::function<bool(Mesh &)> &fn) {
      Mesh m = base;
      ScopedTimer t;
      const bool ok = fn(m);
      max_ms = std::max(max_ms, t.ms());
      ops++;
      if (!ok) {
        refused++;
        return;
      }
      check(what, m, must_stay_closed);
    };
    /* Faces to work on: spread over the mesh, and connected curved regions. */
    std::vector<size_t> singles;
    for (size_t k = 0; k < (o.quick ? 6u : 16u) && k < nf; k++) singles.push_back((k * 7919u + 13u) % nf);
    std::vector<std::vector<uint8_t>> regions;
    for (int k = 0; k < (o.quick ? 3 : 8); k++) regions.push_back(grow_region(base, next() % (uint32_t)nf, 3 + k % 6, rng));
    auto one = [&](size_t f) {
      std::vector<uint8_t> sel(nf, 0);
      sel[f] = 1;
      return sel;
    };
    /* Push/Pull: single faces and curved regions, in and out, through and onto the far side. */
    for (size_t f : singles) {
      const auto lim = meshops::push_pull_limits(base, one(f));
      std::vector<float> ds = {0.05f * s, -0.05f * s, 0.3f * s, -0.3f * s};
      if (lim.through > 0) ds.push_back(-lim.through * 1.2f);
      if (lim.contact > 0) ds.push_back(lim.contact * 1.2f);
      for (float d : ds)
        for (int keep = 0; keep < 2; keep++)
          run(strprintf("push/pull face %zu by %.3g%s", f, d, keep ? " (new face)" : ""), true, [&](Mesh &m) {
            std::vector<uint8_t> sel = one(f);
            return meshops::push_pull(m, sel, d, keep == 0);
          });
    }
    for (size_t r = 0; r < regions.size(); r++)
      for (float d : {0.08f * s, -0.08f * s, -0.6f * s})
        run(strprintf("push/pull curved region %zu (%d faces) by %.3g", r, (int)std::count(regions[r].begin(), regions[r].end(), 1), d), true,
            [&](Mesh &m) {
              std::vector<uint8_t> sel = regions[r];
              meshops::PushPullResult res = meshops::PushPullResult::Moved;
              const bool ok = meshops::push_pull(m, sel, d, true, &res);
              if (std::getenv("BLENDITY_CURVED_DEBUG")) {
                const auto lim = meshops::push_pull_limits(base, regions[r]);
                std::printf("--- %s region %zu by %.3g: ok %d result %d (through %.3g behind %.3g)\n", cv.name.c_str(), r, d, (int)ok, (int)res,
                            lim.through, lim.behind);
              }
              return ok;
            });
    for (size_t r = 0; r < regions.size(); r++)
      for (float d : {0.05f * s, -0.05f * s})
        run(strprintf("push/pull each face of region %zu by %.3g", r, d), true, [&](Mesh &m) {
          std::vector<uint8_t> sel = regions[r];
          return meshops::push_pull_multi(m, sel, d, true, true);
        });
    /* Inset, Extrude, Bevel, Poke, Triangulate on curved regions. */
    for (size_t r = 0; r < regions.size(); r++) {
      for (float th : {0.01f * s, 0.2f * s})
        run(strprintf("inset region %zu by %.3g", r, th), true, [&](Mesh &m) {
          std::vector<uint8_t> sel = regions[r];
          meshops::inset_region(m, sel, th);
          return true;
        });
      run(strprintf("inset faces of region %zu", r), true, [&](Mesh &m) {
        std::vector<uint8_t> sel = regions[r];
        meshops::inset_faces(m, sel, 0.3f);
        return true;
      });
      for (float d : {0.1f * s, -0.05f * s})
        run(strprintf("extrude region %zu by %.3g", r, d), true, [&](Mesh &m) {
          std::vector<uint8_t> sel = regions[r];
          meshops::extrude_faces(m, sel, d);
          return true;
        });
      for (int seg : {1, 3})
        run(strprintf("bevel the edges of region %zu (%d segments)", r, seg), true, [&](Mesh &m) {
          std::vector<uint8_t> fsel = regions[r], vsel(m.vert_count(), 0);
          for (size_t f = 0; f < m.face_count(); f++)
            if (fsel[f])
              for (uint32_t k = 0; k < m.face_size(f); k++) vsel[m.face_verts(f)[k]] = 1;
          return meshops::bevel_edges(m, vsel, fsel, 0.01f * s, seg);
        });
      run(strprintf("poke region %zu", r), true, [&](Mesh &m) {
        std::vector<uint8_t> sel = regions[r];
        return meshops::poke_faces(m, sel, 0.02f * s) > 0;
      });
      run(strprintf("triangulate then quads, region %zu", r), true, [&](Mesh &m) {
        std::vector<uint8_t> sel = regions[r];
        meshops::triangulate_faces(m, sel);
        sel.assign(m.face_count(), 1);
        meshops::tris_to_quads(m, sel, 40.0f);
        return true;
      });
      /* The hard-surface tools (Fluent 4) on curved regions. */
      run(strprintf("grid region %zu", r), true, [&](Mesh &m) {
        std::vector<uint8_t> sel = regions[r];
        meshops::grid_faces(m, sel, 3, 2);
        return true;
      });
      for (float depth : {0.02f * s, -0.02f * s})
        run(strprintf("recess region %zu by %.3g", r, depth), true, [&](Mesh &m) {
          std::vector<uint8_t> sel = regions[r];
          meshops::recess(m, sel, 0.01f * s, depth);
          return true;
        });
      run(strprintf("taper extrude region %zu", r), true, [&](Mesh &m) {
        std::vector<uint8_t> sel = regions[r];
        meshops::extrude_taper(m, sel, 0.1f * s, 0.5f);
        return true;
      });
      run(strprintf("array region %zu", r), false, [&](Mesh &m) {
        std::vector<uint8_t> sel = regions[r];
        return meshops::array_faces(m, sel, 3, Vec3(0.1f, 0.05f, 0.0f) * s) > 0;
      });
      run(strprintf("pipe along region %zu's outline", r), false, [&](Mesh &m) {
        /* A chain of edges: the region's first face's corners, as an open path. */
        size_t f = 0;
        while (f < m.face_count() && !regions[r][f]) f++;
        if (f >= m.face_count()) return false;
        std::vector<uint32_t> path(m.face_verts(f), m.face_verts(f) + m.face_size(f));
        return meshops::pipe(m, path, 0.01f * s, 6);
      });
      /* A hole in the curved surface, closed again by Smart Fill. */
      /* (Not required to close: a lobe that is one face's outline - a fin left between two deleted faces - is left open.) */
      run(strprintf("delete region %zu, Smart Fill the hole", r), false, [&](Mesh &m) {
        /* Only this hole (the teapot's own openings stay open): its vertices, found by position. */
        std::vector<Vec3> ring;
        for (size_t f = 0; f < m.face_count(); f++)
          if (regions[r][f])
            for (uint32_t k = 0; k < m.face_size(f); k++) ring.push_back(m.positions[m.face_verts(f)[k]]);
        meshops::delete_faces(m, regions[r]);
        std::vector<uint8_t> vs(m.vert_count(), 0);
        for (size_t v = 0; v < vs.size(); v++)
          for (const Vec3 &p : ring) vs[v] = vs[v] || length(m.positions[v] - p) < 1e-7f * s;
        meshops::smart_fill(m, &vs);
        return true;
      });
    }
    /* Shapes drawn on a curved face, and across its neighbours; then turned. */
    for (size_t f : singles) {
      const Vec3 n = normalize(base.face_normal(f));
      if (!std::isfinite(n.x)) continue;
      const Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), v = cross(n, u);
      const Vec3 c = meshops::face_area_center(base, f);
      float rmin = 1e30f;
      for (uint32_t k = 0; k < base.face_size(f); k++) {
        const Vec3 a = base.positions[base.face_verts(f)[k]], b = base.positions[base.face_verts(f)[(k + 1) % base.face_size(f)]];
        const Vec3 e = b - a;
        const float t = clampf(dot(c - a, e) / std::max(1e-12f, dot(e, e)), 0.0f, 1.0f);
        rmin = std::min(rmin, length(a + e * t - c));
      }
      for (float frac : {0.4f, 0.8f}) {
        std::vector<Vec3> sq;
        const float r = rmin * frac;
        for (int i = 0; i < 8; i++) {
          const float a = 2.0f * kPi * i / 8;
          sq.push_back(c + (u * std::cos(a) + v * std::sin(a)) * r);
        }
        for (float deg : {0.0f, 30.0f, 90.0f, 170.0f})
          run(strprintf("draw an octagon (%.0f%%) on face %zu, turn it %.0f deg", frac * 100, f, deg), true, [&](Mesh &m) {
            const long in = meshops::imprint_loop(m, f, sq);
            if (in < 0) return false;
            std::vector<uint8_t> moved(m.vert_count(), 0);
            for (uint32_t k = 0; k < m.face_size((size_t)in); k++) moved[m.face_verts((size_t)in)[k]] = 1;
            const Vec3 nn = normalize(m.face_normal((size_t)in)), cc = m.face_center((size_t)in);
            const Quat q = Quat::axis_angle(nn, deg * kDeg2Rad);
            for (size_t k = 0; k < moved.size(); k++)
              if (moved[k]) m.positions[k] = cc + q.rotate(m.positions[k] - cc);
            meshops::repair_rings(m, moved);
            return true;
          });
      }
      /* Across: a circle three times the face, over its neighbours (which lean away). */
      run(strprintf("draw a circle across face %zu and its neighbours", f), true, [&](Mesh &m) {
        std::vector<Vec3> circle;
        for (int i = 0; i < 16; i++) {
          const float a = 2.0f * kPi * i / 16;
          circle.push_back(c + (u * std::cos(a) + v * std::sin(a)) * rmin * 3.0f);
        }
        return meshops::imprint_loop_across(m, circle, n) >= 0;
      });
      /* Follow: the face swept out along a bent path of wire edges from its centre. */
      run(strprintf("follow face %zu along a bent path", f), true, [&](Mesh &m) {
        const uint32_t a = m.add_vert(c), b = m.add_vert(c + n * 0.2f * s), d = m.add_vert(c + n * 0.2f * s + u * 0.15f * s);
        m.add_loose_edge(a, b);
        m.add_loose_edge(b, d);
        if (!meshops::follow(m, f)) return false;
        meshops::merge_by_distance(m, 1e-6f * s);
        return true;
      });
      /* Push Through: a tunnel from this face out the far side. */
      run(strprintf("push face %zu through", f), true, [&](Mesh &m) {
        std::vector<uint8_t> sel = one(f);
        meshops::inset_faces(m, sel, 0.3f);
        return meshops::push_through(m, sel, 1);
      });
    }
    /* Bridge two faces on opposite sides (a handle) and two far regions (a tunnel). */
    if (singles.size() >= 2)
      for (int path : {0, 1, 2})
        run(strprintf("bridge faces %zu and %zu (path %d)", singles[0], singles[singles.size() / 2], path), true, [&](Mesh &m) {
          std::vector<uint8_t> fsel(m.face_count(), 0), vsel(m.vert_count(), 0);
          fsel[singles[0]] = fsel[singles[singles.size() / 2]] = 1;
          for (size_t f = 0; f < m.face_count(); f++)
            if (fsel[f])
              for (uint32_t k = 0; k < m.face_size(f); k++) vsel[m.face_verts(f)[k]] = 1;
          return meshops::bridge(m, vsel, fsel, 6, 0, 1.0f, path);
        });
    /* Clean-up tools. */
    run("merge by distance (tiny)", true, [&](Mesh &m) {
      meshops::merge_by_distance(m, 1e-5f * s);
      return true;
    });
    run("merge selected by distance (a band)", false, [&](Mesh &m) {
      std::vector<uint8_t> vs(m.vert_count(), 0);
      for (size_t v = 0; v < vs.size(); v++) vs[v] = std::fabs(m.positions[v].y - (bb.min.y + bb.max.y) * 0.5f) < 0.1f * s;
      meshops::merge_by_distance_selected(m, 0.08f * s, vs);
      return true;
    });
    run("delete a region, then Delete Loose", false, [&](Mesh &m) {
      meshops::delete_faces(m, regions[0]);
      meshops::delete_loose(m, true, true, true);
      return true;
    });
    run("auto smooth", true, [&](Mesh &m) {
      meshops::shade_auto_smooth(m, 30.0f);
      return true;
    });
    total_ops += ops;
    total_problems += problems;
    total_overlaps += overlaps;
    rep.row({cv.name, num((double)nf), num((double)ops), num((double)refused), num((double)problems), num((double)overlaps), f2(max_ms)});
  }
  rep.note(strprintf("%zu operations on curved meshes, %zu problems, %zu results with faces newly on top of each other", total_ops, total_problems,
                     total_overlaps));
  for (auto &[type, n] : problem_types) rep.note(strprintf("problem %d x: %s", n, type.c_str()));
  for (const std::string &e : examples) rep.note(e);
  for (auto &[type, n] : overlap_types) rep.note(strprintf("faces on top of each other %d x after: %s", n, type.c_str()));
  for (const std::string &e : overlap_examples) rep.note("overlap: " + e);
  curved_projected_draws(rep, o, meshes);
}

static void install_crash_handler() {
#ifdef _WIN32
  SetUnhandledExceptionFilter(crash_handler);
#  ifdef _DEBUG
  _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL, assert_to_crash);  // (round 433)
#  endif
  /* Debug-CRT assertions go to stderr instead of a message box. */
  _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
  _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
}
