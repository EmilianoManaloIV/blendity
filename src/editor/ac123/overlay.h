// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../scene/ac123/api.h"

namespace bl { struct RenderTarget; struct Recti; class Canvas; class Font; class Renderer3D; }

namespace bl::ac123 {

enum class OverlayMode { Off, Collision, Coverage, Excess, Overlap, Cost, Clearance, XRay };

// Call only for the selected, validated installed compound. Neither pass writes depth or object IDs.
void draw_saved_wires(Renderer3D &renderer, const Mat4 &world, const Compound &set);

// Preview only. Saved Scene wires and diagnostic readings use their own colors.
constexpr uint32_t preview_wire_color(bool trigger, uint32_t alpha = 255) {
  return Color::hex(trigger ? 0x41E579 : 0xFF4949, alpha);
}

struct OverlaySample {
  OverlayMode mode = OverlayMode::Off;
  Observation state = Observation::Unknown;
  Vec3 local;
  uint64_t part = 0;
};

struct OverlayData {
  OverlayMode mode = OverlayMode::Off;
  bool visible = true;
  uint64_t owner = 0, source = 0;
  std::vector<OverlaySample> samples;
  std::string coverage, excess, cost;
  void refresh(const FitResult &result);
};

struct OverlayLabel {
  const char *symbol, *name;
  uint32_t color;
};
OverlayLabel overlay_label(Observation state);
const char *overlay_name(OverlayMode mode);

// Pass a null font in raster tests. Counts include occluded observations.
struct OverlayCounts {
  int pass = 0, caution = 0, blocked = 0, unknown = 0, visible = 0;
};
OverlayCounts draw_overlay(Canvas &canvas, Font *font, const Recti &view, const RenderTarget &target,
                           const Mat4 &local_to_clip, const Compound &preview, const OverlayData &data);
}  // namespace bl::ac123
