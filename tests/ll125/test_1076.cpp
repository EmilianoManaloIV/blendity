// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/blockout_object.h"
#include "../../src/scene/reference_apply.h"
#include "../../src/core/json.h"
#include "../../src/editor/ll125/ll125_bake_adapter.h"
#include "../../src/editor/ll125/ll125_pages.h"
#include "../../src/editor/ll125/ll125_charts.h"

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
  test("1563: only verified same-island folds without a shared lightmap sample survive", [] {
    ChartCorner a{{0,0,0}, {}, "room", 0}, b{{1,0,0}, {}, "room", 1};
    ChartCorner c{{0,1,0}, {}, "room", 2}, d{{0,-1,0}, {}, "room", 3};
    std::vector<ChartCorner> corners{a,b,c,b,a,d};
    std::vector<Vec2> uv{{.25f,.25f},{.75f,.25f},{.25f,.75f},{.75f,.25f},{.25f,.25f},{.4f,.25001f}};
    CHECK(prepare_charts(corners, uv, 16, 16, 1).error == "overlap");
    CHECK(verify_baked_charts(corners, uv, 16, 16, 1).error.empty());
    for (int i = 3; i < 6; ++i) corners[i].owner = "other";
    CHECK(verify_baked_charts(corners, uv, 16, 16, 1).error == "overlap");
    corners = {a,b,c,b,a,d};
    uv.back().y = .35f;
    CHECK(verify_baked_charts(corners, uv, 16, 16, 1).error == "overlap");
    for (auto &p : uv) p.y += .03124f;
    uv.back().y = .28127f;
    CHECK(verify_baked_charts(corners, uv, 16, 16, 1).error == "overlap");
  });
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

  test("Explicit bake import validates the scene and retries until the matching receiver confirms", [] {
    Scene scene;
    auto *wall = scene.create("Wall");
    auto mesh = std::make_shared<Mesh>();
    mesh->add_vert({0, 0, 0});
    mesh->add_vert({1, 0, 0});
    mesh->add_vert({0, 1, 0});
    mesh->add_face({0, 1, 2});
    mesh->touch();
    wall->add<MeshFilter>()->mesh = mesh;
    wall->add<MeshRenderer>()->contribute_gi = true;
    LightingData data;
    data.scene_key = 123;
    data.pages.resize(1);
    data.pages[0].width = data.pages[0].height = 16;
    data.pages[0].texels.assign(256, Vec3(2, 0, 0));
    auto &entry = data.entries[wall->id];
    entry.hash = lightmap_content_hash(*mesh, wall->world_matrix());
    entry.tri_uv = {{.25f, .25f}, {.75f, .25f}, {.25f, .75f}};
    BakeRequest request;
    request.ready = request.static_gi = request.uv2 = request.current = true;
    request.atlas = request.shader = request.composition = true;
    const Binding binding{"peer", "room", "s1"};
    Offer offer{true, true, binding.peer, {}, {{"atlas", 1}, {"transport", 1}}};
    BakeAdapter bake;
    TransferQueue tx(binding), rx(binding);
    auto submit = [&] { return bake.submit(scene, data, request, 16, 2, binding, offer, tx); };
    CHECK(!submit().empty());  // No acknowledgement capability.
    offer.features["ack"] = 1;
    request.protected_bake = true;
    CHECK(!submit().empty());
    request.protected_bake = false;
    entry.hash ^= 1;
    CHECK(!submit().empty());
    entry.hash ^= 1;
    entry.tri_uv[2].y = .25f;
    CHECK(!submit().empty());  // Collapsed UV chart.
    entry.tri_uv[2].y = .75f;
    TransferQueue tiny(binding, {32, 1, 32});
    CHECK(!bake.submit(scene, data, request, 16, 2, binding, offer, tiny).empty());
    CHECK(!tiny.depth() && !tx.depth() && !bake.pending());

    auto receive = [&](uint64_t placement = 0) {
      TransferChunk chunk;
      std::string bytes;
      CHECK(tx.peek(chunk));
      CHECK(chunk.cursor.key == "atlas" && chunk.cursor.revision == bake.pending());
      CHECK(rx.receive(chunk, bytes));
      CHECK(tx.advance(chunk));
      const auto lf = bytes.find('\n');
      CHECK(lf != std::string::npos);
      if (lf == std::string::npos) return Json{};
      JsonParser parser{bytes.data(), bytes.data() + lf};
      const auto line = parser.value();
      CHECK(parser.ok && line["t"].str == "ll125_atlas");
      CHECK(line["revision"].str == std::to_string(bake.pending()));
      CHECK(line["session"].str == binding.session);
      const auto &body = line["body"];
      if (body["pages"].size()) {
        CHECK(bytes.compare(lf + 1, 4, "BAP1") == 0);
        CHECK(bytes.find("BAB1", lf + 1) != std::string::npos);
      }
      if (body["corners"].size()) {
        const auto owner = std::to_string(placement ? placement : wall->id);
        CHECK(body["corners"][0]["owner"].str == owner);
        CHECK(body["bindings"][0]["owner"].str == owner);
        CHECK(body["corners"][0]["size"].integer() == 84);
        const size_t start = lf + 1 + body["pages"][0]["size"].integer(0) + 56;
        CHECK(bytes.size() == start + 84);
        const auto &rm = mesh->render_mesh();
        for (size_t i = 0; i < 3 && bytes.size() == start + 84; ++i) {
          const auto offset = start + i * 28;
          CHECK(uint8_t(bytes[offset + 4]) == rm.tri_corner[i]);
          // Little-endian IEEE .25 = 0x3e800000 and .75 = 0x3f400000.
          CHECK(bytes.compare(offset + 20, 4, i == 1 ? "\0\0\x40\x3f" : "\0\0\x80\x3e", 4) == 0);
          CHECK(bytes.compare(offset + 24, 4, i == 2 ? "\0\0\x40\x3f" : "\0\0\x80\x3e", 4) == 0);
        }
      }
      return body;
    };
    CHECK(submit().empty());
    const auto first = bake.pending();
    CHECK(first != 0);
    const auto body = receive();
    CHECK(body["pages"].size() == 1 && body["bindings"].size() == 1);
    CHECK(body["corners"].size() == 1);
    CHECK(body["bindings"][0]["owner"].str == std::to_string(wall->id));
    CHECK(bake.receipt(first, false));
    CHECK(!bake.pending());
    CHECK(submit().empty());
    const auto retry = bake.pending();
    CHECK(retry > first && !bake.receipt(first, true));
    const auto retried = receive();
    CHECK(retried["pages"].size() == 1 && retried["corners"].size() == 1);
    CHECK(bake.receipt(retry, true));
    CHECK(submit().empty() && !tx.depth() && !bake.pending());

    data.pages[0].texels[0].x = 4;
    CHECK(submit().empty());
    const auto changed = receive();
    CHECK(changed["pages"].size() == 1 && changed["corners"].size() == 0);
    CHECK(bake.receipt(bake.pending(), true));
    data.pages[0].texels[0].x = 5;
    CHECK(submit().empty());
    const auto dirty = bake.pending();
    CHECK(dirty > retry);
    CHECK(bake.submit(scene, {}, request, 16, 2, binding, offer, tx).empty());
    CHECK(bake.pending() > dirty && !bake.receipt(dirty, true));
    const auto clear = receive();
    CHECK(clear["pages"].size() == 0 && clear["bindings"].size() == 0);
    CHECK(clear["clears"].size() == 1 && clear["clears"][0].str == std::to_string(wall->id));
    CHECK(bake.receipt(bake.pending(), true));
    CHECK(!bake.pending());
    auto *original = scene.create("Converted wall");
    original->add<Blockout>();
    original->active = false;
    original->blockout_peer = wall->id;
    wall->blockout_peer = original->id;
    CHECK(submit().empty());
    CHECK(receive(original->id)["corners"].size() == 1);
    CHECK(bake.receipt(bake.pending(), true));
    original->add<reference_apply::Marker>();
    CHECK(!submit().empty() && !tx.depth());
    wall->blockout_peer = original->blockout_peer = 0;
    wall->add<reference_apply::Marker>();
    CHECK(!submit().empty() && !tx.depth());
  });
}
