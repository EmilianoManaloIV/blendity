// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone Windows console probe. Link to the corresponding release core.
#include "../../../src/editor/livelink.h"
#include "workload.h"
#include <chrono>
#include <iomanip>
#include <thread>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <psapi.h>

namespace {
template <class F> double micros(F fn) {
  using Clock = std::chrono::steady_clock;
  auto start = Clock::now();
  fn();
  return std::chrono::duration<double, std::micro>(Clock::now() - start)
      .count();
}

double render(Scene &scene, bool empty) {
  CfScene draws;
  scene.for_each([&](GameObject &g) {
    auto *mr = g.get<MeshRenderer>();
    if (!mr || !mr->enabled || !g.active_in_hierarchy())
      return;
    auto *mesh = g.evaluated_mesh();
    if (!mesh)
      return;
    DrawItem item;
    item.mesh = &mesh->render_mesh();
    item.model = g.world_matrix();
    item.materials = &mr->materials;
    item.id = uint32_t(g.id);
    draws.items.push_back(item);
  });
  if (draws.items.empty() != empty)
    return -1;
  Image image;
  RenderTarget target;
  Renderer3D renderer;
  auto view = Mat4::look_at({0, 26, -36}, {0, 0, 0}, {0, 1, 0});
  auto projection = Mat4::perspective(60 * kDeg2Rad, 320.f / 180, .1f, 120);
  cf_render(image, target, 320, 180, view, projection, {}, draws, 0xff204060u,
            &renderer);
  return micros([&] {
    cf_draw(target, view, projection, {}, draws, 0xff204060u, &renderer);
  });
}

uint64_t sync_bytes(Scene &scene) {
  livelink::Link link;
  net::LineClient client;
  if (!link.start(0) || !client.connect(link.port()))
    return 0;
  for (int i = 0; i < 500 && !link.stats().syncs; i++) {
    link.tick(scene, true, 1 + i * .02);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  if (link.stats().syncs != 1)
    return 0;
  link.wait_meshes_for_test();
  std::string line, bin;
  bool ended = false;
  uint64_t received = 0, meshes = 0;
  while (client.read(line, bin, 150)) {
    received += line.size() + 1 + bin.size();
    if (line.rfind(R"({"t":"mesh")", 0) == 0 || line.rfind(R"({"t":"lodmesh")", 0) == 0) {
      if (bin.empty()) return 0;
      ++meshes;
    }
    ended |= line.find("\"t\":\"sync_end\"") != std::string::npos;
  }
  auto stats = link.net_stats();
  if (!ended || meshes != link.stats().meshes || stats.dropped || stats.queued_bytes || received != stats.bytes)
    return 0;
  return received;
}
} // namespace

int main(int argc, char **argv) {
  if (argc != 2)
    return 1;
  register_builtin_components();
  research::register_features();
  Log::echo_stdout = false;
  std::string mode = argv[1], err;
  Scene scene;
  if (mode == "make-empty")
    return save_scene(scene, "input.scene") ? 0 : 2;
  if (mode != "empty" && mode != "no-group" && mode != "active" &&
      mode != "dense")
    return 3;
  bool loaded = false;
  double load = micros([&] { loaded = load_scene("input.scene", scene, err); });
  int count = 0;
  scene.for_each([&](GameObject &) { count++; });
  if (!loaded || count != (mode == "empty" ? 0 : mode == "dense" ? 130 : 246)) {
    std::cerr << err << " count " << count;
    return 4;
  }
  int index = mode == "active" ? 1 : mode == "dense" ? 2 : 0;
  auto probes = gallery1010::populate(scene, index);
  PlayContext ctx;
  ctx.dt = 1.f / 60;
  ctx.key_down = [](int) { return false; };
  double start = micros([&] { scene.start(ctx); });
  if (!scene.jolt_session || (index && !scene.physics))
    return 5;
  auto step = [&] {
    ctx.time += ctx.dt;
    scene.update(ctx);
  };
  for (int i = 0; i < 24; i++)
    step();
  double update = micros([&] {
                    for (int i = 0; i < 96; i++)
                      step();
                  }) /
                  96;
  if (probes.size() != size_t(index * 48) ||
      gallery1010::failures(probes, true))
    return 6;
  double draw = render(scene, mode == "empty");
  if (draw < 0)
    return 7;
  auto bytes = sync_bytes(scene);
  if (!bytes)
    return 8;
  PROCESS_MEMORY_COUNTERS mem{};
  if (!GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof(mem)))
    return 9;
  std::cout << std::setprecision(14) << "VG124 {\"load_us\":" << load
            << ",\"start_us\":" << start << ",\"update_us\":" << update
            << ",\"render_us\":" << draw << ",\"sync_bytes\":" << bytes
            << ",\"peak_bytes\":" << mem.PeakWorkingSetSize
            << ",\"retained_bytes\":" << mem.WorkingSetSize << "}\n";
}
