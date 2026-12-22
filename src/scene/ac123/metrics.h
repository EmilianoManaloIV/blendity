// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "api.h"

namespace bl::ac123 {
struct FitDistanceBounds {
  Status status = Status::Unresolved;
  double missed = 0, excess = 0;
};

// Conservative directed Euclidean distances in local metres. Only Ready
// authorizes a comparison. Supply the same analyzed surface as measure_fit.
FitDistanceBounds fit_distance_bounds(const FitInput &input, const std::vector<Part> &parts, bool solid,
                                      const Cancellation &cancel = {});

struct FitMetrics {
  Status status = Status::Invalid;
  Observation observation = Observation::Unknown;
  bool blocked = false;  // A protected center or route vertex is obstructed.
  double missed = 0;     // Estimated fraction of source area outside physical parts.
  double excess = 0,
         overlap = 0;      // Cubic metres, each cell counted once per metric.
  double uncertainty = 0;  // Grid half diagonal (m), not a bound on volume error.
  double face_radius = 0;  // Largest face subtriangle centroid-to-corner distance (m).
};

// Supply the complete effective mesh (planar convex faces or triangles), with
// solid certified by mesh analysis. Work counts triangle and part probes.
// Ready means measured. Reject Blocked even on Ready. Caution requires a
// separate clearance check. Unresolved open surfaces retain only face metrics
// and point checks. Other failures discard all estimates.
FitMetrics measure_fit(const FitInput &input, const std::vector<Part> &parts, bool solid, int resolution = 12,
                       const Cancellation &cancel = {});
}  // namespace bl::ac123
