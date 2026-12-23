// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../stress/vg124/overlap.h"
#include "../../src/editor/vg124/regenerate.h"
#include "../../src/editor/vg124/sender.h"
#include "../../src/scene/vg124/dispatch.h"
#include "../../src/scene/vg124/inference.h"
#include "../../src/scene/vg124/save.h"
#include "../../src/scene/vg124/world.h"

namespace bl::vg124 {
namespace {

Model lobby() {
  Model model;
  Group group;
  group.id = 100;
  for (Id id : {1, 2}) {
    Member box;
    box.owner = 10;
    box.id = id;
    box.local = Mat4::translate({id == 1 ? 2.f : 6.f, 2, 2});
    box.half_extents = {2, 2, 2};
    model.members.push_back(box);
    group.members.push_back(id);
  }
  model.groups.push_back(group);
  return model;
}

void faults() {
  test("Dense overlapping regions stay occupied across topology changes and restore", [] {
    CHECK(stress::overlap(32) == 0);
  });

  test("Lobby one-shots survive duplicate contacts and reconnect without replay", [] {
    auto model = lobby();
    model.groups.front().profile_keys = {"42"};
    Profile profile;
    profile.id = 42;
    profile.purpose = "trigger";
    profile.key = "lobby";
    ProfileCatalog catalog;
    catalog.profiles.push_back(profile);
    ActionDispatcher actions;
    int entries = 0;
    ActionPolicy policy;
    policy.once_per_visit = true;
    CHECK(actions.bind(profile, policy, [&](const Event &, const Profile &) { ++entries; }));
    SpatialIndex index;
    for (const auto &member : model.members) CHECK(index.upsert(member, Mat4{}));
    OccupancyReducer reducer;
    auto visit = [&](Id step, float x, bool restoring = false) {
      Point actor;
      actor.actor = 200;
      actor.position = {x, 2, 2};
      std::vector<OccupancyContact> contacts;
      for (const auto &hit : index.sample(actor)) {
        contacts.push_back({100, actor.actor, hit.member});
        contacts.push_back({100, actor.actor, hit.member});
      }
      actions.dispatch(model, catalog, reducer.advance(step, contacts, restoring), step, restoring);
    };
    visit(1, -1);
    visit(2, 0.5f);
    visit(3, 4);
    CHECK(entries == 1);
    actions.dispatch(model, catalog, reducer.cancel_all(4), 4);
    actions.stop();
    visit(1, 4, true);
    visit(2, 7.5f);
    visit(3, 9);
    CHECK(entries == 1);
    visit(4, 2);
    CHECK(entries == 2);
  });

  test("Interrupted volume records leave the previous registry intact", [] {
    Scene scene;
    scene.volume_groups = lobby();
    std::string error;
    const auto original = save_volumes(scene);
    CHECK(!original.empty() && original != "invalid");
    for (size_t n = 1; n < original.size(); ++n) {
      CHECK(!load_volumes(std::string_view(original).substr(0, n), scene, error));
      CHECK(save_volumes(scene) == original);
    }
    auto duplicate = original;
    const auto second = duplicate.find("|2|10|0|0|");
    CHECK(second != std::string::npos);
    if (second != std::string::npos) {
      duplicate[second + 1] = '1';
      CHECK(!load_volumes(duplicate, scene, error));
    }
    CHECK(save_volumes(scene) == original);
    CHECK(load_volumes("", scene, error));
    CHECK(save_volumes(scene).empty());
    CHECK(load_volumes(original, scene, error));
    CHECK(save_volumes(scene) == original);
  });

  test("Rapid rebakes coalesce and cancelled jobs cannot replace a room", [] {
    RegenerationQueue queue;
    RegenerationJob job, extra;
    const auto mesh = primitives::cube();
    InferenceRequest request;
    request.owner = 10;
    int polls = 0;
    request.cancelled = [&] { return ++polls >= (request.revision % 2 ? 1 : 4); };
    for (Id i = 1; i <= 64; ++i) {
      for (Id rev = 1; rev <= 128; ++rev) queue.request(100, "room/", rev);
      CHECK(queue.pop(job));
      CHECK(job.geometry_revision == 128 && !queue.pop(extra));
      queue.request(100, "room/", 129);
      queue.cancel();
      CHECK(!queue.finish(job, 128) && !queue.pop(extra));
      polls = 0;
      request.revision = i;
      const auto result = infer_region(*mesh, request);
      CHECK(result.state == InferenceState::Cancelled && result.boxes.empty());
    }
    auto model = lobby();
    Member piece;
    piece.owner = 10;
    piece.provenance = "room/new";
    const auto preview = preview_regeneration(model, 100, "room/", {piece}, 130);
    CHECK(preview.valid);
    CHECK(!apply_regeneration(model, preview, 131));
    CHECK(model.members.size() == 2 && model.groups.front().members.size() == 2);
    CHECK(apply_regeneration(model, preview, 130));
    CHECK(model.members.size() == 3 && model.groups.front().members.size() == 3);
  });

  test("Missing peers and interrupted snapshots cannot replay a retired room", [] {
    auto model = lobby();
    VolumeSender sender;
    const std::string hello = R"({"t":"client","ac":2,"vg":1})";
    for (int i = 0; i < 64; ++i) {
      model.groups.front().label = std::to_string(i);
      const auto absent = sender.update(model, {}, {10});
      CHECK(absent.lines.empty() && absent.pending == 0);
    }
    sender.offer(hello);
    for (int i = 0; i < 64; ++i) {
      const auto waiting = sender.update(model, {}, {});
      CHECK(waiting.pending == 1 && waiting.lines.size() == (i ? 0u : 1u));
    }
    const auto ready = sender.update(model, {}, {10});
    CHECK(ready.pending == 0 && ready.sets == 1 && ready.lines.size() == 1);
    if (ready.lines.size() != 1) return;
    WireReceiver receiver(100);
    WireEvent event;
    auto partial = ready.lines.front();
    const auto pos = partial.find("\"count\":1");
    CHECK(pos != std::string::npos);
    if (pos == std::string::npos) return;
    partial.replace(pos, 9, "\"count\":2");
    CHECK(receiver.accept(partial, event) == WireStatus::Pending);
    CHECK(!receiver.active() && event.members.empty());
    receiver.interrupt();
    CHECK(receiver.accept(ready.lines.front(), event) == WireStatus::Rejected);
    CHECK(!receiver.active());
    model.groups.front().label = "current";
    VolumeSender reconnect;
    reconnect.offer(hello);
    WireReceiver fresh(100);
    const auto sync = reconnect.update(model, {}, {10});
    CHECK(sync.lines.size() == 1);
    if (sync.lines.size() != 1) return;
    CHECK(fresh.accept(sync.lines.front(), event) == WireStatus::Complete);
    CHECK(fresh.active() && event.settings.label == "current" && event.members.size() == 2);
    CHECK(reconnect.update(model, {}, {10}).lines.empty());
    const auto retired = reconnect.update({}, {}, {});
    CHECK(retired.retirements == 1 && retired.lines.size() == 1);
    if (retired.lines.size() != 1) return;
    CHECK(fresh.accept(retired.lines.front(), event) == WireStatus::Complete);
    CHECK(fresh.accept(sync.lines.front(), event) == WireStatus::Rejected);
    CHECK(!fresh.active());
  });

  test("Shared chunk survives rapid handoffs and unloads once after the last request", [] {
    auto model = lobby();
    model.groups.front().profile_keys = {"42"};
    auto other = model.groups.front();
    other.id = 101;
    model.groups.push_back(other);
    Profile profile;
    profile.id = 42;
    profile.purpose = "streaming";
    profile.key = "shared";
    profile.fields["release_delay"] = 2.0;
    ProfileCatalog catalog;
    catalog.profiles.push_back(profile);
    WorldHooks hooks;
    CHECK(hooks.bind(profile));
    auto changes = hooks.update(model, catalog, {{100, 0}, {101, 0}}, 0);
    CHECK(changes.size() == 1 && changes.front().op == WorldOp::Load);
    for (GroupId i = 1; i <= 64; ++i)
      CHECK(hooks.update(model, catalog, {{100 + i % 2, 0}}, i).empty());
    CHECK(hooks.update(model, catalog, {}, 65).empty());
    CHECK(hooks.update(model, catalog, {}, 66).empty());
    changes = hooks.update(model, catalog, {}, 67);
    CHECK(changes.size() == 1 && changes.front().op == WorldOp::Unload);
    CHECK(hooks.stop().empty());
  });
}

} // namespace
} // namespace bl::vg124

void run_vg124_1051_tests() {
  bl::vg124::faults();
}
