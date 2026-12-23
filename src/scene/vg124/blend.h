// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"
#include "../blockout_internal.h"
#include <map>

namespace bl::vg124 {

struct BlendBox {
  Vec3 min, max;
};

// World metres to exposed faces. Outside or missing returns -1.
double union_depth(Vec3 point, const std::vector<BlendBox> &boxes);

struct BlendFace {
  std::vector<blockout::detail::V3> corners;
  blockout::detail::V3 normal;
};

struct BlendSolid {
  std::vector<BlendFace> faces;
};

// Closed convex regions from the spatial index. Ordered face loops, outward unit normals.
double solid_union_depth(Vec3 point, const std::vector<const BlendSolid *> &solids);

enum class BlendEase { Linear, Smooth };
double blend_weight(const Group &group, double depth, BlendEase ease = BlendEase::Linear);

struct BlendInput {
  const Group *group = nullptr;
  double depth = -1;
  double value = 0;
  double enter_seconds = -1; // -1 inherits Group::transition_seconds
  double exit_seconds = -1;
  BlendEase ease = BlendEase::Linear;
  bool hard_cut = false;
};

// One per target and scalar channel. Assign {} to cancel immediately.
struct BlendState {
  struct Layer {
    int priority = 0;
    double progress = 0, spatial = 0, value = 0, exit_seconds = 0;
    BlendEase ease = BlendEase::Linear;
  };
  std::map<GroupId, Layer> layers;
};

double blend_channel(BlendState &state, double baseline, const std::vector<BlendInput> &inputs,
                     double dt);

} // namespace bl::vg124
