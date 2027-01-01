// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/json.h"
#include "../src/core/net_server.h"
#include "../src/editor/livelink.h"
#include "../src/editor/ll125/ll125_session.h"
#include "../src/scene/ac123/api.h"
#include "../src/scene/ac123/save.h"
#include "../src/scene/reference_apply.h"
#include "../src/scene/reference_exclusion.h"

namespace {

void install_trigger(GameObject &child, const MeshPtr &mesh) {
  child.add<MeshFilter>()->mesh = mesh;
  ac123::FitInput input;
  input.positions = mesh->positions;
  input.face_offsets = mesh->face_offsets;
  input.corner_verts = mesh->corner_verts;
  ac123::Compound set;
  set.owner = child.id;
  set.source = ac123::geometry_source(input);
  ac123::Part part;
  part.id = set.high_water = 1;
  part.trigger = part.manual = true;
  part.size = Vec3(1.f);
  set.parts.push_back(part);
  auto *compound = child.add<CompoundColliderComponent>();
  compound->managed_trigger = true;
  CHECK(ac123::encode_compound(set, compound->data));
}

struct Capture {
  uint64_t reference, trigger, local;
  bool synced = false, created = false, moved = false, removed = false;
  int declared = -1, objects = 0;

  void read(net::LineClient &peer, int timeout) {
    std::string line, bin;
    while (peer.read(line, bin, timeout)) {
      JsonParser parser{line.data(), line.data() + line.size()};
      const auto frame = parser.value();
      CHECK(parser.ok);
      const auto id = uint64_t(frame["id"].number());
      const auto &type = frame["t"].str;
      CHECK(id != reference && id != trigger);
      if (type == "object") {
        const auto parent = uint64_t(frame["parent"].number());
        CHECK(parent != reference && parent != trigger);
      }
      if (type == "sync") declared = frame["objects"].integer();
      if (type == "sync_end") synced = true;
      if (type == "object") ++objects;
      if (id != local) continue;
      created |= type == "object";
      moved |= type == "transform";
      removed |= type == "delete";
    }
  }

  void drain(Editor &editor, net::LineClient &peer) {
    for (int i = 0; i < 4; ++i) editor.step_frame_headless();
    editor.livelink_for_test()->wait_meshes_for_test();
    read(peer, 150);
  }

  void connect(Editor &editor, net::LineClient &peer) {
    CHECK(peer.connect(editor.livelink_for_test()->port()));
    for (int i = 0; i < 200 && !synced; ++i) {
      editor.step_frame_headless();
      read(peer, 5);
    }
    drain(editor, peer);
    CHECK(synced && created);
    CHECK(declared == int(editor.scene().object_count()) - 2 && objects == declared);
  }
};

}  // namespace

void tests_reference_exclusion() {
  test("Live Link keeps engine references and their trigger boxes out of recovery inventories", [] {
    Scene scene;
    auto *reference = scene.create("Wall");
    auto *marker = reference->add<reference_apply::Marker>();
    marker->enabled = false;
    reference->active = false;
    auto *sensor = scene.create("Trigger Box", reference);
    sensor->add<CompoundColliderComponent>()->managed_trigger = true;
    auto *local = scene.create("Wall", reference);
    auto *other = scene.create("Trigger Box", local);
    other->add<CompoundColliderComponent>()->managed_trigger = true;
    std::set<uint64_t> owners{reference->id};
    CHECK(reference_exclusion::inventory(scene, owners));
    CHECK(owners.size() == 2 && owners.count(local->id) && owners.count(other->id));
    auto clone = scene.clone();
    scene.roots.clear();
    CHECK(!reference_exclusion::inventory(scene, owners) && owners.empty());
    CHECK(reference_exclusion::inventory(*clone, owners));
    CHECK(owners.size() == 2 && owners.count(local->id) && owners.count(other->id));
  });

  test("Live Link rejects duplicate IDs even when one owner is hidden by reference filtering", [] {
    Scene scene;
    auto *local = scene.create("Wall");
    auto *reference = scene.create("Wall");
    reference->add<reference_apply::Marker>();
    const auto original = reference->id;
    reference->id = local->id;
    std::set<uint64_t> owners{local->id};
    CHECK(!reference_exclusion::inventory(scene, owners) && owners.empty());
    reference->id = original;
    CHECK(reference_exclusion::inventory(scene, owners) && owners.size() == 1 && owners.count(local->id));
  });

  test("Negotiated transform review publishes only the artist wall and skips engine collision", [] {
    Editor editor;
    editor.init_headless(640, 400);
    auto *reference = editor.scene().create("Wall");
    reference->add<reference_apply::Marker>()->placement = "Unity/room/wall";
    auto *trigger = editor.scene().create("Trigger Box", reference);
    trigger->add<CompoundColliderComponent>()->managed_trigger = true;
    const auto local = std::to_string(editor.scene().create("Wall")->id);
    livelink::Link link;
    CHECK(link.start(0));
    if (!link.running()) return;
    link.set_interval_for_test(0);
    link.sessions().editor_context(&editor, fs::join(test_dir(), "r5-review"));
    net::LineClient peer;
    CHECK(peer.connect(link.port()));
    CHECK(peer.send(R"({"t":"client","app":"Unity","ll125":"1|unity-a|ready|edits=1,ack=1"})"));
    bool published = false;
    for (int i = 1; i <= 200 && !published; ++i) {
      link.tick(editor.scene(), false, i * 0.05, nullptr, 7, "room");
      if (auto *review = link.sessions().review())
        review->set_policy(ll125::ReviewPolicy::Review);
      std::string line, bin;
      while (peer.read(line, bin, 5)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto frame = parser.value();
        CHECK(parser.ok);
        if (frame["t"].str != "ll125_edit_base") continue;
        const auto &id = frame["id"].str;
        CHECK(id != std::to_string(reference->id) && id != std::to_string(trigger->id));
        published |= id == local;
      }
    }
    CHECK(published);
  });

  test("Live Link omits reference meshes and collision on sync, edits, delete, Undo and reconnect", [] {
    Editor editor;
    editor.init_headless(640, 400);
    editor.command("create Cube");
    auto *reference = editor.active_object_for_test();
    CHECK(reference && reference->mesh_filter() && reference->mesh_filter()->mesh);
    if (!reference || !reference->mesh_filter() || !reference->mesh_filter()->mesh) return;
    reference->name = "Wall";
    reference->add<reference_apply::Marker>()->placement = "Unity/room/wall";
    reference->add<ColliderComponent>();
    auto *sensor = editor.scene().create("Trigger Box", reference);
    install_trigger(*sensor, reference->mesh_filter()->mesh);
    editor.scene().create("Authored child", reference);
    auto *local = editor.scene().create("Wall");
    const auto ref_id = reference->id, sensor_id = sensor->id, local_id = local->id;
    editor.commit_change("Reference and local wall");
    editor.step_frame_headless();
    CHECK(editor.livelink_start(0));
    auto *link = editor.livelink_for_test();
    if (!link || !link->running()) return;
    link->immediate_transport_for_test();  // Inject synthetic transport changes independently of saving.
    link->set_interval_for_test(0);
    net::LineClient peer;
    Capture first{ref_id, sensor_id, local_id};
    first.connect(editor, peer);
    CHECK(peer.send(R"({"t":"client","app":"Test","ac":{"versions":[2],"mode":"native","features":["mixed","trigger"],"parts":64,"vertices":0,"triangles":0}})"));
    local->set_local_position(Vec3(1, 0, 0));
    reference->set_local_position(Vec3(2, 0, 0));
    reference->get<ColliderComponent>()->enabled = false;
    reference->mesh_filter()->mesh = std::make_shared<Mesh>(*reference->mesh_filter()->mesh);
    reference->mesh_filter()->mesh->positions[0].x += 0.25f;
    first.drain(editor, peer);
    CHECK(first.moved);
    editor.select_object(ref_id);
    editor.command("delete");
    CHECK(!editor.scene().find(ref_id) && !editor.scene().find(sensor_id));
    first.drain(editor, peer);
    editor.command("undo");
    auto *restored = editor.scene().find(ref_id);
    CHECK(restored && reference_exclusion::excluded(*restored));
    CHECK(editor.scene().find(sensor_id));
    first.drain(editor, peer);
    peer.close();
    net::LineClient again;
    Capture second{ref_id, sensor_id, local_id};
    second.connect(editor, again);
    editor.select_object(local_id);
    editor.command("delete");
    second.drain(editor, again);
    CHECK(second.removed);
  });
}
