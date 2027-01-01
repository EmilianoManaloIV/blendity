// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "editor.h"

namespace bl {

// Saved docks retain the original window numbers, including retired slots.
inline bool retired_window(WindowKind k) {
  return k == WindowKind::Research || k == WindowKind::Draw || k == WindowKind::Layers;
}

bool retired_drawing_window_command(const std::string &line);
bool retired_board_command(const std::string &line);
bool retired_drawing_command(const std::string &line);

}  // namespace bl
