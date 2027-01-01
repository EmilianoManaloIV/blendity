// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/image/export_presets.h"

void test_export_presets() {
  using bl::export_presets::propose;
  using bl::link127::report;

  test("Unity previews distinct texture and lightmap limits for each build target", [] {
    const auto rows = report([](const char *, int) { return true; }, false);
    struct Case {
      const char *target, *label, *texture, *lightmap;
    };
    const Case cases[] = {{"desktop", "Desktop", "4096", "2048"},
                          {"standalone_vr", "Standalone VR", "2048", "1024"},
                          {"quest", "Quest", "2048", "1024"},
                          {"mobile", "Mobile", "1024", "512"},
                          {"android", "Android", "1024", "512"},
                          {"ios", "iOS", "1024", "512"}};
    for (const auto &entry : cases) {
      const auto preview = propose("Unity", entry.target, rows);
      CHECK(preview.summary.find("Unity") != std::string::npos);
      CHECK(preview.summary.find(entry.label) != std::string::npos);
      CHECK(preview.summary.find(entry.texture) != std::string::npos);
      CHECK(preview.summary.find(entry.lightmap) != std::string::npos);
      CHECK(preview.limits.texture.resolution == entry.texture);
      CHECK(preview.limits.lightmap.resolution == entry.lightmap);
      CHECK(preview.limits.texture.format.empty() && preview.limits.texture.compression.empty());
      CHECK(preview.limits.lightmap.format.empty() && preview.limits.lightmap.compression.empty());
    }
  });

  test("losing the target or destination clears a previous mobile recommendation", [] {
    const auto rows = report([](const char *, int) { return true; }, false);
    const auto first = propose("Godot", "mobile", rows);
    CHECK(first.limits.texture.resolution == "1024");
    for (const auto &preview : {propose("Godot", "", rows), propose("Godot", "mobile-old", rows),
                                propose("", "mobile", rows)}) {
      CHECK(preview.limits.texture.resolution.empty());
      CHECK(preview.limits.lightmap.resolution.empty());
      CHECK(preview.summary.find("Keep current settings") != std::string::npos);
    }
    CHECK(propose("Godot", "mobile", rows).summary == first.summary);
  });

  test("desktop shows receiver limits and keeps unsupported image types unchanged", [] {
    const auto legacy = report([](std::string_view key, int) { return key == "texture126"; }, true);
    const auto limited = propose("Unity", "desktop", legacy);
    CHECK(limited.limits.texture.resolution == "2048");
    CHECK(limited.summary.find("receiver limit") != std::string::npos);
    CHECK(limited.limits.lightmap.resolution.empty());
    for (std::string_view edge : {"edge4096", "edge8192"}) {
      const auto rows = report([edge](std::string_view key, int) {
        return key == "texture126" || key == edge;
      }, false);
      CHECK(propose("Unity", "desktop", rows).limits.texture.resolution == "4096");
    }
    const auto atlas = report([](std::string_view key, int) { return key == "atlas"; }, false);
    const auto pages = propose("Unity", "desktop", atlas);
    CHECK(pages.limits.texture.resolution.empty());
    CHECK(pages.limits.lightmap.resolution == "2048");
    const auto offline = propose("Unity", "desktop", {});
    CHECK(offline.limits.texture.resolution.empty() && offline.limits.lightmap.resolution.empty());
  });

  test("A reconnected receiver can lose texture support while retaining its lightmap budget", [] {
    const auto full = report([](const char *, int) { return true; }, false);
    const auto changed = report([](std::string_view key, int) {
      return key == "edge8192" || key == "atlas";
    }, false);
    const auto first = propose("Unity", "desktop", full);
    CHECK(first.limits.texture.resolution == "4096");
    const auto next = propose("Unity", "desktop", changed);
    CHECK(next.limits.texture.resolution.empty());
    CHECK(next.limits.lightmap.resolution == "2048");
    CHECK(next.summary.find("Textures unchanged") != std::string::npos);
    CHECK(propose("Unity", "desktop", full).summary == first.summary);
  });
}
