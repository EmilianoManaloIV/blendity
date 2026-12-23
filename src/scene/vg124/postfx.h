// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "blend.h"
#include "profiles.h"
#include <array>

namespace bl {
struct FilterStack;

namespace vg124 {

struct PostFxSample {
  const Group *group = nullptr;
  double depth = -1; // Interior metres after union and camera layer filtering.
};

struct PostFxState {
  struct Layer {
    Profile source;
    Binding binding;
    Fields fields;
  };
  std::map<GroupId, Layer> layers;
  std::array<BlendState, 8> channels;
};

struct PostFxFrame {
  double exposure = 0, tint_r = 1, tint_g = 1, tint_b = 1;
  double contrast = 1, saturation = 1, bloom = 0, vignette = 0;
  std::vector<std::string> gaps;
};

// Cancel a retired group even when it no longer produces a sample.
void cancel_postfx(PostFxState &state, GroupId group);

// One state per camera. Discard on cancellation, feed empty samples on ordinary exit.
PostFxFrame sample_postfx(PostFxState &state, const ProfileCatalog &catalog,
                          const std::vector<PostFxSample> &samples, double dt);
FilterStack postfx_stack(const FilterStack &base, const PostFxFrame &frame);

} // namespace vg124
} // namespace bl
