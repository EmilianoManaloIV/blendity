// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/world.h"
#include <limits>

namespace {
using namespace bl::vg124;

Model world_rooms() {
  Model rooms;
  for (GroupId id : {1u, 2u}) {
    Member member;
    member.id = member.owner = id;
    rooms.members.push_back(member);
    Group room;
    room.id = id;
    room.members = {id};
    room.profile_keys = {"5"};
    rooms.groups.push_back(room);
  }
  return rooms;
}

void shared_chunk() {
  WorldHooks hooks;
  Model rooms = world_rooms();
  ProfileCatalog catalog;
  const Profile chunk{5, "Harbour", "streaming", 1, "harbour",
                      {{"preload", 3.0}, {"release_delay", 2.0}}};
  catalog.profiles = {chunk};
  catalog.bindings[2]["5"] = {5, true, {{"release_delay", 1.0}}};
  CHECK(hooks.update({}, {}, {}, 0).empty());
  CHECK(hooks.update(rooms, catalog, {{1, 0}}, 1).empty());
  CHECK(hooks.bind(chunk));
  CHECK(hooks.update(rooms, catalog, {{1, 3.01}}, 2).empty());
  auto changes = hooks.update(rooms, catalog, {{1, 3}}, 3);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::Load &&
        changes[0].group == 0 && changes[0].profile.key == "harbour");
  CHECK(hooks.update(rooms, catalog, {{1, 3.01}}, 4).empty());
  CHECK(hooks.update(rooms, catalog, {{1, 2.99}}, 5).empty());
  CHECK(hooks.update(rooms, catalog, {{1, 0}, {2, 0}}, 6).empty());
  CHECK(hooks.update(rooms, catalog, {{2, 0}}, 7).empty());
  CHECK(hooks.update(rooms, catalog, {{2, 0}}, 10).empty());
  CHECK(hooks.update(rooms, catalog, {}, 11).empty());
  CHECK(hooks.update(rooms, catalog, {}, 11.99).empty());
  changes = hooks.update(rooms, catalog, {}, 12);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::Unload &&
        changes[0].profile.key == "harbour");
  CHECK(hooks.update(rooms, catalog, {}, 13).empty());

  // Separate authored profiles still address one shared chunk.
  Profile second = chunk;
  second.id = 6;
  catalog.profiles.push_back(second);
  rooms.groups[1].profile_keys = {"6"};
  changes = hooks.update(rooms, catalog, {{1, 0}, {2, 0}}, 14);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::Load);
  CHECK(hooks.update(rooms, catalog, {}, 15).empty());
  changes = hooks.stop();
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::Unload);
  CHECK(hooks.stop().empty());
  // Switching purpose cannot cancel a pending release for the same ID and local key.
  CHECK(hooks.update(rooms, catalog, {{1, 0}}, 0).size() == 1);
  catalog.profiles[0] = {5, "Port", "navigation", 1, "harbour", {}};
  CHECK(hooks.bind(catalog.profiles[0]));
  changes = hooks.update(rooms, catalog, {{1, 0}}, 1);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::Navigation);
  changes = hooks.update(rooms, catalog, {{1, 0}}, 3);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::Unload);
}

void local_world_effects() {
  Model rooms = world_rooms();
  rooms.groups[0].profile_keys = {"5", "6"};
  ProfileCatalog catalog;
  catalog.profiles = {{5, "Road", "navigation", 1, "road", {{"cost", 3.5}}},
                      {6, "Wall", "occlusion", 1, "wall", {{"visible_inside", false}}}};
  catalog.bindings[1]["5"] = {5, true, {{"exclude", true}}};
  WorldHooks hooks;
  for (const auto &profile : catalog.profiles) CHECK(hooks.bind(profile));
  CHECK(hooks.update(rooms, catalog, {{1, 0.01}}, 1).empty());
  auto changes = hooks.update(rooms, catalog, {{1, 0}}, 2);
  CHECK(changes.size() == 2);
  bool navigation = false, visibility = false;
  for (auto &change : changes) {
    CHECK(change.group == 1);
    auto &fields = change.profile.fields;
    if (change.op == WorldOp::Navigation)
      navigation = fields["exclude"] == FieldValue(true) && fields["cost"] == FieldValue(3.5);
    if (change.op == WorldOp::Visibility)
      visibility = fields.count("visible_inside") && fields["visible_inside"] == FieldValue(false);
  }
  CHECK(navigation && visibility);
  CHECK(hooks.update(rooms, catalog, {{1, 0}}, 3).empty());
  catalog.bindings[1]["5"].enabled = false;
  changes = hooks.update(rooms, catalog, {{1, 0}}, 4);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::ClearNavigation);
  changes = hooks.update(rooms, catalog, {}, 5);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::ClearVisibility);
  CHECK(catalog.profiles[0].fields.count("exclude") == 0);
}

void invalid_world_inputs() {
  WorldHooks hooks;
  Model rooms = world_rooms();
  ProfileCatalog catalog;
  const Profile chunk{5, "Pier", "streaming", 1, "pier", {}};
  CHECK(hooks.bind(chunk));
  CHECK(hooks.update(rooms, catalog, {{1, 0}}, 1).empty());
  catalog.profiles = {chunk, chunk};
  CHECK(hooks.update(rooms, catalog, {{1, 0}}, 2).empty());
  catalog.profiles = {chunk};
  rooms.groups[0].enabled = false;
  CHECK(hooks.update(rooms, catalog, {{1, 0}}, 3).empty());
  rooms.groups[0].enabled = true;
  const double bad = std::numeric_limits<double>::quiet_NaN();
  CHECK(hooks.update(rooms, catalog, {{1, bad}}, 4).empty());
  CHECK(hooks.update(rooms, catalog, {{1, 0}}, bad).empty());
  CHECK(hooks.update(rooms, catalog, {{1, 0}}, 2).empty());
  auto changes = hooks.update(rooms, catalog, {{1, 0}}, 5);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::Load);
  CHECK(hooks.update(rooms, catalog, {}, bad).empty());
  changes = hooks.update(rooms, catalog, {}, 6);
  CHECK(changes.size() == 1 && changes[0].op == WorldOp::Unload);
}
} // namespace

void run_vg124_1040_tests() {
  shared_chunk();
  local_world_effects();
  invalid_world_inputs();
}
