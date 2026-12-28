// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/core/project_files.h"
#include "../../../src/editor/artist126/capabilities/a126_capabilities_exchange.h"
#include "../../../src/editor/artist126/settings/a126_settings_store.h"
#include "../../../src/scene/ll125/ll125_protocol.h"

namespace {

using artist126::capabilities::Feature;
using artist126::capabilities::preflight;
using artist126::settings::Scope;
using artist126::settings::Store;

ll125::Offer bridge_offer(const std::string &app, const std::string &version, const std::string &extension = {}) {
  std::string line = "{\"t\":\"client\",\"app\":\"" + app + "\",\"bridge\":\"" + version + "\"";
  if (!extension.empty()) line += ",\"ll125\":\"" + extension + "\"";
  return ll125::parse_offer(line + "}");
}

void check_denial(const ll125::Decision &decision, const char *reason) {
  CHECK(!decision.supported);
  if (decision.reason.find(reason) == std::string::npos) {
    std::printf("    Expected denial containing '%s', got '%s'\n", reason, decision.reason.c_str());
  }
  CHECK(decision.reason.find(reason) != std::string::npos);
}

void check_bridge_compatibility(const std::string &app) {
  constexpr auto lighting = Feature::Lighting;
  constexpr auto volumes = Feature::Volumes;
  const ll125::Binding previous{"quality-peer", "legacy-scene", "prior-session"};
  const ll125::Binding current{"quality-peer", "legacy-scene", "current-session"};

  check_denial(preflight(ll125::parse_offer(""), {}, previous, {lighting}), "hello");
  const auto unextended = bridge_offer(app, "1.2.4");
  check_denial(preflight(unextended, previous, previous, {lighting}), "Update the bridge");

  const auto legacy = bridge_offer(app, "1.2.5", "1|quality-peer|ready|lights=1");
  CHECK(ll125::check(legacy, "lights", 1).supported);
  check_denial(preflight(legacy, previous, previous, {lighting}), "lighting126");

  const auto missing = bridge_offer(app, "1.2.6", "1|quality-peer|ready|lighting126=1");
  CHECK(preflight(missing, current, current, {lighting}).supported);
  check_denial(preflight(missing, current, current, {lighting, volumes}), "volumes126");

  const auto mismatch = bridge_offer(app, "1.2.6", "1|quality-peer|ready|lighting126=1,volumes126=2");
  CHECK(preflight(mismatch, current, current, {lighting}).supported);
  check_denial(preflight(mismatch, current, current, {lighting, volumes}), "version mismatch");

  const auto busy = bridge_offer(app, "1.2.6", "1|quality-peer|busy|lighting126=1,volumes126=1");
  check_denial(preflight(busy, current, current, {lighting, volumes}), "busy");

  const auto ready = bridge_offer(app, "1.2.6", "1|quality-peer|ready|lighting126=1,volumes126=1");
  check_denial(preflight(ready, current, previous, {lighting, volumes}), "Retry on the current connection");
  CHECK(preflight(ready, current, current, {lighting, volumes}).supported);
}

void check_offline_settings() {
  using project_files::read_artist_settings;
  using project_files::save_artist_settings;
  const auto run = test_run_dir(test_dir(), test_run_stamp(), std::random_device{}());
  const std::string project = fs::join(run, u8"1251 settings \u8a2d\u5b9a");
  std::string error, original;
  const bool ready = project_files::create(project, error) && read_artist_settings(project, original);
  CHECK(ready);
  if (!ready) return;

  Store settings;
  CHECK(original.empty());
  CHECK(settings.load(original));
  CHECK(settings.get(Scope::Project, "", "lighting") == "hybrid");
  CHECK(settings.get(Scope::Object, "plane", "lighting") == "hybrid");

  CHECK(settings.set(Scope::Project, "", "lighting", "engine"));
  CHECK(settings.set(Scope::Object, "plane", "lighting", "blendity"));
  CHECK(settings.set(Scope::Object, "stairs", "stairs", "ramp"));
  const auto saved = settings.save();
  CHECK(save_artist_settings(project, original, saved));

  std::string disk;
  Store reopened;
  CHECK(read_artist_settings(project, disk) && disk == saved);
  CHECK(reopened.load(disk));
  CHECK(reopened.get(Scope::Project, "", "lighting") == "engine");
  CHECK(reopened.get(Scope::Object, "plane", "lighting") == "blendity");
  CHECK(reopened.get(Scope::Object, "stairs", "stairs") == "ramp");

  CHECK(reopened.reset(Scope::Object, "plane", "lighting"));
  const auto current = reopened.save();
  CHECK(current != disk);
  CHECK(save_artist_settings(project, disk, current));
  CHECK(!save_artist_settings(project, disk, saved));
  std::string latest;
  CHECK(read_artist_settings(project, latest) && latest == current);

  const auto footer = latest.rfind("|!");
  CHECK(footer != std::string::npos);
  if (footer == std::string::npos) return;
  CHECK(!reopened.load(latest.substr(0, footer)));
  CHECK(reopened.get(Scope::Object, "plane", "lighting") == "engine");
  CHECK(reopened.get(Scope::Object, "stairs", "stairs") == "ramp");
  CHECK(reopened.save() == latest);
}

}  // namespace

void test_a126_quality_policy() {
  test("artist126 compatibility: old projects use defaults and keep offline settings after a stale write", check_offline_settings);
  for (const std::string app : {"Unity", "Unreal", "Godot", "Blender"}) {
    const std::string name = "artist126 compatibility: " + app + " negotiates lighting across bridge versions and reconnects";
    test(name.c_str(), [&] { check_bridge_compatibility(app); });
  }
}
