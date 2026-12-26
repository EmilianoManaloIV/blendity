// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_interface_panel.h"

namespace bl::artist126::ui126 {

// Keep the base palette where it meets the panel's text and focus contrast needs.
ui::Theme accessible_theme(const ui::Theme &theme);

bool draw_accessible_control(ui::Context &ui, const Recti &rect, const Control &control,
                             ui::Icon icon = ui::Icon::None);
PanelResult draw_accessible_panel(ui::Context &ui, ui::Layout &layout, PanelState &state, Mode &mode,
                                  WorkspaceLayout &preferences, const std::string &workspace,
                                  const std::string &panel, const std::vector<Control> &controls);

}  // namespace bl::artist126::ui126
