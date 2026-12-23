// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"

#include "../../src/scene/vg124/model.h"

namespace {

using namespace bl::vg124;

Member box_member(MemberId id, OwnerId owner) {
  Member member;
  member.id = id;
  member.owner = owner;
  return member;
}

Group group_with_member(GroupId id, MemberId member) {
  Group group;
  group.id = id;
  group.members = {member};
  return group;
}

} // namespace

void run_vg124_1008_tests() {
  test("volume groups: an empty scene has no groups or members", [] {
    const Model model;
    CHECK(valid_model(model));
    CHECK(find_member(model, 1) == nullptr);
    CHECK(find_group(model, 1) == nullptr);
  });

  test("volume groups: rename and reorder preserve identity and a shared shape", [] {
    const MemberId shared_id = 9007199254740993ULL;
    Model model;
    model.members = {box_member(shared_id, 11), box_member(22, 11)};
    model.members[0].label = "Doorway";
    model.members[0].source_revision = 91;
    model.members[0].local = Mat4::translate({2.0f, -3.0f, 1.0f});
    model.groups = {group_with_member(shared_id, shared_id), group_with_member(42, shared_id)};
    model.groups[0].members.push_back(22);
    model.groups[0].label = model.groups[1].label = "Entrance";
    model.groups[0].profile_keys = {"71"};
    model.groups[1].profile_keys = {"72"};
    model.groups[1].actors = false;
    model.groups[1].listeners = false;

    CHECK(valid_model(model));
    model.groups[0].label = "Entry light";
    model.members[0].label = "Entry sensor";
    std::swap(model.groups[0], model.groups[1]);
    std::swap(model.members[0], model.members[1]);
    std::swap(model.groups[1].members[0], model.groups[1].members[1]);

    CHECK(valid_model(model));
    CHECK(find_group(model, shared_id) == &model.groups[1]);
    CHECK(find_group(model, 42) == &model.groups[0]);
    CHECK(find_member(model, shared_id) == &model.members[1]);
    CHECK(find_member(model, 22) == &model.members[0]);
    CHECK(model.groups[1].label == "Entry light");
    CHECK(model.groups[0].label == "Entrance");
    CHECK(model.groups[1].profile_keys == std::vector<std::string>{"71"});
    CHECK(model.groups[0].profile_keys == std::vector<std::string>{"72"});
    CHECK(!model.groups[0].actors && model.groups[0].cameras && !model.groups[0].listeners);
    CHECK(model.groups[1].members == (std::vector<MemberId>{22, shared_id}));
    CHECK(model.groups[0].members == std::vector<MemberId>{shared_id});
    CHECK(model.members[1].label == "Entry sensor");
    CHECK(model.members[1].owner == 11);
    CHECK(model.members[1].source_revision == 91);
    CHECK(model.members[1].local.translation() == Vec3(2.0f, -3.0f, 1.0f));
  });

  test("volume groups: partial loading preserves missing references and explicit trigger choices", [] {
    Model model;
    Member part = box_member(12, 401);
    part.shape = Shape::TriggerPart;
    part.part = 506;
    part.source_revision = 29;
    Member all = box_member(13, 402);
    all.shape = Shape::AllTriggers;
    model.members = {part, all};
    model.groups = {group_with_member(14, 12)};
    model.groups[0].members = {12, 13, 99};
    model.groups[0].profile_keys = {"123456789", "missing-project-profile"};

    CHECK(valid_model(model));
    CHECK(find_member(model, 99) == nullptr);
    CHECK(model.groups[0].members == (std::vector<MemberId>{12, 13, 99}));
    CHECK(model.groups[0].profile_keys == (std::vector<std::string>{"123456789", "missing-project-profile"}));
    CHECK(model.members[0].shape == Shape::TriggerPart);
    CHECK(model.members[0].owner == 401 && model.members[0].part == 506);
    CHECK(model.members[0].source_revision == 29);
    CHECK(model.members[1].shape == Shape::AllTriggers);
    CHECK(model.members[1].owner == 402 && model.members[1].part == 0);
  });

  test("volume groups: disabled records and groups without members remain editable", [] {
    Model model;
    model.members = {box_member(8, 31)};
    model.members[0].enabled = false;
    model.groups = {group_with_member(9, 8)};
    model.groups[0].members.clear();
    model.groups[0].enabled = false;

    CHECK(valid_model(model));
    CHECK(find_member(model, 8) == &model.members[0]);
    CHECK(find_group(model, 9) == &model.groups[0]);
    CHECK(!model.members[0].enabled && !model.groups[0].enabled);
    CHECK(model.groups[0].members.empty());
  });

  test("volume groups: invalid and duplicate identities are refused without dropping records", [] {
    Model model;
    model.members = {box_member(1, 10), box_member(2, 10)};
    model.groups = {group_with_member(1, 1), group_with_member(2, 2)};
    CHECK(valid_model(model));

    model.members[1].id = 1;
    CHECK(!valid_model(model));
    CHECK(model.members.size() == 2 && model.members[1].id == 1);
    model.members[1].id = 0;
    CHECK(!valid_model(model));
    model.members[1].id = 2;
    model.members[1].owner = 0;
    CHECK(!valid_model(model));
    model.members[1].owner = 10;
    model.groups[1].id = 1;
    CHECK(!valid_model(model));
    CHECK(model.groups.size() == 2 && model.groups[1].id == 1);
    model.groups[1].id = 0;
    CHECK(!valid_model(model));
    model.groups[1].id = 2;
    model.groups[1].members = {2, 2};
    CHECK(!valid_model(model));
    model.groups[1].members = {0};
    CHECK(!valid_model(model));
    model.groups[1].members = {2};
    CHECK(valid_model(model));
  });

  test("volume groups: malformed shape geometry and ambiguous collider parts are refused", [] {
    Model model;
    const Member box = box_member(1, 10);
    model.members = {box};
    Member &member = model.members[0];
    CHECK(valid_model(model));

    member.half_extents.x = 0.0f;
    CHECK(!valid_model(model));
    member.half_extents.x = -0.5f;
    CHECK(!valid_model(model));
    member.half_extents.x = kNaN;
    CHECK(!valid_model(model));
    member = box;
    member.local.at(0, 3) = kInf;
    CHECK(!valid_model(model));
    member.local = Mat4();
    member.local.at(3, 2) = 1.0f;
    CHECK(!valid_model(model));
    member = box;
    member.local = Mat4::scale({-1.0f, 2.0f, 0.5f});
    CHECK(valid_model(model));

    member = box;
    member.shape = Shape::Convex;
    member.vertices = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    CHECK(!valid_model(model));
    member.vertices.push_back({0, 0, 1});
    CHECK(valid_model(model));
    member.vertices[3].z = kNaN;
    CHECK(!valid_model(model));

    member = box;
    member.shape = Shape::TriggerPart;
    CHECK(!valid_model(model));
    member.part = 5;
    CHECK(valid_model(model));
    member.shape = Shape::AllTriggers;
    CHECK(!valid_model(model));
    member.shape = Shape::Box;
    CHECK(!valid_model(model));
  });

  test("volume groups: malformed profile keys and effect settings are refused", [] {
    Model model;
    model.members = {box_member(1, 10)};
    model.groups = {group_with_member(1, 1)};
    Group &group = model.groups[0];

    group.profile_keys = {""};
    CHECK(!valid_model(model));
    group.profile_keys = {"77", "77"};
    CHECK(!valid_model(model));
    group.profile_keys = {"77"};
    group.weight = kNaN;
    CHECK(!valid_model(model));
    group.weight = 1.1f;
    CHECK(!valid_model(model));
    group.weight = 1.0f;
    group.color.w = -0.1f;
    CHECK(!valid_model(model));
    group.color.w = 1.0f;
    group.blend_distance = -1.0f;
    CHECK(!valid_model(model));
    group.blend_distance = 1.5f;
    group.transition_seconds = kInf;
    CHECK(!valid_model(model));
    group.transition_seconds = 2.0f;
    CHECK(valid_model(model));
  });

  test("volume groups: decimal identities preserve full precision and reject invalid input", [] {
    const Id ids[] = {1, 9007199254740992ULL, 9007199254740993ULL, std::numeric_limits<Id>::max()};
    for (const Id id : ids) {
      Id decoded = 0;
      CHECK(parse_id(std::to_string(id), decoded));
      CHECK(decoded == id);
    }

    const std::string_view invalid[] = {
        "", "0", "01", "18446744073709551616", "-1", "+1", " 1", "1 ", "1.0", "0x1", "1e2",
        std::string_view("1\0", 2),
    };
    for (const std::string_view value : invalid) {
      Id decoded = 17;
      const bool accepted = parse_id(value, decoded);
      if (accepted || decoded != 17) {
        std::printf("  unexpected parse result for decimal ID '%.*s' (%zu bytes)\n",
                    static_cast<int>(value.size()), value.data(), value.size());
      }
      CHECK(!accepted && decoded == 17);
    }
  });
}
