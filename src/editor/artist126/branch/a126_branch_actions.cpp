// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_branch_actions.h"

namespace bl::artist126::branch {

bool parse_asset_delta(std::string_view data, AssetDelta &delta) {
  AssetDelta parsed;
  while (!data.empty()) {
    if (data.size() < 4 || data[1] != '\0') return false;
    auto *paths = &parsed.changes;
    switch (data.front()) {
      case 'A': paths = &parsed.additions; break;
      case 'D': paths = &parsed.deletions; break;
      case 'M': case 'T': break;
      default: return false;
    }
    data.remove_prefix(2);
    const auto end = data.find('\0');
    if (end == 0 || end == data.npos) return false;
    paths->emplace_back(data.substr(0, end));
    data.remove_prefix(end + 1);
  }
  delta = std::move(parsed);
  return true;
}

}  // namespace bl::artist126::branch
