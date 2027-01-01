// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "export_preferences.h"
#include "export_support.h"

namespace bl::image_export {

struct TextureCopy {
  artist126::image::Size size;
  Options options;
  Check decision;
  artist126::codec::Result payload;
};

// Run on a worker with immutable pixels and resolved texture fields. Empty bytes
// keep the previous asset. Retry with decision.loss only after approval for this
// exact job. Recheck the session and source revision before sending the copy.
TextureCopy export_texture(const Bitmap &source, Role role, const export_preferences::Fields &texture,
                           Receiver target, Loss accepted = {});

}  // namespace bl::image_export
