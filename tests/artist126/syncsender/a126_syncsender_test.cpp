// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/syncsender/a126_syncsender.h"
#include "../../../src/editor/artist126/syncsender/a126_syncsender_snapshot.h"
#include "../../../src/editor/artist126/syncsender/a126_syncsender_surfaces.h"

#include <memory>

namespace {
namespace identity = bl::artist126::identity;
namespace sender = bl::artist126::syncsender;

const identity::Scope scope{"project-a", "main", "scene-a"};
const ll125::Binding binding{"receiver-a", "scene-a", "session-a"};

std::string hello(const ll125::Binding &peer, const std::string &code, const std::string &features,
                  const std::string &state = "ready", bool png = false) {
  JsonWriter w;
  w.obj().key("t").str("client").key("ll125").str("1|" + peer.peer + "|" + state + "|" + features);
  if (!code.empty()) w.key("pair126").str(code);
  if (png) w.key("png126").boolean(true);
  return w.end().out;
}

Mesh snapshot_triangle() {
  Mesh mesh;
  mesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  mesh.face_offsets = {0, 3};
  mesh.corner_verts = {0, 1, 2};
  mesh.uvs = {{0, 0}, {1, 0}, {0, 1}};
  mesh.face_material = {0};
  return mesh;
}

// A GLB fixture with the exporter's primitive metadata and an empty BIN chunk.
std::string surface_glb(std::string json) {
  while (json.size() % 4) json.push_back(' ');
  std::string glb = "glTF";
  auto append_word = [&](uint32_t value) {
    for (unsigned byte = 0; byte < 4; ++byte)
      glb.push_back(char((value >> (8 * byte)) & 0xff));
  };
  append_word(2);
  append_word(uint32_t(28 + json.size()));
  append_word(uint32_t(json.size()));
  glb += "JSON" + json;
  append_word(0);
  glb.append("BIN\0", 4);
  return glb;
}

Json read(const std::string &line) {
  JsonParser reader{line.data(), line.data() + line.size()};
  auto value = reader.value();
  CHECK(reader.ok && reader.p == reader.e && value.type == Json::Obj);
  return value;
}

void check_scope(const Json &line, const ll125::Binding &peer) {
  CHECK(line["project"].str == scope.project);
  CHECK(line["branch"].str == scope.branch);
  CHECK(line["scene"].str == scope.scene);
  CHECK(line["peer"].str == peer.peer);
  CHECK(line["session"].str == peer.session);
}

std::optional<identity::Envelope> revision(const Json &line) {
  const auto &fields = line["revision126"];
  JsonWriter w;
  w.obj();
  for (const auto &[key, value] : fields.obj) {
    CHECK(value.type == Json::Str);
    w.key(key.c_str()).str(value.str);
  }
  return identity::decode(w.end().out);
}
}  // namespace

void test_a126_syncsender() {
  test("A late mismatched pairing stops broadcasts and edits delay matched snapshots", [] {
    using sender::Admission;
    const auto offer = hello(binding, sender::code(scope), "geometry126=1");
    CHECK(sender::admit({}, false, false, true) == Admission::Legacy);
    CHECK(sender::admit(R"({"t":"client"})", false, true, false) == Admission::Legacy);
    CHECK(sender::admit(offer, false, false, true) == Admission::Refuse);
    CHECK(sender::admit(offer, false, true, false) == Admission::Stop);
    CHECK(sender::admit(R"({"pair126":null})", false, true, true) == Admission::Stop);
    CHECK(sender::admit(offer, true, true, true) == Admission::Wait);
    CHECK(sender::admit(offer, true, false, true) == Admission::Wait);
    CHECK(sender::admit(offer, true, true, false) == Admission::Paired);
  });

  test("Live Link pairing requires the exact locally selected saved scope and ready binding", [] {
    const std::string code = "project-a/main/scene-a";
    const std::string features = "geometry126=1,recovery126=1";
    CHECK(sender::code(scope) == code);
    CHECK(sender::code({"project/a", "main", "scene-a"}).empty());
    CHECK(sender::pair(scope, binding, hello(binding, code, features)).has_value());
    CHECK(!sender::pair({}, binding, hello(binding, code, features)));
    CHECK(!sender::pair(scope, binding, hello(binding, "project-b/main/scene-a", features)));
    CHECK(!sender::pair(scope, binding, hello(binding, "project-a/feature/scene-a", features)));
    CHECK(!sender::pair(scope, binding, hello(binding, "project-a/main/scene-b", features)));
    CHECK(!sender::pair(scope, binding, hello(binding, "project-a/main/Scene-a", features)));
    CHECK(!sender::pair(scope, binding, hello(binding, code, features, "busy")));
    CHECK(!sender::pair(scope, {binding.peer, "scene-b", binding.session}, hello(binding, code, features)));
    CHECK(!sender::pair(scope, {binding.peer, binding.scene, ""}, hello(binding, code, features)));
    CHECK(!sender::pair(scope, {"receiver-b", binding.scene, binding.session}, hello(binding, code, features)));

    auto malformed = hello(binding, code, features);
    malformed.pop_back();
    CHECK(!sender::pair(scope, binding, malformed));
    CHECK(!sender::pair(scope, binding, malformed + R"(,"pair126":"other"})"));
    CHECK(!sender::pair(scope, binding, hello(binding, code, features) + std::string(512, ' ')));
  });

  test("An opted-in receiver negotiates supported lanes alongside exact legacy peers", [] {
    const std::string code = sender::code(scope);
    const ll125::Binding second{"receiver-b", "scene-a", "session-b"};
    const auto geometry = hello(binding, code, "geometry126=1,texture126=2");
    const auto texture = hello(second, code, "texture126=1,recovery126=1", "ready", true);
    const auto legacy = hello(second, {}, "geometry126=1,recovery126=1");
    CHECK(!sender::pair(scope, second, {}));
    CHECK(!sender::pair(scope, second, R"({"t":"client","app":"Unity"})"));
    CHECK(!sender::pair(scope, second, legacy));
    CHECK(!sender::pair(scope, second, hello(second, code, "geometry126=2,lighting126=1")));

    const auto a = sender::pair(scope, binding, geometry);
    const auto b = sender::pair(scope, second, texture);
    CHECK(a && b);
    if (!a || !b) return;
    CHECK(!a->png_only && b->png_only);
    CHECK(a->accepts(binding) && b->accepts(second));
    CHECK(!a->accepts(second) && !b->accepts(binding));
    CHECK(!a->accepts({binding.peer, binding.scene, "new-session"}));
    CHECK(!a->accepts({binding.peer, "another-scene", binding.session}));
    CHECK(ll125::check(ll125::parse_offer(geometry), "geometry126", 1).supported);
    CHECK(!ll125::check(ll125::parse_offer(geometry), "texture126", 1).supported);
    CHECK(!ll125::check(ll125::parse_offer(texture), "geometry126", 1).supported);
    CHECK(ll125::check(ll125::parse_offer(texture), "texture126", 1).supported);
    CHECK(!ll125::check(ll125::parse_offer(geometry), "recovery126", 1).supported);
    CHECK(ll125::check(ll125::parse_offer(texture), "recovery126", 1).supported);
  });

  test("A late pairing announcement names the new negotiated session", [] {
    const ll125::Binding late{binding.peer, binding.scene, "session-late"};
    CHECK(!sender::pair(scope, binding, {}));
    const auto offer = hello(late, sender::code(scope), "recovery126=1");
    const auto paired = sender::pair(scope, late, offer);
    CHECK(paired.has_value());
    if (!paired) return;
    const auto negotiated = read(ll125::session_line(ll125::parse_offer(offer), late));
    const auto announced = read(paired->announcement(""));
    CHECK(negotiated["t"].str == "ll125" && negotiated["ready"].b);
    CHECK(announced["t"].str == "sync126" && announced["mode"].str == "protect");
    CHECK(announced["scene"].str == negotiated["scene"].str);
    CHECK(announced["peer"].str == negotiated["peer"].str);
    CHECK(announced["session"].str == negotiated["session"].str);
    check_scope(announced, late);
    CHECK(!paired->accepts(binding));
  });

  test("Scoped preview and exact frames carry the same persisted mesh owner and map channel", [] {
    constexpr uint64_t preview_number = 9007199254740993ull;
    const identity::Target mesh{scope, "17", "mesh", {}};
    const identity::Target map{scope, "17", "map_6_oak-01_Base_Map", "material_oak-01"};
    for (const auto &target : {mesh, map}) {
      const bool is_mesh = target.component == "mesh";
      const std::string legacy = is_mesh ? R"({"t":"mesh","id":17,"topology":true,"verts":4,"bin":256})"
                                         : R"({"t":"texture","key":42,"format":"png","non_color":false,"bin":64})";
      for (auto op : {identity::Op::Preview, identity::Op::Final}) {
        const auto number = preview_number + (op == identity::Op::Final);
        auto scoped = legacy;
        sender::stamp(scoped, binding, identity::encode({target, number, op}));
        const auto transmitted = read(scoped);
        CHECK(transmitted["t"].str == (is_mesh ? "mesh" : "texture"));
        CHECK(transmitted["peer"].str == binding.peer && transmitted["session"].str == binding.session);
        CHECK(transmitted["bin"].integer() == (is_mesh ? 256 : 64));
        CHECK((is_mesh ? transmitted["id"] : transmitted["key"]).integer() == (is_mesh ? 17 : 42));
        const auto record = revision(transmitted);
        CHECK(record && record->op == op && record->revision == number);
        CHECK(record && record->target.scope == scope && record->target.object == "17");
        CHECK(record && record->target.component == target.component && record->target.asset == target.asset);
      }
      CHECK(read(legacy)["revision126"].type == Json::Null);
    }
  });

  test("A complete source inventory preserves large object IDs and maps deletion defaults safely", [] {
    auto paired = sender::pair(scope, binding, hello(binding, sender::code(scope), "recovery126=1"));
    CHECK(paired.has_value());
    if (!paired) return;
    constexpr uint64_t high = 9007199254740993ull;
    // Inventory owners must also survive numeric scene frames and journal replay.
    // Revisions travel as decimal strings and can exceed that safe integer range.
    constexpr uint64_t max_owner = 9007199254740991ull;
    const std::set<uint64_t> objects{max_owner, 42, 17};
    const std::pair<const char *, const char *> policies[] = {
        {"", "protect"}, {"protected", "protect"}, {"forgotten-policy", "protect"},
        {"restore", "automatic"}, {"two_way", "two_way"},
    };
    for (const auto &[saved, mode] : policies) {
      const auto line = read(paired->inventory(saved, high, objects));
      check_scope(line, binding);
      CHECK(line["t"].str == "inventory126" && line["mode"].str == mode);
      CHECK(line["revision"].type == Json::Str && line["revision"].str == "9007199254740993");
      CHECK(line["catalog126"].number() == 1);
      CHECK(line["retention_days"].number() == 7);
      CHECK(line["objects"].size() == 3);
      CHECK(line["objects"][0].str == "17" && line["objects"][1].str == "42");
      CHECK(line["objects"][2].str == "9007199254740991");
      CHECK(paired->inventory(saved, high, {high, 42, 17}).empty());
    }
    CHECK(paired->inventory("two_way", high, {1, max_owner, max_owner + 1}).empty());
    CHECK(paired->inventory("two_way", high, objects, -1).empty());

    const auto custom = read(paired->inventory("two_way", UINT64_MAX, {1}, 29));
    check_scope(custom, binding);
    CHECK(custom["t"].str == "inventory126" && custom["mode"].str == "two_way");
    CHECK(custom["catalog126"].number() == 1 && custom["retention_days"].number() == 29);
    CHECK(custom["revision"].str == "18446744073709551615");
    CHECK(custom["objects"].size() == 1 && custom["objects"][0].str == "1");

    const auto empty = read(paired->inventory("protected", high + 1, {}));
    CHECK(empty["objects"].type == Json::Arr && empty["objects"].size() == 0);
    CHECK(empty["revision"].str == "9007199254740994" && empty["mode"].str == "protect");
    CHECK(paired->inventory("protected", 0, objects).empty());
    CHECK(paired->inventory("protected", high, {0, 17}).empty());
  });

  test("Source Undo restores only a root removed in that peer session and fences stale geometry", [] {
    using identity::ApplyResult;
    using identity::Op;
    const ll125::Binding late{binding.peer, binding.scene, "session-late"};
    auto first = sender::pair(scope, binding, hello(binding, sender::code(scope), "recovery126=1"));
    auto fresh = sender::pair(scope, late, hello(late, sender::code(scope), "recovery126=1"));
    CHECK(first && fresh);
    if (!first || !fresh) return;
    CHECK(first->root("protected", 2, 17, true).empty());
    CHECK(first->root("protected", 0, 17, false).empty());
    CHECK(first->root("protected", 2, 0, false).empty());
    first->inventory_due = false;
    auto removed = read(first->root("protected", 2, 17, false));
    CHECK(first->inventory_due);
    CHECK(first->root("protected", 3, 17, false).empty());
    CHECK(fresh->root("protected", 3, 17, true).empty());
    CHECK(first->root("protected", 3, 42, true).empty());
    const auto requested = read(fresh->root("protected", 3, 17, true, true));
    check_scope(requested, late);
    CHECK(requested["t"].str == "restore126" && requested["id"].integer() == 17);
    first->inventory_due = false;
    auto restored = read(first->root("protected", 4, 17, true));
    CHECK(first->inventory_due);
    CHECK(first->root("protected", 5, 17, true).empty());
    check_scope(removed, binding);
    check_scope(restored, binding);
    CHECK(removed["t"].str == "delete" && restored["t"].str == "restore126");
    CHECK(removed["mode"].str == "protect" && restored["mode"].str == "protect");
    CHECK(removed["id"].integer() == 17 && restored["id"].integer() == 17);
    const auto del = revision(removed);
    const auto undo = revision(restored);
    CHECK(del && del->op == Op::Delete && del->revision == 2);
    CHECK(undo && undo->op == Op::Restore && undo->revision == 4);
    CHECK(del && del->target.object == "17" && del->target.component == "root" && del->target.asset.empty());
    if (!del || !undo) return;
    const auto commit = [](const identity::Envelope &, std::string_view, size_t) { return true; };
    const identity::Target mesh{scope, "17", "mesh", {}};
    identity::RevisionStore receiver(scope);
    CHECK(receiver.apply({mesh, 1, Op::Final}, true, commit) == ApplyResult::Applied);
    CHECK(receiver.apply(*del, true, commit) == ApplyResult::Applied);
    CHECK(receiver.apply({mesh, 3, Op::Preview}, true, commit) == ApplyResult::Deleted);
    CHECK(receiver.apply(*undo, true, commit) == ApplyResult::Applied);
    CHECK(receiver.apply({mesh, 3, Op::Final}, true, commit) == ApplyResult::Stale);
    CHECK(receiver.apply({mesh, 5, Op::Final}, true, commit) == ApplyResult::Applied);
  });

  test("Live Link defers the whole snapshot until a Blockout corner is repaired (1295)", [] {
    const Mesh mesh = snapshot_triangle();
    Mesh blockout = snapshot_triangle();
    blockout.uvs.pop_back();
    const Mat4 world = Mat4::identity();
    sender::Snapshot incomplete;
    CHECK(incomplete.accept(17, true, &mesh, false, 1, nullptr, world));
    CHECK(!incomplete.accept(42, true, &blockout, true, 1, nullptr, world));
    CHECK(!incomplete.accept(64, true, nullptr, false, std::nullopt, nullptr, world));
    CHECK(!incomplete.complete(1));  // A reduced count must never commit the partial snapshot.
    CHECK(!incomplete.complete(3));
    CHECK(incomplete.error.find("owner 42") != std::string::npos);
    CHECK(incomplete.error.find("corner UV") != std::string::npos);

    blockout.uvs.push_back(mesh.uvs.back());
    sender::Snapshot repaired;
    CHECK(repaired.accept(17, true, &mesh, false, 1, nullptr, world));
    CHECK(repaired.accept(42, true, &blockout, true, 1, nullptr, world));
    CHECK(repaired.accept(64, true, nullptr, false, std::nullopt, nullptr, world));
    CHECK(repaired.complete(3));
    CHECK(repaired.error.empty());
  });

  test("Live Link reports bad Blockout slots, material tokens, and hierarchy counts (1295)", [] {
    Mesh mesh = snapshot_triangle();
    mesh.face_material[0] = 1;
    const Mat4 world = Mat4::identity();
    sender::Snapshot slot;
    CHECK(!slot.accept(42, true, &mesh, true, 1, nullptr, world));
    CHECK(slot.error.find("owner 42") != std::string::npos);
    CHECK(slot.error.find("material slots") != std::string::npos);
    CHECK(!slot.complete(1));
    sender::Snapshot two_slots;
    CHECK(two_slots.accept(42, true, &mesh, true, 2, nullptr, world));
    CHECK(two_slots.complete(1));
    sender::Snapshot no_renderer;
    CHECK(!no_renderer.accept(42, true, &mesh, true, std::nullopt, nullptr, world));

    sender::Snapshot unresolved_material;
    CHECK(!unresolved_material.accept(17, false, &mesh, false, 2, nullptr, world));
    CHECK(unresolved_material.error.find("owner 17") != std::string::npos);
    CHECK(unresolved_material.error.find("material identity") != std::string::npos);
    sender::Snapshot no_id;
    CHECK(!no_id.accept(0, true, nullptr, false, std::nullopt, nullptr, world));
    sender::Snapshot numeric;
    CHECK(numeric.accept(9007199254740991ULL, true, nullptr, false, std::nullopt, nullptr, world));
    CHECK(numeric.complete(1));
    CHECK(!numeric.accept(9007199254740992ULL, true, nullptr, false, std::nullopt, nullptr, world));
    CHECK(!numeric.complete(2));
    sender::Snapshot duplicate;
    CHECK(duplicate.accept(17, true, &mesh, false, 2, nullptr, world));
    CHECK(!duplicate.accept(17, true, nullptr, false, std::nullopt, nullptr, world));
    CHECK(!duplicate.complete(1));
    CHECK(duplicate.error.find("owner 17") != std::string::npos);
    CHECK(duplicate.error.find("identity") != std::string::npos);
    sender::Snapshot hierarchy;
    CHECK(hierarchy.accept(17, true, &mesh, false, 2, nullptr, world));
    CHECK(!hierarchy.complete(2));
    CHECK(hierarchy.error.find("hierarchy") != std::string::npos);
    CHECK(sender::Snapshot{}.complete(0));
  });

  test("Live Link preflights the exact mesh and its separate rig source (1295)", [] {
    const Mesh mesh = snapshot_triangle();
    Mesh invalid = snapshot_triangle();
    invalid.corner_verts.back() = uint32_t(invalid.vert_count());
    const Mat4 world = Mat4::identity();
    sender::Snapshot bad_mesh;
    CHECK(!bad_mesh.accept(17, true, &invalid, false, 1, nullptr, world));
    CHECK(bad_mesh.error.find("owner 17") != std::string::npos);
    CHECK(bad_mesh.error.find("geometry") != std::string::npos);
    sender::Snapshot rest;
    CHECK(!rest.accept(42, true, &mesh, false, 1, &invalid, world));
    CHECK(rest.error.find("owner 42") != std::string::npos);
    CHECK(rest.error.find("rig geometry") != std::string::npos);
    invalid = snapshot_triangle();
    invalid.uvs.back().x = kNaN;
    sender::Snapshot rig_uvs;
    CHECK(!rig_uvs.accept(42, true, &mesh, false, 1, &invalid, world));
    Mat4 bad_transform = world;
    bad_transform.m[0] = kNaN;
    sender::Snapshot transform;
    CHECK(!transform.accept(42, true, &mesh, false, 1, &mesh, bad_transform));
    sender::Snapshot repaired;
    CHECK(repaired.accept(42, true, &mesh, false, 1, &mesh, world));
    CHECK(repaired.complete(1));

    const Mesh empty;
    sender::Snapshot empty_owner;
    CHECK(empty_owner.accept(64, true, &empty, true, std::nullopt, nullptr, world));
    CHECK(empty_owner.complete(1));
    invalid = snapshot_triangle();
    invalid.face_offsets = {0};  // Still has corners, so it cannot be emitted as an empty owner.
    sender::Snapshot bad_empty;
    CHECK(!bad_empty.accept(64, true, &invalid, true, 1, nullptr, world));
    CHECK(!bad_empty.complete(1));
    CHECK(bad_empty.error.find("owner 64") != std::string::npos);
  });

  test("Live Link retries a waiting silent client after repair and retires disconnects (1295)", [] {
    const int silent = 17, paired = 42, disconnected = 64;
    sender::SnapshotRetry retry;
    CHECK(!retry.waiting(0.0));
    retry = {"bad UV", 2.0};
    CHECK(retry.waiting(2.0));
    CHECK(retry.waiting(2.249));
    CHECK(!retry.waiting(2.25));
    CHECK(!retry.waiting(1.0));
    sender::PendingClients deferred;
    deferred.remember({silent, paired, disconnected});
    deferred.remember({paired, silent});
    std::vector<int> recipients{paired};
    deferred.resume(recipients, [&](int client) { return client != disconnected; });
    const std::vector<int> expected{paired, silent};
    CHECK(recipients == expected);
    CHECK(deferred.ids.empty());
    deferred.remember(recipients);  // Another invalid tick postpones the same clients again.
    recipients.clear();
    deferred.resume(recipients, [&](int client) { return client == silent; });
    CHECK(recipients == std::vector<int>{silent});
    CHECK(deferred.ids.empty());
  });

  test("Live Link keeps missing map recipients eligible until all pixels load (1295)", [] {
    CHECK(!sender::complete_pixels(0, 0, 0));
    CHECK(!sender::complete_pixels(4, 0, 0));
    CHECK(!sender::complete_pixels(-4, 8, 32));
    CHECK(!sender::complete_pixels(4, 8, 0));
    CHECK(!sender::complete_pixels(4, 8, 31));
    CHECK(!sender::complete_pixels(4, 8, 33));
    CHECK(sender::complete_pixels(4, 8, 32));

    const int existing = 11, newcomer = 22, departed = 33;
    sender::PendingClients missing;
    missing.remember({newcomer, departed});
    missing.remember({newcomer});
    std::vector<int> explicit_clients;
    missing.resume(explicit_clients, [&](int id) { return id == existing || id == newcomer; });
    // Only the newcomer needs the explicit unchanged-pixel delivery.
    CHECK(explicit_clients == std::vector<int>{newcomer});
    CHECK(missing.ids.empty());
  });

  test("Godot routes the occupied source slots of a six-slot renderer (1305)", [] {
    const auto slots = sender::surface_slots(surface_glb(
        R"({"meshes":[{"primitives":[{"extras":{"slot":0}},{"extras":{"slot":2}},{"extras":{"slot":4}}]}]})"));
    const sender::SurfaceSlots expected{{0, 0}, {2, 1}, {4, 2}};
    CHECK(slots == expected);

    sender::SurfaceRoutes routes;
    routes.reset(11);
    routes.delivered(11, 20, std::make_shared<const sender::SurfaceSlots>(slots));
    // Source 1 is an interior hole. Source 5 has a material but no primitive.
    CHECK(routes.generation(11, 20, 0) != 0);
    CHECK(routes.generation(11, 20, 1) == 0);
    CHECK(routes.generation(11, 20, 2) != 0);
    CHECK(routes.generation(11, 20, 3) == 0);
    CHECK(routes.generation(11, 20, 4) != 0);
    CHECK(routes.generation(11, 20, 5) == 0);
  });

  test("Godot routes no descriptor for a missing or ambiguous GLB slot mapping (1305)", [] {
    const char *const ambiguous[] = {
        R"({"meshes":[{"primitives":[{"extras":{"slot":2}},{"extras":{"slot":2}}]}]})",
        R"({"meshes":[{"primitives":[{"extras":{"slot":2}},{"extras":{}}]}]})",
        R"({"meshes":[{"primitives":[{"extras":{"slot":2}},{"extras":{"slot":-1}}]}]})",
        R"({"meshes":[{"primitives":[{"extras":{"slot":2}},{"extras":{"slot":2.5}}]}]})",
        R"({"meshes":[{"primitives":[{"extras":{"slot":2}},{"extras":{"slot":2147483648}}]}]})",
        R"({"meshes":[{"primitives":[{"extras":{"slot":2}}]},{"primitives":[{"extras":{"slot":7}}]}]})",
        R"({"meshes":[]})",
    };
    sender::SurfaceRoutes routes;
    routes.reset(11);
    const auto valid = std::make_shared<const sender::SurfaceSlots>(sender::SurfaceSlots{{2, 0}});
    for (const char *json : ambiguous) {
      routes.delivered(11, 20, valid);
      CHECK(routes.generation(11, 20, 2) != 0);
      const auto slots = sender::surface_slots(surface_glb(json));
      CHECK(slots.empty());
      routes.delivered(11, 20, std::make_shared<const sender::SurfaceSlots>(slots));
      CHECK(routes.generation(11, 20, 2) == 0);
    }
    auto truncated = surface_glb(R"({"meshes":[{"primitives":[{"extras":{"slot":2}}]}]})");
    truncated.pop_back();
    CHECK(sender::surface_slots(truncated).empty());
    CHECK(sender::surface_slots({}).empty());
  });

  test("Godot refreshes descriptors for every base mesh replacement (1305)", [] {
    const auto initial = std::make_shared<const sender::SurfaceSlots>(
        sender::SurfaceSlots{{0, 0}, {2, 1}, {4, 2}});
    sender::SurfaceRoutes routes;
    routes.reset(11);
    routes.delivered(11, 20, initial);
    const auto base = routes.generation(11, 20, 0);
    const auto moving = routes.generation(11, 20, 2);
    const auto returning = routes.generation(11, 20, 4);
    CHECK(base && moving && returning);

    const auto reduced = std::make_shared<const sender::SurfaceSlots>(sender::SurfaceSlots{{0, 0}, {2, 1}});
    routes.delivered(11, 20, reduced);
    const auto reduced_base = routes.generation(11, 20, 0);
    const auto reduced_moving = routes.generation(11, 20, 2);
    CHECK(reduced_base && reduced_base != base);
    CHECK(reduced_moving && reduced_moving != moving);
    CHECK(routes.generation(11, 20, 4) == 0);

    routes.delivered(11, 20, initial);
    const auto restored_base = routes.generation(11, 20, 0);
    const auto restored_moving = routes.generation(11, 20, 2);
    const auto after_return = routes.generation(11, 20, 4);
    CHECK(restored_base && restored_base != reduced_base);
    CHECK(restored_moving && restored_moving != reduced_moving);
    CHECK(after_return && after_return != returning);

    const auto remapped = std::make_shared<const sender::SurfaceSlots>(sender::SurfaceSlots{{2, 0}, {4, 1}});
    routes.delivered(11, 20, remapped);
    const auto remapped_moving = routes.generation(11, 20, 2);
    const auto remapped_returning = routes.generation(11, 20, 4);
    CHECK(remapped_moving && remapped_moving != restored_moving);
    CHECK(remapped_returning && remapped_returning != after_return);
    CHECK(routes.generation(11, 20, 0) == 0);

    routes.delivered(11, 20, remapped);
    const auto repeated_moving = routes.generation(11, 20, 2);
    const auto repeated_returning = routes.generation(11, 20, 4);
    CHECK(repeated_moving && repeated_moving != remapped_moving);
    CHECK(repeated_returning && repeated_returning != remapped_returning);
    // Polls between deliveries use the same key for duplicate suppression.
    CHECK(routes.generation(11, 20, 2) == repeated_moving);
    CHECK(routes.generation(11, 20, 4) == repeated_returning);
  });

  test("Godot forgets retired owner and session surfaces independently (1305)", [] {
    sender::SurfaceRoutes routes;
    routes.reset(11);
    routes.reset(22);
    const auto slot_two = std::make_shared<const sender::SurfaceSlots>(sender::SurfaceSlots{{2, 0}});
    const auto slot_five = std::make_shared<const sender::SurfaceSlots>(sender::SurfaceSlots{{5, 0}});
    routes.delivered(11, 20, slot_two);
    routes.delivered(11, 40, slot_five);
    routes.delivered(22, 20, slot_five);
    const auto first_owner = routes.generation(11, 20, 2);
    const auto second_owner = routes.generation(11, 40, 5);
    const auto second_peer = routes.generation(22, 20, 5);
    CHECK(first_owner && second_owner && second_peer);
    CHECK(routes.generation(11, 20, 5) == 0);
    CHECK(routes.generation(11, 40, 2) == 0);
    CHECK(routes.generation(22, 20, 2) == 0);
    CHECK(routes.generation(22, 40, 5) == 0);

    routes.delivered(11, 20, slot_two);
    const auto replacement = routes.generation(11, 20, 2);
    CHECK(replacement && replacement != first_owner);
    CHECK(routes.generation(11, 40, 5) == second_owner);
    CHECK(routes.generation(22, 20, 5) == second_peer);

    routes.remove(20);
    CHECK(routes.generation(11, 20, 2) == 0);
    CHECK(routes.generation(22, 20, 5) == 0);
    CHECK(routes.generation(11, 40, 5) == second_owner);
    routes.delivered(11, 20, slot_two);
    const auto restored = routes.generation(11, 20, 2);
    CHECK(restored && restored != replacement);

    routes.delivered(22, 20, slot_five);
    routes.forget(11);
    routes.delivered(11, 20, slot_two);  // An outgoing job finished after disconnect.
    CHECK(routes.generation(11, 20, 2) == 0);
    CHECK(routes.generation(22, 20, 5) != 0);
    routes.reset(11);
    routes.delivered(11, 20, slot_two);
    const auto reconnect = routes.generation(11, 20, 2);
    CHECK(reconnect && reconnect != restored);
    routes.reset(11);  // A fresh sync can reuse a connected client.
    CHECK(routes.generation(11, 20, 2) == 0);
    CHECK(routes.generation(22, 20, 5) != 0);

    routes = {};
    CHECK(routes.generation(22, 20, 5) == 0);
  });
}
