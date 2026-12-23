// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/model.h"
#include "../../scene/vg124/profiles.h"

namespace bl::vg124 {

enum class GroupOp {
  Create, Label, Add, Remove, SelectAll, Split, Merge, Duplicate, Lock, Delete, BulkAssign
};

struct GroupCommand {
  GroupOp op = GroupOp::Create;
  GroupId group = 0, other = 0;
  std::string label;
  std::vector<MemberId> members;
  bool locked = true, keep_target_settings = false;
};

struct GroupResult {
  bool changed = false;
  GroupId group = 0;
  std::vector<MemberId> selection;
  std::string error;
  bool settings_conflict = false;
};

// Call volume_commit once after a changed result. SelectAll is read-only.
GroupResult apply_group_command(Model &, ProfileCatalog &, const GroupCommand &);

} // namespace bl::vg124

namespace bl {
class Editor;
struct Recti;
namespace ui { class Context; }
namespace vg124 {

struct GroupCommandState {
  std::string label, message;
  GroupId source = 0;
  GroupId pending_target = 0;
  Id pending_revision = 0;
};

void draw_group_commands(Editor &, ui::Context &, Recti);

} // namespace vg124
} // namespace bl
