// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_interface_workspace.h"
#include "../../ui.h"

namespace bl::artist126::ui126 {

struct PanelState {
  bool expanded = false;
  bool customizing = false;
};

struct PanelResult {
  std::string activated;
  bool layout_changed = false;
  bool mode_changed = false;
};

bool draw_control(ui::Context &ui, const Recti &rect, const Control &control, ui::Icon icon = ui::Icon::None);
PanelResult draw_panel(ui::Context &ui, ui::Layout &layout, PanelState &state, Mode &mode, WorkspaceLayout &preferences,
                       const std::string &workspace, const std::string &panel, const std::vector<Control> &controls);

}  // namespace bl::artist126::ui126
