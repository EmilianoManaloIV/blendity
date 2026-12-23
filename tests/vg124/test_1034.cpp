// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/regenerate.h"

namespace {
using namespace bl::vg124;

constexpr GroupId kRoom = 6;
constexpr GroupId kOther = 7;
constexpr char kRegion[] = "blockout/room1/";
constexpr char kOtherRegion[] = "blockout/room10/";

Member box(MemberId id, const std::string &key, Vec3 center, Vec3 half_extents) {
  Member member;
  member.id = id;
  member.owner = 42;
  member.local = Mat4::translate(center);
  member.half_extents = half_extents;
  member.provenance = key;
  return member;
}

Model room_model() {
  Model model;
  model.revision = 9;
  model.members = {
      box(11, "blockout/room1/wall", {3, 1, 0}, {0.125f, 1, 4}),
      box(12, "blockout/room1/door", {3, 1, 1}, {0.25f, 1, 0.5f}),
      box(13, "blockout/room1/floor", {0, -0.125f, 0}, {3, 0.125f, 4}),
      box(14, "blockout/room1/alcove", {3, 1, 3}, {0.5f, 1, 0.5f}),
      box(15, "blockout/room10/wall", {9, 1, 0}, {0.125f, 1, 3}),
      box(17, "blockout/room1/wall", {3, 1, 0}, {0.125f, 1, 4}),
      box(16, "", {-1, 1, 0}, {0.5f, 1, 0.25f}),
  };
  model.members[0].label = "East wall";
  model.members[1].label = "Service door";
  model.members[3].enabled = false;
  model.members[3].label = "Keep alcove clear";
  model.members.back().label = "Hand-shaped sensor";
  for (auto &member : model.members) {
    if (!member.provenance.empty()) member.source_revision = 81;
  }
  Group group;
  group.id = kRoom;
  group.members = {11, 12, 13, 14, 15, 16};
  group.label = "Service floor";
  group.profile_keys = {"112"};
  group.priority = -2;
  group.weight = 0.75f;
  group.blend_distance = 0.25f;
  group.transition_seconds = 0.5f;
  group.layer_mask = 0x3u;
  group.cameras = false;
  Group other;
  other.id = kOther;
  other.members = {17};
  model.groups = {group, other};
  return model;
}

std::vector<Member> edited_boxes(const Model &model) {
  std::vector<Member> generated(model.members.begin(), model.members.begin() + 4);
  for (auto &member : generated) {
    member.id = 0;
    member.label = "Generator label";
    member.enabled = true;
    member.source_revision = 0;
  }
  generated[0].local = Mat4::translate({4, 1, 0});
  generated[1].half_extents.z = 0.75f;
  generated[3].local = Mat4::translate({4, 1, 3});
  return generated;
}

void check_rejected(Model model, GroupId group, const std::string &region,
                    const std::vector<Member> &generated, Id snapshot) {
  const auto revision = model.revision;
  const auto members = model.members.size();
  const auto groups = model.groups.size();
  const auto first_membership = model.groups.front().members;
  const auto wall_before = model.members.front().local.translation().x;
  auto preview = preview_regeneration(model, group, region, generated, snapshot);
  CHECK(!preview.valid);
  CHECK(!preview.error.empty());
  CHECK(!apply_regeneration(model, preview, snapshot));
  CHECK(model.revision == revision);
  CHECK(model.members.size() == members);
  CHECK(model.groups.size() == groups);
  CHECK(!model.members.empty() && model.members.front().local.translation().x == wall_before);
  CHECK(!model.groups.empty() && model.groups.front().members == first_membership);
}

}  // namespace

void run_vg124_1034_tests() {
  using namespace bl::vg124;

  test("Regeneration previews only the moved wall and widened door and keeps their labels", [] {
    auto model = room_model();
    const auto generated = edited_boxes(model);
    CHECK(valid_model(model));
    const auto preview = preview_regeneration(model, kRoom, kRegion, generated, 82);
    CHECK(preview.valid && preview.error.empty());
    CHECK(preview.added.empty() && preview.retired.empty());
    CHECK(std::set<MemberId>(preview.updated.begin(), preview.updated.end()) ==
          (std::set<MemberId>{11, 12}));
    CHECK(preview.updated.size() == 2);

    CHECK(model.members.front().local.translation().x == 3);
    CHECK(model.members[1].half_extents.z == 0.5f);
    CHECK(model.revision == 9);
    CHECK(apply_regeneration(model, preview, 82));
    CHECK(valid_model(model));
    CHECK(model.members.size() == 7);
    const auto *wall = find_member(model, 11);
    const auto *door = find_member(model, 12);
    const auto *floor = find_member(model, 13);
    const auto *alcove = find_member(model, 14);
    const auto *neighbor = find_member(model, 15);
    const auto *hand = find_member(model, 16);
    const auto *other_wall = find_member(model, 17);
    const auto *group = find_group(model, kRoom);
    CHECK(wall && wall->local.translation().x == 4 && wall->label == "East wall" &&
          wall->source_revision == 82);
    CHECK(door && door->half_extents.z == 0.75f && door->label == "Service door" &&
          door->source_revision == 82);
    CHECK(floor && floor->source_revision == 81 && floor->local.translation().y == -0.125f);
    CHECK(alcove && !alcove->enabled && alcove->label == "Keep alcove clear" &&
          alcove->local.translation().x == 3);
    CHECK(other_wall && other_wall->local.translation().x == 3 && other_wall->source_revision == 81);
    CHECK(neighbor && neighbor->local.translation().x == 9 && neighbor->source_revision == 81);
    CHECK(hand && hand->provenance.empty() && hand->label == "Hand-shaped sensor" &&
          hand->local.translation().x == -1);
    CHECK(group && group->members == (std::vector<MemberId>{11, 12, 13, 14, 15, 16}));
    CHECK(group && group->label == "Service floor" &&
          group->profile_keys == std::vector<std::string>{"112"});
    CHECK(group && group->priority == -2 && group->weight == 0.75f &&
          group->blend_distance == 0.25f && group->transition_seconds == 0.5f &&
          group->layer_mask == 0x3u && !group->cameras);

    const auto revision = model.revision;
    const auto repeated = preview_regeneration(model, kRoom, kRegion, generated, 83);
    CHECK(repeated.valid);
    CHECK(repeated.updated.empty() && repeated.added.empty() && repeated.retired.empty());
    CHECK(!apply_regeneration(model, repeated, 83));
    CHECK(model.revision == revision);
  });

  test("Confirming source removal retires its shapes and keeps manual shapes and exclusions", [] {
    auto model = room_model();
    const auto preview = preview_regeneration(model, kRoom, kRegion, {}, 82);
    CHECK(preview.valid && preview.added.empty() && preview.updated.empty());
    CHECK(std::set<MemberId>(preview.retired.begin(), preview.retired.end()) ==
          (std::set<MemberId>{11, 12, 13}));
    CHECK(preview.retired.size() == 3);
    CHECK(apply_regeneration(model, preview, 82));
    CHECK(valid_model(model));
    CHECK(!find_member(model, 11) && !find_member(model, 12) && !find_member(model, 13));
    const auto *alcove = find_member(model, 14);
    const auto *group = find_group(model, kRoom);
    CHECK(alcove && !alcove->enabled && alcove->label == "Keep alcove clear");
    CHECK(find_member(model, 15) && find_member(model, 16) && find_member(model, 17));
    CHECK(group && group->members == (std::vector<MemberId>{14, 15, 16}));
  });

  test("Cancel discards the preview and stale source or scene edits leave the current model intact", [] {
    auto model = room_model();
    const auto generated = edited_boxes(model);
    {
      const auto cancelled = preview_regeneration(model, kRoom, kRegion, generated, 82);
      CHECK(cancelled.valid && !cancelled.updated.empty());
    }
    CHECK(model.revision == 9 && model.members.front().local.translation().x == 3);

    const auto preview = preview_regeneration(model, kRoom, kRegion, generated, 82);
    CHECK(preview.valid);
    CHECK(!apply_regeneration(model, preview, 83));
    CHECK(model.revision == 9 && model.members.front().local.translation().x == 3);

    // An unrelated edit must survive even if its caller has not bumped Model::revision.
    model.members.back().label = "User renamed the sensor while fitting";
    CHECK(!apply_regeneration(model, preview, 82));
    CHECK(model.revision == 9 && model.members.front().local.translation().x == 3);
    CHECK(model.members.back().label == "User renamed the sensor while fitting");
  });

  test("Regeneration leaves old hand-authored shapes and unresolved references intact", [] {
    Model empty;
    const auto absent = preview_regeneration(empty, kRoom, kRegion, {}, 82);
    CHECK(!absent.valid && !apply_regeneration(empty, absent, 82));
    CHECK(empty.members.empty() && empty.groups.empty() && empty.revision == 0);

    Model model;
    model.members = {box(1, "", {-1, 0, 0}, {1, 1, 1})};
    model.members.front().label = "Hand-authored sensor without provenance";
    Group target;
    target.id = kRoom;
    target.members = {1};
    Group partial;
    partial.id = kOther;
    partial.members = {2};
    model.groups = {target, partial};
    CHECK(valid_model(model));

    const auto generated = box(0, "blockout/room1/new", {0, 2, 0}, {1, 1, 1});
    const auto preview = preview_regeneration(model, kRoom, kRegion, {generated}, 82);
    CHECK(preview.valid && preview.updated.empty() && preview.retired.empty());
    CHECK(preview.added.size() == 1);
    if (preview.added.size() != 1) return;
    const auto added = preview.added.front();
    CHECK(added != 0 && added != 1 && added != 2);
    CHECK(apply_regeneration(model, preview, 82));
    const auto *member = find_member(model, added);
    const auto *hand = find_member(model, 1);
    const auto *other = find_group(model, kOther);
    CHECK(valid_model(model));
    CHECK(member && member->owner == generated.owner && member->source_revision == 82);
    CHECK(hand && hand->label == "Hand-authored sensor without provenance" && hand->source_revision == 0 &&
          hand->provenance.empty());
    CHECK(!find_member(model, 2));
    CHECK(other && other->members == std::vector<MemberId>{2});
  });

  test("Regeneration conflicts require review before any shape can change", [] {
    auto model = room_model();
    auto generated = edited_boxes(model);
    model.groups.front().locked = true;
    check_rejected(model, kRoom, kRegion, generated, 82);

    model = room_model();
    model.groups.front().members.push_back(999);
    check_rejected(model, kRoom, kRegion, generated, 82);

    model = room_model();
    model.groups.back().members.push_back(11);
    check_rejected(model, kRoom, kRegion, generated, 82);
    check_rejected(model, kRoom, kRegion, {}, 82);

    model = room_model();
    generated.front().owner = 99;
    check_rejected(model, kRoom, kRegion, generated, 82);
  });

  test("Malformed or incomplete regeneration inputs cannot modify a room", [] {
    const auto model = room_model();
    const auto generated = edited_boxes(model);
    // kOther now has an independent wall. Use an actually missing group here.
    check_rejected(model, 999, kRegion, generated, 82);
    check_rejected(model, kRoom, kRegion, generated, 0);
    check_rejected(model, kRoom, "blockout/room1", generated, 82);

    auto invalid = generated;
    invalid[1].provenance = invalid[0].provenance;
    check_rejected(model, kRoom, kRegion, invalid, 82);
    invalid[1] = generated[1];
    invalid[1].provenance = std::string(kRegion) + "nested/door";
    check_rejected(model, kRoom, kRegion, invalid, 82);
    invalid[1] = generated[1];
    invalid[1].provenance = std::string(kOtherRegion) + "door";
    check_rejected(model, kRoom, kRegion, invalid, 82);
    invalid[1] = generated[1];
    invalid[1].half_extents.z = 0;
    check_rejected(model, kRoom, kRegion, invalid, 82);
    invalid[1] = generated[1];
    invalid[1].local.at(0, 3) = kNaN;
    check_rejected(model, kRoom, kRegion, invalid, 82);

    invalid[1] = generated[1];
    invalid[1].local.at(0, 0) = 0;
    check_rejected(model, kRoom, kRegion, invalid, 82);

    auto duplicate = model;
    duplicate.members[1].provenance = duplicate.members[0].provenance;
    check_rejected(duplicate, kRoom, kRegion, generated, 82);
    duplicate = model;
    duplicate.members[1].id = duplicate.members[0].id;
    check_rejected(duplicate, kRoom, kRegion, generated, 82);
  });

  test("Room output order cannot transfer an exclusion to a surviving box", [] {
    Model model;
    model.members = {box(11, "room/42/9/1", {0, 0, 0}, {1, 1, 1}),
                     box(12, "room/42/9/2", {3, 0, 0}, {1, 1, 1})};
    model.members.front().enabled = false;
    model.members.front().label = "Excluded";
    Group group;
    group.id = kRoom;
    group.members = {11, 12};
    model.groups.push_back(group);
    auto survivor = model.members.back();
    survivor.provenance = "room/42/9/1";
    check_rejected(model, kRoom, "room/42/9/", {survivor}, 82);
    auto moved = model.members;
    moved.back().local = Mat4::translate({4, 0, 0});
    const auto preview = preview_regeneration(model, kRoom, "room/42/9/", moved, 82);
    CHECK(preview.valid && preview.updated == std::vector<MemberId>{12});
  });

  test("Regeneration coalesces room requests and rejects obsolete or cancelled jobs", [] {
    RegenerationQueue queue;
    queue.request(kRoom, kRegion, 81);
    queue.request(kRoom, kRegion, 82);
    RegenerationJob obsolete;
    RegenerationJob next;
    CHECK(queue.pop(obsolete));
    CHECK(obsolete.group == kRoom && obsolete.prefix == kRegion && obsolete.geometry_revision == 82);
    CHECK(!queue.pop(next));

    queue.request(kRoom, kRegion, 83);
    CHECK(!queue.finish(obsolete, 82));
    CHECK(queue.pop(next));
    CHECK(next.geometry_revision == 83 && next.ticket != obsolete.ticket);
    CHECK(!queue.finish(next, 84));

    queue.request(kRoom, kRegion, 84);
    CHECK(queue.pop(next));
    queue.request(kRoom, kOtherRegion, 84);
    RegenerationJob other;
    CHECK(queue.pop(other));
    CHECK(other.prefix == kOtherRegion);
    CHECK(queue.finish(other, 84));
    CHECK(!queue.finish(other, 84));

    queue.request(kOther, kRegion, 85);
    queue.cancel();
    CHECK(!queue.finish(next, 84));
    CHECK(!queue.pop(other));
    queue.request(kRoom, kRegion, 84);
    CHECK(queue.pop(other));
    CHECK(other.ticket != next.ticket);
    CHECK(!queue.finish(next, 84));
    CHECK(queue.finish(other, 84));
  });
}
