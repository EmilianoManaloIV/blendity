// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_image_inspect.h"
#include "a126_image_resolution.h"

namespace bl::artist126::image {

/* Filters a transfer copy into a no-larger size. Failure preserves the output. */
bool resize(const Bitmap &source, Role role, Size size, Bitmap &out);

}  // namespace bl::artist126::image
