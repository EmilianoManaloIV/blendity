// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_branch_picker.h"

#include <algorithm>
#include <unordered_map>

namespace bl::artist126::branch {
namespace {

std::string search_key(std::string_view text) {
  std::string key(text);
  for (char &c : key) {
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  }
  return key;
}

}  // namespace

bool Picker::is_favorite(std::string_view ref) const {
  return std::find(favorites.begin(), favorites.end(), ref) != favorites.end();
}

void Picker::toggle_favorite(const std::string &ref) {
  const auto found = std::find(favorites.begin(), favorites.end(), ref);
  if (found != favorites.end()) favorites.erase(found);
  else if (!ref.empty()) favorites.push_back(ref);
}

void Picker::record_visit(const std::string &ref) {
  if (ref.empty() || (!recent.empty() && recent.front() == ref)) return;
  recent.erase(std::remove(recent.begin(), recent.end(), ref), recent.end());
  recent.insert(recent.begin(), ref);
  if (recent.size() > 12) recent.resize(12);
}

std::vector<const Branch *> Picker::matches(const std::vector<Branch> &branches, Group group) const {
  std::vector<const Branch *> rows;
  const auto needle = search_key(filter);
  std::unordered_map<std::string_view, const Branch *> by_ref;
  for (const auto &branch : branches) {
    if (!needle.empty() && search_key(branch.ref).find(needle) == std::string::npos) continue;
    if (group == Group::Local || group == Group::Remote) {
      if (branch.remote == (group == Group::Remote)) rows.push_back(&branch);
    } else {
      by_ref.emplace(branch.ref, &branch);
    }
  }
  if (group == Group::Favorites || group == Group::Recent) {
    for (const auto &ref : group == Group::Favorites ? favorites : recent) {
      const auto branch = by_ref.find(ref);
      if (branch != by_ref.end()) rows.push_back(branch->second);
    }
  }
  return rows;
}

std::string branch_tracking_label(const Branch &branch) {
  if (branch.tracking) {
    const auto counts = *branch.tracking;
    return "Ahead " + std::to_string(counts.first) + ", behind " + std::to_string(counts.second);
  }
  if (!branch.upstream.empty()) return "Upstream unavailable";
  return {};
}

}  // namespace bl::artist126::branch
