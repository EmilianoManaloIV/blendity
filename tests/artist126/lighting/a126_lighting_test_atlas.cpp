// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/lighting/a126_lighting_atlas.h"

void test_a126_lighting_atlas() {
  using namespace bl::artist126::lighting;
  test("shared native atlas stages only complete, current owner bindings", [] {
    ll125::AtlasPage page;
    page.width = page.height = 1;
    page.color = {8, 2, 0.5f};
    std::vector<uint8_t> bytes;
    CHECK(ll125::encode_atlas(page, bytes));
    const auto hash = ll125::atlas_hash(bytes);
    ll125::BakeDelta delta;
    delta.generation = 3;
    delta.pages[hash] = bytes;
    std::vector<ll125::BakeOwner> owners{{17, 0, {hash, 7, 8, 9, 10}}, {18, 0, {hash, 6, 8, 9, 10}}};
    for (auto &owner : owners) CHECK(ll125::encode_binding(owner.binding, delta.bindings[owner.owner]));
    AtlasHistory good, staged;
    CHECK(stage_atlas("scene", owners, 1, delta, {true}, {}, good));
    CHECK(good.size() == 2);
    if (good.size() != 2) return;
    ll125::BakeDelta retire;
    retire.generation = 4;
    const auto allow = [](uint64_t id) { return id != 17; };
    retire.clears = {17, 18};
    CHECK(!stage_atlas("scene", {}, 0, retire, {true}, good, staged, allow));
    CHECK(staged.empty());
    retire.clears = {17};
    CHECK(!stage_atlas("scene", {owners.back()}, 1, retire, {true}, good, staged, allow));
    CHECK(staged.empty());
    AtlasHistory removed;
    CHECK(stage_atlas("scene", {owners.back()}, 1, retire, {true}, good, removed));
    CHECK(!removed.count(17) && removed.count(18));
    ++delta.generation;
    delta.bindings.erase(18);
    delta.pages[hash].pop_back();
    CHECK(!stage_atlas("scene", owners, 1, delta, {true}, good, staged));
    CHECK(staged.empty());
    delta.pages.clear();
    CHECK(!stage_atlas("scene", owners, 1, delta, {true}, {}, staged));
    ++owners.front().binding.geometry;
    CHECK(!stage_atlas("scene", owners, 1, delta, {true}, good, staged));
    CHECK(ll125::encode_binding(owners.front().binding, delta.bindings[17]));
    CHECK(stage_atlas("scene", owners, 1, delta, {true}, good, staged));
    CHECK(good.at(17).record().applied_revision == 3);
    CHECK(staged.at(17).record().previous && staged.at(17).record().applied_revision == 4);
    CHECK(staged.at(18).record().applied_revision == 3);
    CHECK(!stage_atlas("other", owners, 1, delta, {true}, good, staged));
  });
  test("acknowledged atlas bindings cannot mask stale owner manifests", [] {
    ll125::AtlasPage page;
    page.width = page.height = 1;
    page.color = {8, 2, 0.5f};
    std::vector<uint8_t> bytes;
    CHECK(ll125::encode_atlas(page, bytes));
    const auto hash = ll125::atlas_hash(bytes);
    ll125::BakeDelta initial;
    initial.generation = 3;
    initial.pages.emplace(hash, bytes);
    const std::vector<ll125::BakeOwner> owners{{17, 0, {hash, 7, 8, 9, 10}}};
    CHECK(ll125::encode_binding(owners.front().binding, initial.bindings[17]));

    AtlasHistory confirmed;
    CHECK(stage_atlas("scene", owners, 2, initial, {true}, {}, confirmed));
    if (!confirmed.count(17)) return;
    AtlasHistory staged = confirmed;
    ll125::BakeDelta reuse;
    reuse.generation = 4;
    CHECK(stage_atlas("scene", owners, 2, reuse, {true}, confirmed, staged));
    for (auto field : {&ll125::AtlasBinding::page, &ll125::AtlasBinding::geometry,
                       &ll125::AtlasBinding::placement, &ll125::AtlasBinding::lighting}) {
      auto changed = owners;
      ++(changed.front().binding.*field);
      CHECK(!stage_atlas("scene", changed, 2, reuse, {true}, confirmed, staged));
    }
    auto changed = owners;
    ++changed.front().binding.texels_per_meter;
    CHECK(!stage_atlas("scene", changed, 2, reuse, {true}, confirmed, staged));
    changed = owners;
    changed.front().binding.st = {0.75f, 0.75f, 0.25f, 0.25f};
    CHECK(!stage_atlas("scene", changed, 2, reuse, {true}, confirmed, staged));
    changed = owners;
    changed.front().page = 1;
    CHECK(!stage_atlas("scene", changed, 2, reuse, {true}, confirmed, staged));

    auto malformed = initial;
    malformed.generation = 4;
    malformed.pages.clear();
    malformed.bindings[17].pop_back();
    CHECK(!stage_atlas("scene", owners, 2, malformed, {true}, confirmed, staged));
    CHECK(staged.count(17) == 1);
    if (staged.count(17)) CHECK(staged.at(17).record().applied_revision == 3);
  });
}
