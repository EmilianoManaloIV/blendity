// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "blockout_object.h"

namespace bl {

bool generated_hemisphere(const blockout::Piece &piece);
void blockout_sphere_bounds(const BlockoutPiece &source, Vec3 &lo, Vec3 &hi);
void blockout_sphere_geometry(const BlockoutPiece &source, blockout::Piece &piece, std::string *why);

}  // namespace bl
