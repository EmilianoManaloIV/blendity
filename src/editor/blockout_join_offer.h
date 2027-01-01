// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace bl {
class Scene;
uint64_t blockout_repair_offer(Scene &scene, uint64_t revision, uint64_t active);
}
