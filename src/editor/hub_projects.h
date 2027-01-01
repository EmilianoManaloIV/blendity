// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "hub_shell.h"

namespace bl::hub {
// Allow isolated shell sessions to use their own bookmark directory and folder picker.
using ProjectPicker = std::function<bool(platform::Window *, std::string &)>;
DrawPage projects_in(std::string preferences, ProjectPicker pick);
}  // namespace bl::hub
