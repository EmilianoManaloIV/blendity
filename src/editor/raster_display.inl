// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/core.h"
#include "../render/raster.h"

namespace bl::raster_display {

// note_submitted() records input counts alone. A completed raster pass also
// records stage timings and output counts, even when it culls everything.
inline bool measured(const RasterStats &s) {
  return s.ms_total > 0 || s.ms_vertex > 0 || s.ms_setup > 0 || s.ms_bin > 0 ||
         s.ms_raster > 0 || s.ms_shade > 0 || s.tris_rasterized || s.objects_culled;
}

inline std::string triangles(const RasterStats &s) {
  if (!measured(s)) return strprintf("Triangles %zu submitted", s.tris_submitted);
  return strprintf("Triangles %zu (%zu drawn)", s.tris_submitted, s.tris_rasterized);
}

inline std::string objects(const RasterStats &s) {
  if (!measured(s)) return strprintf("Objects %d submitted", s.objects_submitted);
  return strprintf("Objects %d (%d culled)", s.objects_submitted, s.objects_culled);
}

inline std::string stage_time(const RasterStats &s, double ms) {
  return measured(s) ? strprintf("%.2f ms", ms) : "Unavailable";
}

}  // namespace bl::raster_display
