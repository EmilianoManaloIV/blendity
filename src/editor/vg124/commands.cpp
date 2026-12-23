// SPDX-License-Identifier: GPL-2.0-or-later
#include "commands.h"
#include "../editor.h"
#include "../ui.h"
#include "integration.h"

#include <algorithm>
#include <limits>
#include <unordered_set>
#include <utility>

namespace bl::vg124 {
namespace {

using Bindings = std::map<std::string, Binding>;

GroupResult failure(GroupId id, const char *message) {
  return {false, id, {}, message};
}

GroupResult changed(Model &model, GroupId id) {
  ++model.revision;
  return {true, id, {}, {}};
}

auto locate_group(Model &model, GroupId id) {
  return std::find_if(model.groups.begin(), model.groups.end(),
                      [id](const Group &group) { return id && group.id == id; });
}

std::unordered_set<MemberId> known_members(const Model &model) {
  std::unordered_set<MemberId> known;
  known.reserve(model.members.size());
  for (const Member &member : model.members)
    if (member.id) known.insert(member.id);
  return known;
}

std::string unique_label(const Model &model, std::string label, GroupId except = 0) {
  if (label.empty()) label = "Volume Group";
  std::unordered_set<std::string_view> used;
  used.reserve(model.groups.size());
  for (const Group &group : model.groups)
    if (group.id != except) used.insert(group.label);
  std::string name = label;
  for (size_t suffix = 2; used.count(name); ++suffix)
    name = label + " (" + std::to_string(suffix) + ")";
  return name;
}

GroupId fresh_group_id(const Model &model, const ProfileCatalog &catalog) {
  std::unordered_set<GroupId> used;
  used.reserve(model.groups.size());
  for (const Group &group : model.groups) used.insert(group.id);
  for (GroupId id = model.revision + 1; id; ++id)
    if (!used.count(id) && !catalog.bindings.count(id)) return id;
  return 0;
}

// An empty binding map reserves the retired ID without keeping any overrides.
// Scene IO preserves these keys and reserves them when cloning groups.
void retire_group(ProfileCatalog &catalog, GroupId id) {
  catalog.bindings[id].clear();
}

const Bindings &bindings_for(const ProfileCatalog &catalog, GroupId id) {
  static const Bindings empty;
  const auto found = catalog.bindings.find(id);
  return found == catalog.bindings.end() ? empty : found->second;
}

bool same_bindings(const Bindings &a, const Bindings &b) {
  if (a.size() != b.size()) return false;
  return std::equal(a.begin(), a.end(), b.begin(), [](const auto &lhs, const auto &rhs) {
    return lhs.first == rhs.first && lhs.second.profile_id == rhs.second.profile_id &&
           lhs.second.enabled == rhs.second.enabled && lhs.second.overrides == rhs.second.overrides;
  });
}

bool same_settings(const Group &a, const Group &b) {
  return a.profile_keys == b.profile_keys && a.enabled == b.enabled &&
         a.color.x == b.color.x && a.color.y == b.color.y && a.color.z == b.color.z &&
         a.color.w == b.color.w && a.priority == b.priority && a.weight == b.weight &&
         a.blend_distance == b.blend_distance && a.transition_seconds == b.transition_seconds &&
         a.layer_mask == b.layer_mask && a.actors == b.actors && a.cameras == b.cameras &&
         a.listeners == b.listeners;
}

void append_members(std::vector<MemberId> &members, const std::vector<MemberId> &incoming) {
  std::unordered_set<MemberId> seen(members.begin(), members.end());
  for (MemberId id : incoming)
    if (seen.insert(id).second) members.push_back(id);
}

GroupResult add_group(Model &model, ProfileCatalog &catalog, Group group,
                      const std::string &label, GroupId binding_source = 0) {
  const GroupId id = fresh_group_id(model, catalog);
  if (!id) return failure(binding_source, "No available volume group ID");
  group.id = id;
  group.label = unique_label(model, label);
  const auto &bindings = bindings_for(catalog, binding_source);
  if (binding_source && !bindings.empty()) {
    // Keep the source binding and publish the group only after its override copy succeeds.
    model.groups.reserve(model.groups.size() + 1);
    catalog.bindings.emplace(id, bindings);
  }
  model.groups.push_back(std::move(group));
  return changed(model, id);
}

} // namespace

GroupResult apply_group_command(Model &model, ProfileCatalog &catalog, const GroupCommand &command) {
  const GroupId id = command.group;
  if (!valid_model(model)) return failure(id, "Volume group model is invalid");
  const auto group = locate_group(model, id);
  if (command.op != GroupOp::Create && group == model.groups.end())
    return failure(id, "Volume group was not found");

  GroupResult result{false, id, {}, {}};
  if (command.op == GroupOp::SelectAll) {
    const auto known = known_members(model);
    for (MemberId member : group->members)
      if (known.count(member)) result.selection.push_back(member);
    return result;
  }
  if (group != model.groups.end() && group->locked &&
      command.op != GroupOp::Lock && command.op != GroupOp::Create)
    return failure(id, "Volume group is locked");
  if (!valid_catalog(catalog)) return failure(id, "Volume profile catalog is invalid");
  if (model.revision == std::numeric_limits<Id>::max())
    return failure(id, "Volume group revision exhausted");

  switch (command.op) {
    case GroupOp::Create:
    case GroupOp::Add:
    case GroupOp::BulkAssign: {
      const auto known = known_members(model);
      for (MemberId member : command.members)
        if (!known.count(member)) return failure(id, "Volume member was not found");
      if (command.op == GroupOp::Create) {
        Group created;
        append_members(created.members, command.members);
        return add_group(model, catalog, std::move(created), command.label);
      }
      auto members = group->members;
      append_members(members, command.members);
      if (members.size() == group->members.size()) return result;
      group->members = std::move(members);
      return changed(model, id);
    }
    case GroupOp::Label: {
      std::string label = unique_label(model, command.label, id);
      if (label == group->label) return result;
      group->label = std::move(label);
      return changed(model, id);
    }
    case GroupOp::Remove: {
      const std::unordered_set<MemberId> removed(command.members.begin(), command.members.end());
      if (removed.count(0)) return failure(id, "Volume member ID must be nonzero");
      const auto tail = std::remove_if(group->members.begin(), group->members.end(),
                                       [&removed](MemberId member) { return removed.count(member) != 0; });
      if (tail == group->members.end()) return result;
      group->members.erase(tail, group->members.end());
      return changed(model, id);
    }
    case GroupOp::Split: {
      const std::unordered_set<MemberId> selected(command.members.begin(), command.members.end());
      if (selected.empty() || selected.count(0)) return failure(id, "Select volume members to split");
      auto split = *group;
      split.members.clear();
      std::vector<MemberId> remaining;
      for (MemberId member : group->members)
        (selected.count(member) ? split.members : remaining).push_back(member);
      if (split.members.size() != selected.size() || remaining.empty())
        return failure(id, "Split requires a subset of the group's members");
      const auto source_index = group - model.groups.begin();
      const std::string label = command.label.empty() ? group->label : command.label;
      auto added = add_group(model, catalog, std::move(split), label, id);
      if (added.changed) model.groups[source_index].members = std::move(remaining);
      return added;
    }
    case GroupOp::Merge: {
      const auto source = locate_group(model, command.other);
      if (source == model.groups.end() || source == group)
        return failure(id, "Choose another volume group to merge");
      if (source->locked) return failure(id, "Source volume group is locked");
      if (!command.keep_target_settings &&
          (!same_settings(*group, *source) ||
           !same_bindings(bindings_for(catalog, id), bindings_for(catalog, source->id)))) {
        result.error = "Volume group settings differ. Confirm keeping target settings.";
        result.settings_conflict = true;
        return result;
      }
      auto merged = group->members;
      append_members(merged, source->members);
      retire_group(catalog, source->id);
      group->members = std::move(merged);
      model.groups.erase(source);
      return changed(model, id);
    }
    case GroupOp::Duplicate: {
      const std::string label = command.label.empty() ? group->label : command.label;
      return add_group(model, catalog, *group, label, id);
    }
    case GroupOp::Lock:
      if (group->locked == command.locked) return result;
      group->locked = command.locked;
      return changed(model, id);
    case GroupOp::Delete:
      retire_group(catalog, id);
      model.groups.erase(group);
      return changed(model, 0);
    case GroupOp::SelectAll:
      break;
  }
  return failure(id, "Unknown volume group operation");
}

void draw_group_commands(Editor &editor, ui::Context &u, Recti r) {
  auto &state = editor_state(editor);
  auto &panel = state.commands;
  auto &model = editor.scene().volume_groups;
  if (state.pick.scene_serial && state.pick.scene_serial != editor.scene().serial)
    state.pick = {};
  state.pick.scene = &editor.scene();
  state.pick.scene_serial = editor.scene().serial;
  const Group *active = find_group(model, state.active);
  const Group *source = find_group(model, panel.source);
  const bool editable = editor.volume_editable();
  const bool unlocked = active && !active->locked;
  const bool picked = !state.pick.members.empty();
  if (!source) panel.source = 0;
  if (panel.pending_target && (!source || panel.pending_target != state.active ||
                               panel.pending_revision != editor.volume_revision())) {
    panel.pending_target = 0;
    panel.message.clear();
  }
  const int row_height = u.row_h() + u.px(3);
  if (r.h < 5 * row_height) {
    u.label(r, "Expand the panel to manage groups");
    return;
  }

  auto cell = [&](int row, int col, int count = 3) {
    const int x = col * r.w / count;
    return Recti{r.x + x, r.y + row * row_height, (col + 1) * r.w / count - x - u.px(3), u.row_h()};
  };
  GroupCommand cmd;
  cmd.group = state.active;
  cmd.other = panel.source;
  bool apply = false;
  std::string action;
  auto button = [&](Recti pos, const char *name, GroupOp op, bool ready, const char *why) {
    const bool allowed = editable || op == GroupOp::SelectAll;
    if (u.button_enabled(pos, name, allowed && ready, allowed ? why : "Editing is unavailable here")) {
      cmd.op = op;
      action = name;
      apply = true;
    }
  };

  u.text_field(u.id("vg124_group_label"), cell(0, 0, 2), panel.label, nullptr, "Group name");
  button(cell(0, 2, 4), "New", GroupOp::Create, true, "");
  u.tooltip("Create a group from the picked members, or an empty group if none are picked");
  button(cell(0, 3, 4), "Rename", GroupOp::Label, unlocked && !panel.label.empty(),
         "Select an unlocked group and enter a name");
  button(cell(1, 0), "Select all", GroupOp::SelectAll, active != nullptr, "Select a group");
  u.tooltip("Replace the Pick selection with every available member of the active group");
  button(cell(1, 1), "Add picks", GroupOp::BulkAssign, unlocked && picked, "Pick members and select an unlocked group");
  button(cell(1, 2), "Remove", GroupOp::Remove, unlocked && picked, "Pick members and select an unlocked group");
  u.tooltip("Remove picked members from this group only");
  button(cell(2, 0), "Split", GroupOp::Split, unlocked && picked, "Pick a subset of an unlocked group");
  button(cell(2, 1), "Duplicate", GroupOp::Duplicate, unlocked, "Select an unlocked group");
  button(cell(2, 2), active && active->locked ? "Unlock" : "Lock", GroupOp::Lock, active != nullptr, "Select a group");
  cmd.locked = unlocked;

  if (panel.pending_target) {
    button(cell(3, 0, 2), "Keep target", GroupOp::Merge, unlocked, "Select an unlocked target");
    u.tooltip("Merge members and discard the source settings and profile overrides");
    cmd.keep_target_settings = true;
    if (u.button(cell(3, 1, 2), "Cancel")) {
      panel.pending_target = 0;
      panel.message.clear();
    }
  } else {
    if (u.button_enabled(cell(3, 0), "Set source", editable && unlocked, "Select an unlocked merge source")) {
      panel.source = state.active;
      panel.message.clear();
    }
    button(cell(3, 1), "Merge", GroupOp::Merge, unlocked && source && panel.source != state.active,
           "Set a source, then select another group to keep");
    button(cell(3, 2), "Delete", GroupOp::Delete, unlocked, "Select an unlocked group");
    u.tooltip("Delete this group and its overrides. Keep the member shapes.");
  }
  const std::string status = (active ? active->label : "No group") + "  /  " +
      std::to_string(state.pick.members.size()) + " picked" + (source ? "  /  From " + source->label : "");
  u.label(cell(4, 0, 1), panel.message.empty() ? status : panel.message);
  if (!apply) return;

  if (cmd.op == GroupOp::Create || cmd.op == GroupOp::Split || cmd.op == GroupOp::Duplicate ||
      cmd.op == GroupOp::Label)
    cmd.label = panel.label;
  if (cmd.op == GroupOp::Create || cmd.op == GroupOp::Split || cmd.op == GroupOp::BulkAssign ||
      cmd.op == GroupOp::Remove)
    cmd.members = state.pick.members;
  const auto result = apply_group_command(model, editor.scene().volume_profiles, cmd);
  panel.pending_target = result.settings_conflict ? state.active : 0;
  panel.pending_revision = editor.volume_revision();
  panel.message = result.error;
  if (result.settings_conflict) panel.message = "Settings differ. Discard source settings?";
  if (cmd.op == GroupOp::SelectAll && result.error.empty()) {
    state.pick.members = result.selection;
    state.pick.rooms.clear();
  }
  if (!result.changed) return;
  state.active = cmd.op == GroupOp::Delete ? 0 : result.group;
  if (cmd.op == GroupOp::Merge || (cmd.op == GroupOp::Delete && cmd.group == panel.source))
    panel.source = 0;
  panel.label.clear();
  editor.volume_commit(action + " volume group");
}

} // namespace bl::vg124
