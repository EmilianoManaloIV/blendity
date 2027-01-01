// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_templates.h"
#include "../src/core/project_files.h"
#include "../src/core/project_settings.h"

void test_hub_templates() {
  namespace hub = bl::hub_templates;
  namespace disk = std::filesystem;
  using hub::Result;

  test("New Project saves each template and its lighting and performance preferences", [] {
    for (const auto &preset : hub::templates) {
      const auto root = disk::u8path(test_dir()) / "hub_templates" / preset.id;
      std::string error;
      CHECK(hub::create(root.u8string(), hub::defaults(preset), true, error) == Result::Created);
      CHECK(error.empty());
      CHECK(disk::is_directory(root / "Assets" / "Scenes"));
      CHECK(disk::is_regular_file(root / "Blendity.project"));
      project_settings::Store saved;
      CHECK(saved.read(root.u8string()));
      CHECK(saved.get("template") == preset.id);
      CHECK(saved.get("target_platform") == preset.target_platform);
      CHECK(saved.get("renderer") == preset.renderer);
      CHECK(saved.get("lighting") == preset.lighting);
      CHECK(saved.get("performance") == preset.performance);
    }
  });

  test("New Project accepts an empty folder and keeps overrides when creation is repeated", [] {
    const auto root = disk::u8path(test_dir()) / "H3 New project";
    CHECK(disk::create_directory(root));
    auto choice = hub::defaults(hub::templates[0]);
    choice.target_platform = "ios";
    choice.renderer = "raster";
    std::string error, before, after;
    CHECK(hub::create(root.u8string(), choice, true, error) == Result::Created);
    CHECK(project_files::read_artist_settings(root.u8string(), before));
    project_settings::Store saved;
    CHECK(saved.load(before));
    CHECK(saved.get("template") == "studio");
    CHECK(saved.get("target_platform") == "ios");
    CHECK(saved.get("renderer") == "raster");
    CHECK(hub::create(root.u8string(), hub::defaults(hub::templates[2]), true, error) == Result::Failed);
    CHECK(!error.empty());
    CHECK(project_files::read_artist_settings(root.u8string(), after) && before == after);
  });

  test("New Project cancellation and stale choices leave the destination absent", [] {
    const auto root = disk::u8path(test_dir()) / "H3 Cancelled";
    const auto choice = hub::defaults(hub::templates[1]);
    std::string error = "old error";
    CHECK(hub::create(root.u8string(), choice, false, error) == Result::Cancelled);
    CHECK(error.empty() && !disk::exists(root));
    CHECK(hub::create("", choice, true, error) == Result::Failed);
    CHECK(hub::create(root.u8string() + std::string(1, '\0') + "suffix", choice, true, error) == Result::Failed);
    for (auto field : {&hub::Selection::template_id, &hub::Selection::target_platform, &hub::Selection::renderer}) {
      auto stale = choice;
      stale.*field = "unknown";
      CHECK(hub::create(root.u8string(), stale, true, error) == Result::Failed);
      CHECK(!error.empty() && !disk::exists(root));
    }
  });

  test("New Project refuses a folder containing only a hidden file or an existing manifest", [] {
    for (const auto name : {".keep", "Blendity.project"}) {
      const auto root = disk::u8path(test_dir()) / (std::string("H3 Occupied-") + name);
      CHECK(disk::create_directory(root));
      const auto file = (root / name).u8string();
      CHECK(fs::write_file(file, "preserve me"));
      std::string error, bytes;
      const auto choice = hub::defaults(hub::templates[0]);
      CHECK(hub::create(root.u8string(), choice, true, error) == Result::Failed);
      CHECK(!error.empty() && !disk::exists(root / "Assets") && !disk::exists(root / "Blendity.settings"));
      CHECK(fs::read_file(file, bytes) && bytes == "preserve me");
      CHECK(hub::create(file, choice, true, error) == Result::Failed);
      CHECK(fs::read_file(file, bytes) && bytes == "preserve me");
    }
  });

  test("New Project leaves an unregistered folder of existing scenes untouched", [] {
    const auto root = disk::u8path(test_dir()) / "H3 Existing scenes";
    const auto scenes = root / "Assets" / "Scenes";
    CHECK(disk::create_directories(scenes));
    const auto scene = (scenes / "untitled.scene").u8string();
    CHECK(fs::write_file(scene, "existing scene"));
    std::string error, bytes;
    const auto choice = hub::defaults(hub::templates[1]);
    CHECK(hub::create(root.u8string(), choice, false, error) == Result::Cancelled);
    CHECK(hub::create(root.u8string(), choice, true, error) == Result::Failed);
    CHECK(!disk::exists(root / "Blendity.project") && !disk::exists(root / "Blendity.settings"));
    CHECK(fs::read_file(scene, bytes) && bytes == "existing scene");
  });
}
