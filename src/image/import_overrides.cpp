// SPDX-License-Identifier: GPL-2.0-or-later
#include "import_overrides.h"
#include "../core/project_settings.h"

namespace bl::import_overrides {
namespace {

constexpr std::string Fields::*settings[] = {
    &Fields::resolution, &Fields::format, &Fields::compression};

}  // namespace

Plan plan(const project_settings::Store &project, std::string_view asset_mode,
          const link127::Report &rows, const Snapshot &snapshot, const Fields &compatible) {
  Plan result;
  result.mode = asset_mode.empty() ? project.get("import_mode") : std::string(asset_mode);
  if (result.mode == "export_only") return result;

  const bool enforce = result.mode == "enforce";
  if (!enforce && result.mode != "automatic") {
    result.reason = "Unknown import mode. Kept engine settings.";
    return result;
  }
  if (!snapshot.managed) {
    result.reason = "Live Link does not manage this asset.";
    return result;
  }
  if (!link127::supports(rows, enforce ? "enforce127" : "auto127")) {
    result.reason = "The receiver does not support the selected import mode.";
    return result;
  }

  for (auto field : settings) {
    const auto &target = compatible.*field;
    if (target.empty()) continue;
    const auto &current = snapshot.current.*field;
    const auto &last = snapshot.last_applied.*field;
    if (enforce || snapshot.newly_created) {
      result.writes.*field = target;
    } else if (current.empty() || last.empty()) {
      result.reason = "Kept settings without a current or last applied value.";
    } else if (current != last) {
      result.manual.*field = current;
    } else if (current != target) {
      result.writes.*field = target;
    }
  }
  return result;
}

Fields confirmed(Fields previous, const Plan &proposal, const Fields &successful_readback) {
  for (auto field : settings) {
    const auto &actual = successful_readback.*field;
    if (!(proposal.writes.*field).empty() && !actual.empty()) previous.*field = actual;
  }
  return previous;
}

}  // namespace bl::import_overrides
