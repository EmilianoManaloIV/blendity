// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_lighting_data.h"
#include "a126_lighting_recovery.h"
#include "../../ll125/ll125_pages.h"

namespace bl::artist126::lighting {

// Per BakeAdapter connection. The caller stages on a copy, publishes that copy
// only after an applied receipt and discards it on rejection or disconnect.
struct AtlasOwner {
  LightingRecovery history;
  ll125::AtlasBinding native;
  AtlasOwner(const LightingTarget &target, const std::string &scene) : history(target, scene) {}
  const RecoveryRecord &record() const { return history.record(); }
};
using AtlasHistory = std::map<uint64_t, AtlasOwner>;
bool stage_atlas(const std::string &scene, const std::vector<ll125::BakeOwner> &owners,
                 uint32_t page_count, const ll125::BakeDelta &delta, PageSupport support,
                 const AtlasHistory &confirmed, AtlasHistory &candidate,
                 const std::function<bool(uint64_t)> &allow = {});

}  // namespace bl::artist126::lighting
