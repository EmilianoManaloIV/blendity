// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/integration.h"
#include "../../src/scene/blockout_object.h"
#include "../../src/editor/vg124/pick.h"
#include "../../src/scene/vg124/profiles.h"

namespace {

using namespace bl::vg124;

Member room(MemberId id, OwnerId owner, Vec3 center) {
  Member result;
  result.id = id;
  result.owner = owner;
  result.local.m[12] = center.x;
  result.local.m[13] = center.y;
  result.local.m[14] = center.z;
  result.half_extents = {1, 1, 1};
  return result;
}

} // namespace

void run_pick_model_tests() {
  using namespace bl::vg124;
  test("volume picking combines two rooms on one baked mesh and a room on another owner", [] {
    Model model;
    ProfileCatalog profiles;
    model.members = {room(1, 10, {-4, 0, 0}), room(2, 10, {0, 0, 0}),
                     room(3, 10, {4, 0, 0}), room(4, 20, {8, 0, 0})};
    Group alarm;
    alarm.id = 100;
    alarm.label = "Alarm";
    alarm.members = {2};
    alarm.profile_keys = {"42"};
    model.groups = {alarm};
    const Mat4 identity;
    const Vec2 seeds[] = {{-4, 0}, {4, 0}, {8, 0}};
    std::vector<MemberId> selection;
    for (Vec2 seed : seeds)
      for (const Member &member : model.members)
        if (pick_intersects(pick_footprint(member, identity, {}), seed, seed))
          selection.push_back(member.id);
    const PickResult combined = apply_pick_edit(model, profiles, PickEdit::Combine, 0, 0, selection, "West Wing");
    CHECK(combined.error.empty());
    const Group *group = find_group(model, combined.group);
    CHECK(group && group->label == "West Wing" && group->members == (std::vector<MemberId>{1, 3, 4}));
    CHECK(combined.group != alarm.id);
    CHECK(model.members.size() == 4);
    CHECK(model.members[1].owner == 10 && model.members[3].owner == 20);

    const PickResult split = apply_pick_edit(model, profiles, PickEdit::Split, combined.group, 0, {4}, "Annex");
    CHECK(split.group && split.group != combined.group);
    group = find_group(model, combined.group);
    CHECK(group && group->members == (std::vector<MemberId>{1, 3}));
    const PickResult moved = apply_pick_edit(model, profiles, PickEdit::Reassign, combined.group, split.group,
                                             {3}, "");
    CHECK(moved.group == split.group);
    group = find_group(model, split.group);
    CHECK(group && group->members == (std::vector<MemberId>{4, 3}));
    CHECK(model.members[2].owner == 10);
    const Group *unchanged = find_group(model, alarm.id);
    CHECK(unchanged && unchanged->label == alarm.label && unchanged->members == alarm.members &&
          unchanged->profile_keys == alarm.profile_keys);
    CHECK(valid_model(model));
  });

  test("volume picking selects only the requested height and rejects non-room geometry", [] {
    Member lower = room(1, 10, {0, 0, 0});
    const Member upper = room(2, 10, {0, 3, 0});
    const Mat4 identity;
    CHECK(pick_footprint(lower, identity, {}).top < pick_footprint(upper, identity, {}).top);
    CHECK(pick_intersects(pick_footprint(lower, identity, 0), {-2, -2}, {0, 0}));
    CHECK(pick_footprint(upper, identity, 0).polygon.empty());
    CHECK(pick_footprint(lower, identity, 3).polygon.empty());

    lower.local.m[4] = 2;
    const auto angled = pick_footprint(lower, identity, 0.5f);
    CHECK(pick_intersects(angled, {1.5f, 0}, {1.5f, 0}));
    CHECK(!pick_intersects(angled, {-0.5f, 0}, {-0.5f, 0}));
    CHECK(!pick_intersects(angled, {3, -2}, {4, 2}));
    lower.enabled = false;
    CHECK(pick_footprint(lower, identity, {}).polygon.empty());
    lower.enabled = true;
    lower.shape = Shape::TriggerPart;
    CHECK(pick_footprint(lower, identity, {}).polygon.empty());
  });

  test("volume picking refuses missing, disabled and locked inputs atomically", [] {
    Model model;
    ProfileCatalog profiles;
    CHECK(!apply_pick_edit(model, profiles, PickEdit::Combine, 0, 0, {}, "Empty").group);
    CHECK(!apply_pick_edit(model, profiles, PickEdit::Combine, 0, 0, {10}, "Missing").group);
    CHECK(model.groups.empty() && model.revision == 0);

    model.members = {room(1, 10, {}), room(2, 10, {})};
    model.members[1].enabled = false;
    CHECK(!apply_pick_edit(model, profiles, PickEdit::Combine, 0, 0, {1, 2}, "Disabled").group);
    const auto source = apply_pick_edit(model, profiles, PickEdit::Combine, 0, 0, {1, 1}, "Source");
    const auto target = apply_pick_edit(model, profiles, PickEdit::Combine, 0, 0, {1}, "Target");
    CHECK(source.group && target.group);
    if (!source.group || !target.group) return;
    model.groups.back().locked = true;
    const Id revision = model.revision;
    CHECK(!apply_pick_edit(model, profiles, PickEdit::Reassign, source.group, target.group, {1}, "").group);
    CHECK(model.revision == revision && model.groups.front().members == std::vector<MemberId>{1});
    model.groups.back().locked = false;
    CHECK(apply_pick_edit(model, profiles, PickEdit::Reassign, source.group, target.group, {1}, "").group ==
          target.group);
    CHECK(model.groups.front().members.empty() && model.groups.back().members == std::vector<MemberId>{1});

    PickState state;
    state.members = {1};
    state.dragging = true;
    cancel_pick(state);
    CHECK(!state.dragging && state.members == std::vector<MemberId>{1});
  });

  test("volume box picking crosses rotated rooms and skips empty corners", [] {
    const Member member = room(1, 10, {});
    Mat4 owner_world;
    const float diagonal = std::sqrt(0.5f);
    owner_world.m[0] = owner_world.m[2] = owner_world.m[10] = diagonal;
    owner_world.m[8] = -diagonal;
    owner_world.m[12] = 12;
    owner_world.m[13] = 2;
    owner_world.m[14] = -5;
    const auto footprint = pick_footprint(member, owner_world, 2);
    CHECK(pick_intersects(footprint, {11.95f, -7}, {12.05f, -3}));
    CHECK(!pick_intersects(footprint, {13.1f, -3.9f}, {13.2f, -3.8f}));
    CHECK(pick_intersects(pick_footprint(member, owner_world, 3), {12, -5}, {12, -5}));
    CHECK(pick_footprint(member, owner_world, 3.01f).polygon.empty());
  });

  test("volume picking ignores degenerate rooms and invalid slice or pointer values", [] {
    Member member = room(1, 10, {});
    const Mat4 identity;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const auto footprint = pick_footprint(member, identity, {});
    CHECK(!pick_intersects(footprint, {nan, 0}, {0, 0}));
    CHECK(pick_footprint(member, identity, nan).polygon.empty());

    Mat4 collapsed;
    collapsed.m[5] = 0;
    CHECK(pick_footprint(member, collapsed, {}).polygon.empty());
    member.half_extents.x = 0;
    CHECK(pick_footprint(member, identity, {}).polygon.empty());
    member.half_extents.x = nan;
    CHECK(pick_footprint(member, identity, {}).polygon.empty());
  });

  test("volume reassignment leaves both groups intact if the second change fails", [] {
    Model model;
    ProfileCatalog profiles;
    model.members = {room(1, 10, {}), room(2, 20, {})};
    Group north, south;
    north.id = 100;
    north.label = "North";
    north.members = {1};
    south.id = 101;
    south.label = "South";
    south.members = {2};
    model.groups = {north, south};
    model.revision = std::numeric_limits<Id>::max() - 1;
    const Id revision = model.revision;

    // The destination edit can consume the last revision, but removal then fails.
    const auto moved = apply_pick_edit(model, profiles, PickEdit::Reassign, north.id, south.id, {1}, "");
    CHECK(!moved.group && !moved.error.empty());
    CHECK(model.revision == revision);
    CHECK(model.groups.size() == 2);
    const Group *source = find_group(model, north.id);
    const Group *destination = find_group(model, south.id);
    CHECK(source && source->members == north.members);
    CHECK(destination && destination->members == south.members);
  });
}

void run_vg124_1032_tests() {
  run_pick_model_tests();
  test("Pick combines baked rooms from the list in one Undo without changing either mesh", [] {
    Editor editor;
    editor.init_headless(1440, 1080);
    const auto plain = editor.scene().create("Plain Object")->id;
    auto bake = [&](const std::string &name, const std::string &labels, float x) {
      auto *owner = editor.scene().create(name);
      const auto id = owner->id;
      owner->add<Blockout>()->cell = 0.125f;
      owner->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
      owner->add<MeshRenderer>();
      for (char label : labels) {
        auto *child = editor.scene().create(std::string(1, label), owner);
        auto *piece = child->add<BlockoutPiece>();
        piece->room = true;
        piece->size = {4, 4, 4};
        piece->wall = piece->floor = piece->ceiling = 0.125f;
        child->set_local_position({x, 2, 2});
        x += 4.25f;
      }
      editor.select_for_test(id, false);
      r34_steps(editor, 3);
      editor.command("blockout wait");
      editor.command("blockout bake");
      editor.step_frame_headless();
      return id;
    };
    const auto house = bake("House", "ABC", 2);
    const auto annex = bake("Annex", "D", 18);
    auto hash = [&](uint64_t id) -> uint64_t {
      auto *owner = editor.scene().find(id);
      auto *filter = owner ? owner->get<MeshFilter>() : nullptr;
      CHECK(owner && !owner->parent && filter && filter->mesh);
      return filter && filter->mesh ? blockout_mesh_hash(*filter->mesh) : 0;
    };
    const auto main_hash = hash(house), annex_hash = hash(annex);
    CHECK(main_hash && annex_hash);
    editor.select_for_test(house, false);
    editor.select_for_test(annex, true);
    editor.select_for_test(plain, true);
    editor.record_buttons_for_test(true);
    editor.command("volume_groups pick");
    r34_steps(editor, 3);
    auto click = [&](const std::string &label) {
      const auto &buttons = editor.ui_for_test().button_rects;
      const auto found = buttons.find(label);
      CHECK(found != buttons.end());
      if (found == buttons.end()) return false;
      const auto r = found->second;
      r34_click(editor, r.x + r.w / 2, r.y + r.h / 2);
      editor.step_frame_headless();
      return true;
    };
    const auto depth = editor.undo_depth_for_test();
    if (!click("Preview Baked Rooms")) return;
    auto &pick = vg124::editor_state(editor).pick;
    CHECK(pick.previews.size() == 4);
    CHECK(pick.message.find("Recovered 4 room previews") != std::string::npos);
    CHECK(pick.message.find("Plain Object:") != std::string::npos);
    pick.mode = 1;
    pick.label = "Interior";
    if (!click("A / House") || !click("C / House") || !click("D / Annex")) return;
    CHECK(pick.rooms.size() == 3 && editor.scene().volume_groups.members.empty());
    if (!click("Combine")) return;
    const auto &model = editor.scene().volume_groups;
    CHECK(editor.undo_depth_for_test() == depth + 1);
    CHECK(model.groups.size() == 1 && model.groups.front().label == "Interior");
    CHECK(model.members.size() == 3 && pick.members.size() == 3);
    std::set<std::string> labels;
    for (const auto &member : model.members) {
      CHECK(member.owner == (member.label == "D" ? annex : house));
      labels.insert(member.label);
    }
    CHECK(labels == (std::set<std::string>{"A", "C", "D"}));
    CHECK(model.groups.size() == 1 && model.groups.front().members == pick.members);
    CHECK(hash(house) == main_hash && hash(annex) == annex_hash);
    editor.command("undo");
    CHECK(editor.scene().volume_groups.members.empty() && editor.scene().volume_groups.groups.empty());
    CHECK(hash(house) == main_hash && hash(annex) == annex_hash);
    editor.command("redo");
    CHECK(editor.scene().volume_groups.members.size() == 3);
    CHECK(hash(house) == main_hash && hash(annex) == annex_hash);
  });
}
