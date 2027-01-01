// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/link_capabilities.h"
#include "export_preferences.h"

#include <string>
#include <string_view>

namespace bl::export_presets {

struct Proposal {
  std::string summary;
  export_preferences::Preferences limits;
};

// Preview only. Use nonempty long-edge limits as fallbacks for unset fields
// after resolving manual preferences. Refresh when the target or peer changes.
Proposal propose(std::string_view destination, std::string_view target, const link127::Report &rows);

}  // namespace bl::export_presets
