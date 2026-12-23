// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/commands.h"

namespace {

using namespace bl::vg124;

Member member(MemberId id, OwnerId owner) {
  Member result;
  result.id = id;
  result.owner = owner;
  return result;
}

GroupResult run(Model &model, ProfileCatalog &catalog, GroupOp op, GroupId id = 0,
                std::vector<MemberId> members = {}, std::string label = {}) {
  GroupCommand command;
  command.op = op;
  command.group = id;
  command.label = std::move(label);
  command.members = std::move(members);
  return apply_group_command(model, catalog, command);
}

} // namespace

void run_vg124_1021_tests() {
  test("volume group creation and labeling resolve name collisions", [] {
    Model model;
    ProfileCatalog catalog;
    const auto first = run(model, catalog, GroupOp::Create);
    const auto second = run(model, catalog, GroupOp::Create);
    CHECK(first.changed && second.changed && model.groups.size() == 2);
    if (model.groups.size() != 2) return;
    CHECK(first.group && second.group && first.group != second.group);
    CHECK(model.groups[0].label == "Volume Group");
    CHECK(model.groups[1].label == "Volume Group (2)");
    CHECK(run(model, catalog, GroupOp::Label, second.group, {}, "Water").changed);
    CHECK(!run(model, catalog, GroupOp::Label, second.group, {}, "Water").changed);
    CHECK(run(model, catalog, GroupOp::Label, first.group, {}, "Water").changed);
    CHECK(model.groups[0].label == "Water (2)");
    CHECK(model.groups[1].label == "Water");
    CHECK(model.revision == 4);
    CHECK(valid_model(model));
  });

  test("volume group assignment spans owners and rejected edits leave state intact", [] {
    Model model;
    model.members = {member(10, 100), member(20, 200), member(30, 300)};
    model.members[1].enabled = false;
    ProfileCatalog catalog;
    CHECK(!run(model, catalog, GroupOp::Create, 0, {10, 0}).error.empty());
    CHECK(model.groups.empty() && model.revision == 0);
    const auto created = run(model, catalog, GroupOp::Create, 0, {10});
    CHECK(created.changed && model.groups.size() == 1);
    if (model.groups.size() != 1) return;
    CHECK(!run(model, catalog, GroupOp::BulkAssign, created.group, {30, 60}).error.empty());
    CHECK(model.groups[0].members == std::vector<MemberId>{10});
    CHECK(model.revision == 1);
    CHECK(run(model, catalog, GroupOp::BulkAssign, created.group, {20, 20, 10}).changed);
    CHECK(!run(model, catalog, GroupOp::Add, created.group, {10, 20}).changed);
    CHECK(run(model, catalog, GroupOp::Add, created.group, {30}).changed);

    // Unresolved links can occur when an owner is unavailable after loading a scene.
    model.groups[0].members.push_back(40);
    const auto selection = run(model, catalog, GroupOp::SelectAll, created.group);
    CHECK(!selection.changed && selection.error.empty());
    CHECK((selection.selection == std::vector<MemberId>{10, 20, 30}));
    CHECK((model.groups[0].members == std::vector<MemberId>{10, 20, 30, 40}));
    CHECK(model.revision == 3);
    CHECK(!run(model, catalog, GroupOp::Remove, created.group, {20, 0}).error.empty());
    CHECK((model.groups[0].members == std::vector<MemberId>{10, 20, 30, 40}));
    CHECK(model.revision == 3);
    CHECK(run(model, catalog, GroupOp::Remove, created.group, {20, 40}).changed);
    CHECK((model.groups[0].members == std::vector<MemberId>{10, 30}));
    CHECK(model.members.size() == 3 && model.members[1].owner == 200);
    CHECK(model.revision == 4 && valid_model(model));
  });

  test("duplicate, split and delete preserve source shapes and other memberships", [] {
    Model model;
    model.members = {member(10, 100), member(20, 200), member(30, 300)};
    model.members[0].shape = Shape::TriggerPart;
    model.members[0].part = 777;
    ProfileCatalog catalog;
    const GroupId first = run(model, catalog, GroupOp::Create, 0, {10, 20, 30}, "Room").group;
    CHECK(first && model.groups.size() == 1);
    if (model.groups.size() != 1) return;
    model.groups[0].profile_keys = {"400"};
    model.groups[0].priority = 9;
    catalog.bindings[first]["400"] = {400, false, {{"volume", 0.5}}};
    const auto duplicate = run(model, catalog, GroupOp::Duplicate, first);
    CHECK(duplicate.changed && duplicate.group != first);
    CHECK(!run(model, catalog, GroupOp::Split, first, {10, 20, 30}).error.empty());
    CHECK(!run(model, catalog, GroupOp::Split, first, {10, 99}).error.empty());
    CHECK(model.groups.size() == 2 && model.revision == 2);
    const auto split = run(model, catalog, GroupOp::Split, first, {30, 10}, "North");
    CHECK(split.changed && model.groups.size() == 3);
    if (model.groups.size() != 3) return;
    CHECK(model.groups[0].members == std::vector<MemberId>{20});
    CHECK((model.groups[1].members == std::vector<MemberId>{10, 20, 30}));
    CHECK((model.groups[2].members == std::vector<MemberId>{10, 30}));
    CHECK(model.groups[1].label == "Room (2)" && model.groups[2].label == "North");
    CHECK(model.groups[2].priority == 9 && model.groups[2].profile_keys == model.groups[0].profile_keys);
    CHECK(catalog.bindings.size() == 3);
    const auto copied = catalog.bindings.find(split.group);
    CHECK(copied != catalog.bindings.end());
    if (copied != catalog.bindings.end()) {
      CHECK(copied->second.count("400") == 1);
      const auto binding = copied->second.find("400");
      if (binding != copied->second.end())
        CHECK(!binding->second.enabled && binding->second.overrides == catalog.bindings[first]["400"].overrides);
    }
    const auto deleted = run(model, catalog, GroupOp::Delete, split.group);
    CHECK(deleted.changed && deleted.group == 0 && model.groups.size() == 2);
    if (model.groups.size() != 2) return;
    CHECK(catalog.bindings.count(split.group) && catalog.bindings.at(split.group).empty() && catalog.bindings.count(duplicate.group) == 1);
    CHECK(model.groups[0].members == std::vector<MemberId>{20});
    CHECK((model.groups[1].members == std::vector<MemberId>{10, 20, 30}));
    CHECK(model.members.size() == 3 && model.members[0].owner == 100 && model.members[0].part == 777);
    CHECK(model.revision == 4 && valid_model(model));
  });

  test("volume group merge respects locks and requires explicit resolution of conflicting settings", [] {
    Model model;
    model.members = {member(10, 100), member(20, 200), member(30, 300)};
    ProfileCatalog catalog;
    const GroupId target = run(model, catalog, GroupOp::Create, 0, {10, 20}, "Target").group;
    const GroupId source = run(model, catalog, GroupOp::Create, 0, {20, 30}, "Source").group;
    CHECK(target && source && model.groups.size() == 2);
    if (model.groups.size() != 2) return;
    CHECK(run(model, catalog, GroupOp::Lock, source).changed);
    CHECK(!run(model, catalog, GroupOp::Lock, source).changed);
    CHECK(!run(model, catalog, GroupOp::Delete, source).error.empty());
    CHECK(!run(model, catalog, GroupOp::Label, source, {}, "Changed").error.empty());
    CHECK(run(model, catalog, GroupOp::SelectAll, source).selection.size() == 2);

    GroupCommand merge;
    merge.op = GroupOp::Merge;
    merge.group = target;
    merge.other = source;
    CHECK(!apply_group_command(model, catalog, merge).error.empty());
    GroupCommand unlock;
    unlock.op = GroupOp::Lock;
    unlock.group = source;
    unlock.locked = false;
    CHECK(apply_group_command(model, catalog, unlock).changed);

    model.groups[0].priority = 2;
    model.groups[1].priority = 9;
    const auto priority_conflict = apply_group_command(model, catalog, merge);
    CHECK(!priority_conflict.changed && priority_conflict.settings_conflict);
    CHECK(model.groups.size() == 2 && model.revision == 4);
    if (model.groups.size() != 2) return;
    CHECK(model.groups[0].priority == 2 && model.groups[1].priority == 9);

    model.groups[1].priority = 2;
    model.groups[0].profile_keys = {"400"};
    model.groups[1].profile_keys = {"400"};
    catalog.bindings[target]["400"] = {400, true, {{"volume", 0.5}}};
    catalog.bindings[source]["400"] = {400, true, {{"volume", 0.7}}};
    const auto conflict = apply_group_command(model, catalog, merge);
    CHECK(!conflict.changed && !conflict.error.empty() && conflict.settings_conflict);
    CHECK(model.groups.size() == 2 && model.revision == 4 && catalog.bindings.size() == 2);
    if (model.groups.size() != 2) return;
    CHECK((model.groups[0].members == std::vector<MemberId>{10, 20}));
    merge.keep_target_settings = true;
    CHECK(apply_group_command(model, catalog, merge).changed);
    CHECK(model.groups.size() == 1 && model.revision == 5);
    if (model.groups.size() != 1) return;
    CHECK(model.groups[0].id == target && model.groups[0].label == "Target");
    CHECK(model.groups[0].priority == 2);
    CHECK((model.groups[0].members == std::vector<MemberId>{10, 20, 30}));
    CHECK(catalog.bindings.count(source) && catalog.bindings.at(source).empty());
    CHECK(catalog.bindings[target]["400"].overrides == Fields({{"volume", 0.5}}));
    CHECK(valid_model(model));
  });

  test("matching volume groups merge without a settings override", [] {
    Model model;
    ProfileCatalog catalog;
    const GroupId target = run(model, catalog, GroupOp::Create, 0, {}, "Target").group;
    const GroupId source = run(model, catalog, GroupOp::Create, 0, {}, "Source").group;
    GroupCommand merge;
    merge.op = GroupOp::Merge;
    merge.group = target;
    merge.other = target;
    CHECK(!apply_group_command(model, catalog, merge).error.empty());
    merge.other = source;
    CHECK(apply_group_command(model, catalog, merge).changed);
    CHECK(model.groups.size() == 1 && model.revision == 3);
    CHECK(!run(model, catalog, GroupOp::Delete, source).error.empty());
    CHECK(model.revision == 3);
  });

  test("deleted volume group IDs cannot refer to later groups in a loaded scene", [] {
    Model model;
    ProfileCatalog catalog;
    for (GroupId id : {1, 2, 3}) {
      Group imported;
      imported.id = id;
      imported.label = "Imported " + std::to_string(id);
      model.groups.push_back(std::move(imported));
    }
    const auto created = run(model, catalog, GroupOp::Create, 0, {}, "Temporary");
    CHECK(created.changed && created.group != 0 && model.revision == 1);
    CHECK(run(model, catalog, GroupOp::Delete, created.group).changed);
    const auto replacement = run(model, catalog, GroupOp::Create, 0, {}, "Replacement");
    CHECK(replacement.changed && replacement.group != created.group);
    const auto stale = run(model, catalog, GroupOp::Label, created.group, {}, "Wrong group");
    CHECK(!stale.changed && !stale.error.empty());
    CHECK(model.groups.size() == 4 && model.revision == 3 && valid_model(model));
  });

  test("retired imported group IDs stay reserved after deletion or merge", [] {
    for (GroupOp op : {GroupOp::Delete, GroupOp::Merge}) {
      Model model;
      ProfileCatalog catalog;
      Group target, source;
      target.id = 1;
      source.id = 2;
      model.groups = {target, source};
      GroupCommand cmd;
      cmd.op = op;
      cmd.group = op == GroupOp::Delete ? 2 : 1;
      cmd.other = 2;
      CHECK(apply_group_command(model, catalog, cmd).changed);
      CHECK(catalog.bindings.count(2) && catalog.bindings.at(2).empty());
      const auto replacement = run(model, catalog, GroupOp::Create);
      CHECK(replacement.changed && replacement.group != 2);
      CHECK(!run(model, catalog, GroupOp::Delete, 2).changed);
      CHECK(model.groups.size() == 2 && model.revision == 2 && valid_catalog(catalog));
    }
  });

  test("ambiguous selections and invalid profile copies are rejected", [] {
    Model model;
    ProfileCatalog catalog;
    model.members = {member(10, 100), member(20, 200)};
    const auto id = run(model, catalog, GroupOp::Create, 0, {10, 20}).group;
    model.groups.push_back(model.groups.front());
    const auto selection = run(model, catalog, GroupOp::SelectAll, id);
    CHECK(!selection.error.empty() && selection.selection.empty());
    model.groups.pop_back();
    catalog.bindings[id]["400"] = {401, true, {}};
    CHECK(!run(model, catalog, GroupOp::Duplicate, id).error.empty());
    CHECK(!run(model, catalog, GroupOp::Split, id, {10}).error.empty());
    CHECK(model.revision == 1 && model.groups.size() == 1 && catalog.bindings.size() == 1);
    CHECK(model.groups.front().members.size() == 2);
  });

  test("malformed volume group data cannot be edited", [] {
    Model model;
    model.members = {member(10, 100), member(10, 200)};
    ProfileCatalog catalog;
    CHECK(!run(model, catalog, GroupOp::Create, 0, {10}).error.empty());
    CHECK(model.groups.empty() && model.revision == 0);
    model.members.pop_back();

    Group existing;
    existing.id = 1;
    existing.label = "Imported";
    model.groups.push_back(existing);
    catalog.bindings[2]["400"] = {400, false, {}};
    const auto created = run(model, catalog, GroupOp::Create);
    CHECK(created.changed && created.group != 0 && created.group != existing.id);
    CHECK(created.group != 2 && model.revision == 1);
    CHECK(catalog.bindings.size() == 1);
    model.groups.push_back(existing);
    CHECK(!run(model, catalog, GroupOp::Delete, 1).error.empty());
    CHECK(model.groups.size() == 3 && model.revision == 1);
    model.groups.pop_back();

    model.revision = std::numeric_limits<Id>::max();
    CHECK(!run(model, catalog, GroupOp::Create).error.empty());
    CHECK(model.groups.size() == 2 && model.revision == std::numeric_limits<Id>::max());
  });
}
