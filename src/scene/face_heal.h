// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "mesh.h"

namespace bl::meshops {

// Replace one convex boss or pocket cap and its straight quad walls with the
// selected support-plane patch. Failure leaves the mesh and face mask intact.
bool delete_heal(Mesh &m, std::vector<uint8_t> &selection, std::string *error);

}  // namespace bl::meshops
