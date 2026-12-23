// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_assets.h"

#include <algorithm>
#include <set>
#include <utility>

namespace {

using bl::ll125::IdentityUpdate;
using namespace bl::ll125::assets;

IdentityUpdate rack_update(int index, std::uint64_t revision = 1) {
  return {{"freight", "rack", "rack" + std::to_string(index), "frame"}, "blendity",
          "rack-mesh", revision, false};
}

Instance rack(int index) {
  const std::string number = std::to_string(index);
  return {"position-x=" + number, "trigger=aisle" + number + ";enabled=" + std::to_string(index % 2),
          {{Kind::Geometry, "rack-triangles;uv0;uv2"},
           {Kind::Texture, "albedo;srgb;rgba=steel"},
           {Kind::Page, "lightmap;linear;rgba=steel"},
           {Kind::Material, "metal;albedo=steel;roughness=0.35"}}};
}

bool creates_asset(const Delta &delta, Id id, const Asset &asset) {
  return id > 0 && std::any_of(delta.create.begin(), delta.create.end(), [&](const Creation &created) {
    return created.id == id && created.asset.kind == asset.kind && created.asset.bytes == asset.bytes;
  });
}

}  // namespace

void run_ll125_1073_tests() {
  test("Live Link shares a thousand racks and splits only the edited mesh", [] {
    PeerAssets cache("freight", "blendity");
    const Instance first = rack(0);
    const IdentityUpdate initial = rack_update(0);
    const Delta *delta = cache.stage(initial, first);
    CHECK(delta && delta->create.size() == first.assets.size());
    if (!delta || delta->create.size() != first.assets.size()) return;
    const std::vector<Id> shared = delta->binding.ids;
    CHECK(shared.size() == first.assets.size());
    if (shared.size() != first.assets.size()) return;
    for (std::size_t i = 0; i < first.assets.size(); ++i) {
      CHECK(creates_asset(*delta, shared[i], first.assets[i]));
    }
    CHECK(cache.commit());

    for (int i = 1; i < 1000; ++i) {
      const IdentityUpdate update = rack_update(i);
      const Instance instance = rack(i);
      delta = cache.stage(update, instance);
      CHECK(delta && delta->create.empty() && delta->retire.empty());
      if (!delta) return;
      CHECK(delta->binding.ids == shared);
      CHECK(delta->binding.transform == instance.transform);
      CHECK(delta->binding.triggers == instance.triggers);
      CHECK(delta->binding.update.key.instance == update.key.instance);
      CHECK(cache.commit());
    }
    CHECK(cache.size() == first.assets.size());

    IdentityUpdate edit = rack_update(438, 2);
    edit.asset = "rack-mesh-edited";
    Instance changed = rack(438);
    changed.assets.front().bytes += ";edited-vertex";
    delta = cache.stage(edit, changed);
    CHECK(delta && delta->create.size() == 1 && delta->retire.empty());
    if (!delta || delta->create.size() != 1) return;
    CHECK(delta->create.front().asset.kind == Kind::Geometry);
    CHECK(delta->create.front().asset.bytes == changed.assets.front().bytes);
    CHECK(delta->create.front().id > 0 && delta->create.front().id != shared.front());
    std::vector<Id> edited_ids = shared;
    edited_ids.front() = delta->create.front().id;
    CHECK(delta->binding.ids == edited_ids);
    CHECK(cache.commit());
    CHECK(cache.size() == first.assets.size() + 1);

    for (int i = 0; i < 1000; ++i) {
      const Assignment *retained = cache.find(rack_update(i).key);
      const Instance expected = rack(i);
      CHECK(retained && retained->ids == (i == 438 ? edited_ids : shared));
      CHECK(retained && retained->transform == expected.transform && retained->triggers == expected.triggers);
      CHECK(retained && retained->update.revision == (i == 438 ? 2u : 1u));
    }
  });

  test("Live Link reuses exact typed bytes and preserves ordered material slots", [] {
    PeerAssets cache("freight", "blendity");
    const std::string pixels("RGBA\0\x80\x01", 7);
    const Asset texture{Kind::Texture, pixels};
    const Asset page{Kind::Page, pixels};
    const Asset paint{Kind::Material, "channel=base;dependency=texture-A"};
    const Asset primer{Kind::Material, "channel=base;dependency=texture-B"};
    Instance first = rack(0);
    first.assets = {first.assets.front(), texture, page, paint, primer, paint};
    const Delta *delta = cache.stage(rack_update(0), first);
    CHECK(delta && delta->create.size() == 5 && delta->binding.ids.size() == 6);
    if (!delta || delta->binding.ids.size() != 6) return;
    const std::vector<Id> original = delta->binding.ids;
    const std::set<Id> distinct(original.begin(), original.end());
    CHECK(distinct.size() == 5);
    CHECK(original[1] != original[2]);
    CHECK(original[3] != original[4] && original[3] == original[5]);
    CHECK(cache.commit());

    Instance reordered = rack(1);
    reordered.assets = {first.assets.front(), page, texture, primer, paint, paint};
    delta = cache.stage(rack_update(1), reordered);
    CHECK(delta && delta->create.empty() && delta->retire.empty());
    if (!delta) return;
    const std::vector<Id> reordered_ids{original[0], original[2], original[1], original[4], original[3], original[3]};
    CHECK(delta->binding.ids == reordered_ids);
    CHECK(cache.commit());

    reordered.assets[1].bytes += ";directional";
    reordered.assets[2].bytes.back() = '\x02';
    reordered.assets.pop_back();
    delta = cache.stage(rack_update(1, 2), reordered);
    CHECK(delta && delta->create.size() == 2 && delta->retire.empty() && delta->binding.ids.size() == 5);
    if (!delta || delta->create.size() != 2 || delta->binding.ids.size() != 5) return;
    CHECK(delta->binding.ids[0] == original[0]);
    CHECK(!distinct.count(delta->binding.ids[1]) && !distinct.count(delta->binding.ids[2]));
    CHECK(delta->binding.ids[1] != delta->binding.ids[2]);
    CHECK(delta->binding.ids[3] == original[4] && delta->binding.ids[4] == original[3]);
    CHECK(creates_asset(*delta, delta->binding.ids[1], reordered.assets[1]));
    CHECK(creates_asset(*delta, delta->binding.ids[2], reordered.assets[2]));
    CHECK(cache.commit());
    const Assignment *other = cache.find(rack_update(0).key);
    CHECK(other && other->ids == original);
  });

  test("Live Link holds the last rack binding through interrupted or rejected updates", [] {
    PeerAssets cache("freight", "blendity");
    const IdentityUpdate initial = rack_update(0, 2);
    const Instance first = rack(0);
    const Delta *delta = cache.stage(initial, first);
    CHECK(delta && delta->create.size() == first.assets.size());
    if (!delta) return;
    CHECK(cache.find(initial.key) == nullptr);
    CHECK(cache.stage(rack_update(1), rack(1)) == nullptr);
    cache.cancel();
    CHECK(!cache.commit());
    CHECK(cache.find(initial.key) == nullptr && cache.size() == 0);
    delta = cache.stage(initial, first);
    CHECK(delta && delta->create.size() == first.assets.size());
    if (!delta) return;
    const std::vector<Id> before = delta->binding.ids;
    CHECK(before.size() == first.assets.size());
    if (before.size() != first.assets.size()) return;
    CHECK(cache.commit());

    const IdentityUpdate replacement = rack_update(0, 3);
    Instance edited = first;
    edited.assets.front().bytes += ";replacement";
    edited.transform = "position-x=-1";
    edited.triggers = "trigger=aisle0;enabled=1";
    delta = cache.stage(replacement, edited);
    CHECK(delta && delta->create.size() == 1 && delta->retire.size() == 1);
    const Assignment *retained = cache.find(initial.key);
    CHECK(retained && retained->ids == before && retained->update.revision == initial.revision);
    cache.cancel();
    CHECK(!cache.commit() && cache.size() == first.assets.size());

    CHECK(cache.stage(initial, first) == nullptr);
    CHECK(cache.stage(initial, edited) == nullptr);
    CHECK(cache.stage(rack_update(0), edited) == nullptr);

    IdentityUpdate invalid = replacement;
    invalid.owner = "another-writer";
    CHECK(cache.stage(invalid, edited) == nullptr);
    invalid = replacement;
    invalid.key.scene = "another-scene";
    CHECK(cache.stage(invalid, edited) == nullptr);
    invalid = replacement;
    invalid.key.submesh = "../frame";
    CHECK(cache.stage(invalid, edited) == nullptr);
    invalid = replacement;
    invalid.revision = 0;
    CHECK(cache.stage(invalid, edited) == nullptr);
    CHECK(cache.stage(replacement, {}) == nullptr);
    Instance incomplete = edited;
    incomplete.assets.front().bytes.clear();
    CHECK(cache.stage(replacement, incomplete) == nullptr);
    incomplete = edited;
    std::swap(incomplete.assets[0], incomplete.assets[1]);
    CHECK(cache.stage(replacement, incomplete) == nullptr);
    incomplete = edited;
    incomplete.assets.back().bytes.clear();
    CHECK(cache.stage(replacement, incomplete) == nullptr);

    retained = cache.find(initial.key);
    CHECK(retained && retained->ids == before && retained->update.revision == initial.revision);
    CHECK(retained && retained->transform == first.transform && retained->triggers == first.triggers);
    CHECK(cache.size() == first.assets.size());

    delta = cache.stage(replacement, edited);
    CHECK(delta && delta->create.size() == 1 && delta->retire == std::vector<Id>{before.front()});
    if (!delta) return;
    const std::vector<Id> after = delta->binding.ids;
    CHECK(cache.commit());
    retained = cache.find(initial.key);
    CHECK(retained && retained->ids == after && retained->update.revision == replacement.revision);
    CHECK(retained && retained->transform == edited.transform && retained->triggers == edited.triggers);
    CHECK(cache.size() == first.assets.size());
  });

  test("Live Link moves a rack without resending its unchanged assets", [] {
    PeerAssets cache("freight", "blendity");
    const Instance first = rack(0);
    const IdentityUpdate initial = rack_update(0);
    const IdentityUpdate placement = rack_update(0, 2);
    CHECK(cache.stage_placement(placement, "x=7", "disabled") == nullptr);
    const Delta *delta = cache.stage(initial, first);
    CHECK(delta != nullptr);
    if (!delta) return;
    const std::vector<Id> shared = delta->binding.ids;
    CHECK(cache.commit());

    IdentityUpdate relink = placement;
    relink.asset = "another-mesh";
    CHECK(cache.stage_placement(relink, "x=7", "disabled") == nullptr);
    delta = cache.stage_placement(placement, "x=7", "disabled");
    CHECK(delta && delta->create.empty() && delta->retire.empty() && delta->binding.ids == shared);
    if (!delta) return;
    CHECK(cache.commit());
    const Assignment *moved = cache.find(placement.key);
    CHECK(moved && moved->ids == shared && moved->update.revision == placement.revision);
    CHECK(moved && moved->transform == "x=7" && moved->triggers == "disabled");
    CHECK(cache.stage_placement(placement, "x=8", "enabled") == nullptr);
  });

  test("Live Link keeps the prior binding when a replacement exceeds the peer byte limit", [] {
    PeerAssets cache("freight", "blendity", 9);
    const IdentityUpdate initial = rack_update(0);
    const Instance first{"x=0", "", {{Kind::Geometry, "mesh"}, {Kind::Texture, "t"}, {Kind::Texture, "t"}}};
    const Delta *delta = cache.stage(initial, first);
    CHECK(delta && delta->create.size() == 2 && cache.bytes() == 5);
    if (!delta) return;
    const std::vector<Id> original = delta->binding.ids;
    CHECK(cache.commit());

    const IdentityUpdate update = rack_update(0, 2);
    Instance replacement{"x=7", "", {{Kind::Geometry, "new"}, {Kind::Material, "xx"}}};
    CHECK(cache.stage(update, replacement) == nullptr);
    CHECK(cache.size() == 2 && cache.bytes() == 5);
    CHECK(!cache.commit());
    const Assignment *prior = cache.find(initial.key);
    CHECK(prior && prior->update.revision == initial.revision && prior->ids == original);

    replacement.assets.back().bytes = "x";
    delta = cache.stage(update, replacement);
    CHECK(delta && delta->create.size() == 2 && cache.bytes() == 9);
    if (!delta) return;
    CHECK(cache.commit());
    CHECK(cache.size() == 2 && cache.bytes() == 4);
  });

  test("Live Link resends resources to independent peers and on reconnect", [] {
    const IdentityUpdate current = rack_update(0, 9);
    const Instance first = rack(0);
    PeerAssets still_connected("freight", "blendity");
    const Delta *delta = still_connected.stage(current, first);
    CHECK(delta && delta->create.size() == first.assets.size());
    if (!delta) return;
    const std::vector<Id> still_connected_ids = delta->binding.ids;
    CHECK(still_connected.commit());

    // The connection can have the same scene and writer names across peers and reconnects.
    for (int connection = 0; connection < 2; ++connection) {
      PeerAssets incoming("freight", "blendity");
      delta = incoming.stage(current, first);
      CHECK(delta && delta->create.size() == first.assets.size());
      if (!delta) return;
      CHECK(delta->retire.empty());
      CHECK(incoming.commit());
      delta = incoming.stage(rack_update(1), rack(1));
      CHECK(delta && delta->create.empty());
      if (!delta) return;
      CHECK(incoming.commit());
    }
    CHECK(still_connected.stage(current, first) == nullptr);
    delta = still_connected.stage(rack_update(1), rack(1));
    CHECK(delta && delta->create.empty() && delta->binding.ids == still_connected_ids);
    if (delta) CHECK(still_connected.commit());
  });

  test("Live Link retires each generated handle at its last release and allows explicit restore", [] {
    PeerAssets cache("freight", "blendity");
    Instance first = rack(0);
    first.assets.push_back(first.assets.back());
    const Delta *delta = cache.stage(rack_update(0), first);
    CHECK(delta && delta->create.size() == 4);
    if (!delta) return;
    const std::set<Id> generated(delta->binding.ids.begin(), delta->binding.ids.end());
    CHECK(generated.size() == 4);
    CHECK(cache.commit());
    delta = cache.stage(rack_update(1), rack(1));
    CHECK(delta && delta->create.empty());
    if (!delta) return;
    CHECK(cache.commit());

    IdentityUpdate first_release = rack_update(0, 2);
    first_release.tombstone = true;
    delta = cache.stage(first_release, {});
    CHECK(delta && delta->retire.empty() && delta->create.empty() && delta->binding.ids.empty());
    if (!delta) return;
    CHECK(cache.commit());
    CHECK(cache.size() == generated.size());

    IdentityUpdate final_release = rack_update(1, 2);
    final_release.tombstone = true;
    delta = cache.stage(final_release, {});
    CHECK(delta && delta->retire.size() == generated.size());
    if (!delta) return;
    const std::set<Id> retiring(delta->retire.begin(), delta->retire.end());
    CHECK(retiring == generated);
    cache.cancel();
    const Assignment *still_live = cache.find(final_release.key);
    CHECK(still_live && !still_live->update.tombstone && still_live->update.revision == 1);
    CHECK(cache.size() == generated.size());

    delta = cache.stage(final_release, {});
    CHECK(delta && delta->retire.size() == generated.size() && delta->create.empty());
    if (!delta) return;
    const std::set<Id> retry_retiring(delta->retire.begin(), delta->retire.end());
    CHECK(retry_retiring == generated);
    CHECK(cache.commit());
    CHECK(cache.size() == 0);
    CHECK(cache.stage(final_release, {}) == nullptr);

    const IdentityUpdate restored = rack_update(1, 3);
    CHECK(cache.stage(restored, rack(1)) == nullptr);
    delta = cache.stage(restored, rack(1), true);
    CHECK(delta && delta->create.size() == generated.size() && delta->retire.empty());
    if (!delta) return;
    for (Id id : delta->binding.ids) {
      CHECK(id > 0 && !generated.count(id));
    }
    CHECK(cache.commit());
  });
}
