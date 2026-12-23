// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/sender.h"
#include "../../src/scene/ac123/wire.h"

namespace {
using namespace bl::vg124;
namespace ac = bl::ac123;

constexpr char kOffered[] =
    R"({"t":"client","vg":1,"ac":{"versions":[2],"mode":"native","features":["trigger"],"parts":64,"vertices":64,"triangles":124}})";
constexpr Id kHall = 10, kRoom = 20, kOwner = 40, kOther = 50, kPart = 60, kSource = 70;

Group group(Id id, const char *label, std::initializer_list<Id> members) {
  Group g;
  g.id = id;
  g.label = label;
  g.members = members;
  return g;
}

Member box(Id id, Id owner) {
  Member m;
  m.id = id;
  m.owner = owner;
  m.local = Mat4::translate({3, -2, 1});
  m.half_extents = {2, 3, 4};
  return m;
}

Member trigger(Id id, Shape shape, Id part = 0) {
  auto m = box(id, kOwner);
  m.shape = shape;
  m.part = part;
  return m;
}

ac::WireResult collider(Id seq, bool trigger_part = true, bool supported = true) {
  ac::WireEvent e;
  e.owner = kOwner;
  e.seq = seq;
  e.source = kSource;
  ac::Part p;
  p.id = kPart;
  p.size = {2, 3, 4};
  p.trigger = trigger_part;
  e.parts.push_back(p);
  auto caps = ac::wire_caps(kOffered);
  caps.trigger = supported;
  return ac::wire_encode(e, caps);
}

WireEvent receive_one(WireReceiver &receiver, const VolumeUpdate &update) {
  WireEvent e;
  CHECK(update.lines.size() == 1);
  if (update.lines.size() == 1) CHECK(receiver.accept(update.lines.front(), e) == WireStatus::Complete);
  return e;
}
} // namespace

void run_vg124_1041_tests() {
  using namespace bl::vg124;
  test("Volume Link sends current membership only after each peer offers support", [] {
    const std::unordered_set<Id> active{kOwner};
    Model model;
    model.members = {trigger(1, Shape::TriggerPart, kPart), trigger(2, Shape::AllTriggers)};
    model.groups = {group(kHall, "Earlier name", {1, 2})};
    VolumeSender legacy, delayed;
    legacy.offer(R"({"t":"client"})");
    delayed.offer(R"({"t":"client","vg":0})");
    const auto ac2 = collider(1);
    CHECK(!ac2.line.empty() && !ac2.unsupported);
    legacy.collider(kOwner, {ac2.line});
    CHECK(legacy.update(model, {}, active).lines.empty());
    CHECK(delayed.update(model, {}, active).lines.empty());
    model.groups[0].label = "Current name";
    delayed.offer(kOffered);
    CHECK(!legacy.offered() && delayed.offered());
    delayed.collider(kOwner, {R"({"t":"collider","id":40,"shape":"none"})", ac2.line});
    WireReceiver receiver(kHall);
    auto update = delayed.update(model, {}, active);
    auto e = receive_one(receiver, update);
    CHECK(update.sets == 1 && update.pending == 0 && update.retirements == 0);
    CHECK(e.group == kHall && e.seq == 1 && e.settings.label == "Current name");
    CHECK(e.members.size() == 2 && receiver.active());
    if (e.members.size() == 2) {
      CHECK(e.members[0].shape == Shape::TriggerPart && e.members[0].part == kPart);
      CHECK(e.members[1].shape == Shape::AllTriggers && e.members[1].part == 0);
      CHECK(e.members[0].source_revision == kSource && e.members[1].source_revision == kSource);
    }
    CHECK(model.members[0].source_revision == 0 && model.members[1].source_revision == 0);
    CHECK(delayed.update(model, {}, active).lines.empty());
    CHECK(legacy.update(model, {}, active).lines.empty());

    // A replacement AC2 set can invalidate contacts without changing the authored source.
    delayed.collider(kOwner, {collider(2).line});
    e = receive_one(receiver, delayed.update(model, {}, active));
    CHECK(e.seq == 2 && receiver.active());
    VolumeSender reconnected;
    reconnected.offer(kOffered);
    reconnected.collider(kOwner, {ac2.line});
    WireReceiver fresh(kHall);
    e = receive_one(fresh, reconnected.update(model, {}, active));
    CHECK(e.seq == 1 && fresh.active());
  });

  test("Volume Link retires only unavailable groups and restores them in sequence", [] {
    std::unordered_set<Id> active{kOwner, kOther};
    Model model;
    VolumeSender sender;
    sender.offer(kOffered);
    // An older scene and empty catalog introduce no synthetic groups.
    const auto empty = sender.update(model, {}, active);
    CHECK(empty.lines.empty() && empty.pending == 0);
    model.members = {trigger(1, Shape::TriggerPart, kPart), box(2, kOther)};
    model.groups = {group(kHall, "Hall", {1}), group(kRoom, "Room", {2})};
    sender.collider(kOwner, {collider(1).line});
    WireReceiver hall(kHall), room(kRoom);
    WireEvent hall_event, room_event;
    const auto installed = sender.update(model, {}, active);
    CHECK(installed.sets == 2 && installed.lines.size() == 2);
    if (installed.lines.size() != 2) return;
    CHECK(hall.accept(installed.lines[0], hall_event) == WireStatus::Complete && hall.active());
    CHECK(room.accept(installed.lines[1], room_event) == WireStatus::Complete && room.active());
    CHECK(room_event.members.size() == 1 && room_event.members.front().shape == Shape::Box);
    CHECK(room_event.members.size() == 1 && room_event.members.front().local.m[12] == 3);

    const auto unsupported = collider(2, true, false);
    CHECK(!unsupported.line.empty() && unsupported.unsupported);
    sender.collider(kOwner, {unsupported.line});
    auto update = sender.update(model, {}, active);
    hall_event = receive_one(hall, update);
    CHECK(hall_event.op == WireOp::Unavailable && hall_event.seq == 2 && !hall.active());
    CHECK(update.pending == 1 && update.retirements == 1 && update.sets == 0 && room.active());
    update = sender.update(model, {}, active);
    CHECK(update.lines.empty() && update.pending == 1);

    // A solid part with the right ID and a trigger with the wrong source both stay pending.
    sender.collider(kOwner, {collider(3, false).line});
    CHECK(sender.update(model, {}, active).lines.empty());
    sender.collider(kOwner, {collider(4).line});
    model.members[0].source_revision = kSource + 1;
    update = sender.update(model, {}, active);
    CHECK(update.lines.empty() && update.pending == 1);
    model.members[0].source_revision = kSource;
    hall_event = receive_one(hall, sender.update(model, {}, active));
    CHECK(hall_event.seq == 3 && hall.active() && room.active());

    active.erase(kOwner);
    hall_event = receive_one(hall, sender.update(model, {}, active));
    CHECK(hall_event.seq == 4 && hall_event.op == WireOp::Unavailable && !hall.active());
    active.insert(kOwner);
    model.members.push_back(model.members.front());
    CHECK(sender.update(model, {}, active).lines.empty());
    model.members.pop_back();
    model.groups[0].members = {999};
    update = sender.update(model, {}, active);
    CHECK(update.lines.empty() && update.pending == 1);
    CHECK(model.groups[0].members == std::vector<Id>{999});
    model.groups[0].members = {1};
    model.groups[0].enabled = false;
    hall_event = receive_one(hall, sender.update(model, {}, active));
    CHECK(hall_event.seq == 5 && hall_event.op == WireOp::Set && !hall_event.settings.enabled);
    CHECK(!hall.active() && room.active());

    const Group removed = model.groups.front();
    model.groups.erase(model.groups.begin());
    hall_event = receive_one(hall, sender.update(model, {}, active));
    CHECK(hall_event.seq == 6 && hall_event.op == WireOp::Remove && room.active());
    CHECK(sender.update(model, {}, active).lines.empty());
    model.groups.push_back(removed);
    model.groups.back().enabled = true;
    hall_event = receive_one(hall, sender.update(model, {}, active));
    CHECK(hall_event.seq == 7 && hall.active() && room.active());
  });

  test("Volume Link sends only current enabled requests resolved by decimal profile ID", [] {
    Model model;
    model.members = {box(1, kOwner)};
    model.groups = {group(kHall, "Hall", {1})};
    model.groups[0].profile_keys = {"42", "43", "042", "hall", "99"};
    ProfileCatalog profiles;
    profiles.profiles = {{42, "Hall music", "audio", 1, "hall", {{"gain", 0.5}}},
                         {43, "Muted music", "audio", 1, "muted", {{"gain", 1.0}}}};
    profiles.bindings[kHall]["42"] = {42, true, {{"gain", 0.25}}};
    profiles.bindings[kHall]["43"] = {43, false, {}};
    VolumeSender sender;
    sender.offer(kOffered);
    WireReceiver hall(kHall);
    auto e = receive_one(hall, sender.update(model, profiles, {kOwner}));
    CHECK(e.effects.size() == 1 && e.effects.front().id == 42 && e.effects.front().key == "hall");
    if (e.effects.size() == 1) {
      const auto gain = e.effects.front().fields.find("gain");
      CHECK(gain != e.effects.front().fields.end() && gain->second == FieldValue(0.25));
    }
    CHECK(profiles.profiles.front().fields.at("gain") == FieldValue(0.5));
    CHECK(sender.update(model, profiles, {kOwner}).lines.empty());
    profiles.bindings[kHall]["42"].enabled = false;
    e = receive_one(hall, sender.update(model, profiles, {kOwner}));
    CHECK(e.seq == 2 && e.effects.empty());
  });

  test("Volume Link notices same-revision edits and inherited owner activity", [] {
    Scene scene;
    GameObject *parent = scene.create("Parent");
    const GameObject *owner = scene.create("Volume owner", parent);
    const GameObject *other = scene.create("Other volume owner");
    auto &model = scene.volume_groups;
    model.revision = 17;
    model.groups = {group(kHall, "Hall", {1}), group(kRoom, "Room", {2})};
    model.groups.front().profile_keys = {"42"};
    model.members = {box(1, owner->id), box(2, other->id)};
    auto &profiles = scene.volume_profiles;
    profiles.profiles = {{42, "Hall music", "audio", 1, "hall", {{"gain", 0.5}}}};
    auto &binding = profiles.bindings[kHall]["42"];
    binding = {42, true, {{"gain", 0.25}}};

    VolumeInputs inputs;
    CHECK(inputs.refresh(scene));
    CHECK(inputs.active().size() == 2 && inputs.active().count(owner->id) && inputs.active().count(other->id));
    CHECK(!inputs.refresh(scene));

    model.groups.front().label = "Revised hall";
    CHECK(inputs.refresh(scene));
    CHECK(!inputs.refresh(scene));
    model.members.front().half_extents.x += 1;
    CHECK(inputs.refresh(scene));
    CHECK(!inputs.refresh(scene));
    binding.overrides["gain"] = 0.75;
    CHECK(inputs.refresh(scene));
    CHECK(!inputs.refresh(scene));

    parent->active = false;
    CHECK(inputs.refresh(scene));
    CHECK(!inputs.active().count(owner->id) && inputs.active().count(other->id));
    CHECK(!inputs.refresh(scene));
    parent->active = true;
    CHECK(inputs.refresh(scene));
    CHECK(inputs.active().size() == 2 && inputs.active().count(owner->id) && inputs.active().count(other->id));
    CHECK(!inputs.refresh(scene));
    CHECK(model.revision == 17);
  });

  test("Volume Link retires old membership when a new scene reuses the same IDs", [] {
    const std::unordered_set<Id> active{kOwner};
    Model model;
    model.members = {box(1, kOwner)};
    model.groups = {group(kHall, "Hall", {1})};
    model.revision = 17;
    VolumeSender sender;
    sender.offer(kOffered);
    CHECK(!sender.scene(100));
    WireReceiver hall(kHall);
    const auto first = receive_one(hall, sender.update(model, {}, active));
    CHECK(first.group == kHall && first.seq == 1 && first.op == WireOp::Set && hall.active());
    CHECK(!sender.scene(100) && !sender.dirty());
    CHECK(sender.update(model, {}, active).lines.empty());

    CHECK(sender.scene(101) && sender.dirty());
    const auto switched = sender.update(model, {}, active);
    CHECK(switched.retirements == 1 && switched.sets == 1 && switched.pending == 0);
    CHECK(switched.lines.size() == 2);
    if (switched.lines.size() != 2) return;
    WireEvent e;
    CHECK(hall.accept(switched.lines[0], e) == WireStatus::Complete && !hall.active());
    CHECK(e.group == kHall && e.seq == first.seq + 1 && e.op == WireOp::Remove);
    CHECK(hall.accept(switched.lines[1], e) == WireStatus::Complete && hall.active());
    CHECK(e.group == kHall && e.seq == first.seq + 2 && e.op == WireOp::Set);
    CHECK(e.settings.label == first.settings.label && e.settings.members == first.settings.members);
    CHECK(!sender.scene(101) && !sender.dirty());
    CHECK(sender.update(model, {}, active).lines.empty());
  });

  test("Volume Link chunks large replacements and interrupted sets leave other groups active", [] {
    const std::unordered_set<Id> active{kOwner, kOther};
    Model model;
    model.members = {box(1, kOwner), box(2, kOther)};
    model.groups = {group(kHall, "Hall", {1}), group(kRoom, "Room", {2})};
    VolumeSender sender;
    sender.offer(kOffered);
    WireReceiver hall(kHall), room(kRoom);
    WireEvent e;
    const auto initial = sender.update(model, {}, active);
    CHECK(initial.lines.size() == 2);
    if (initial.lines.size() != 2) return;
    CHECK(hall.accept(initial.lines[0], e) == WireStatus::Complete && hall.active());
    CHECK(room.accept(initial.lines[1], e) == WireStatus::Complete && room.active());

    for (Id id = 3; id <= 13000; ++id) {
      model.members.push_back(box(id, kOwner));
      model.groups[0].members.push_back(id);
    }
    const auto interrupted = sender.update(model, {}, active);
    CHECK(interrupted.sets == 1 && interrupted.retirements == 0);
    CHECK(interrupted.lines.size() > 1);
    if (interrupted.lines.size() < 2) return;
    CHECK(hall.accept(interrupted.lines[0], e) == WireStatus::Pending);
    CHECK(!hall.active() && room.active());
    CHECK(hall.accept(interrupted.lines[0], e) == WireStatus::Rejected);
    CHECK(hall.accept(interrupted.lines[1], e) == WireStatus::Rejected);
    CHECK(!hall.active() && room.active());
    CHECK(sender.update(model, {}, active).lines.empty());

    model.groups[0].label = "Revised hall";
    const auto complete = sender.update(model, {}, active);
    CHECK(complete.sets == 1 && complete.lines.size() > 1);
    for (size_t i = 0; i < complete.lines.size(); ++i) {
      CHECK(complete.lines[i].size() <= 1048576);
      const bool last = i + 1 == complete.lines.size();
      CHECK(hall.accept(complete.lines[i], e) == (last ? WireStatus::Complete : WireStatus::Pending));
      CHECK(hall.active() == last && room.active());
    }
    CHECK(e.seq == 3 && e.settings.label == "Revised hall");
    CHECK(e.settings.members == model.groups[0].members && e.members.size() == model.groups[0].members.size());
  });
}
