// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "decal_projection.h"

namespace bl::decal {
// Pass the authored matrix each time. On success, projector is the current
// surface pose. On ambiguity, both the saved anchor and projector are intact.
bool attach(const Target &target, Mat4 &projector, std::string &anchor, std::string &warning, bool two_sided = false);
}  // namespace bl::decal
