// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_settings.h"
#include "../src/image/import_overrides.h"

namespace {
using namespace bl::import_overrides;

link127::Report import_features(bool automatic = true, bool enforce = true) {
  return link127::report([=](std::string_view key, int version) {
    return version == 1 && ((automatic && key == "auto127") || (enforce && key == "enforce127"));
  }, false);
}

bool untouched(const Plan &result) {
  return result.writes.resolution.empty() && result.writes.format.empty() && result.writes.compression.empty();
}
}  // namespace

void test_import_overrides() {
  using namespace bl::import_overrides;
  test("Automatic import keeps a manual texture format while updating other fields", [] {
    project_settings::Store project;
    const auto saved = project.save();
    const Fields target{"2048", "png", "0"};
    Snapshot texture{true, true, {}, {}};
    const auto first = plan(project, "", import_features(), texture, target);
    CHECK(first.mode == "automatic");
    CHECK(first.writes.resolution == "2048" && first.writes.format == "png" && first.writes.compression == "0");
    texture.newly_created = false;
    texture.last_applied = confirmed({}, first, {"1024", "png", "0"});
    texture.current = {"1024", "jpeg", "0"};
    const auto next = plan(project, "", import_features(), texture, {"4096", "jpeg", "80"});
    CHECK(next.writes.resolution == "4096" && next.writes.compression == "80");
    CHECK(next.manual.format == "jpeg" && next.writes.format.empty());
    texture.last_applied = confirmed(texture.last_applied, next, {"4096", "jpeg", ""});
    CHECK(texture.last_applied.resolution == "4096");
    CHECK(texture.last_applied.format == "png" && texture.last_applied.compression == "0");
    texture.current.resolution = "4096";
    const auto retry = plan(project, "", import_features(), texture, {"4096", "png", "80"});
    CHECK(retry.writes.resolution.empty() && retry.writes.format.empty() && retry.writes.compression == "80");
    CHECK(project.save() == saved);
  });

  test("A lightmap can override each project import mode and return to inheritance", [] {
    project_settings::Store project;
    const Fields target{"2048", "exr", ""};
    const Snapshot map{true, false, {"2048", "png", "30"}, {"2048", "exr", "30"}};
    for (const char *mode : {"automatic", "enforce", "export_only"}) {
      CHECK(project.set("import_mode", mode));
      const auto saved = project.save();
      for (const char *asset : {"", "automatic", "enforce", "export_only"}) {
        const auto result = plan(project, asset, import_features(), map, target);
        CHECK(result.mode == (*asset ? asset : mode));
        if (result.mode == "enforce") {
          CHECK(result.writes.resolution == "2048" && result.writes.format == "exr");
          CHECK(result.writes.compression.empty());
        } else {
          CHECK(untouched(result));
          CHECK(result.manual.format == (result.mode == "automatic" ? "png" : ""));
        }
      }
      CHECK(project.save() == saved);
    }
  });

  test("Missing history or a disconnected receiver cannot take ownership of engine settings", [] {
    project_settings::Store project;
    const Fields target{"2048", "png", "50"};
    Snapshot image{true, false, {"", "jpeg", "10"}, {"1024", "", "10"}};
    const auto partial = plan(project, "", import_features(), image, target);
    CHECK(partial.writes.resolution.empty() && partial.writes.format.empty() && !partial.reason.empty());
    CHECK(partial.manual.format.empty() && partial.writes.compression == "50");
    CHECK(untouched(plan(project, "automatic", import_features(false, true), image, target)));
    CHECK(untouched(plan(project, "enforce", import_features(true, false), image, target)));
    CHECK(untouched(plan(project, "unknown", import_features(), image, target)));
    const auto skip = plan(project, "export_only", {}, image, target);
    CHECK(untouched(skip) && skip.reason.empty());
    CHECK(confirmed(image.last_applied, skip, target).resolution == "1024");
    image.managed = false;
    CHECK(untouched(plan(project, "enforce", import_features(), image, target)));
    CHECK(untouched(plan(project, "automatic", import_features(), image, target)));
  });

  test("A failed enforce keeps history for the next automatic import", [] {
    project_settings::Store project;
    CHECK(project.set("import_mode", "enforce"));
    Snapshot asset{true, false, {"512", "jpeg", "10"}, {"512", "png", "10"}};
    const Fields target{"2048", "exr", ""};
    const auto force = plan(project, "", import_features(), asset, target);
    const auto failed = confirmed(asset.last_applied, force, {});
    CHECK(failed.resolution == "512" && failed.format == "png" && failed.compression == "10");
    asset.last_applied = confirmed(failed, force, {"1024", "", "90"});
    CHECK(asset.last_applied.resolution == "1024" && asset.last_applied.format == "png");
    CHECK(asset.last_applied.compression == "10");
    asset.current.resolution = "1024";
    const auto retry = plan(project, "automatic", import_features(), asset, target);
    CHECK(retry.writes.resolution == "2048" && retry.writes.format.empty());
    CHECK(retry.manual.format == "jpeg" && retry.writes.compression.empty());
  });
}
