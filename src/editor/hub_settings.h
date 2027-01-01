// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/project_settings.h"
#include "../image/export_preferences.h"
#include "hub_shell.h"

namespace bl::hub {

// Read local defaults without creating files or opening a project.
bool read_preferences(project_settings::Store &out, std::string_view profile = "Global");
export_preferences::Preferences export_defaults(const project_settings::Store &settings);
// Only for newly created projects. Unselected fields retain their template values.
bool apply_defaults(const project_settings::Store &defaults, project_settings::Store &new_project);

}  // namespace bl::hub
