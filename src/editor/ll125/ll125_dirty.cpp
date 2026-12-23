// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_dirty.h"

#include <cmath>

namespace bl::ll125 {

bool RebakeTimer::poll(uint64_t current, double now) {
  if (!current || !std::isfinite(now) || now < 0) {
    *this = {};
    return false;
  }
  if (revision != current || deadline == 0 || deadline > now + 1.0) {
    revision = current;
    deadline = now + 1.0;
    return false;
  }
  if (deadline < 0 || now < deadline) return false;
  cancel(current);
  return true;
}

}  // namespace bl::ll125
