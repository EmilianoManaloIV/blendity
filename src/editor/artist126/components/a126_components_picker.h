// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_components_rules.h"

namespace bl::artist126::components {

RuleResult check_choice(const GameObject &target, const std::string &name, bool locked);
// Returns whether components changed. The caller opens Auto Colliders setup and owns Undo.
bool apply_choice(GameObject &target, const std::string &name, bool locked);
// Searches the extra labels, with the selection's eligible suggestion first.
std::vector<std::string> picker_extras(const GameObject &target, const std::string &lowercase_search);

}  // namespace bl::artist126::components
