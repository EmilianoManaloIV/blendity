// SPDX-License-Identifier: GPL-2.0-or-later
// Verification-only executable linked in place of the release entry point.
#include "tests/test_common.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace bl;
namespace roomfs = std::filesystem;

static bool change_ceiling(Scene &scene) {
  int rooms = 0;
  for (auto id : {10, 20}) {
    auto *room = scene.find(id);
    if (!room || !room->mesh_renderer()) return false;
    bool found = false;
    for (auto &mat : room->mesh_renderer()->materials) {
      if (!mat || mat->name != "Office Ceiling") continue;
      found = true;
      auto &path = mat->base_map.path;
      if (path == "Assets/room/changed/albedo.png") continue;  // Shared slot.
      if (path != "Assets/room/ceiling/albedo.png") return false;
      path = "Assets/room/changed/albedo.png";
      mat->touch();
    }
    if (found) ++rooms;
  }
  return rooms == 2;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  const roomfs::path dir(argv[1]);
  register_builtin_components();
  research::register_features();
  Editor ed;
  ed.init_headless(1100, 800);
  ed.viewport_device_for_test(1);
  ed.command("open " + (dir / "sender/room.scene").generic_string());
  ed.command("blockout wait");
  // A saved path alone still negotiates a preview-only live_ scene.
  ed.command("livelink identity enable");
  auto &scene = ed.scene();
  if (!scene.find(12) || !scene.find(23) || !ed.livelink_start(0)) return 3;
  auto *link = ed.livelink_for_test();
  std::ofstream(dir / "port") << link->port() << std::endl;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(45);
  // Count every accepted socket, including short-lived discovery bypasses.
  auto connections = [&](uint64_t expected) {
    const auto stats = link->net_stats();
    std::ofstream(dir / "connections.log", std::ios::app)
        << expected << " " << stats.accepted << " " << stats.dropped << std::endl;
    return stats.accepted == expected && stats.dropped == 0;
  };
  int step = 0;
  while (!roomfs::exists(dir / "done")) {
    if (std::chrono::steady_clock::now() >= deadline || roomfs::exists(dir / "abort")) return 4;
    if (step == 0 && roomfs::exists(dir / "change")) {
      if (link->clients() != 4 || !connections(4) || !change_ceiling(scene)) return 5;
      ++step;
      std::ofstream(dir / "changed.ok") << "10 20";
    }
    if (step == 1 && roomfs::exists(dir / "delete")) {
      if (link->clients() != 4 || !connections(8) || !scene.find(12)) return 6;
      ed.command("select Staircase");
      ed.command("delete");
      ed.command("blockout wait");
      if (scene.find(12) || !scene.find(23)) return 7;
      ++step;
      std::ofstream(dir / "deleted.ok") << "12";
    }
    if (step == 2 && roomfs::exists(dir / "offline") && link->clients() == 0) {
      if (!connections(8)) return 9;
      ++step;
      std::ofstream(dir / "quiet.ok") << "0";
    }
    if (step == 3 && !roomfs::exists(dir / "clean") && link->net_stats().accepted != 8) return 9;
    ed.step_frame_headless();
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
  }
  return step == 3 && connections(12) ? 0 : 8;
}
