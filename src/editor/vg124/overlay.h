// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../render/canvas.h"
#include "../../scene/vg124/model.h"

namespace bl {
class Renderer3D;
class Scene;

namespace vg124 {
struct BrowserState;
void draw_overlay(Canvas &canvas, Font &font, Recti view, const Renderer3D &renderer,
                  const Scene &scene, bool floor_filter = false, float floor_y = 0,
                  const BrowserState *browser = nullptr);

// One convex world-space point set per volume or resolved trigger part.
struct OverlayResult {
  Recti bounds;
  bool clipped = false;
  bool invalid = false;
};

OverlayResult paint_regions(Canvas &canvas, Recti view, const Mat4 &vp, const Group &group,
                            const std::vector<std::vector<Vec3>> &regions,
                            bool floor_filter = false, float floor_y = 0);
}  // namespace vg124
}  // namespace bl
