// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace bl::ll125 {

struct IdentityKey {
  std::string scene, source, instance, submesh;
};

// Opaque, case-sensitive IDs. Invalid input gives an empty key (ADR 0212).
std::string identity_key(const IdentityKey &key);
std::string asset_key(const std::string &scene, const std::string &asset);

struct IdentityUpdate {
  IdentityKey key;
  std::string owner, asset;
  std::uint64_t revision = 0;
  bool tombstone = false;
};

struct IdentityRecord {
  IdentityUpdate update;
  std::string native_override;
};

enum class IdentityResult { Applied, Replay, Rejected };

class IdentityStore {
 public:
  IdentityStore(std::string scene, std::string owner);
  IdentityResult apply(const IdentityUpdate &update, bool restore = false);
  // Receiver-only reference. Empty clears a live binding's override.
  bool set_override(const IdentityKey &key, const std::string &token);
  const IdentityRecord *find(const IdentityKey &key) const;

  // Local snapshot. Load only into a fresh store to prevent accidental rollback.
  std::string save() const;
  bool load(std::string_view bytes);

 private:
  std::string scene_, owner_;
  std::map<std::string, IdentityRecord> records_;
};

}  // namespace bl::ll125
