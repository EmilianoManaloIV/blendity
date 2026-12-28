// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_lighting_policy.h"

namespace bl::artist126::lighting {

std::optional<Policy> parse_policy(std::string_view value) {
  if (value == "hybrid") return Policy::Hybrid;
  if (value == "blendity") return Policy::Blendity;
  if (value == "engine") return Policy::Engine;
  return std::nullopt;
}

Decision resolve(Policy project, std::optional<Policy> object, Support support) {
  Decision decision;
  decision.policy = object.value_or(project);
  if (support.local_override) {
    decision.status = PolicyStatus::LocalOverride;
    return decision;
  }
  if (support.package_missing) {
    decision.status = PolicyStatus::PackageMissing;
    return decision;
  }

  decision.create_native = support.native;
  if (decision.policy != Policy::Engine && support.compatible_data) {
    decision.transfer = true;
    decision.status = PolicyStatus::Transfer;
  } else if (decision.policy != Policy::Blendity && support.can_rebuild) {
    decision.rebuild = true;
    decision.status = PolicyStatus::Rebuild;
  } else if (support.native) {
    decision.status = decision.policy == Policy::Blendity ? PolicyStatus::NeedsSourceBake
                                                         : PolicyStatus::NeedsLocalBake;
  }
  return decision;
}

}  // namespace bl::artist126::lighting
