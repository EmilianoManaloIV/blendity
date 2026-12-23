// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_look.h"
#include <atomic>
#include <cstddef>

namespace bl {
struct RenderTarget;
}

namespace bl::ll125 {

// Top-left, tightly packed crop. Positive axial metres, zero for background.
// Linear uses linear-sRGB primaries, display uses encoded sRGB in [0,1].
struct CameraPixel {
  float r = 0, g = 0, b = 0, depth_m = -1;
};
struct CameraFrame {
  LookCapture look;
  std::vector<CameraPixel> pixels;
  bool has_depth = true; // RGB-only readbacks set false and leave depth_m at -1.
};

enum class CompareStatus { Invalid, Mismatch, Unsupported, Empty, Cancelled, ColorOnly, Ready };
struct CameraHeat {
  bool selected = false, silhouette = false;
  float depth_m = 0, color = 0; // shared foreground only for depth, absolute Y or delta E00
};
struct CameraDifference {
  CompareStatus status = CompareStatus::Invalid;
  LookMismatch mismatch = LookMismatch::Invalid;
  std::size_t samples = 0, overlap = 0, nonblack = 0;
  double silhouette_fraction = 0, mean_depth_m = 0;
  double mean_abs_y = 0, median_relative_y = 0, median_delta_e = 0;
  std::vector<CameraHeat> heat;
};

// Worker only. Keep the completed target stable, including its attached color
// backing store. Supply verified applied settings and digest. Replace only on success.
CompareStatus capture_reference(const LookCapture &, const RenderTarget &, CameraFrame &,
                                const std::atomic_bool *cancel = nullptr);

// A nonzero mask entry includes a pixel. An empty vector includes the whole crop.
// ColorOnly permits only color fields for the requested output. Geometry requires
// Ready. Depth also requires overlap,
// relative Y requires nonblack reference samples. No score certifies parity.
CameraDifference compare_frames(const CameraFrame &, const CameraFrame &,
                                const std::vector<unsigned char> &mask = {},
                                const std::atomic_bool *cancel = nullptr);
} // namespace bl::ll125
