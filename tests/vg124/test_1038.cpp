// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include <limits>
#include "../../src/scene/vg124/environment.h"

namespace {
namespace vg = bl::vg124;
using Hook = vg::EnvironmentHook;

vg::Group room(vg::GroupId id, int priority, std::string profile) {
  vg::Group group;
  group.id = id;
  group.priority = priority;
  group.profile_keys = {profile};
  return group;
}

bool reports(const vg::EnvironmentFrame &frame, Hook hook, vg::BindingStatus status) {
  const auto it = frame.hooks.find(hook);
  return it != frame.hooks.end() && it->second == status;
}
}  // namespace

void run_vg124_1038_tests() {
  test("Zero boundary depth or zero weight immediately restores lighting and fog", [] {
    vg::EnvironmentMixer mixer;
    EnvironmentSettings base;
    base.strength = 4;
    base.fog = false;
    vg::Model model;
    model.groups = {room(7, 0, "1")};
    model.groups.front().transition_seconds = 1;
    model.groups.front().blend_distance = 1;
    vg::ProfileCatalog catalog;
    catalog.profiles = {{1, "Hall", "environment", 1, "", {{"light", 2.0}, {"fog_density", 0.25}}}};
    auto inside = [&] {
      const auto frame = mixer.step(model, catalog, {{7, 1}}, 0, 0, 1, base);
      CHECK(frame.settings.strength == 2);
      CHECK(frame.settings.fog && frame.settings.fog_density == 0.25f);
    };
    auto restored = [&](double depth) {
      const auto frame = mixer.step(model, catalog, {{7, depth}}, 0, 0, 0.1, base);
      CHECK(frame.settings.strength == 4);
      CHECK(!frame.settings.fog && frame.settings.fog_mode == base.fog_mode);
      CHECK(frame.settings.fog_density == base.fog_density);
    };
    inside();
    restored(0);
    inside();
    model.groups.front().weight = 0;
    restored(1);
  });

  test("Stacked interiors keep outer fog and restore the current world on exit", [] {
    vg::EnvironmentMixer mixer;
    EnvironmentSettings base;
    base.strength = 4;
    vg::Model model;
    model.groups = {room(7, 3, "2"), room(8, 1, "1")};
    vg::ProfileCatalog catalog;
    catalog.profiles = {
        {1, "Hall", "environment", 1, "", {{"light", 2.0}, {"fog_density", 0.25}, {"fog_r", 0.125}}},
        {2, "Cellar", "environment", 1, "", {{"light", 0.5}}}};
    catalog.bindings[7]["2"] = {2, true, {{"light", 0.75}}};
    auto frame = mixer.step(model, catalog, {{7, 1}, {8, 1}}, 0, 0, 0.1, base);
    CHECK(frame.settings.strength == 0.75f);
    CHECK(frame.settings.fog && frame.settings.fog_mode == 1);
    CHECK(frame.settings.fog_density == 0.25f);
    CHECK(frame.settings.fog_color.x == 0.125f);
    CHECK(frame.settings.fog_color.y == base.fog_color.y);
    CHECK(frame.hooks.empty());
    CHECK(std::get<double>(catalog.profiles[1].fields.at("light")) == 0.5);
    frame = mixer.step(model, catalog, {{8, 1}, {7, -1, 1}}, 0, 0, 0.1, base);
    CHECK(frame.settings.strength == 2);
    base.strength = 6;
    frame = mixer.step(model, catalog, {}, 0, 0, 0.1, base);
    CHECK(frame.settings.strength == 6);
    CHECK(!frame.settings.fog && frame.settings.fog_mode == base.fog_mode);
    CHECK(frame.settings.fog_density == base.fog_density);
    CHECK(frame.settings.fog_color.x == base.fog_color.x);
  });

  test("Weather needs a matching local handler and retires on replacement or exit", [] {
    int active = 0, cleared = 0, replacement = 0;
    vg::EnvironmentMixer mixer;
    vg::Model model;
    model.groups = {room(7, 0, "1")};
    vg::ProfileCatalog catalog;
    catalog.profiles = {{1, "Storm", "environment", 1, "rain", {{"light", 0.5}}}};
    auto enter = [&] { return mixer.step(model, catalog, {{7, 1}}, 0, 0, 0.1, {}); };
    auto other = catalog.profiles.front();
    other.key = "snow";
    CHECK(mixer.bind(Hook::Weather, other, [](const vg::Profile *) { CHECK(false); }));
    CHECK(reports(enter(), Hook::Weather, vg::BindingStatus::Unbound));
    CHECK(mixer.bind(Hook::Weather, catalog.profiles.front(), [&](const vg::Profile *p) {
      if (p) ++active;
      else ++cleared;
    }));
    CHECK(reports(enter(), Hook::Weather, vg::BindingStatus::Ready));
    CHECK(active == 1 && cleared == 0);
    CHECK(mixer.bind(Hook::Weather, catalog.profiles.front(), [&](const vg::Profile *p) {
      replacement += p ? 1 : -1;
    }));
    enter();
    CHECK(active == 1 && cleared == 1 && replacement == 1);
    mixer.step(model, catalog, {}, 0, 0, 0.1, {});
    CHECK(replacement == 0);
  });

  test("Eye and body cross water independently and only bound hooks run", [] {
    struct Calls { int applied = 0, cleared = 0; } eyes, bodies, swims, surfaces;
    vg::EnvironmentMixer mixer;
    vg::Model model;
    model.groups = {room(7, 0, "3")};
    vg::ProfileCatalog catalog;
    catalog.profiles = {{3, "Lake", "water", 1, "lake", {{"surface", 1.0}}}};
    catalog.bindings[7]["3"] = {3, true, {{"surface", 2.0}}};
    auto tick = [&](double eye, double body) {
      return mixer.step(model, catalog, {{7, 1, 1}}, eye, body, 0.1, {});
    };
    auto frame = tick(2, 1.5);
    CHECK(!frame.underwater && frame.submerged);
    CHECK(reports(frame, Hook::Buoyancy, vg::BindingStatus::Unbound));
    auto observe = [&](Hook hook, Calls &count) {
      CHECK(mixer.bind(hook, catalog.profiles.front(), [&count](const vg::Profile *p) {
        if (p) CHECK(std::get<double>(p->fields.at("surface")) == 2.0);
        if (p) ++count.applied;
        else ++count.cleared;
      }));
    };
    observe(Hook::Underwater, eyes);
    observe(Hook::Buoyancy, bodies);
    observe(Hook::Swim, swims);
    observe(Hook::Surface, surfaces);
    frame = tick(1.5, 2);
    CHECK(frame.underwater && !frame.submerged);
    CHECK(eyes.applied == 1 && bodies.applied == 0 && swims.applied == 0 && surfaces.applied == 1);
    frame = tick(3, 1.5);
    CHECK(!frame.underwater && frame.submerged);
    CHECK(eyes.cleared == 1 && bodies.applied == 1 && swims.applied == 1);
    mixer.reset();
    mixer.reset();
    CHECK(eyes.cleared == 1 && bodies.cleared == 1 && swims.cleared == 1 && surfaces.cleared == 1);
    catalog.bindings[7]["3"].overrides["body"] = false;
    frame = tick(1, 1);
    CHECK(frame.underwater && !frame.submerged);
    catalog.bindings[7]["3"].overrides = {{"camera", false}, {"body", true}, {"surface", 2.0}};
    frame = tick(0, 0);
    CHECK(!frame.underwater && frame.submerged);
  });

  test("Old scenes and stale or invalid volume inputs leave the world unchanged", [] {
    vg::EnvironmentMixer mixer;
    EnvironmentSettings base;
    base.strength = 3;
    vg::Model model;
    vg::ProfileCatalog catalog;
    auto unchanged = [&](double depth) {
      const auto frame = mixer.step(model, catalog, {{7, depth, depth}}, -1, -1, 0.1, base);
      CHECK(frame.settings.strength == 3 && !frame.settings.fog);
      CHECK(!frame.underwater && !frame.submerged && frame.hooks.empty());
    };
    unchanged(1);
    model.groups = {room(7, 0, "1")};
    unchanged(1);
    catalog.profiles = {{1, "Hall", "environment", 1, "", {{"light", 2.0}}}};
    catalog.bindings[7]["1"] = {1, false, {}};
    unchanged(1);
    catalog.bindings.clear();
    unchanged(std::numeric_limits<double>::quiet_NaN());
    model.groups.front().enabled = false;
    unchanged(1);
  });
}
