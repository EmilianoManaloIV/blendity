// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_pages.h"

using namespace bl::ll125;

namespace {
LightingData bake_fixture() {
  LightingData data;
  Lightmap rgb;
  rgb.width = 1;
  rgb.height = 2;
  rgb.texels = {{2, 0, 0}, {0, 1, 0}};
  data.pages.push_back(rgb);
  return data;
}

BakeOwner baked_owner(uint64_t id, int page = 0) {
  return {id, page, {0, 11, 12, 13, 16, {1, 1, 0, 0}}};
}

AtlasPage received_page(const BakeDelta &d, uint64_t id) {
  AtlasPage page;
  AtlasBinding binding;
  CHECK(d.pages.size() == 1);
  auto it = d.bindings.find(id);
  CHECK(it != d.bindings.end());
  if (it == d.bindings.end() || d.pages.empty()) return page;
  CHECK(decode_binding(it->second, binding));
  CHECK(binding.page == d.pages.begin()->first);
  CHECK(decode_atlas(d.pages.begin()->second, binding.page, page));
  return page;
}
}  // namespace

void run_ll125_1076_tests() {
  test("Unity rebakes track color and light membership separately from UV edits", [] {
    auto source = bake_fixture();
    source.entries[7] = {11, 0, {{0, 0}, {1, 0}, {0, 1}}};
    source.light_modes[42] = 1;
    CHECK(source.link_page(0) == source.pages[0].serial);
    CHECK(source.link_page(1) == 0 && source.link_uv(7) == 0);
    auto rebake = source;
    CHECK(source.pages[0].serial != rebake.pages[0].serial);
    source.prepare_link_keys();
    rebake.prepare_link_keys();
    CHECK(source.link_page(0) == rebake.link_page(0));
    CHECK(source.link_uv(7) != 0 && source.link_uv(7) == rebake.link_uv(7));

    auto moved = source;
    moved.entries[7].tri_uv[1].x = 0.75f;
    moved.prepare_link_keys();
    CHECK(source.link_uv(7) != moved.link_uv(7));
    CHECK(source.link_page(0) == moved.link_page(0));

    auto changed = source;
    changed.pages[0].texels[0].x = 3;
    changed.prepare_link_keys();
    CHECK(source.link_page(0) != changed.link_page(0));
    CHECK(source.link_uv(7) == changed.link_uv(7));

    auto direct = source;
    direct.light_modes[42] = 2;
    direct.prepare_link_keys();
    CHECK(source.link_page(0) != direct.link_page(0));
    CHECK(source.link_uv(7) == direct.link_uv(7));
  });

  test("Live Link rebakes send only changed linear pages and affected owners", [] {
    auto data = bake_fixture();
    data.pages.push_back(data.pages.front());
    std::vector<BakeOwner> owners{baked_owner(7), baked_owner(8), baked_owner(9, 1)};
    BakeTransfer tx;
    BakeDelta d;
    CHECK(tx.prepare(data, owners, true, true, d));
    CHECK(d.bindings.size() == 3);
    const auto page = received_page(d, 7);
    CHECK(page.flags == 0);
    CHECK(page.color == std::vector<float>({2, 0, 0, 0, 1, 0}));
    CHECK(tx.confirm(d.generation));
    std::reverse(owners.begin(), owners.end());
    CHECK(tx.prepare(data, owners, true, true, d));
    CHECK(d.pages.empty() && d.bindings.empty() && d.clears.empty());
    CHECK(tx.confirm(d.generation));

    data.pages[0].texels[0].x = 4;
    CHECK(tx.prepare(data, owners, true, true, d));
    CHECK(d.bindings.size() == 2 && d.bindings.count(8) && !d.bindings.count(9));
    CHECK(received_page(d, 7).color == std::vector<float>({4, 0, 0, 0, 1, 0}));
    CHECK(tx.confirm(d.generation));
    owners.front().binding.placement++;
    CHECK(tx.prepare(data, owners, true, true, d));
    CHECK(d.pages.empty() && d.bindings.size() == 1 && d.bindings.count(9));
    CHECK(tx.confirm(d.generation));
    owners.pop_back();
    CHECK(tx.prepare(data, owners, true, true, d));
    CHECK(d.pages.empty() && d.bindings.empty() && d.clears == std::vector<uint64_t>{7});
  });

  test("Live Link uses available direction and shadow channels only for capable peers", [] {
    auto data = bake_fixture();
    data.light_modes = {{40, 4}, {70, 7}, {80, 2}};
    data.dir_pages = data.mask_pages = data.pages;
    auto &dir = data.dir_pages.front();
    dir.texels = {{0, 0, 1}, {0, 0, 0}};
    dir.alpha = {1, 0.5f};
    data.mask_pages.front().texels = {{0, 1, 1}, {1, 1, 1}};
    data.mask_pages.front().alpha = {1, 0.25f};
    for (bool direction : {false, true}) {
      for (bool mask : {false, true}) {
        BakeTransfer tx;
        BakeDelta d;
        CHECK(tx.prepare(data, {baked_owner(7)}, direction, mask, d));
        const auto page = received_page(d, 7);
        CHECK((page.flags & AtlasDirect) != 0);
        CHECK(bool(page.flags & AtlasDirection) == direction);
        CHECK(bool(page.flags & AtlasMask) == mask);
        if (direction)
          CHECK(page.direction == std::vector<float>({0.5f, 0.5f, 1, 1, 0.5f, 0.5f, 0.5f, 0.5f}));
        if (mask) {
          CHECK(page.lights[0] == 40 && page.lights[3] == 70);
          CHECK(page.mask == std::vector<float>({0, 1, 1, 1, 1, 1, 1, 0.25f}));
        }
      }
    }
    dir.alpha.clear();
    BakeTransfer loaded;
    BakeDelta d;
    CHECK(loaded.prepare(data, {baked_owner(7)}, true, false, d));
    CHECK(received_page(d, 7).direction.empty());
  });

  test("Invalid bake references and truncated planes leave the valid transfer confirmable", [] {
    auto data = bake_fixture();
    auto owner = baked_owner(7);
    BakeTransfer tx;
    BakeDelta d;
    CHECK(tx.prepare(data, {owner}, true, true, d));
    const auto initial = d.generation;
    CHECK(!tx.prepare(data, {owner, owner}, true, true, d));
    CHECK(!tx.prepare(data, {baked_owner(0)}, true, true, d));
    CHECK(!tx.prepare(data, {baked_owner(7, -1)}, true, true, d));
    CHECK(!tx.prepare(data, {baked_owner(7, 1)}, true, true, d));
    data.dir_pages = data.mask_pages = data.pages;
    data.mask_pages.front().texels.assign(2, Vec3(1.0f));
    data.light_modes[70] = 7;
    CHECK(!tx.prepare(data, {owner}, false, true, d));
    data.light_modes.clear();
    data.dir_pages.front().alpha = {1};
    data.light_modes[40] = 4;
    data.mask_pages.front().texels.clear();
    CHECK(!tx.prepare(data, {owner}, true, false, d));
    CHECK(!tx.prepare(data, {owner}, false, true, d));
    data.pages.front().texels.pop_back();
    CHECK(!tx.prepare(data, {owner}, false, false, d));
    CHECK(tx.confirm(initial));
    CHECK(tx.prepare(bake_fixture(), {owner}, true, true, d));
    CHECK(d.pages.empty() && d.bindings.empty() && d.clears.empty());
  });

  test("Live Link retries interrupted bakes and fences late confirmations after a clear", [] {
    auto data = bake_fixture();
    const auto owner = baked_owner(7);
    BakeTransfer tx;
    BakeDelta first, retry, clear, restored;
    CHECK(tx.prepare(data, {owner}, false, false, first));
    CHECK(tx.prepare(data, {owner}, false, false, retry));
    CHECK(retry.generation > first.generation);
    CHECK(retry.pages == first.pages && retry.bindings == first.bindings);
    CHECK(tx.prepare({}, {}, false, false, clear));
    CHECK(clear.generation > retry.generation && clear.clears == std::vector<uint64_t>{7});
    CHECK(!tx.confirm(retry.generation));
    CHECK(tx.confirm(clear.generation));
    CHECK(!tx.confirm(first.generation));
    CHECK(!tx.confirm(clear.generation));
    CHECK(tx.prepare(data, {owner}, false, false, restored));
    CHECK(restored.pages == first.pages && restored.bindings == first.bindings);
    CHECK(tx.confirm(restored.generation));

    // A lost clear acknowledgement may mean the peer already released its last page.
    CHECK(tx.prepare({}, {}, false, false, clear));
    CHECK(tx.prepare(data, {owner}, false, false, restored));
    CHECK(restored.pages == first.pages && restored.bindings == first.bindings);
    CHECK(!tx.confirm(clear.generation));
    CHECK(tx.confirm(restored.generation));
    BakeTransfer reconnect;
    CHECK(reconnect.prepare(data, {owner}, false, false, retry));
    CHECK(retry.pages == first.pages && retry.bindings == first.bindings);
  });
}
