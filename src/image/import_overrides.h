// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "export_preferences.h"
#include "../core/link_capabilities.h"

#include <string>
#include <string_view>

namespace bl::import_overrides {

using Fields = export_preferences::Fields;

// One engine asset, platform and image kind. Only the adapter that just
// created the asset can assert newly_created. Missing history is insufficient.
struct Snapshot {
  bool managed = false;
  bool newly_created = false;
  Fields current, last_applied;
};

struct Plan {
  std::string mode, reason;
  Fields writes, manual;
};

// Recompute immediately before applying. Supply compatible settings in the
// same canonical engine representation as current. Empty fields are skipped.
Plan plan(const project_settings::Store &project, std::string_view asset_mode,
          const link127::Report &rows, const Snapshot &snapshot, const Fields &compatible);

// Persist only after success. Omit failed fields from successful_readback.
Fields confirmed(Fields previous, const Plan &proposal, const Fields &successful_readback);

}  // namespace bl::import_overrides
