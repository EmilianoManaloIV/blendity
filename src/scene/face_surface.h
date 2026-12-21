// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "mesh.h"

namespace bl::meshops {
bool select_surface(const Mesh &m, std::vector<uint8_t> &selection, std::string *error);
}  // namespace bl::meshops
