// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <cstring>

namespace bl::artist126::material {

// Keep checks on the stored representation even when the caller permits
// finite-only floating-point optimizations. Clang can fold an ordinary
// bit-pattern check away after inlining with -ffast-math.
inline bool finite_input(const float &value) {
  uint32_t word;
  std::memcpy(&word, &value, sizeof(word));
  const volatile uint32_t stored = word;
  return (stored & 0x7f800000u) != 0x7f800000u;
}

}  // namespace bl::artist126::material
