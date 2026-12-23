// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_presets.h"
#include "../../src/editor/ll125/ll125_streaming.h"
#include "../../src/editor/ll125/ll125_workspace.h"
#include <filesystem>
#include <fstream>

namespace {
namespace disk = std::filesystem;
namespace presets = bl::ll125::presets;

std::string preset_project(const char *name) {
  const auto run = test_run_dir(test_dir(), test_run_stamp(), std::random_device{}() % 100000u);
  auto path = disk::u8path(run) / name;
  disk::create_directories(path);
  return path.u8string();
}
}  // namespace

void run_ll125_1084_tests() {
  using presets::Preset;
  using presets::Status;
  test("Live Link keeps two Unity destinations separate across project switches", [] {
    const auto a = preset_project("1084 source a"), b = preset_project("1084 source b");
    std::string error;
    Preset room, cell, out;
    room.include = {"materials", "lights"};
    room.exclude = {"animation"};
    room.scope = "room";
    room.scope_id = UINT64_MAX;
    room.renderer = "urp";
    room.quality = "high";
    room.cpu_percent = 50;
    room.memory_mib = 512;
    room.bandwidth_kib_s = 1024;
    cell.scope = "cell";
    cell.scope_id = 42;
    cell.exclude = {"lights"};
    cell.renderer = "hdrp";
    CHECK(presets::save(a, "unity-a", room, error));
    CHECK(presets::save(a, "unity-b", cell, error));
    CHECK(presets::save(b, "unity-a", cell, error));
    CHECK(presets::load(a, "unity-a", out, error) == Status::Saved);
    CHECK(out.scope == "room" && out.scope_id == UINT64_MAX);
    CHECK(out.include == room.include && out.exclude == room.exclude);
    CHECK(out.allows("lights") && !out.allows("meshes"));
    CHECK(out.renderer == "urp" && out.quality == "high");
    CHECK(out.cpu_percent == 50 && out.memory_mib == 512 && out.bandwidth_kib_s == 1024);
    CHECK(presets::load(a, "unity-b", out, error) == Status::Saved);
    CHECK(out.scope == "cell" && out.scope_id == 42 && out.renderer == "hdrp");
    CHECK(!out.allows("lights") && out.allows("meshes"));
    CHECK(presets::load(b, "unity-a", out, error) == Status::Saved);
    CHECK(out.renderer == "hdrp" && out.cpu_percent == 0 && error.empty());
  });

  test("Live Link inherits 1.2.4 sync until a destination has its own preset", [] {
    const auto root = preset_project("1084 legacy");
    std::string error;
    Preset out;
    out.renderer = "urp";
    CHECK(presets::load(root, "unity-a", out, error) == Status::Inherit);
    CHECK(error.empty() && out.renderer == "auto" && disk::is_empty(disk::u8path(root)));
    out.scope = "collection";
    out.scope_id = 1;
    CHECK(presets::save(root, "unity-a", out, error));
    CHECK(presets::load(root, "unity-b", out, error) == Status::Inherit);
    CHECK(out.scope == "scene" && out.scope_id == 0 && out.allows("animation"));
    CHECK(presets::load(root, "unity-a", out, error) == Status::Saved);
    CHECK(out.scope == "collection" && out.scope_id == 1);
  });

  test("Live Link keeps the last saved settings after rejected changes", [] {
    const auto root = preset_project("1084 rejected");
    std::string error;
    Preset p;
    const auto abandoned = disk::u8path(root) / ".blendity-transfer-v1.tmp-1";
    disk::create_directory(abandoned);
    p.cpu_percent = 100;
    CHECK(presets::save(root, "unity-a", p, error));
    CHECK(disk::is_directory(abandoned));
    CHECK(!presets::save(root, "../other", p, error));
    p.cpu_percent = 101;
    CHECK(!presets::save(root, "unity-a", p, error));
    p = {};
    p.memory_mib = -1;
    CHECK(!presets::save(root, "unity-a", p, error));
    p = {};
    p.bandwidth_kib_s = -1;
    CHECK(!presets::save(root, "unity-a", p, error));
    p = {};
    p.scope = "room";
    CHECK(!presets::save(root, "unity-a", p, error));
    p = {};
    p.include = p.exclude = {"lights"};
    CHECK(!presets::save(root, "unity-a", p, error));
    CHECK(!error.empty());
    CHECK(presets::load(root, "unity-a", p, error) == Status::Saved);
    CHECK(p.cpu_percent == 100 && error.empty());
  });

  test("Live Link refuses a truncated transfer file without overwriting it", [] {
    const auto root = preset_project("1084 damaged");
    const auto path = disk::u8path(root) / ".blendity-transfer-v1";
    std::string error;
    Preset p;
    p.renderer = "urp";
    CHECK(presets::save(root, "unity-a", p, error));
    const auto size = disk::file_size(path);
    CHECK(size > 1);
    if (size <= 1) return;
    disk::resize_file(path, size - 1);
    CHECK(presets::load(root, "unity-a", p, error) == Status::Error);
    CHECK(p.renderer == "auto" && !error.empty());
    CHECK(!presets::save(root, "unity-b", p, error));
    CHECK(disk::file_size(path) == size - 1);
  });

  test("Live Link follows selection or visible renderers without storing a stale object ID", [] {
    const auto root = preset_project("1084 dynamic");
    std::string error;
    for (const std::string mode : {"selected", "visible"}) {
      Preset p, loaded;
      p.scope = mode;
      CHECK(presets::save(root, "unity-a", p, error));
      p.scope_id = 42;
      CHECK(!presets::save(root, "unity-a", p, error));
      CHECK(presets::load(root, "unity-a", loaded, error) == Status::Saved);
      CHECK(loaded.scope == mode && loaded.scope_id == 0);
    }
  });

  test("Live Link separates regional drafts from application to the current sender", [] {
    const auto root = preset_project("1084 regional");
    const auto path = disk::u8path(root) / "area.scene";
    std::ofstream(path) << "area";
    Scene scene;
    ll125::Workspace ws;
    ws.scope(root, path.u8string(), 1);
    CHECK(ws.enable_identity());
    ll125::Sessions sessions;
    const std::string hello = R"({"t":"client","app":"Unity","ll125":"1|unity-a|ready|transport=1,assets=1,ack=1,materials=1"})";
    CHECK(!sessions.observe(1, hello, ws.token).empty());
    const auto peers = sessions.status();
    if (peers.size() != 1) { CHECK(false); return; }
    const auto &peer = peers.front();
    CHECK(ws.preset(peer, false));
    ws.draft.scope = "cell";
    ws.draft.scope_id = ll125::streaming::cell_id(-13, 27);
    ws.draft.cpu_percent = 25;
    ws.draft.memory_mib = 64;
    ws.draft.bandwidth_kib_s = 512;
    ws.draft.exclude.insert("materials");
    CHECK(ws.preset(peer, true));
    ws.draft = {};
    CHECK(ws.preset(peer, false));
    CHECK(ws.cell_x == -13 && ws.cell_z == 27);
    CHECK(ws.draft.cpu_percent == 25 && ws.draft.memory_mib == 64 && ws.draft.bandwidth_kib_s == 512);
    CHECK(sessions.wants_materials());
    CHECK(ws.apply_preset(sessions, peer, scene));
    CHECK(!sessions.wants_materials());

    ws.draft.scope = "selected";
    ws.draft.scope_id = 0;
    ws.draft.exclude.clear();
    auto unsupported = peer;
    unsupported.offer.features.erase("ack");
    CHECK(!ws.preset_blocker(unsupported, scene).empty());
    unsupported = peer;
    unsupported.transport = false;
    CHECK(!ws.preset_blocker(unsupported, scene).empty());
    ws.draft.scope = "scene";
    CHECK(!ws.preset_blocker(unsupported, scene).empty());
    ws.draft.scope = "visible";
    ws.draft.exclude.insert("assets");
    CHECK(!ws.apply_preset(sessions, peer, scene));
    CHECK(!sessions.wants_materials());
    ws.draft.exclude.clear();
    ws.draft.scope = "room";
    ws.draft.scope_id = UINT64_MAX;
    CHECK(!ws.apply_preset(sessions, peer, scene));
    ws.draft.scope_id = scene.create("Hall")->id;
    CHECK(ws.preset_blocker(peer, scene).empty());
    CHECK(ws.preset(peer, true));
    CHECK(ws.preset(peer, false));
    CHECK(ws.reselect_root && !ws.apply_preset(sessions, peer, scene));
    ws.reselect_root = false;  // Explicit hierarchy choice in the workspace.
    CHECK(ws.preset_blocker(peer, scene).empty());

    sessions.forget(1);
    CHECK(!sessions.observe(1, hello, ws.token).empty());
    CHECK(!ws.apply_preset(sessions, peer, scene));
    const auto next = sessions.status();
    CHECK(next.size() == 1);
    if (!next.empty()) CHECK(!ws.editing(next.front()));
    CHECK(sessions.wants_materials());
    sessions.forget(1);
    CHECK(sessions.observe(1, R"({"t":"client","app":"Unity","bridge":"1.2.4"})", ws.token).empty());
    for (const auto &legacy : sessions.status()) CHECK(!ws.preset(legacy, false));
    CHECK(!sessions.binding(1));
  });
}
