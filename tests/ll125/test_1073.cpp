// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/json.h"
#include "../../src/core/net_server.h"
#include "../../src/editor/livelink.h"
#include "../../src/editor/ll125/ll125_asset_adapter.h"
#include "../../src/editor/ll125/ll125_assets.h"
#include "../../src/editor/ll125/ll125_delta.h"
#include "../../src/editor/ll125/ll125_streaming.h"
#include "../../src/scene/material.h"
#include "../../src/scene/ll125/ll125_surface.h"

#include <algorithm>
#include <charconv>
#include <set>
#include <utility>

namespace {

using bl::ll125::IdentityUpdate;
using namespace bl::ll125::assets;

Json asset_json(const std::string &text) {
  JsonParser parser{text.data(), text.data() + text.size()};
  Json json = parser.value();
  parser.ws();
  CHECK(parser.ok && parser.p == parser.e && json.type == Json::Obj);
  return json;
}

Json asset_receipt(const Json &message, const char *status, const std::string &session) {
  JsonWriter out;
  out.obj().key("t").str("ll125_ack").key("feature").str("assets").key("v").integer(1)
      .key("peer").str(message["peer"].str).key("scene").str(message["scene"].str)
      .key("session").str(session).key("owner").str(message["owner"].str)
      .key("revision").str(message["revision"].str).key("status").str(status).end();
  return asset_json(out.out);
}

std::string asset_unhex(const std::string &hex) {
  if (hex.size() % 2 != 0) return {};
  std::string bytes;
  bytes.reserve(hex.size() / 2);
  for (size_t i = 0; i < hex.size(); i += 2) {
    unsigned value = 0;
    const char *last = hex.data() + i + 2;
    const auto decoded = std::from_chars(last - 2, last, value, 16);
    if (decoded.ec != std::errc{} || decoded.ptr != last) return {};
    bytes.push_back(static_cast<char>(value));
  }
  return bytes;
}

std::vector<std::string> asset_handles(const Json &list) {
  CHECK(list.type == Json::Arr);
  std::vector<std::string> handles;
  for (const auto &entry : list.arr) {
    CHECK(entry.type == Json::Str && !entry.str.empty());
    handles.push_back(entry.str);
  }
  return handles;
}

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

MeshPtr checker_squares(bool mirrored, int count = 1) {
  auto mesh = std::make_shared<Mesh>();
  const Vec2 uvs[] = {{0, 0}, {1, 0}, {1, 1}, mirrored ? Vec2(1, 0) : Vec2(0, 1)};
  for (int i = 0; i < count; ++i) {
    const float x = 2.0f * i;
    const uint32_t first = uint32_t(mesh->positions.size());
    const uint32_t face[] = {first, first + 1, first + 2, first + 3};
    mesh->positions.insert(mesh->positions.end(), {{x, 0, 0}, {x + 1, 0, 0}, {x + 1, 1, 0}, {x, 1, 0}});
    mesh->add_face(face, 4, uvs);
  }
  return mesh;
}

GameObject &checker_prop(Scene &scene, const MeshPtr &mesh) {
  auto &object = *scene.create("Checker square");
  object.add<MeshFilter>()->mesh = mesh;
  auto *renderer = object.add<MeshRenderer>();
  renderer->materials = {std::make_shared<Material>()};
  renderer->contribute_gi = true;
  return object;
}

std::string checker_asset_glb(Scene &scene) {
  using namespace bl::ll125;
  const Binding binding{"peer", "checker", "s1"};
  const Offer offer = parse_offer(R"({"t":"client","ll125":"1|peer|ready|assets=1,ack=1,transport=1"})");
  const TransferLimits limits{1u << 20, 2, 1024};
  TransferQueue tx(binding, limits), rx(binding, limits);
  net::Server server;
  AssetAdapter adapter;
  for (int i = 0; i < 4 && !tx.depth(); ++i) adapter.tick(scene, nullptr, offer, binding, server, 1, &tx);
  if (!tx.depth()) {
    CHECK(!adapter.pending());
    return {};
  }
  TransferChunk part;
  std::string complete;
  while (tx.peek(part)) {
    const bool advanced = rx.receive(part, complete) && tx.advance(part);
    CHECK(advanced);
    if (!advanced) return {};
  }
  CHECK(!complete.empty() && !rx.depth());
  const Json message = asset_json(complete);
  CHECK(message["t"].str == "ll125_assets");
  const auto &creates = message["body"]["create"].arr;
  const auto geometry = std::find_if(creates.begin(), creates.end(), [](const Json &asset) {
    return asset["kind"].str == "geometry";
  });
  CHECK(geometry != creates.end());
  return geometry == creates.end() ? std::string{} : asset_unhex((*geometry)["hex"].str);
}

std::array<std::string, 2> checker_worker_glbs(Scene &scene, uint64_t owner, const LightingData &lighting) {
  std::array<std::string, 2> glbs;
  livelink::Link link;
  CHECK(link.start(0));
  if (!link.running()) return glbs;
  link.set_interval_for_test(0);
  net::LineClient client;
  CHECK(client.connect(link.port()));
  const bool sent = client.send(R"({"t":"client","app":"Unity","caps":["lightmaps"]})");
  CHECK(sent);
  if (!sent) return glbs;
  for (int i = 1; i <= 200 && (glbs[0].empty() || glbs[1].empty()); ++i) {
    link.tick(scene, false, i * 0.05, &lighting, 7, "checker");
    link.wait_meshes_for_test();
    std::string line, bin;
    while (client.read(line, bin, 5)) {
      const Json message = asset_json(line);
      if (message["t"].str == "mesh" && message["id"].number() == double(owner))
        glbs[message["lightmap"].str.empty() ? 0 : 1] = std::move(bin);
    }
  }
  CHECK(!glbs[0].empty() && !glbs[1].empty());
  return glbs;
}

// Opt-in stdio relay for the isolated Unity trial. Unity supplies the offer and
// every receipt. Keep the ordinary group and the 1407 assertions independent.
void transfer_checker(Scene &scene, uint64_t owner, const std::array<std::string, 2> &worker,
                      const std::string &mode, const std::string &expected_asset) {
  using namespace bl::ll125;
  auto read_line = [] {
    char line[4098];
    if (!std::fgets(line, sizeof(line), stdin) || !std::strchr(line, '\n')) return std::string{};
    return std::string(line, std::strcspn(line, "\r\n"));
  };
  auto send = [](const char *label, const std::string &data) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    for (unsigned char c : data) {
      hex += digits[c >> 4];
      hex += digits[c & 15];
    }
    std::printf("1413 %s %s\n", label, hex.c_str());
    std::fflush(stdout);
  };
  const Offer offer = parse_offer(read_line());
  const Binding binding{offer.peer, "checker", mode};
  const bool ready = offer.ready && check(offer, "assets", 1).supported && check(offer, "ack", 1).supported &&
                     check(offer, "transport", 1).supported;
  CHECK(ready);
  if (!ready) return;
  send("session", session_line(offer, binding));
  send("owner", std::to_string(owner));
  send("ordinary", worker[0]);
  send("chart", worker[1]);
  TransferQueue queue(binding, {1u << 20, 2, 1024}), mirror(binding, {1u << 20, 2, 1024});
  net::Server server;
  AssetAdapter adapter;
  auto tick = [&] { adapter.tick(scene, nullptr, offer, binding, server, 1, &queue); };
  uint64_t previous = 0;
  Json rejected;
  for (int attempt = 0; attempt < 2; ++attempt) {
    for (int i = 0; i < 8 && !queue.depth(); ++i) tick();
    const auto revision = adapter.pending();
    CHECK(queue.depth() == 1 && revision > previous);
    if (!queue.depth() || revision <= previous) return;
    if (attempt) CHECK(!adapter.ack(rejected));
    TransferChunk part;
    std::string complete;
    while (queue.peek(part)) {
      CHECK(mirror.receive(part, complete));
      CHECK(part.cursor.revision == revision);
      send("chunk", part.line());
      send("bytes", part.bin);
      if (!queue.advance(part)) {
        CHECK(false);
        return;
      }
    }
    const auto packet = asset_json(complete);
    int found = 0;
    for (const auto &item : packet["body"]["create"].arr) {
      if (item["kind"].str != "geometry") continue;
      ++found;
      CHECK(asset_unhex(item["hex"].str) == expected_asset);
    }
    CHECK(found == 1 && !expected_asset.empty());
    send("receipt", std::to_string(revision));
    const auto line = read_line();
    CHECK(!line.empty());
    if (line.empty()) return;
    const Json receipt = asset_json(line);
    const bool reject = mode == "retry" && !attempt;
    CHECK(receipt["status"].str == (reject ? "rejected" : "applied"));
    const bool accepted = adapter.ack(receipt);
    CHECK(accepted && !adapter.pending() && !adapter.ack(receipt));
    if (!accepted) return;
    if (!reject) break;
    previous = revision;
    rejected = receipt;
  }
  for (int i = 0; i < 8; ++i) tick();
  CHECK(!queue.depth() && !adapter.pending());
}

struct CheckerGlb {
  const std::string &bytes;
  Json json;
  size_t bin = 0;

  explicit CheckerGlb(const std::string &data) : bytes(data) {
    if (bytes.size() < 28 || bytes.compare(0, 4, "glTF") != 0) return;
    uint32_t json_size = 0;
    std::memcpy(&json_size, bytes.data() + 12, sizeof(json_size));
    if (json_size > bytes.size() - 28) return;
    json = asset_json(bytes.substr(20, json_size));
    bin = 28 + size_t(json_size);
  }

  template<class T> std::vector<T> read(const Json &index, int component, const char *type) const {
    if (!bin || index.type != Json::Num) return {};
    const Json &accessor = json["accessors"][size_t(index.integer())];
    if (accessor["componentType"].integer() != component || accessor["type"].str != type) return {};
    const Json &view = json["bufferViews"][size_t(accessor["bufferView"].integer())];
    const size_t offset = bin + size_t(view["byteOffset"].integer(0)) + size_t(accessor["byteOffset"].integer(0));
    const size_t count = size_t(accessor["count"].integer(0));
    if (!count || offset > bytes.size() || count > (bytes.size() - offset) / sizeof(T)) return {};
    std::vector<T> out(count);
    std::memcpy(out.data(), bytes.data() + offset, count * sizeof(T));
    return out;
  }
};

}  // namespace

void run_ll125_1073_tests() {
  test("Live Link sends shared static props only after negotiation and keeps them through a rejected receipt", [] {
    using namespace bl::ll125;
    Scene scene;
    const MeshPtr mesh = primitives::cube();
    auto material = std::make_shared<Material>();
    material->surface = int(MaterialSurface::Cutout);
    material->alpha_clip = 0.375f;
    material->tiling = {2, 3, 1};
    material->double_sided = true;
    auto prop = [&](const char *name, float x) {
      auto *object = scene.create(name);
      object->set_local_position({x, 0, 0});
      object->add<MeshFilter>()->mesh = mesh;
      auto *renderer = object->add<MeshRenderer>();
      renderer->contribute_gi = true;
      renderer->materials = {material};
      return object;
    };
    GameObject *near_rack = prop("Near rack", 1);
    GameObject *far_rack = prop("Far rack", 129);
    auto *collider = near_rack->add<CompoundColliderComponent>();
    collider->triggers_enabled = true;
    const std::string near_id = std::to_string(near_rack->id);
    const std::string far_id = std::to_string(far_rack->id);

    Binding binding{"peer", "freight", "s1"};
    const Offer offer = parse_offer(R"({"t":"client","ll125":"1|peer|ready|assets=1,ack=1,transport=1"})");
    const TransferLimits limits{1u << 20, 2, 1024};
    TransferQueue tx(binding, limits), rx(binding, limits);
    net::Server server;
    AssetAdapter adapter;
    for (const char *missing : {"assets", "ack", "transport"}) {
      Offer unsupported = offer;
      unsupported.features.erase(missing);
      CHECK(!adapter.tick(scene, nullptr, unsupported, binding, server, 1, &tx));
      CHECK(!adapter.pending() && !tx.depth());
    }
    auto tick = [&] { return adapter.tick(scene, nullptr, offer, binding, server, 1, &tx); };
    auto next = [&]() -> Json {
      // The scheduler can finish an empty or exhausted plan between sends.
      for (int n = 0; n < 4 && !tx.depth(); ++n) tick();
      TransferChunk part;
      std::string complete;
      while (tx.peek(part)) {
        CHECK(part.cursor.revision == adapter.pending());
        const bool transferred = rx.receive(part, complete) && tx.advance(part);
        CHECK(transferred);
        if (!transferred) return {};
        CHECK(complete.empty() == (part.cursor.offset + part.raw < part.cursor.total));
      }
      CHECK(!complete.empty() && !rx.depth());
      CHECK(!complete.empty() && complete.back() == '\n');
      const Json message = asset_json(complete);
      CHECK(message["t"].str == "ll125_assets" && message["feature"].str == "assets");
      CHECK(message["peer"].str == binding.peer && message["scene"].str == binding.scene);
      CHECK(message["session"].str == binding.session);
      CHECK(message["revision"].str == std::to_string(adapter.pending()));
      return message;
    };
    auto applied = [&](const Json &message) {
      CHECK(adapter.ack(asset_receipt(message, "applied", binding.session)));
      CHECK(!adapter.pending());
    };

    const Json refused = next();
    CHECK(refused["body"]["create"].size() == 2);
    CHECK(!tick() && !tx.depth());
    CHECK(!adapter.ack(asset_receipt(refused, "applied", "foreign-session")));
    CHECK(adapter.pending() != 0);
    CHECK(adapter.ack(asset_receipt(refused, "rejected", binding.session)));
    CHECK(!adapter.pending());

    const Json first = next();
    CHECK(first["owner"].str == refused["owner"].str);
    CHECK(first["revision"].str != refused["revision"].str);
    CHECK(!adapter.ack(asset_receipt(refused, "applied", binding.session)));
    const auto shared = asset_handles(first["body"]["ids"]);
    CHECK(shared.size() == 2);
    CHECK(first["body"]["material_keys"].size() == 1);
    if (shared.size() != 2) return;
    const auto &creations = first["body"]["create"].arr;
    CHECK(std::any_of(creations.begin(), creations.end(), [&](const Json &asset) {
      return asset["id"].str == shared[0] && asset["kind"].str == "geometry" &&
             asset["hex"].str.substr(0, 8) == "676c5446";
    }));
    const auto slot = std::find_if(creations.begin(), creations.end(), [&](const Json &asset) {
      return asset["id"].str == shared[1] && asset["kind"].str == "material";
    });
    CHECK(creations.size() == 2 && slot != creations.end());
    if (slot != creations.end()) {
      const Json sent = asset_json(asset_unhex((*slot)["hex"].str));
      const auto &surface = sent["ll125_surface"];
      CHECK(surface["version"].integer() == 1 && surface["alpha"].integer() == int(AlphaMode::Mask));
      CHECK(surface["cutoff"].num == 0.375 && surface["double_sided"].b);
      const auto &scale = surface["maps"][int(Channel::BaseColor)]["scale"];
      CHECK(scale[0].num == 2 && scale[1].num == 3);
    }
    applied(first);

    const Json second = next();
    CHECK(second["owner"].str != first["owner"].str);
    CHECK(asset_handles(second["body"]["ids"]) == shared && second["body"]["create"].size() == 0);
    for (const Json *message : {&first, &second}) {
      const bool is_near = (*message)["owner"].str == near_id;
      CHECK(is_near || (*message)["owner"].str == far_id);
      const auto &body = (*message)["body"];
      CHECK(body["world"].size() == 16 && body["world"][12].num == (is_near ? 1 : 129));
      CHECK(body["triggers"].type == Json::Bool && body["triggers"].b == is_near);
    }
    applied(second);

    near_rack->set_local_position({7, 0, 0});
    collider->triggers_enabled = false;
    const Json placement = next();
    const auto &update = placement["body"];
    CHECK(placement["owner"].str == near_id && update["world"][12].num == 7 && !update["triggers"].b);
    CHECK(update["changed"].integer() == int(DeltaTransform | DeltaCollider));
    CHECK(asset_handles(update["ids"]) == shared && update["create"].size() == 0 && update["retire"].size() == 0);
    applied(placement);

    adapter.focus(0, 0);
    const Json far_release = next();
    CHECK(far_release["owner"].str == far_id && far_release["body"]["remove"].b);
    CHECK(asset_handles(far_release["body"]["retire"]).empty());
    applied(far_release);
    adapter.focus(12, 0);
    const Json near_release = next();
    CHECK(near_release["owner"].str == near_id && near_release["body"]["remove"].b);
    const auto retired = asset_handles(near_release["body"]["retire"]);
    CHECK(retired.size() == shared.size());
    CHECK(std::is_permutation(retired.begin(), retired.end(), shared.begin(), shared.end()));
    applied(near_release);
    CHECK(scene.find(near_rack->id) == near_rack && scene.find(far_rack->id) == far_rack);

    // Only one material fits. The new cell is offered before the old one retires.
    size_t one_rack = 0;
    for (const auto &creation : creations) one_rack += creation["hex"].str.size() / 2;
    adapter = AssetAdapter(one_rack);
    adapter.focus(0, 0);
    const Json near_only = next();
    CHECK(near_only["owner"].str == near_id);
    applied(near_only);
    auto other = std::make_shared<Material>(*material);
    other->metallic = 1;
    other->touch();
    far_rack->mesh_renderer()->materials = {other};
    adapter.focus(4, 0);
    const Json evicted = next();
    CHECK(evicted["owner"].str == near_id && evicted["body"]["remove"].b);
    applied(evicted);
    const Json recovered = next();
    CHECK(recovered["owner"].str == far_id && recovered["body"]["create"].size() == 2);
    applied(recovered);

    // The child's world position is in cell -1. Its local position and its
    // parent's cell are both outside the requested neighborhood.
    adapter = AssetAdapter();
    far_rack->mesh_renderer()->materials = {material};
    scene.set_parent(near_rack, far_rack, -1, false);
    near_rack->set_local_position({-130, 0, 0});
    GameObject *aisle = prop("Aisle", 2);
    const auto aisle_id = std::to_string(aisle->id);
    presets::Preset region;
    region.scope = "cell";
    auto focus_cell = [&](int x) {
      region.scope_id = streaming::cell_id(x, 0);
      CHECK(adapter.configure(region, one_rack));
    };
    auto quiet = [&] {
      for (int i = 0; i < 8 && !tx.depth(); ++i) tick();
      CHECK(!tx.depth() && !adapter.pending());
    };
    focus_cell(-2);
    const Json parent = next();
    CHECK(parent["owner"].str == far_id && parent["body"]["create"].size() == 2);
    const auto resident = asset_handles(parent["body"]["ids"]);
    CHECK(!adapter.configure({}, one_rack));
    applied(parent);
    const Json child = next();
    CHECK(child["owner"].str == near_id && child["body"]["world"][12].num == -1);
    CHECK(asset_handles(child["body"]["ids"]) == resident && !child["body"]["create"].size());
    applied(child);
    quiet();  // Never prefetch the cold aisle two cells away.
    CHECK(!adapter.configure(region, one_rack - 1));
    focus_cell(-3);
    quiet();  // Keep both the warm child and its remote prerequisite.
    focus_cell(-4);
    const Json child_out = next();
    CHECK(child_out["owner"].str == near_id && child_out["body"]["remove"].b);
    CHECK(asset_handles(child_out["body"]["retire"]).empty());
    applied(child_out);
    const Json parent_out = next();
    CHECK(parent_out["owner"].str == far_id && parent_out["body"]["remove"].b);
    CHECK(parent_out["body"]["retire"].size() == 2);
    applied(parent_out);

    region.scope = "room";
    region.scope_id = far_rack->id;
    CHECK(adapter.configure(region, one_rack));
    const Json room = next();
    CHECK(room["owner"].str == far_id);
    applied(room);
    const Json member = next();
    CHECK(member["owner"].str == near_id);
    applied(member);
    quiet();
    region.scope = "collection";
    region.scope_id = aisle->id;
    CHECK(adapter.configure(region, one_rack));
    const Json replacement = next();
    CHECK(replacement["owner"].str == aisle_id && !replacement["body"]["remove"].b);
    CHECK(asset_handles(replacement["body"]["ids"]) == asset_handles(room["body"]["ids"]));
    CHECK(!replacement["body"]["create"].size());
    applied(replacement);
    for (const auto &id : {near_id, far_id}) {
      const Json release = next();
      CHECK(release["owner"].str == id && release["body"]["remove"].b);
      CHECK(asset_handles(release["body"]["retire"]).empty());
      applied(release);
    }
    quiet();

    // Defer the parent and child together until their payloads fit.
    adapter = AssetAdapter();
    far_rack->mesh_renderer()->materials = {other};
    region.scope = "cell";
    region.scope_id = streaming::cell_id(-2, 0);
    CHECK(adapter.configure(region, 1));
    quiet();
    CHECK(adapter.configure(region, one_rack * 3));
    const auto unblocked = next();
    CHECK(unblocked["owner"].str == far_id);
    applied(unblocked);
    const auto dependent = next();
    CHECK(dependent["owner"].str == near_id);
    applied(dependent);
    far_rack->mesh_renderer()->materials = {material};

    // No retirement and no budget change. The parent now fits after
    // dropping a second material, so its unchanged child must retry too.
    adapter = AssetAdapter();
    far_rack->mesh_renderer()->materials = {material, other};
    focus_cell(-2);
    quiet();
    far_rack->mesh_renderer()->materials = {material};
    const auto smaller = next();
    CHECK(smaller["owner"].str == far_id);
    applied(smaller);
    const auto resumed = next();
    CHECK(resumed["owner"].str == near_id);
    applied(resumed);

    // Reverting a failed edit clears pressure without another parent packet.
    adapter = AssetAdapter();
    region.scope = "selected";
    region.scope_id = 0;
    CHECK(adapter.configure(region, one_rack));
    adapter.selection({far_rack->id});
    const auto original = next();
    CHECK(original["owner"].str == far_id);
    applied(original);
    far_rack->mesh_renderer()->materials = {material, other};
    adapter.selection({near_rack->id});
    quiet();
    far_rack->mesh_renderer()->materials = {material};
    const auto after_revert = next();
    CHECK(after_revert["owner"].str == near_id);
    applied(after_revert);
    region.scope = "cell";

    // Repeated parent rejection must not publish its dependent child.
    adapter = AssetAdapter();
    focus_cell(-2);
    for (int i = 0; i < 2; ++i) {
      const auto rejected = next();
      CHECK(rejected["owner"].str == far_id);
      CHECK(adapter.ack(asset_receipt(rejected, "rejected", binding.session)));
    }
    CHECK(!tick() && !tx.depth());
    quiet();
    invalidate_material_textures();  // A global refresh leaves this untextured rack unchanged.
    quiet();
    // Recover in a new scope, then interrupt before the third receipt.
    region.scope = "selected";
    region.scope_id = 0;
    CHECK(adapter.configure(region, one_rack));
    adapter.selection({near_rack->id, aisle->id});
    const auto recovered_parent = next();
    CHECK(recovered_parent["owner"].str == far_id);
    applied(recovered_parent);
    const auto recovered_child = next();
    CHECK(recovered_child["owner"].str == near_id);
    applied(recovered_child);
    adapter.selection({});
    for (const auto &id : {near_id, far_id}) {
      const auto retired_member = next();
      CHECK(retired_member["owner"].str == id && retired_member["body"]["remove"].b);
      applied(retired_member);
    }
    quiet();

    // 1321. Each refusal allows exactly one retry, even after reconciliation.
    auto refuse_twice = [&](const std::string &owner, bool remove) {
      const auto attempt = next();
      CHECK(attempt["owner"].str == owner && attempt["body"]["remove"].b == remove);
      CHECK(adapter.ack(asset_receipt(attempt, "rejected", binding.session)));
      const auto retry = next();
      CHECK(retry["owner"].str == owner && retry["body"]["remove"].b == remove);
      CHECK(retry["revision"].str != attempt["revision"].str);
      CHECK(!adapter.ack(asset_receipt(attempt, "applied", binding.session)));
      CHECK(adapter.ack(asset_receipt(retry, "rejected", binding.session)));
      CHECK(!adapter.ack(asset_receipt(retry, "applied", binding.session)));
    };
    adapter = AssetAdapter();
    const size_t budget = one_rack * 4;
    CHECK(adapter.configure(region, budget));
    adapter.selection({near_rack->id, aisle->id});
    refuse_twice(far_id, false);
    const auto independent = next();
    CHECK(independent["owner"].str == aisle_id);
    applied(independent);
    quiet();  // Neither a third parent attempt nor an orphaned child.
    far_rack->mesh_filter()->mesh = primitives::cube(2);
    refuse_twice(far_id, false);
    quiet();
    CHECK(adapter.configure(region, budget));
    refuse_twice(far_id, false);
    quiet();

    // A new session starts fresh. A late refusal must charge the old
    // geometry, even if the mesh has already changed on the sender.
    binding.session = "s2";
    CHECK(tx.rebind(binding) && rx.rebind(binding));
    const auto fresh = next();
    CHECK(fresh["owner"].str == far_id);
    CHECK(!adapter.ack(asset_receipt(fresh, "applied", "s1")));
    far_rack->mesh_filter()->mesh = primitives::cube(3);
    CHECK(adapter.ack(asset_receipt(fresh, "rejected", binding.session)));
    const auto edited = next();
    CHECK(edited["owner"].str == far_id && edited["revision"].str != fresh["revision"].str);
    CHECK(adapter.ack(asset_receipt(edited, "rejected", binding.session)));
    // Repeated edits must not starve the next independent object.
    const auto fresh_aisle = next();
    CHECK(fresh_aisle["owner"].str == aisle_id);
    applied(fresh_aisle);
    const auto edited_retry = next();
    CHECK(edited_retry["owner"].str == far_id && edited_retry["revision"].str != edited["revision"].str);
    CHECK(!adapter.ack(asset_receipt(edited, "applied", binding.session)));
    CHECK(adapter.ack(asset_receipt(edited_retry, "rejected", binding.session)));
    quiet();

    far_rack->mesh_filter()->mesh = mesh;
    const auto restored_parent = next();
    CHECK(restored_parent["owner"].str == far_id);
    applied(restored_parent);
    const auto restored_child = next();
    CHECK(restored_child["owner"].str == near_id);
    applied(restored_child);
    quiet();
    adapter.selection({aisle->id});
    refuse_twice(near_id, true);
    quiet();  // The rejected child still needs its parent.
    CHECK(adapter.configure(region, budget));
    refuse_twice(near_id, true);
    quiet();
    CHECK(adapter.configure(region, budget));
    for (const auto &id : {near_id, far_id}) {
      const auto release = next();
      CHECK(release["owner"].str == id && release["body"]["remove"].b);
      CHECK(asset_handles(release["body"]["retire"]).empty());
      applied(release);
    }
    quiet();

    // A refused replacement keeps the original handles usable.
    aisle->mesh_filter()->mesh = primitives::cube(4);
    refuse_twice(aisle_id, false);
    quiet();
    aisle->mesh_filter()->mesh = mesh;
    aisle->set_local_position({3, 0, 0});
    const auto still_resident = next();
    CHECK(still_resident["owner"].str == aisle_id);
    CHECK(asset_handles(still_resident["body"]["ids"]) == asset_handles(fresh_aisle["body"]["ids"]));
    CHECK(still_resident["body"]["changed"].integer() == int(DeltaTransform));
    applied(still_resident);
    quiet();
  });

  test("Live Link distinguishes native material instances by their ordered texture handles", [] {
    PeerAssets cache("freight", "blendity");
    Instance prop{"matrix", "", {{Kind::Geometry, "mesh"}, {Kind::Material, "base"},
                                  {Kind::Texture, "red"}}};
    auto bind = [&](int i, int revision) {
      const Delta *delta = cache.stage(rack_update(i, revision), prop);
      CHECK(delta != nullptr);
      if (!delta) return std::vector<std::string>{};
      auto keys = cache.material_keys(delta->binding);
      CHECK(cache.commit());
      return keys;
    };
    const auto red = bind(1, 1);
    CHECK(red.size() == 1 && bind(2, 1) == red);
    prop.assets.back().bytes = "blue";
    const auto blue = bind(2, 2);
    CHECK(blue.size() == 1 && red != blue);
    const auto *original = cache.find(rack_update(1).key);
    CHECK(original && cache.material_keys(*original) == red);
  });

  test("Live Link retries after retirement even when occupied bytes stay equal", [] {
    PeerAssets cache("freight", "blendity", 100);
    const Instance original{"matrix", "", {{Kind::Geometry, std::string(82, 'g')},
                                          {Kind::Material, "original"}}};
    CHECK(cache.stage(rack_update(1), original) && cache.commit());
    const auto deferred = cache.release_epoch();
    const Instance desired{"matrix", "", {{Kind::Geometry, "new-mesh"}, {Kind::Material, "new-matl"}}};
    CHECK(cache.bytes() == 90 && !cache.stage(rack_update(2), desired));
    Instance replaced = original;
    replaced.assets.back() = desired.assets.back();
    CHECK(cache.stage(rack_update(1, 2), replaced));
    cache.cancel();
    CHECK(cache.release_epoch() == deferred);
    CHECK(cache.stage(rack_update(1, 2), replaced) && cache.commit());
    CHECK(cache.bytes() == 90 && cache.release_epoch() != deferred);
    CHECK(cache.stage(rack_update(2), desired) && cache.commit());
    CHECK(cache.bytes() == 98);
  });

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

  test("1407: reusable, ordinary and baked Live Link geometry keeps mirrored checker tangent splits", [] {
    constexpr uint32_t source_ids[] = {0, 2, 1, 0, 3, 2};
    constexpr Vec2 chart[] = {{0.125f, 0.25f}, {0.625f, 0.25f}, {0.625f, 0.75f}, {0.125f, 0.75f}};
    const char *trial = std::getenv("BLENDITY_TRANSFER1413");
    // Keep both original controls. The interactive case also separates UV2
    // across the shared diagonal, independently of the mirrored UV0 split.
    for (int variant = 0; variant < (trial && *trial ? 3 : 2); ++variant) {
      const bool mirrored = variant != 1, seam = variant == 2;
      Scene scene;
      const auto mesh = checker_squares(mirrored);
      const auto &object = checker_prop(scene, mesh);
      LightingData lighting;
      auto &page = lighting.pages.emplace_back();
      page.width = page.height = 1;
      page.texels.emplace_back(0.5f);
      auto &entry = lighting.entries[object.id];
      entry.hash = lightmap_content_hash(*mesh, object.world_matrix());
      for (uint32_t corner : mesh->render_mesh().tri_corner) {
        Vec2 uv = chart[mesh->corner_verts[corner]];
        if (seam && entry.tri_uv.size() >= 3) uv.y += 0.125f;
        entry.tri_uv.push_back(uv);
      }
      lighting.prepare_link_keys();

      const std::string asset = checker_asset_glb(scene);
      const auto worker = checker_worker_glbs(scene, object.id, lighting);
      if (seam) transfer_checker(scene, object.id, worker, trial, asset);
      const size_t vertex_count = mirrored ? 6 : 4;
      std::vector<uint32_t> base_indices;
      std::vector<std::array<float, 4>> base_tangents;
      for (const auto *bytes : {&worker[0], &asset, &worker[1]}) {
        const CheckerGlb glb(*bytes);
        const Json &primitives = glb.json["meshes"][0]["primitives"];
        CHECK(primitives.size() == 1 && primitives[0]["extras"]["slot"].integer() == 0);
        const auto &p = primitives[0];
        const auto &attrs = p["attributes"];
        const auto indices = glb.read<uint32_t>(p["indices"], 5125, "SCALAR");
        const auto ids = glb.read<float>(attrs["_VERT"], 5126, "SCALAR");
        const auto positions = glb.read<Vec3>(attrs["POSITION"], 5126, "VEC3");
        const auto normals = glb.read<Vec3>(attrs["NORMAL"], 5126, "VEC3");
        const auto uvs = glb.read<Vec2>(attrs["TEXCOORD_0"], 5126, "VEC2");
        const auto tangents = glb.read<std::array<float, 4>>(attrs["TANGENT"], 5126, "VEC4");
        const auto uv2 = glb.read<Vec2>(attrs["TEXCOORD_1"], 5126, "VEC2");
        const bool supplemental = bytes == &worker[1];
        CHECK(uv2.size() == (supplemental ? vertex_count : 0));
        if (bytes == &worker[0]) {
          base_indices = indices;
          base_tangents = tangents;
        } else {
          CHECK(indices == base_indices);
          CHECK(tangents == base_tangents);
        }
        const bool complete = indices.size() == std::size(source_ids) && ids.size() == vertex_count &&
                              positions.size() == vertex_count && normals.size() == vertex_count &&
                              uvs.size() == vertex_count && tangents.size() == vertex_count;
        CHECK(complete);
        if (!complete) continue;
        CHECK(std::set<uint32_t>(indices.begin(), indices.end()).size() == vertex_count);
        for (size_t i = 0; i < indices.size(); ++i) {
          const uint32_t v = indices[i], source = source_ids[i];
          CHECK(v < vertex_count);
          if (v >= vertex_count) continue;
          const Vec3 pos = mesh->positions[source];
          CHECK(ids[v] == float(source));
          CHECK(positions[v] == Vec3(-pos.x, pos.y, pos.z));
          CHECK(normals[v] == Vec3(0, 0, 1));
          const Vec2 uv = mesh->uvs[source];
          CHECK(uvs[v].x == uv.x && uvs[v].y == 1.0f - uv.y);
          const auto &tangent = tangents[v];
          const Vec3 direction(tangent[0], tangent[1], tangent[2]);
          CHECK_NEAR(length(direction), 1.0f, 0.00001f);
          CHECK_NEAR(dot(direction, normals[v]), 0.0f, 0.00001f);
          CHECK(tangent[3] == (mirrored && i >= 3 ? -1.0f : 1.0f));
          if (supplemental && uv2.size() == vertex_count)
            CHECK(uv2[v].x == chart[source].x && uv2[v].y == 1.0f - chart[source].y - (seam && i >= 3 ? 0.125f : 0.0f));
        }
      }
    }
  });

  test("1407: reusable Live Link geometry keeps its payload and mesh eligibility limits", [] {
    Scene scene;
    auto &object = checker_prop(scene, checker_squares(false, 104));
    CHECK(!checker_asset_glb(scene).empty());
    // 624 mirrored vertices at 52 bytes each exceed 28 KiB before indices or headers.
    object.mesh_filter()->mesh = checker_squares(true, 104);
    CHECK(checker_asset_glb(scene).empty());
    object.mesh_filter()->mesh = checker_squares(false);
    auto &materials = object.mesh_renderer()->materials;
    materials.resize(9, materials.front());
    CHECK(checker_asset_glb(scene).empty());
  });
}
