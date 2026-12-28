// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_identity.h"

namespace bl::ll125 {

// Evaluated signatures for one binding. Zero means absent (including clears).
// Include changes to referenced content, even when the asset token stays fixed.
struct DeltaFields {
  std::uint64_t mesh = 0, transform = 0, uv = 0, shader = 0;
  std::uint64_t image = 0, collider = 0, lighting = 0;
  bool contributes_gi = false;
};

enum DeltaChange : unsigned {
  DeltaMesh = 1u << 0,
  DeltaTransform = 1u << 1,
  DeltaUv = 1u << 2,
  DeltaShader = 1u << 3,
  DeltaImage = 1u << 4,
  DeltaCollider = 1u << 5,
  DeltaLighting = 1u << 6,
  DeltaGi = 1u << 7,
  DeltaAsset = 1u << 8,
  DeltaDelete = 1u << 9,
};

enum DeltaInvalidation : unsigned {
  DeltaPlacement = 1u << 0,
  DeltaBake = 1u << 1,
  DeltaMapping = 1u << 2,
  DeltaFit = 1u << 3,
};

struct SceneDelta {
  IdentityResult result = IdentityResult::Rejected;
  unsigned changed = 0;
  unsigned invalidated = 0;
  std::string previous_asset;
};

// One tracker per peer/session. Submit every affected instance of a shared asset.
// apply advances the baseline. Discard on disconnect or dropped delivery.
class DeltaTracker {
 public:
  DeltaTracker(const std::string &scene, const std::string &owner);
  SceneDelta apply(const IdentityUpdate &update, const DeltaFields &fields, bool restore = false);

 private:
  IdentityStore identities_;
  std::map<std::string, DeltaFields> live_;
};

}  // namespace bl::ll125
