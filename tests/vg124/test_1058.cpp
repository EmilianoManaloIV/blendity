// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/json.h"
#include "../../src/editor/vg124/generate.h"
#include "../../src/editor/vg124/pick.h"
#include "../../src/editor/vg124/regenerate.h"
#include "../../src/editor/vg124/sender.h"
#include "../../src/scene/ac123/save.h"
#include "../../src/scene/blockout_object.h"
#include "../../src/scene/vg124/baked.h"
#include "../../src/scene/vg124/save.h"

void run_baked_mesh_1058_tests();

namespace {
using namespace bl::vg124;

void check_transfer(const Scene &scene, Id abc, Id d) {
  const auto &model = scene.volume_groups;
  const auto &profiles = scene.volume_profiles;
  VolumeInputs inputs;
  CHECK(inputs.refresh(scene));
  CHECK(!inputs.refresh(scene));
  const auto &active = inputs.active();
  CHECK(active.size() == 2 && active.count(abc) && active.count(d));
  VolumeSender sender;
  CHECK(sender.update(model, profiles, active).lines.empty());
  const std::string hello = R"({"t":"client","vg":1})";
  sender.offer(hello);
  // No AC2 offer or collider snapshot. Only analytic sensors can resolve.
  const auto first = sender.update(model, profiles, active);
  CHECK(first.sets == 2 && !first.pending);
  CHECK(sender.update(model, profiles, active).lines.empty());
  auto renamed = model;
  renamed.groups[0].label = "Gallery";
  const auto delta = sender.update(renamed, profiles, active);
  CHECK(delta.sets == 1 && !delta.retirements);
  WireReceiver gallery(model.groups[0].id);
  WireEvent event;
  for (const auto &line : delta.lines) CHECK(gallery.accept(line, event) != WireStatus::Rejected);
  CHECK(gallery.active() && event.settings.label == "Gallery" && event.effects.empty());
  CHECK(event.members.size() == 3);
  std::unordered_set<Id> received;
  for (const auto &m : event.members) {
    CHECK(m.shape == Shape::Box && !m.part);
    const auto *original = find_member(model, m.id);
    CHECK(original && original->owner == m.owner && original->half_extents == m.half_extents &&
          std::equal(m.local.m, m.local.m + 16, original->local.m));
    received.insert(m.id);
  }
  CHECK(received == std::unordered_set<Id>(renamed.groups[0].members.begin(), renamed.groups[0].members.end()));
  const auto missing = sender.update(renamed, profiles, {abc});
  CHECK(missing.pending == 1 && missing.retirements == 1);
  for (const auto &line : missing.lines) CHECK(gallery.accept(line, event) != WireStatus::Rejected);
  CHECK(!gallery.active() && event.op == WireOp::Unavailable);
  const auto back = sender.update(renamed, profiles, active);
  CHECK(back.sets == 1);
  for (const auto &line : back.lines) CHECK(gallery.accept(line, event) != WireStatus::Rejected);
  CHECK(gallery.active());
  renamed.groups.pop_back();
  CHECK(sender.update(renamed, profiles, active).retirements == 1);
  const auto restore = sender.update(model, profiles, active);
  CHECK(restore.sets == 2);
  VolumeSender reconnected;
  reconnected.offer(hello);
  const auto replay = reconnected.update(model, profiles, active);
  CHECK(replay.lines == first.lines);
  for (const auto *snapshot : {&first, &replay}) {
    WireReceiver environment(model.groups[0].id), security(model.groups[1].id);
    WireEvent events[2];
    for (const auto &line : snapshot->lines) {
      JsonParser parser{line.data(), line.data() + line.size()};
      const auto id = parser.value()["group"].str;
      const int index = id == std::to_string(model.groups[0].id) ? 0 : 1;
      auto &target = index ? security : environment;
      CHECK(target.accept(line, events[index]) != WireStatus::Rejected);
    }
    CHECK(environment.active() && security.active());
    for (int i : {0, 1}) {
      CHECK(events[i].settings.members == model.groups[i].members);
      CHECK(events[i].settings.label == model.groups[i].label);
    }
    CHECK(events[0].effects.empty());
    CHECK(events[1].effects.size() == 1 && events[1].effects.front().key == "alarm");
    environment.interrupt();
    security.interrupt();
    CHECK(!environment.active() && !security.active());
  }
  Model alarm = model;
  alarm.groups.erase(alarm.groups.begin());
  WireReceiver receiver(model.groups[1].id);
  for (const auto &line : sender.update(alarm, profiles, active).lines)
    CHECK(gallery.accept(line, event) != WireStatus::Rejected);
  CHECK(!gallery.active() && event.op == WireOp::Remove);
  // Reconnect with just B to inspect the complete effect record independently.
  VolumeSender peer;
  peer.offer(hello);
  for (const auto &line : peer.update(alarm, profiles, active).lines)
    CHECK(receiver.accept(line, event) != WireStatus::Rejected);
  CHECK(receiver.active() && event.members.size() == 1 && event.members.front().owner == abc);
  CHECK(event.effects.size() == 1 && event.effects.front().key == "alarm");
  CHECK(event.settings.members == alarm.groups.front().members);
  auto duplicate = alarm;
  const Member *sensor = find_member(alarm, event.members.empty() ? 0 : event.members.front().id);
  CHECK(sensor);
  if (!sensor) return;
  duplicate.members.push_back(*sensor);
  CHECK(!valid_model(duplicate));
  CHECK(peer.update(duplicate, profiles, active).pending == 1);
  CHECK(peer.update(alarm, profiles, active).sets == 1);
}

GameObject *make_floor(Editor &ed, const std::string &labels, float x) {
  auto *root = ed.scene().create("Mansion");
  root->add<Blockout>()->cell = 0.125f;
  root->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  root->add<MeshRenderer>();
  for (char label : labels) {
    auto *room = ed.scene().create(std::string(1, label), root);
    auto *piece = room->add<BlockoutPiece>();
    piece->room = true;
    piece->size = {4, 4, 4};
    piece->wall = piece->floor = piece->ceiling = 0.125f;
    room->set_local_position({x, 2, 2});
    x += 4.25f;
  }
  const Id id = root->id;
  ed.select_for_test(id, false);
  for (int i = 0; i < 3; ++i) ed.step_frame_headless();
  ed.command("blockout wait");
  ed.command("blockout bake");
  ed.step_frame_headless();
  return ed.scene().find(id);
}

void mansion() {
  Editor ed;
  ed.init_headless(900, 600);
  auto *root = make_floor(ed, "ABC", 2);
  auto *wing = make_floor(ed, "D", 18);
  CHECK(root && wing);
  if (!root || !wing) return;
  const Id abc = root->id, d = wing->id;
  root->set_local_position({8, 1, -2});
  root->set_local_rotation(Quat::euler({0, 90, 0}));
  root->set_local_scale({2, 1, 1});
  const auto main = recover_baked_rooms(*root), annex = recover_baked_rooms(*wing);
  CHECK(main.rooms.size() == 3 && annex.rooms.size() == 1);
  if (main.rooms.size() != 3 || annex.rooms.size() != 1) return;

  ac123::Compound original;
  original.owner = abc;
  original.source = main.revision;
  original.high_water = 81;
  ac123::Part part;
  part.id = 81;
  part.size = {4, .125f, 4};
  original.parts.push_back(part);
  std::string data;
  CHECK(ac123::encode_compound(original, data));
  root->add<CompoundColliderComponent>()->data = data;
  auto material = std::make_shared<Material>();
  material->name = "Mansion stone";
  root->get<MeshRenderer>()->materials = {material};
  ed.volume_commit("Original baked mansion");
  const auto baseline = save_volumes(ed.scene());
  const auto depth = ed.undo_depth_for_test();
  auto unchanged = [&](Scene &scene) {
    for (Id id : {abc, d}) {
      auto *go = scene.find(id);
      auto *filter = go ? go->get<MeshFilter>() : nullptr;
      CHECK(filter && filter->mesh && !filter->mesh->uvs.empty());
      if (!filter || !filter->mesh) continue;
      // Includes face offsets, corner indices, UVs and face materials.
      CHECK(blockout_mesh_hash(*filter->mesh) == (id == abc ? main.revision : annex.revision));
      auto *cc = go->get<CompoundColliderComponent>();
      if (id == abc) {
        CHECK(cc && cc->data == data);
        auto *renderer = go->get<MeshRenderer>();
        CHECK(renderer && renderer->materials.size() == 1 && renderer->materials.front() &&
              renderer->materials.front()->name == "Mansion stone");
      }
      else CHECK(!cc);
    }
  };
  unchanged(ed.scene());
  const auto input = capture_generate(ed.scene(), {abc, d});
  CHECK(input);
  if (!input) return;
  auto preview = plan_generate(*input, PortalMode::Room, {}, nullptr, true);
  CHECK(preview.rows.size() == 4);
  CHECK(save_volumes(ed.scene()) == baseline && ed.undo_depth_for_test() == depth);
  const auto result = apply_generate(ed.scene(), *input, preview);
  CHECK(result.changed && result.applied == 4);
  auto &generated = ed.scene().volume_groups;
  CHECK(generated.groups.size() == 1 && generated.members.size() == 4);
  if (generated.groups.size() != 1 || generated.members.size() != 4) return;
  ed.volume_commit("Generate mansion sensors");
  const auto together = save_volumes(ed.scene());
  unchanged(ed.scene());

  // Pick A, C and D at their map positions. Split the unpicked room into its own alarm.
  std::vector<Id> selected, excluded;
  for (const auto &member : generated.members) {
    auto *owner = ed.scene().find(member.owner);
    CHECK(owner);
    if (!owner) return;
    const auto footprint = pick_footprint(member, owner->world_matrix_uncached(), {});
    bool hit = false;
    for (float x : {2.f, 10.f, 18.f}) {
      auto *building = ed.scene().find(x == 18 ? d : abc);
      if (!building) return;
      const auto center = building->world_matrix_uncached().point({x, 2, 2});
      hit |= pick_intersects(footprint, {center.x - .1f, center.z - .1f}, {center.x + .1f, center.z + .1f});
    }
    CHECK(hit == (member.label != "B"));
    (hit ? selected : excluded).push_back(member.id);
  }
  CHECK(selected.size() == 3 && excluded.size() == 1);
  auto &profiles = ed.scene().volume_profiles;
  const auto split = apply_pick_edit(generated, profiles, PickEdit::Split, generated.groups.front().id,
                                     0, excluded, "B");
  CHECK(split.group && generated.groups.size() == 2);
  if (!split.group || generated.groups.size() != 2) return;
  generated.groups[0].label = "A C D";
  generated.groups[0].profile_keys.clear();
  generated.groups[1].profile_keys = {"42"};
  profiles.profiles.push_back({42, "Alarm", "trigger", 1, "alarm", {}});
  ed.volume_commit("Assign mansion sensors");
  CHECK(ed.undo_depth_for_test() == depth + 2);
  const Model scratch = generated;
  Model stale = scratch;
  const auto &box = scratch.members.front();
  const auto prefix = box.provenance.substr(0, box.provenance.rfind('/') + 1);
  const auto retire = preview_regeneration(stale, scratch.groups[box.label == "B" ? 1 : 0].id,
                                           prefix, {}, box.source_revision);
  CHECK(retire.valid && retire.retired.size() == 1);
  CHECK(!apply_regeneration(stale, retire, box.source_revision ^ 1));
  CHECK(apply_regeneration(stale, retire, box.source_revision));
  unchanged(ed.scene());
  const auto authored = save_volumes(ed.scene());
  CHECK(authored != baseline && authored != "invalid");
  std::string malformed;
  CHECK(!load_volumes(authored.substr(0, authored.size() / 2), ed.scene(), malformed));
  CHECK(save_volumes(ed.scene()) == authored);
  ed.command("undo");
  CHECK(save_volumes(ed.scene()) == together);
  unchanged(ed.scene());
  ed.command("undo");
  CHECK(save_volumes(ed.scene()) == baseline);
  ed.command("redo");
  CHECK(save_volumes(ed.scene()) == together);
  unchanged(ed.scene());
  ed.command("redo");
  CHECK(save_volumes(ed.scene()) == authored);
  unchanged(ed.scene());

  Scene reload;
  std::string error;
  CHECK(load_scene_text(save_scene_text(ed.scene()), reload, error));
  unchanged(reload);
  CHECK(save_volumes(reload) == authored);
  const auto &model = reload.volume_groups;
  CHECK(model.groups.size() == 2 && model.members.size() == 4);
  if (model.groups.size() != 2 || model.members.size() != 4) return;
  CHECK(model.groups[0].members.size() == 3 && model.groups[1].members.size() == 1);
  std::unordered_set<std::string> labels;
  for (const auto &m : model.members) {
    labels.insert(m.label);
    const auto &g = model.groups[m.label == "B" ? 1 : 0];
    CHECK(std::count(g.members.begin(), g.members.end(), m.id) == 1);
    CHECK(m.owner == (m.label == "D" ? d : abc));
  }
  CHECK(labels == std::unordered_set<std::string>({"A", "B", "C", "D"}));
  check_transfer(reload, abc, d);
  unchanged(reload);
  auto *floor = reload.find(abc);
  if (!floor) return;
  auto *copy = reload.duplicate(floor);
  CHECK(copy && copy->id != abc && model.groups.size() == 4);
  if (!copy) return;
  copy->set_local_position({8, 5.25f, -2});
  size_t copied = 0;
  for (const auto &m : model.members) {
    if (m.owner != copy->id) continue;
    ++copied;
    CHECK(!find_member(scratch, m.id));
    const auto center = copy->world_matrix_uncached().point(m.local.translation());
    CHECK_NEAR(center.y, 7.25f, 1e-4f);
  }
  CHECK(copied == 3);
  unchanged(reload);
  auto *filter = floor->get<MeshFilter>();
  if (!filter || !filter->mesh || filter->mesh->positions.empty()) return;
  filter->mesh = std::make_shared<Mesh>(*filter->mesh);
  filter->mesh->positions.front().x += 0.25f;
  const auto edited = blockout_mesh_hash(*filter->mesh);
  CHECK(edited != main.revision && recover_baked_rooms(*floor).rooms.empty());
  CHECK(blockout_mesh_hash(*filter->mesh) == edited);
}
} // namespace

void run_vg124_1058_tests() {
  test("1058: baked mansion keeps A C D separate from B through Undo, save and reconnect", mansion);
  run_baked_mesh_1058_tests();
}
