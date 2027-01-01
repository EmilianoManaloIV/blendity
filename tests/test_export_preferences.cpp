// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_settings.h"
#include "../src/image/export_preferences.h"

void test_export_preferences() {
  namespace prefs = bl::export_preferences;

  test("A Quest ceiling texture keeps its shared format and compression", [] {
    const prefs::Preferences global{{"original", "png", "4"}, {"2048", "exr", "5"}};
    project_settings::Store project;
    CHECK(project.set("texture_resolution", "4096"));
    CHECK(project.set("texture_format", "png"));
    CHECK(project.set("texture_compression", "2"));
    CHECK(project.set("lightmap_resolution", "1024"));
    CHECK(project.set("lightmap_compression", "6"));
    const auto saved = project.save();
    prefs::Preferences engine;
    engine.texture = {"2048", "jpeg", "80"};
    engine.lightmap.compression = "0";
    const auto profile = prefs::resolve(global, project, engine, {}, "quest");
    CHECK(profile.texture.format == "jpeg");
    CHECK(profile.texture.compression == "80");
    prefs::Asset ceiling;
    ceiling.shared.texture = {"", "png", "8"};
    ceiling.platforms["quest"].texture.resolution = "1024";

    const auto quest = prefs::resolve(global, project, engine, ceiling, "quest");
    CHECK(quest.texture.resolution == "1024");
    CHECK(quest.texture.format == "png");
    CHECK(quest.texture.compression == "8");
    CHECK(quest.lightmap.resolution == "1024");
    CHECK(quest.lightmap.format == "exr");
    CHECK(quest.lightmap.compression == "0");
    const auto desktop = prefs::resolve(global, project, engine, ceiling, "desktop");
    CHECK(desktop.texture.resolution == "2048");
    CHECK(desktop.texture.format == "png");
    CHECK(desktop.texture.compression == "8");
    CHECK(ceiling.platforms.size() == 1);
    CHECK(ceiling.shared.texture.resolution.empty());
    CHECK(project.save() == saved);
  });

  test("Resetting individual export fields reveals the latest inherited values", [] {
    prefs::Preferences global{{"original", "png", "4"}, {"4096", "exr", "5"}};
    project_settings::Store project;
    CHECK(project.set("texture_resolution", "2048"));
    CHECK(project.set("texture_format", "png"));
    CHECK(project.set("texture_compression", "0"));
    CHECK(project.set("lightmap_format", "png"));
    global.texture.format = "jpeg";
    prefs::Asset asset;
    asset.shared.lightmap.resolution = "2048";
    asset.platforms["mobile"].lightmap = {"", "auto", "7"};
    const auto mobile = prefs::resolve(global, project, {}, asset, "mobile");
    CHECK(mobile.texture.resolution == "2048");
    CHECK(mobile.texture.format == "png");
    CHECK(mobile.texture.compression == "0");
    CHECK(mobile.lightmap.resolution == "2048");
    CHECK(mobile.lightmap.format == "auto");
    CHECK(mobile.lightmap.compression == "7");

    CHECK(project.reset("texture_format"));
    asset.platforms["mobile"].lightmap.format.clear();
    const auto reset = prefs::resolve(global, project, {}, asset, "mobile");
    CHECK(reset.texture.format == "jpeg");
    CHECK(reset.texture.compression == "0");
    CHECK(reset.lightmap.format == "png");
    CHECK(reset.lightmap.compression == "7");
  });

  test("A missing target or rejected project value leaves export defaults intact", [] {
    project_settings::Store project;
    CHECK(!project.set("texture_resolution", "-1"));
    prefs::Asset asset;
    asset.platforms[""].texture.resolution = "512";
    asset.platforms["quest"].lightmap.format = "png";
    const auto result = prefs::resolve({}, project, {}, asset, "");
    CHECK(result.texture.resolution.empty());
    CHECK(result.texture.format.empty());
    CHECK(result.texture.compression.empty());
    CHECK(result.lightmap.resolution.empty());
    CHECK(result.lightmap.format.empty());
    CHECK(result.lightmap.compression.empty());
  });

  test("Switching back to Quest preserves an explicit asset choice equal to the old shared value", [] {
    prefs::Asset asset;
    asset.shared.texture = {"2048", "png", "4"};
    asset.platforms["quest"].texture.resolution = "2048";
    asset.platforms["quest"].lightmap.compression = "0";
    project_settings::Store project;
    CHECK(project.set("lightmap_compression", "6"));
    CHECK(prefs::resolve({}, project, {}, asset, "quest").texture.resolution == "2048");
    asset.shared.texture = {"4096", "jpeg", "85"};
    for (const char *target : {"", "quest-old", "Quest"}) {
      const auto other = prefs::resolve({}, project, {}, asset, target);
      CHECK(other.texture.resolution == "4096" && other.lightmap.compression == "6");
    }
    const auto back = prefs::resolve({}, project, {}, asset, "quest");
    CHECK(back.texture.resolution == "2048" && back.texture.format == "jpeg");
    CHECK(back.texture.compression == "85" && back.lightmap.compression == "0");
    CHECK(asset.platforms.size() == 1);
  });
}
