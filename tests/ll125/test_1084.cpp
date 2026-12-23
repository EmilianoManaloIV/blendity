// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_presets.h"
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
}
