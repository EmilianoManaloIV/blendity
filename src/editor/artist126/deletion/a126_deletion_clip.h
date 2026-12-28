// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>

namespace bl::artist126::deletion {

template<typename Job>
bool clip_references(const Job &job, uint64_t id)
{
  if (job.root == id) return true;
  for (const auto &target : job.targets) {
    if (target.id == id) return true;
  }
  return false;
}

}  // namespace bl::artist126::deletion
