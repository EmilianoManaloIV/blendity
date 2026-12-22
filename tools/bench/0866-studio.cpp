// SPDX-License-Identifier: GPL-2.0-or-later
// CPU workloads for task 0866. Run via tools/bench_studio.py.
#include "../../src/editor/editor.h"
#include "../../src/core/project_files.h"
#include "../../src/core/net.h"
#include "../../src/scene/import.h"
#include "../../src/scene/uv.h"
#include "../../src/texture/procedural_texture.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <psapi.h>
#else
#  include <sys/resource.h>
#  include <time.h>
#endif

namespace {
using namespace bl;
using Clock = std::chrono::steady_clock;

void require(bool ok, const char *what) {
  if (!ok) throw std::runtime_error(what);
}

double cpu_ms(bool caller) {
#ifdef _WIN32
  FILETIME start, finish, kernel, user;
  require(caller ? GetThreadTimes(GetCurrentThread(), &start, &finish, &kernel, &user)
                 : GetProcessTimes(GetCurrentProcess(), &start, &finish, &kernel, &user), "CPU time");
  auto ticks = [](FILETIME f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
  return (ticks(kernel) + ticks(user)) / 10000.0;
#else
  timespec t{};
  require(clock_gettime(caller ? CLOCK_THREAD_CPUTIME_ID : CLOCK_PROCESS_CPUTIME_ID, &t) == 0, "CPU time");
  return 1000.0 * t.tv_sec + t.tv_nsec / 1e6;
#endif
}

size_t peak_bytes() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS info{};
  require(GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof(info)), "peak working set");
  return info.PeakWorkingSetSize;
#else
  rusage info{};
  require(getrusage(RUSAGE_SELF, &info) == 0, "peak RSS");
#  ifdef __APPLE__
  return info.ru_maxrss;
#  else
  return size_t(info.ru_maxrss) * 1024;
#  endif
#endif
}

template<class F> void sample(const char *name, size_t work, F operation) {
  const double process = cpu_ms(false), caller = cpu_ms(true);
  const auto begin = Clock::now();
  operation();
  const double wall = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
  const double thread_ms = cpu_ms(true) - caller, process_ms = cpu_ms(false) - process;
  std::printf("0866,%s,%zu,%.6f,%.6f,%.6f,%zu\n", name, work, wall, thread_ms, process_ms, peak_bytes());
}

void seed(const std::string &root) {
  std::string error;
  require(project_files::create(root, error), "create empty project");
  Editor ed;
  ed.init_headless(900, 600);
  auto *object = ed.scene().create("Big Sphere");
  object->set_local_position({0, 2, -8});
  object->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 256, 196);
  object->add<MeshRenderer>();
  const auto file = root + "/Assets/Scenes/Entry.scene";
  require(save_scene(ed.scene(), file) && project_files::remember(root, file, error), "save project entry");
}

const Mesh &sphere_mesh(Editor &ed) {
  auto *sphere = ed.scene().find_by_name("Big Sphere");
  auto *filter = sphere ? sphere->get<MeshFilter>() : nullptr;
  require(filter && filter->mesh, "no sphere in loaded scene");
  return *filter->mesh;
}

void project(const std::string &root) {
  Editor ed;
  ed.init_headless(900, 600);
  ed.viewport_device_for_test(1);
  for (auto name : {"first_open", "warm_open"}) {
    if (std::string(name) == "warm_open") {
      ed.scene().find_by_name("Big Sphere")->name = "Before reopen";
      require(!ed.scene().find_by_name("Big Sphere"), "reset before reopen");
    }
    sample(name, 1, [&] {
      auto file = project_files::entry(root);
      require(!file.empty() && ed.open_scene_for_test(file), "open entry");
      ed.step_frame_headless();
    });
    require(sphere_mesh(ed).face_count() == 256 * 196, "sphere topology");
  }
  // tests/test_editor.cpp::tests_round185, including redraw and Undo.
  ed.command("select Big Sphere");
  ed.command("edit vertex");
  for (int i = 0; i < 3; ++i) ed.step_frame_headless();
  ed.command("fsel 100 101 102");
  ed.step_frame_headless();
  const Mesh *source = &sphere_mesh(ed);  // tests_round185 requires Undo to restore this exact mesh.
  const auto before = source->face_count();
  const auto original = source->positions;
  sample("extrude_frame", 3, [&] { ed.command("editop extrude"); ed.step_frame_headless(); });
  const auto after = sphere_mesh(ed).face_count();
  require(after > before && ed.last_op_valid_for_test(), "extrude");
  ed.step_frame_headless();
  const auto extruded = sphere_mesh(ed).positions;
  const auto corners = sphere_mesh(ed).corner_verts;
  const auto offsets = sphere_mesh(ed).face_offsets;
  sample("adjust_frame", 3, [&] { ed.command("redo amount 0.3"); ed.step_frame_headless(); });
  const auto &adjusted = sphere_mesh(ed);
  require(adjusted.face_count() == after && ed.last_op_valid_for_test() &&
          adjusted.corner_verts == corners && adjusted.face_offsets == offsets &&
          adjusted.positions.size() == extruded.size(), "adjustment topology");
  size_t moved = 0;
  for (size_t i = 0; i < extruded.size(); ++i)
    if (!(adjusted.positions[i] == extruded[i])) ++moved;
  require(moved > 0, "adjustment changed no positions");
  ed.step_frame_headless();
  ed.command("undo");
  const auto &restored = sphere_mesh(ed);
  require(&restored == source && restored.face_count() == before && restored.positions == original &&
          !ed.frame_profile_totals().gpu_views, "single Undo or CPU path");
  std::printf("0866-edit,%zu,%zu,1\n", moved, extruded.size());
}

void drawing() {
  // tests/test_sketch.cpp::PadRig, one event per frame.
  using platform::EventType;
  Editor ed;
  ed.init_headless(1600, 900);
  ed.viewport_device_for_test(1);
  ed.command("layout Drawing");
  ed.step_frame_headless();
  ed.command("window Draw");
  for (int i = 0; i < 3; ++i) ed.step_frame_headless();
  ed.command("sketch place flat");
  ed.command("sketch brush Marker");
  ed.sketch_select_tool_for_test(0);
  auto pad = ed.pad_rect_for_test();
  require(pad.w > 250 && pad.h > 0 && ed.sketch_for_test().strokes.empty(), "Draw pad");
  auto pen = [&](EventType type, int offset) {
    platform::Event e{};
    e.type = type;
    e.x = pad.x + pad.w / 2 + offset;
    e.y = pad.y + pad.h / 2;
    e.pointer = platform::Pointer::Pen;
    e.pen = true;
    e.pressure = 1.0f;
    ed.set_clock_for_test(ed.clock_for_test() + 0.02);
    ed.step_frame_headless({e});
  };
  pen(EventType::MouseMove, -120);
  pen(EventType::MouseDown, -120);
  for (int i = 1; i <= 16; ++i)
    sample("draw_move", 1, [&] { pen(EventType::MouseMove, i * 15 - 120); });
  sample("draw_release", 1, [&] { pen(EventType::MouseUp, 120); });
  ed.step_frame_headless();
  const auto &strokes = ed.sketch_for_test().strokes;
  require(strokes.size() == 1 && strokes.front().pts.size() >= 2 && strokes.front().brush == 4 &&
          !ed.frame_profile_totals().gpu_views, "Draw stroke or CPU path");
}

void packing() {
  // Same disjoint quad construction as tools/bench/0838-uv-pack.cpp.
  Mesh m;
  for (int i = 0; i < 10000; ++i) {
    for (int j = 0; j < 4; ++j) {
      float a = (j + 0.5f) * 6.2831853f / 4 + i % 11 * 0.13f;
      Vec2 p{std::cos(a) * (1 + i % 7), std::sin(a)};
      m.corner_verts.push_back(uint32_t(m.positions.size()));
      m.positions.push_back({p.x, p.y, 0});
      m.uvs.push_back(p);
    }
    m.face_offsets.push_back(uint32_t(m.uvs.size()));
  }
  const auto initial = m.uvs;
  const char *names[] = {"standard", "quick", "compact"};
  for (int i = 0; i < 3; ++i) {
    m.uvs = initial;
    sample(names[i], 10000, [&] { uvops::pack_islands(m, nullptr, 0.001f, true, uvops::PackMethod(i)); });
    require(m.uvs.size() == initial.size(), "UV length");
    double area = 0;
    for (size_t j = 0; j < m.uvs.size(); ++j) {
      Vec2 p = m.uvs[j], q = m.uvs[j % 4 == 3 ? j - 3 : j + 1];
      require(p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1, "UV bounds");
      area += double(p.x) * q.y - double(q.x) * p.y;
    }
    require(area > 0 && area <= 2.0001, "UV area");
    std::printf("coverage %s %.8f\n", names[i], area / 2);
  }
}

// Same deferred 1080p close-up as stress/stress_main.cpp, task 0031.
void shading() {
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
  std::vector<uint32_t> images[2];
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
    auto frame = [&] {
      r.begin(&rt, Mat4::look_at(env.camera_pos, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(60 * kDeg2Rad, 16.0f / 9, 0.01f, 10), env, opt);
      r.clear(0xFF000000);
      DrawItem it;
      it.mesh = &quad->render_mesh_tangents();
      it.materials = &mats;
      it.double_sided = true;
      r.add(it);
      r.flush();
    };
    frame();
    auto &reference = images[mode];
    reference = fb.pixels;
    require(reference.size() == 1920 * 1080, "unexpected target size");
    require(std::any_of(reference.begin(), reference.end(), [&](uint32_t p) { return p != reference.front(); }),
            "uniform close-up");
    for (int i = 0; i < 3; ++i) {
      sample(mode ? "bricks_live" : "bricks_image", 1920 * 1080, frame);
      require(fb.pixels == reference, "close-up changed after warmup");
    }
  }
  // Hash after both timing loops to keep reference work out of the samples.
  size_t different = 0;
  for (size_t i = 0; i < images[0].size(); ++i)
    if (images[0][i] != images[1][i]) ++different;
  require(different > 0, "live and image close-ups are identical");
  auto hash = [](const std::vector<uint32_t> &pixels) {
    return net::sha256(std::string(reinterpret_cast<const char *>(pixels.data()), pixels.size() * sizeof(uint32_t)));
  };
  std::printf("0866-pixels,%s,%s,%zu\n", hash(images[0]).c_str(), hash(images[1]).c_str(), different);
}

void import_grid(const std::string &root) {
  ImportResult model;
  sample("obj_decode", 20000, [&] { require(import_obj_file(root + "/grid.obj", model), "OBJ import"); });
  size_t faces = 0;
  for (const auto &node : model.nodes)
    if (node.mesh) faces += node.mesh->face_count();
  require(faces == 20000, "OBJ triangle count");
}
} // namespace

int main(int argc, char **argv) try {
  for (auto key : {"BLENDITY_PROJECT", "BLENDITY_TRASH", "BLENDITY_PREFS_DIR", "BLENDITY_CACHE_DIR"})
    require(std::getenv(key) && *std::getenv(key), "use bench_studio.py");
  require(argc == 2 && std::filesystem::is_regular_file(".studio-0866"), "missing scratch marker");
  const std::string root = std::getenv("BLENDITY_PROJECT"), route = argv[1];
  require(std::filesystem::u8path(root) == std::filesystem::current_path() / "project", "scratch root mismatch");
  if (route == "seed") seed(root);
  else if (route == "project") project(root);
  else if (route == "draw") drawing();
  else if (route == "uv") packing();
  else if (route == "shade") shading();
  else if (route == "import") import_grid(root);
  else return 2;
  std::printf("0866-pass,%s\n", route.c_str());
  return 0;
} catch (const std::exception &e) {
  std::fprintf(stderr, "0866: %s\n", e.what());
  return 1;
}
