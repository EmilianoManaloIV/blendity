// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/manifest.h"

void run_vg124_1055_tests() {
  using namespace bl::vg124;
  test("1055 packaged lobby: updated companion retains requests without binding handlers", [] {
    Model model;
    for (Id part : {1, 2}) {
      Member room;
      room.id = part;
      room.owner = 10;
      room.local = bl::Mat4::translate({part == 1 ? 2.f : 6.f, 2, 2});
      room.half_extents = {2, 2, 2};
      model.members.push_back(room);
    }
    Group lobby;
    lobby.id = 100;
    lobby.label = "Lobby";
    lobby.members = {1, 2};
    lobby.profile_keys = {"42", "43", "44"};
    lobby.blend_distance = 1;
    model.groups.push_back(lobby);
    ProfileCatalog catalog;
    catalog.profiles = {{42, "Bound", "trigger", 1, "lobby.bound", {}},
                        {43, "Other", "trigger", 1, "lobby.old", {}},
                        {44, "Audio", "audio", 1, "lobby.audio", {{"gain", 0.5}}}};
    const std::vector<ManifestObject> owners = {{10, 15, 19}};
    const auto first = encode_manifest(model, catalog, owners);
    catalog.profiles[1].key = "lobby.unbound";
    const auto updated = encode_manifest(model, catalog, owners);
    CHECK(!first.empty() && !updated.empty() && first != updated);
    CHECK(!inspect_manifest("", owners).valid);
    CHECK(inspect_manifest(updated, {}).owners.empty());
    CHECK(inspect_manifest(updated, {{20, 15, 18}}).owners.empty());
    const auto loaded = inspect_manifest(updated, {{20, 15, 19}});
    CHECK(loaded.valid && loaded.groups.size() == 1);
    CHECK(loaded.owners.count(10) && loaded.owners.at(10) == 20);
    if (loaded.groups.size() != 1) return;
    const auto &event = loaded.groups.front();
    CHECK(event.group == 100 && event.settings.members == lobby.members);
    CHECK(event.settings.profile_keys == lobby.profile_keys && event.effects.size() == 3);
    if (event.effects.size() != 3) return;
    const Fields trigger{{"enter", true}, {"stay", false}, {"exit", true}, {"cooldown", 0.0},
                         {"once_per_visit", false}};
    const Fields audio{{"gain", 0.5}, {"bus", std::string{}}, {"fade_in", 0.0}, {"fade_out", 0.0},
                       {"reverb", 0.0}, {"loop", true}};
    for (size_t i = 0; i < event.effects.size(); ++i) {
      CHECK(event.effects[i].id == catalog.profiles[i].id);
      CHECK(event.effects[i].key == catalog.profiles[i].key);
      CHECK(event.effects[i].fields == (i == 2 ? audio : trigger));
      CHECK(catalog.profiles[i].fields.size() == (i == 2 ? 1u : 0u));
    }
    CHECK(catalog.bindings.empty());
  });
}
