// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include <algorithm>
#include <cstring>
#include "../src/core/json.h"
#include "../src/editor/ll125/ll125_bake_adapter.h"
#include "../src/scene/bake_revision.h"

using namespace bl::ll125;

void test_bake_revision() {
  test("A failed rebake keeps both renderers, their UV2 and the prior atlas together", [] {
    LightingData data;
    data.pages.resize(2);
    for (auto &page : data.pages) {
      page.width = page.height = 1;
      page.texels = {{2, 1, 0}};
    }
    data.pages[1].texels[0].x = 4;
    std::vector<BakeOwner> owners{{7, 0, {0, 11, 12, 13, 16, {.5f, .5f, .25f, .25f}}},
                                  {8, 0, {0, 21, 22, 13, 16}}, {9, 1, {0, 31, 32, 13, 16}}};
    BakeTransfer sender;
    BakeDelta delta;
    CHECK(sender.prepare(data, owners, false, false, delta, true));
    CHECK(delta.pages.size() == 2 && delta.bindings.size() == 3);
    CHECK(sender.confirm(delta.generation));

    bake_revision::Records corners;
    bake_revision::Owners expected;
    std::vector<uint64_t> direct;
    bake_revision::Snapshot view{delta.pages, delta.bindings, corners, delta.clears, direct};
    for (const auto &owner : owners) {
      auto &stream = corners[owner.owner];
      stream.resize(84);
      // LE float 1.0 for U of corner one and V of corner two.
      stream[50] = stream[82] = 128;
      stream[51] = stream[83] = 63;
      expected[owner.owner] = owner.binding;
      expected[owner.owner].page = delta.page_content.at(owner.page);
    }
    RevisionJournal journal("room");
    uint64_t active = 0;
    int calls = 0;
    bool accept = true;
    auto deliver = [&](uint64_t revision) {
      return bake_revision::apply(journal, {"room", revision, bake_revision::content_id(view)},
                                  view, expected, [&](const RecoveryRecord &next) {
        ++calls;
        if (!accept) return false;
        active = next.confirmed.revision;
        return true;
      });
    };
    CHECK(deliver(1) == RevisionResult::Applied);
    CHECK(deliver(1) == RevisionResult::Replay);
    data.pages[1].texels[0].x = 6;
    CHECK(sender.prepare(data, owners, false, false, delta, true));
    CHECK(delta.pages.size() == 2 && delta.bindings.size() == 3);
    const auto changed = delta.page_content.at(1);
    CHECK(deliver(2) == RevisionResult::Invalid);
    expected[9].page = changed;
    auto page = delta.pages.extract(changed);
    CHECK(deliver(2) == RevisionResult::Invalid);
    delta.pages.insert(std::move(page));
    delta.pages.at(changed).back() ^= 1;
    CHECK(deliver(2) == RevisionResult::Invalid);
    delta.pages.at(changed).back() ^= 1;
    const auto original_id = bake_revision::content_id(view);
    auto &uv = corners[7];
    const auto last = uv.back();
    uv.pop_back();
    CHECK(deliver(2) == RevisionResult::Invalid);
    uv.push_back(last);
    // The same three valid corners in another order cannot reuse the original receipt.
    std::swap_ranges(uv.begin(), uv.begin() + 28, uv.begin() + 28);
    CHECK(bake_revision::apply(journal, {"room", 2, original_id}, view, expected,
                               [&](const RecoveryRecord &) { ++calls; return true; }) == RevisionResult::Invalid);
    std::swap_ranges(uv.begin(), uv.begin() + 28, uv.begin() + 28);
    CHECK(bake_revision::content_id(view) == original_id && calls == 1);
    corners[7][51] = 127;
    CHECK(deliver(2) == RevisionResult::Invalid);
    corners[7][51] = 63;
    expected[7].st[2] = 0;
    CHECK(deliver(2) == RevisionResult::Invalid);
    expected[7].st[2] = .25f;
    CHECK(calls == 1 && active == 1);
    accept = false;
    CHECK(deliver(2) == RevisionResult::Failed);
    CHECK(active == 1 && journal.record() && journal.record()->confirmed.revision == 1);
    accept = true;
    CHECK(deliver(2) == RevisionResult::Applied);
    CHECK(deliver(1) == RevisionResult::Stale);
    CHECK(active == 2 && sender.confirm(delta.generation));
    CHECK(sender.prepare({}, {}, false, false, delta, true));
    expected.clear();
    corners.clear();
    CHECK(bake_revision::content_id(view) == "12385267693019846912");
    CHECK(delta.clears.size() == 3 && deliver(3) == RevisionResult::Applied);
  });

  test("Atlas receipts update the visible status and preserve page details, UV2 and assignments", [] {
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
    Offer offer{true, true, binding.peer, {}, {{"atlas", 1}, {"transport", 1}, {"ack", 1}, {"bake127", 1}}};
    BakeAdapter adapter;
    TransferQueue tx(binding), rx(binding);
    auto submit = [&] { return adapter.submit(scene, data, request, 16, 2, binding, offer, tx); };
    std::string previous;
    for (int i = 0; i < 2; ++i) {
      data.pages[0].texels[0].x += 1;
      CHECK(submit().empty());
      TransferChunk chunk;
      std::string bytes;
      CHECK(tx.peek(chunk) && rx.receive(chunk, bytes) && tx.advance(chunk));
      auto lf = bytes.find('\n');
      CHECK(lf != std::string::npos);
      if (lf == std::string::npos) return;
      JsonParser parser{bytes.data(), bytes.data() + lf};
      const auto line = parser.value();
      const auto &body = line["body"];
      CHECK(parser.ok && body["pages"].size() == 1 && body["bindings"].size() == 1);
      CHECK(body["corners"][0]["size"].integer() == 84);
      CHECK(!body["bake127"].str.empty() && body["bake127"].str != previous);
      previous = body["bake127"].str;
      const auto revision = adapter.pending();
      const auto queued = adapter.last_export();
      const auto header = "Last atlas " + std::to_string(revision);
      const auto details = queued.find('\n');
      CHECK(queued.substr(0, details) == header + " queued");
      CHECK(queued.find("\nTransfer payload") != std::string::npos);
      if (details == std::string::npos) return;
      CHECK(!adapter.receipt(revision - 1, false) && adapter.last_export() == queued);
      CHECK(adapter.receipt(revision, true));
      const auto applied = header + " applied" + queued.substr(details);
      CHECK(adapter.last_export() == applied);
      CHECK(!adapter.receipt(revision, false) && adapter.last_export() == applied);
    }
    CHECK(submit().empty() && !tx.depth());
    for (bool cancel : {false, true}) {
      data.pages[0].texels[0].x += 1;
      CHECK(submit().empty() && adapter.pending());
      const auto revision = adapter.pending();
      const auto queued = adapter.last_export();
      if (cancel) {
        adapter.check_pending(tx, [](uint64_t) { return false; });
      } else {
        TransferChunk sent;
        CHECK(tx.peek(sent) && tx.advance(sent));
        CHECK(adapter.receipt(revision, false));
      }
      CHECK(!adapter.pending() && !tx.depth());
      const auto details = queued.find('\n');
      CHECK(details != std::string::npos);
      if (details == std::string::npos) return;
      CHECK(adapter.last_export() == "Last atlas " + std::to_string(revision) +
            " rejected or cancelled" + queued.substr(details));
    }
    data.pages.clear();
    CHECK(!submit().empty() && !tx.depth() && !adapter.pending());
  });

  test("Moving one renderer resends a shared page only for complete bake transfers", [] {
    LightingData data;
    data.pages.resize(1);
    data.pages[0].width = data.pages[0].height = 1;
    data.pages[0].texels = {{1, 2, 3}};
    for (bool complete : {false, true}) {
      std::vector<BakeOwner> owners{{7, 0, {0, 11, 12, 13, 16}}, {8, 0, {0, 21, 22, 13, 16}}};
      BakeTransfer sender;
      BakeDelta first, moved, retry;
      CHECK(sender.prepare(data, owners, false, false, first, complete));
      CHECK(first.pages.size() == 1 && first.bindings.size() == 2 && sender.confirm(first.generation));
      owners[0].binding.st = {.5f, .5f, .25f, .25f};
      CHECK(sender.prepare(data, owners, false, false, moved, complete));
      CHECK(complete ? moved.pages == first.pages : moved.pages.empty());
      CHECK(moved.bindings.count(7) && moved.bindings.count(8) == (complete ? 1u : 0u));
      CHECK(sender.prepare(data, owners, false, false, retry, complete));
      CHECK(retry.pages == moved.pages && retry.bindings == moved.bindings);
      CHECK(!sender.confirm(moved.generation) && sender.confirm(retry.generation));
    }
  });

  // 1614. Check the serialized words against both the scene and the
  // existing binary placement field. Older peers still receive BAB1 alone.
  test("1614 A rotated rail transfers its baked placement without rounding or changing BAB1", [] {
    for (bool complete : {true, false}) {
      Scene scene;
      auto *rail = scene.create("Rail");
      auto *lamp = scene.create("Rail lights");
      lamp->add<Light>()->mode = 2;
      lamp->add<ArrayModifier>()->count = 2;
      rail->set_local_position({-3.5f, 1.71f, 2.28f});
      rail->set_local_euler({-26.565f, 0, 0});
      rail->set_local_scale({.105f, .12f, 2.93f});
      auto mesh = std::make_shared<Mesh>();
      mesh->add_vert({0, 0, 0});
      mesh->add_vert({1, 0, 0});
      mesh->add_vert({0, 1, 0});
      mesh->add_face({0, 1, 2});
      mesh->touch();
      rail->add<MeshFilter>()->mesh = mesh;
      rail->add<MeshRenderer>()->contribute_gi = true;
      LightingData data;
      data.scene_key = 123;
      data.pages.resize(1);
      data.pages[0].width = data.pages[0].height = 16;
      data.pages[0].texels.assign(256, Vec3(2, 0, 0));
      const auto source = rail->world_matrix();
      auto &entry = data.entries[rail->id];
      entry.hash = lightmap_content_hash(*mesh, source);
      data.light_modes[lamp->id] = 2;
      data.light_modes[LightBakeKeys(scene).key(lamp->id, 1)] = 2;
      entry.tri_uv = {{.25f, .25f}, {.75f, .25f}, {.25f, .75f}};
      BakeRequest request;
      request.ready = request.static_gi = request.uv2 = request.current = true;
      request.atlas = request.shader = request.composition = true;
      const Binding binding{"peer", "room", "s1"};
      Offer offer{true, true, binding.peer, {}, {{"atlas", 1}, {"transport", 1}, {"ack", 1}}};
      if (complete) offer.features["bake127"] = 1;
      BakeAdapter adapter;
      TransferQueue tx(binding), rx(binding);
      CHECK(adapter.submit(scene, data, request, 16, 2, binding, offer, tx).empty());
      TransferChunk chunk;
      std::string bytes;
      CHECK(tx.peek(chunk) && rx.receive(chunk, bytes) && tx.advance(chunk));
      const auto lf = bytes.find('\n');
      CHECK(lf != std::string::npos);
      if (lf == std::string::npos) return;
      JsonParser parser{bytes.data(), bytes.data() + lf};
      const auto line = parser.value();
      const auto &body = line["body"];
      CHECK(parser.ok && body["bindings"].size() == 1 && body["pages"].size() == 1);
      const auto &record = body["bindings"][0];
      CHECK(body["directLights"].size() == 1 && body["directLights"][0].str == std::to_string(lamp->id));
      CHECK(record["owner"].str == std::to_string(rail->id) && record["size"].integer() == 56);
      const auto &words = record["worldBits"];
      CHECK(complete ? words.size() == 16 : words.type == Json::Null);
      if (complete) {
        for (int i = 0; i < 16; ++i) {
          uint32_t expected;
          std::memcpy(&expected, &source.m[i], sizeof(expected));
          CHECK(words[i].number(-1) == double(expected));
        }
      }
      const auto offset = lf + 1 + body["pages"][0]["size"].integer();
      CHECK(offset + 56 <= bytes.size() && bytes.compare(offset, 4, "BAB1") == 0);
      if (offset + 56 > bytes.size()) return;
      uint64_t placement = 0;
      for (int i = 0; i < 8; ++i)
        placement |= uint64_t(uint8_t(bytes[offset + 20 + i])) << (8 * i);
      CHECK(placement == lightmap_placed_hash(1, source));
    }
  });

  // 1614. A large scene stays within the receiver's header cap even when
  // all transforms are distinct. Keep the geometry under the corner limit.
  test("1614 Eight thousand cubes fit the atlas header and retain all baked assignments", [] {
    constexpr int cubes = 8000;
    constexpr int side = 1024;
    Scene scene;
    auto mesh = primitives::cube();
    CHECK(mesh->render_mesh().indices.size() == 36);
    LightingData data;
    data.scene_key = 123;
    data.pages.resize(1);
    auto &page = data.pages[0];
    page.width = page.height = side;
    page.texels.assign(side * side, Vec3(2, 0, 0));
    for (int i = 0; i < cubes; ++i) {
      auto *cube = scene.create("Cube " + std::to_string(i));
      cube->set_local_position({float(i % 100) * 2, 1, float(i / 100) * 2});
      cube->set_local_euler({-26.565f, 35, 12});
      cube->set_local_scale({.105f, .12f, 2.93f});
      cube->add<MeshFilter>()->mesh = mesh;
      cube->add<MeshRenderer>()->contribute_gi = true;
      auto &entry = data.entries[cube->id];
      entry.hash = lightmap_content_hash(*mesh, cube->world_matrix());
      // The 96,000 triangles fit in 320 columns of separate 3-texel cells.
      for (int face = 0; face < 12; ++face) {
        int index = i * 12 + face;
        float u = float(3 * (index % 320) + 1) / side;
        float v = float(3 * (index / 320) + 1) / side;
        entry.tri_uv.insert(entry.tri_uv.end(), {{u, v}, {u + 1.f / side, v}, {u, v + 1.f / side}});
      }
    }
    BakeRequest request;
    request.ready = request.static_gi = request.uv2 = request.current = true;
    request.atlas = request.shader = request.composition = true;
    const Binding binding{"peer", "room", "s1"};
    Offer offer{true, true, binding.peer, {}, {{"atlas", 1}, {"transport", 1}, {"ack", 1}, {"bake127", 1}}};
    BakeAdapter adapter;
    TransferQueue tx(binding), rx(binding);
    CHECK(adapter.submit(scene, data, request, 16, 0, binding, offer, tx).empty());
    std::string bytes;
    while (tx.depth()) {
      TransferChunk chunk;
      bool ok = tx.peek(chunk) && rx.receive(chunk, bytes) && tx.advance(chunk);
      CHECK(ok);
      if (!ok) return;
    }
    const auto lf = bytes.find('\n');
    CHECK(lf < (1u << 20));
    if (lf == std::string::npos) return;
    JsonParser parser{bytes.data(), bytes.data() + lf};
    const auto line = parser.value();
    const auto &body = line["body"];
    CHECK(parser.ok && !body["bake127"].str.empty());
    CHECK(body["bindings"].size() == cubes && body["corners"].size() == cubes);
    CHECK(body["pages"].size() == 1);
    const auto &records = body["bindings"].arr;
    const auto proofs = std::count_if(records.begin(), records.end(), [](const Json &record) {
      return record["worldBits"].type != Json::Null;
    });
    CHECK(proofs == 0 || proofs == cubes);
    CHECK(bytes.size() == lf + 1 + 48 + side * side * 12 + cubes * (56 + 36 * 28));
  });

  test("1615 Reopening a native bake restores the exact Live Link reflection", [] {
    using namespace bl::artist126::probes;
    Editor ed;
    r35_open(ed);
    ed.command("lighting mode manual");
    auto *floor = r35_add(ed, "Plane", "Floor", {}, Vec3(1), Vec3(.3f));
    const auto texture = fs::join(test_dir(), "probe1615.png");
    uint32_t pixels[4] = {0xff773300, 0xff442200, 0xff773300, 0xff442200};
    CHECK(write_png(texture, pixels, 2, 2, 2));
    floor->mesh_renderer()->materials.front()->base_map.path = texture;
    auto *probe = ed.scene().create("Conservatory");
    probe->add<ReflectionProbeComponent>()->resolution = 16;
    probe->set_world_position({0, 1, 0});
    const uint64_t id = probe->id;
    ed.commit_change("Place a reflection probe");
    ed.command("save Reflection1615");
    const auto path = ed.scene().path;
    CHECK(!path.empty());
    if (path.empty()) return;
    r35_bake(ed);
    ed.command("save");
    CHECK(ed.linked_reflections().count(id) == 1);
    if (!ed.linked_reflections().count(id)) return;
    const auto directory = fs::join(fs::parent(path), fs::stem(path));
    const auto proof = fs::join(directory, "ReflectionLinks.bin");
    const auto cube = fs::join(directory, "ReflectionProbes.bin");
    std::string stored, original;
    CHECK(fs::read_file(proof, stored) && stored.size() == 32);
    CHECK(fs::read_file(cube, original) && !original.empty());
    if (stored.size() != 32 || original.empty()) return;
    auto transfer = [&]() {
      auto *owner = ed.scene().find(id);
      const auto &captures = ed.linked_reflections();
      const auto found = captures.find(id);
      if (!owner || found == captures.end()) return std::string();
      auto start = begin_reflection_capture(*owner, ed.linked_probe_key(true));
      if (!start) return std::string();
      auto packet = reflection_probe_transfer(start->placement, start->scene_key, 2, &found->second);
      return packet.local_recapture ? std::string() : packet.body;
    };
    const auto expected = transfer();
    CHECK(!expected.empty());
    invalidate_material_textures();
    CHECK(ed.open_scene_for_test(path));
    CHECK(transfer() == expected);
    std::string roundtrip;
    CHECK(fs::read_file(cube, roundtrip) && original == roundtrip);
    auto fallback = [&]() {
      CHECK(ed.open_scene_for_test(path));
      CHECK(ed.linked_reflections().empty());
      CHECK(ed.reflection_probe_bakes_for_test().count(id) == 1);
    };
    CHECK(fs::remove_file(proof));
    fallback();
    std::string bad = stored;
    bad.back() ^= 1;
    for (const auto &bytes : {stored.substr(0, 31), bad, std::string(5000, 'X')}) {
      CHECK(fs::write_file(proof, bytes));
      fallback();
    }
    CHECK(fs::write_file(proof, stored));
    std::string error;
    std::map<uint64_t, ReflectionProbeBake> bakes;
    CHECK(load_reflection_probe_bakes(cube, bakes, error) && bakes.count(id));
    if (!bakes.count(id)) return;
    bakes.at(id).faces[2][0].x += 1;
    CHECK(save_reflection_probe_bakes(cube, bakes, error));
    fallback();
    CHECK(fs::write_file(cube, original));
    CHECK(ed.open_scene_for_test(path));
    CHECK(transfer() == expected);
    auto edit = [&](float change) {
      ed.scene().find_by_name("Directional Light")->get<Light>()->intensity += change;
      ed.commit_change("Adjust the lighting");
      ed.command("save");
    };
    edit(1);
    fallback();
    edit(-1);
    CHECK(ed.open_scene_for_test(path));
    CHECK(transfer() == expected);
    pixels[0] = 0xff1122ff;
    CHECK(write_png(texture, pixels, 2, 2, 2));
    texture_cache_clear();
    invalidate_material_textures();
    fallback();
  });

  test("1615 Saved provenance belongs only to its native cube and original placement", [] {
    using namespace bl::artist126::probes;
    Scene scene;
    auto *probe = scene.create("Mirror");
    probe->add<ReflectionProbeComponent>()->resolution = 16;
    auto start = begin_reflection_capture(*probe, 10);
    CHECK(start.has_value());
    if (!start) return;
    ReflectionProbeBake bake;
    bake.size = 16;
    bake.capture_eye = probe->world_position();
    bake.capture_near = start->placement.near_clip;
    bake.capture_far = start->placement.far_clip;
    bake.has_capture = true;
    for (auto &face : bake.faces) face.assign(256, Vec3(.25f));
    std::map<uint64_t, ReflectionCapture> captures;
    const auto path = fs::join(test_dir(), "Standalone1615.bin");
    auto legacy = finish_reflection_capture(*start, bake);
    CHECK(legacy && !legacy->proof());
    if (!legacy) return;
    captures.emplace(probe->id, *legacy);
    CHECK(save_reflection_proofs(path, captures) && !fs::exists(path));
    start->persistent_key = 77;
    auto fresh = finish_reflection_capture(*start, bake);
    CHECK(fresh && fresh->proof());
    if (!fresh) return;
    captures.at(probe->id) = *fresh;
    CHECK(save_reflection_proofs(path, captures));
    CHECK(save_reflection_proofs(path, captures));
    std::map<uint64_t, ReflectionProbeBake> bakes{{probe->id, bake}};
    auto restore = [&](uint64_t key) {
      return restore_reflection_proofs(path, scene, bakes, 11, key);
    };
    CHECK(restore(77).count(probe->id) == 1);
    CHECK(restore(78).empty());
    bakes.at(probe->id).from_unity = true;
    CHECK(restore(77).empty());
    bakes.at(probe->id).from_unity = false;
    bakes.at(probe->id).has_capture = false;
    CHECK(restore(77).empty());
    bakes.at(probe->id).has_capture = true;
    probe->get<ReflectionProbeComponent>()->box_size.x += 1;
    CHECK(restore(77).empty());
    probe->get<ReflectionProbeComponent>()->box_size.x -= 1;
    probe->set_world_position({1, 0, 0});
    CHECK(restore(77).empty());
    CHECK(save_reflection_proofs(path, {}) && !fs::exists(path));
  });

  test("1615 Save As retains each verified reflection after reopening a clean scene", [] {
    Editor ed;
    r35_open(ed);
    ed.command("lighting mode manual");
    r35_add(ed, "Plane", "Floor", {}, Vec3(1), Vec3(.3f));
    std::vector<uint64_t> ids;
    for (int i = 0; i < 2; ++i) {
      auto *probe = ed.scene().create(i == 0 ? "West" : "East");
      probe->add<ReflectionProbeComponent>()->resolution = 16;
      probe->set_world_position({float(i * 2 - 1), 1, 0});
      ids.push_back(probe->id);
    }
    ed.commit_change("Place two reflection probes");
    ed.command("save ReflectionEmpty1615");
    const auto empty_path = ed.scene().path;
    ed.command("save ReflectionPair1615");
    const auto original = ed.scene().path;
    CHECK(!original.empty());
    if (original.empty()) return;
    r35_bake(ed);
    ed.command("save");
    CHECK(ed.open_scene_for_test(original));
    CHECK(ed.linked_reflections().size() == ids.size());
    if (ed.linked_reflections().size() != ids.size()) return;
    ed.command("save ReflectionCopy1615");
    const auto copy = ed.scene().path;
    CHECK(!copy.empty() && copy != original);
    if (copy.empty() || copy == original) return;
    const auto directory = fs::join(fs::parent(copy), fs::stem(copy));
    CHECK(fs::exists(fs::join(directory, "ReflectionProbes.bin")));
    CHECK(fs::exists(fs::join(directory, "ReflectionLinks.bin")));
    CHECK(ed.open_scene_for_test(copy));
    for (auto id : ids) {
      CHECK(ed.reflection_probe_bakes_for_test().count(id) == 1);
      CHECK(ed.linked_reflections().count(id) == 1);
    }
    auto *west = ed.scene().find(ids.front());
    CHECK(west != nullptr);
    if (!west) return;
    west->set_world_position({-2, 1, 0});
    ed.commit_change("Move the west probe");
    ed.command("save");
    CHECK(ed.open_scene_for_test(copy));
    CHECK(ed.linked_reflections().count(ids.front()) == 0);
    CHECK(ed.linked_reflections().count(ids.back()) == 1);
    CHECK(ed.open_scene_for_test(original));
    CHECK(ed.linked_reflections().size() == ids.size());
    CHECK(ed.open_scene_for_test(empty_path));
    CHECK(ed.reflection_probe_bakes_for_test().empty());
    ed.command("save ReflectionCopy1615");
    CHECK(ed.scene().path == copy);
    CHECK(!fs::exists(fs::join(directory, "ReflectionProbes.bin")));
    CHECK(!fs::exists(fs::join(directory, "ReflectionLinks.bin")));
    CHECK(ed.open_scene_for_test(copy));
    CHECK(ed.linked_reflections().empty());
  });
}
