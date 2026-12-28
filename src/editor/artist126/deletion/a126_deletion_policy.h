// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_deletion_protected.h"
#include <array>

namespace bl::artist126::deletion {

Policy deletion_policy(std::string_view project_setting);

struct PolicyPrompt {
  const char *message;
  std::array<Choice, 2> choices;
  std::array<const char *, 2> labels;
};

std::optional<PolicyPrompt> policy_prompt(Policy policy);

// Keep_source and restore actions are deliberately selected through their own prompt.
// This only approves source removal when both branch admission and the exact source revision hold.
bool accepts_reverse_removal(const DestinationAction &action, const SourceLedger &source,
                             bool unpaused);

}  // namespace bl::artist126::deletion
