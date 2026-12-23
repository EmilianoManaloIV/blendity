// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/model.h"
#include "../../scene/vg124/profiles.h"

namespace bl {
class Editor;
struct Recti;
namespace ui {
class Context;
}
namespace vg124 {

struct InspectorState {
  std::vector<GroupId> selection;
  Id revision = 0, model_revision = 0;
  GroupId anchor = 0;
  ProfileTarget target = ProfileTarget::Blendity;
  std::string key, message;
  int height = 0;
  bool picking = false, library = false, shared = false;
};

enum class InspectorOp { Setting, Attach, Detach, Create, Override, Reset, Shared, Add, Remove };
struct InspectorEdit {
  InspectorOp op = InspectorOp::Setting;
  std::string field, value, key;
  bool confirmed = false;
};

// Empty error means success. A changed revision means one Undo step.
std::string inspect_edit(Model &, ProfileCatalog &, const std::vector<GroupId> &, const InspectorEdit &);
void draw_inspector(Editor &, ui::Context &, Recti, InspectorState &, GroupId active);

} // namespace vg124
} // namespace bl
