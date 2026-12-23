// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../scene/vg124/postfx.h"
#include "../../scene/scene.h"
#include "../camera_filter.h"

namespace bl::vg124 {

FilterStack postfx_stack(const FilterStack &base, const PostFxFrame &f) {
  FilterStack stack = base;
  // Native components capture their parameters by value for both CPU and card passes.
  if (f.exposure || f.contrast != 1 || f.saturation != 1 ||
      f.tint_r != 1 || f.tint_g != 1 || f.tint_b != 1) {
    ColorGradingEffect grade;
    grade.exposure = float(f.exposure);
    grade.contrast = float(f.contrast - 1);
    grade.saturation = float(f.saturation - 1);
    grade.gain = {float(f.tint_r), float(f.tint_g), float(f.tint_b)};
    grade.contribute(stack);
  }
  if (f.bloom > 0) {
    BloomEffect bloom;
    bloom.intensity = float(f.bloom);
    bloom.contribute(stack);
  }
  if (f.vignette > 0) {
    VignetteEffect vignette;
    vignette.intensity = float(f.vignette);
    vignette.contribute(stack);
  }
  return stack;
}

} // namespace bl::vg124
