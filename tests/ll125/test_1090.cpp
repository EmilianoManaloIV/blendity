// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../src/core/json.h"
#include "../../src/editor/ll125/ll125_compare_ui.h"
#include "../test_common.h"

namespace {
using namespace bl::ll125;

std::array<CompareInput, 5> door_views() {
  std::array<CompareInput, 5> inputs{};
  const LookProfile profiles[] = {LookProfile::Blendity, LookProfile::UnityUrp, LookProfile::UnrealStatic,
                                  LookProfile::GodotMobile, LookProfile::BlenderCycles};
  for (size_t i = 0; i < inputs.size(); ++i) {
    auto &frame = inputs[i].frame;
    frame.look = {1,
                  profiles[i],
                  "build1",
                  "gpu1",
                  "digest" + std::to_string(i),
                  "mansion",
                  "revision1",
                  "door",
                  "pose",
                  42,
                  1750000,
                  7,
                  2,
                  1,
                  {0, 0, 2, 1},
                  LookEye::Mono,
                  LookProjection::Perspective,
                  .1,
                  1000,
                  50,
                  36,
                  1,
                  0,
                  0,
                  LookOutput::Display,
                  0,
                  "sRGB",
                  "standard",
                  {"bloom-v1"},
                  "high",
                  "off",
                  "off"};
    frame.pixels = {{0, 0, 0, 2}, {0, 1, 0, 0}};
    if (!i)
      continue;
    inputs[i].mask = {1, 0};
    DiagnosticRow row;
    row.profile = profiles[i];
    row.feature = "materials";
    row.object = "local-door";
    row.status = Compatibility::Converted;
    inputs[i].objects.push_back({row, "remote-door-" + std::to_string(i)});
  }
  inputs[0].frame.pixels = {{1, 1, 1, 2}, {0, 0, 0, 0}};
  return inputs;
}

Json read_views(const CompareWorkspace &workspace) {
  const auto text = workspace.report();
  JsonParser parser{text.data(), text.data() + text.size()};
  const Json doc = parser.value();
  parser.ws();
  CHECK(parser.ok && parser.p == parser.e);
  CHECK(doc["views"].size() == 5);
  return doc["views"];
}
} // namespace

void run_ll125_1090_tests() {
  using namespace bl::ll125;
  test("Comparison exports five views and selects local and receiver objects", [] {
    CompareWorkspace w;
    for (size_t i = 0; i < 5; ++i)
      CHECK(w.status(i) == "Missing");
    w.prepare(door_views());
    const Json views = read_views(w);
    CHECK(views[0]["capture"]["revision"].str == "revision1");
    CHECK(views[0]["metrics"].type == Json::Null);
    for (int i = 1; i < 5; ++i) {
      CHECK(views[i]["capture"]["image"].str == "digest" + std::to_string(i));
      CHECK(views[i]["capture"]["frame"].integer() == 42);
      CHECK(views[i]["metrics"]["samples"].integer() == 1);
      CHECK_NEAR(views[i]["metrics"]["median_delta_e"].number(), 100, .01);
      CHECK(w.selected() && w.selected()->source.object == "local-door");
      CHECK(w.selected() && w.selected()->receiver == "remote-door-" + std::to_string(i));
      CHECK(w.command("next"));
    }
    CHECK(w.command("previous"));
    CHECK(w.selected() && w.selected()->receiver == "remote-door-4");
    CHECK(w.report().find("local-door") == std::string::npos);
    CHECK(w.report().find("remote-door") == std::string::npos);
  });

  test("Comparison applies one viewport and distinguishes masked heat from wipe", [] {
    CompareWorkspace w;
    w.prepare(door_views());
    CHECK(w.command("zoom+"));
    CHECK(w.command("right"));
    CHECK(w.pixel(0, .1, .5) == 0xff000000u);
    for (size_t i = 1; i < 5; ++i)
      CHECK(w.pixel(i, .1, .5) == 0xff00ff00u);
    CHECK(w.command("reset"));
    CHECK(w.command("wipe+"));
    CHECK(w.pixel(1, .1, .5) == 0xffffffffu);
    CHECK(w.pixel(1, .9, .5) == 0xff00ff00u);
    CHECK(w.command("heat"));
    CHECK(w.pixel(1, .1, .5) == 0xffff0000u);
    CHECK(w.pixel(1, .9, .5) == CompareWorkspace{}.pixel(1, .9, .5));
    CHECK(!w.command("unknown"));
    CHECK(w.command("normal"));
    CHECK(w.pixel(1, .1, .5) == 0xff000000u);
  });

  test("Comparison invalidates old scores and selections before recovery", [] {
    CompareWorkspace w;
    w.prepare(door_views());
    auto inputs = door_views();
    inputs[1].frame.look.frame++;
    inputs[2].frame.pixels.clear();
    inputs[3].frame.look.revision = "old";
    inputs[4].stale = true;
    w.prepare(inputs);
    CHECK(w.status(1).find("Mismatch") != std::string::npos);
    CHECK(w.status(2) == "Missing");
    CHECK(w.status(3) == "Stale");
    CHECK(w.status(4) == "Stale");
    CHECK(!w.selected());
    CHECK(w.report().find("metrics") == std::string::npos);
    inputs = door_views();
    inputs[1].frame.look.profile = LookProfile::GodotMobile;
    inputs[2].frame.look.width = 0;
    inputs[3].mask = {0, 0};
    inputs[4].frame.pixels.pop_back();
    w.prepare(inputs);
    CHECK(w.report().find("metrics") == std::string::npos);
    inputs = door_views();
    inputs[0].stale = true;
    w.prepare(inputs);
    CHECK(w.report().find("metrics") == std::string::npos);
    std::atomic_bool cancel{true};
    w.prepare(door_views(), &cancel);
    CHECK(w.report().find("metrics") == std::string::npos);
    w.prepare(door_views());
    CHECK(read_views(w)[1]["metrics"]["samples"].integer() == 1);
    CHECK(w.selected() != nullptr);
  });

  test("RGB-only comparison omits unavailable geometry measurements", [] {
    auto inputs = door_views();
    auto &frame = inputs[1].frame;
    frame.has_depth = false;
    for (auto &p : frame.pixels)
      p.depth_m = -1;
    CompareWorkspace w;
    w.prepare(inputs);
    const Json metrics = read_views(w)[1]["metrics"];
    CHECK(metrics["samples"].integer() == 1);
    CHECK_NEAR(metrics["median_delta_e"].number(), 100, .01);
    CHECK(metrics["silhouette_fraction"].type == Json::Null);
    CHECK(metrics["mean_depth_m"].type == Json::Null);
  });

  test("Linear comparison exports luminance and marks silhouette separately", [] {
    auto inputs = door_views();
    for (auto &v : inputs) {
      v.frame.look.output = LookOutput::Linear;
      v.frame.look.color_space = "linear-sRGB";
      v.frame.look.view = "identity";
    }
    inputs[1].frame.pixels[0].depth_m = 0;
    CompareWorkspace w;
    w.prepare(inputs);
    const Json metrics = read_views(w)[1]["metrics"];
    CHECK_NEAR(metrics["mean_abs_y"].number(), 1, .001);
    CHECK(metrics["median_delta_e"].type == Json::Null);
    CHECK(metrics["mean_depth_m"].type == Json::Null);
    CHECK_NEAR(metrics["silhouette_fraction"].number(), 1, .001);
    CHECK(w.command("heat"));
    CHECK(w.pixel(1, .1, .5) == 0xffffff00u);
  });
}
