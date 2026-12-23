// SPDX-License-Identifier: GPL-2.0-or-later
#include "contacts.h"

#include <algorithm>
#include <tuple>

namespace bl::vg124 {
void normalize_trigger_pairs(std::vector<TriggerPair> &pairs) {
  const auto key = [](const TriggerPair &p) { return std::tie(p.actor, p.owner, p.part, p.layer); };
  pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [](const TriggerPair &p) {
    return !p.actor || !p.owner || !p.part || p.layer >= 32;
  }), pairs.end());
  std::sort(pairs.begin(), pairs.end(), [&](const auto &a, const auto &b) { return key(a) < key(b); });
  pairs.erase(std::unique(pairs.begin(), pairs.end(), [&](const auto &a, const auto &b) {
    return key(a) == key(b);
  }), pairs.end());
}
}  // namespace bl::vg124
