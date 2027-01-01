// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "link_identity.h"

#include <cstdint>
#include <string>

namespace bl::link_duplicates {

enum class Origin { Unknown, Manual, IntentionalCopy, Generated };
enum class Usage { Unknown, Referenced, Unused };
enum class Decision { Keep, Replay, Review, Quarantine };

struct Resource {
  link_identity::Target target;
  int lod = 0;
  std::string native_id;  // Stable local token for the observed resource.
  Origin origin = Origin::Unknown;

  // From a trusted local creation record for this target and LOD, never copied object metadata.
  std::string created_id;
  std::string delivery;  // Identifies the exact applied payload across retries.
  std::uint64_t revision = 0;
  bool unchanged = false;  // Native contents still verified against that delivery.
  Usage usage = Usage::Unknown;
  bool quarantined = false;
};

// Compare under one native snapshot with the current authoritative active resource.
// Replay is a no-op. Only Quarantine permits moving the candidate into reversible
// isolation. Recheck before moving if the snapshot changed. Never remove placements.
Decision reconcile(const link_identity::Scope &trusted, const Resource &active,
                   const Resource &candidate);

}  // namespace bl::link_duplicates
