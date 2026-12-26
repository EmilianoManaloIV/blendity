// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>

#include "api.h"
#include "refit.h"
#include "sheets.h"

namespace bl::ac123 {
class FitCache;
bool decode_legacy_fit(const std::string &data, ColliderFit &out);

// Required for nonempty routes. Verify the full route at index against this
// candidate, with caller-owned avatar settings and scene context.
using RouteCheck = std::function<Observation(const FitInput &, const Compound &, size_t, const Cancellation &)>;

struct FitOptions {
  FitCache *cache = nullptr;  // Optional caller-owned cache, alive through return.
  PartFaces previous_faces;
  PartFaces *result_faces = nullptr;  // Optional caller-owned output on success.
  float resolution = 0.125f;
  float sheet_thickness = 0;  // Zero refuses open meshes.
  SheetSide sheet_side = SheetSide::Centered;
  bool convert_to_ramp = false;  // Only with the Stairs profile.
  int stair_choice = 0;  // Automatic, Ramp, Individual Steps, Hybrid, Mesh.
  // Masks in player, prop order. Supply only with verified separate filters.
  std::optional<std::array<uint32_t, 2>> stair_hybrid_masks;
  RouteCheck check_route;
};

// Pass a copy of the ready preview with edits, keeping its protected volumes.
FitResult check_edited_fit(const FitInput &input, FitResult edited, const Cancellation &cancel = {},
                           const RouteCheck &check_route = {});

// Synchronous detached preview. Use encode_profile for input.options, or leave it
// empty for Architecture. Include changes to FitOptions in the request generation.
FitResult fit(const FitInput &input, const Cancellation &cancel = {}, const FitOptions &options = {});
}  // namespace bl::ac123
