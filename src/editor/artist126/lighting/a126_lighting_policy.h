// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <optional>
#include <string_view>

namespace bl::artist126::lighting {

enum class Policy { Hybrid = 0, Blendity = 1, Engine = 2 };

enum class PolicyStatus {
  Unsupported, Native, Transfer, Rebuild, NeedsSourceBake, NeedsLocalBake,
  PackageMissing, LocalOverride
};

struct Support {
  bool native = false;
  bool compatible_data = false;
  bool can_rebuild = false;
  bool package_missing = false;
  bool local_override = false;
};

struct Decision {
  Policy policy = Policy::Hybrid;
  bool create_native = false;
  bool transfer = false;
  bool rebuild = false;
  PolicyStatus status = PolicyStatus::Unsupported;
};

std::optional<Policy> parse_policy(std::string_view value);
Decision resolve(Policy project, std::optional<Policy> object, Support support);

}  // namespace bl::artist126::lighting
