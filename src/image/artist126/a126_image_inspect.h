// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../image.h"

namespace bl::artist126::image {

enum class Role { Color, LinearColor, Normal, Mask, Packed, Lightmap };

struct Info {
  bool valid = false;
  bool srgb = false;
  bool transparent = false;
  bool packed = false;
  bool alpha_data = false;
  bool hdr = false;
  int bits = 0;
};

/* Reports decoded storage precision. The role supplies the meaning of the channels. */
Info inspect(const Bitmap &source, Role role);

}  // namespace bl::artist126::image
