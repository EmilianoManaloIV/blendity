// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ll125/ll125_cells.h"

namespace cells1070 = bl::ll125::cells;

void run_ll125_1070_tests() {
  namespace c = cells1070;
  test("LL125 shared sensor survives either cell unloading", [] {
    const c::Scope a{c::Kind::Cell, 1}, b{c::Kind::Cell, 2};
    const c::Ref sensor{c::Resource::Sensor, 31};
    for (bool reverse : {false, true}) {
      c::Registry world;
      for (auto scope : {a, b}) {
        CHECK(world.load(scope, 1, {sensor}));
        CHECK(world.commit(scope, 1));
      }
      auto first = reverse ? b : a;
      auto last = reverse ? a : b;
      CHECK(world.unload(first, 2));
      CHECK(world.state(first) == c::State::Unloading);
      CHECK(world.references(sensor) == 2);
      CHECK(world.commit(first, 2));
      CHECK(world.state(first) == c::State::Unloaded);
      CHECK(world.state(last) == c::State::Loaded);
      CHECK(world.references(sensor) == 1);
      CHECK(world.unload(last, 2));
      CHECK(world.commit(last, 2));
      CHECK(world.references(sensor) == 0);
    }
  });

  test("LL125 same-numbered room and collection reject stale or malformed replacements independently", [] {
    c::Registry world;
    const c::Scope room{c::Kind::Room, 1}, collection{c::Kind::Collection, 1};
    const c::Ref sensor{c::Resource::Sensor, 1}, asset{c::Resource::Asset, 1};
    CHECK(!world.load({c::Kind::Room, 0}, 1, {sensor}));
    CHECK(!world.load(room, 0, {sensor}));
    CHECK(world.load(room, 2, {sensor, asset}));
    CHECK(world.commit(room, 2));
    CHECK(world.load(collection, 1, {asset}));
    CHECK(world.commit(collection, 1));
    CHECK(!world.load(room, 3, {sensor, sensor}));
    CHECK(!world.load(room, 4, {{c::Resource::Object, 0}}));
    CHECK(!world.unload(room, 1));
    CHECK(!world.load(room, 2, {}));
    CHECK(!world.commit(room, 4));
    CHECK(world.references(sensor) == 1);
    CHECK(world.references(asset) == 2);
    CHECK(world.state(room) == c::State::Loaded);
  });

  test("LL125 cancellation and reconnect preserve only complete snapshots", [] {
    c::Registry world;
    const c::Scope room{c::Kind::Room, 7};
    const c::Ref sensor{c::Resource::Sensor, 31}, group{c::Resource::Group, 12};
    CHECK(world.load(room, 1, {sensor}));
    CHECK(world.commit(room, 1));
    CHECK(world.load(room, 2, {group}));
    CHECK(world.state(room) == c::State::Loading);
    CHECK(world.references(sensor) == 1);
    CHECK(world.references(group) == 0);
    CHECK(world.cancel(room, 2));
    CHECK(!world.commit(room, 2));
    CHECK(!world.load(room, 2, {group}));
    CHECK(world.unload(room, 3));
    CHECK(world.cancel(room, 3));
    CHECK(world.state(room) == c::State::Loaded);
    CHECK(world.references(sensor) == 1);
    CHECK(world.load(room, 4, {group}));
    CHECK(!world.commit(room, 3));
    CHECK(world.commit(room, 4));
    CHECK(world.references(sensor) == 0);
    CHECK(world.references(group) == 1);
    c::Registry reconnect;
    CHECK(reconnect.load(room, 1, {group}));
    CHECK(reconnect.commit(room, 1));
    CHECK(reconnect.references(group) == world.references(group));
    CHECK(reconnect.references(sensor) == 0);
  });

  test("LL125 audio needs one exact trusted local binding", [] {
    const vg124::Profile audio{42, "Hall", "audio", 1, "hall", {{"gain", 0.5}}};
    const c::LocalBinding trusted{12, audio, true};
    CHECK(c::eligible(12, audio, {trusted}));
    CHECK(!c::eligible(12, audio, {}));
    CHECK(!c::eligible(12, audio, {{12, audio, false}}));
    CHECK(!c::eligible(12, audio, {trusted, trusted}));
    CHECK(!c::eligible(13, audio, {trusted}));
    auto changed = audio;
    changed.fields["gain"] = 0.75;
    CHECK(!c::eligible(12, changed, {trusted}));
    changed.fields["gain"] = std::int32_t{1};
    CHECK(!c::eligible(12, changed, {{12, changed, true}}));
    changed = audio;
    changed.id = 43;
    CHECK(!c::eligible(12, changed, {trusted}));
    changed = audio;
    changed.key = "lobby";
    CHECK(!c::eligible(12, changed, {trusted}));
    changed = audio;
    changed.version = 2;
    CHECK(!c::eligible(12, changed, {{12, changed, true}}));
    changed = audio;
    changed.purpose = "unknown";
    CHECK(!c::eligible(12, changed, {{12, changed, true}}));
    CHECK(c::eligible(12, audio, {trusted}));
  });
}
