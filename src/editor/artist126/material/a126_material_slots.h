// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <memory>
#include <string>
#include <string_view>

namespace bl::artist126::material {

// A promoted inline material keeps its preferences. Independent copies get
// a new token on first use. Snapshot and Undo copies bypass this path.
inline std::string copied_identity(const std::string &original, bool promote) {
  return promote ? original : std::string{};
}

// Reuse a wire key only when one expired record owns the supplied stable identity.
template<class Records>
int unique_expired_key(const Records &records, std::string_view identity) {
  if (identity.empty()) return 0;
  int key = 0;
  for (const auto &[candidate, record] : records) {
    if (record.identity != identity) continue;
    if (!record.ptr.expired() || key != 0) return 0;
    key = candidate;
  }
  return key;
}

// Call with a non-null source and its immutable identity, or an empty identity for legacy data.
// Keep the sent payload state when a replacement takes over an expired wire key.
template<class Records, class PointerKeys, class Material>
int bind_material_key(Records &records, PointerKeys &pointer_keys, int &next_key,
                      const std::shared_ptr<Material> &source, std::string_view identity) {
  const auto cached = pointer_keys.find(source.get());
  if (cached != pointer_keys.end()) {
    const auto record = records.find(cached->second);
    if (record != records.end() && record->second.ptr.lock() == source) {
      if (record->second.identity.empty() && !identity.empty()) record->second.identity = identity;
      return cached->second;
    }
  }

  int key = unique_expired_key(records, identity);
  if (key == 0) key = next_key++;
  auto &record = records[key];
  record.ptr = source;
  record.identity = identity;
  pointer_keys[source.get()] = key;
  return key;
}

}  // namespace bl::artist126::material
