// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_identity.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace bl::ll125::assets {

using Id = std::uint64_t;
enum class Kind { Geometry, Texture, Page, Material };

// Canonical static payload including format, interpretation and dependency keys.
struct Asset {
  Kind kind;
  std::string bytes;
  bool operator<(const Asset &other) const;
};

struct Instance {
  std::string transform, triggers;
  std::vector<Asset> assets;  // Geometry first, followed by ordered assignment slots.
};

struct Assignment {
  IdentityUpdate update;
  std::string transform, triggers;
  std::vector<Id> ids;
};

struct Creation {
  Id id;
  Asset asset;
};

struct Delta {
  std::vector<Creation> create;
  Assignment binding;
  std::vector<Id> retire;  // Session memory only, after applying binding.
};

// One serialized worker per negotiated peer/session. Destroy on reconnect.
// Validate domain payloads before staging. Keep native overrides outside this cache.
class PeerAssets {
 public:
  PeerAssets(std::string scene, std::string owner,
             std::size_t payload_limit = static_cast<std::size_t>(-1));
  PeerAssets(const PeerAssets &) = delete;
  PeerAssets &operator=(const PeerAssets &) = delete;

  // Null on rejection. Result valid until commit/cancel. Commit only on delivery.
  const Delta *stage(const IdentityUpdate &update, const Instance &instance, bool restore = false);
  // Only for unchanged assets and assignment slots verified by the caller.
  const Delta *stage_placement(const IdentityUpdate &update, std::string transform,
                               std::string triggers);
  // Adapter slot layout: each template followed by its ordered texture dependencies.
  // Native materials must be cached by this complete key, never the template ID alone.
  std::vector<std::string> material_keys(const Assignment &binding) const;
  bool commit();
  Id release_epoch() const { return release_epoch_; }
  void cancel();
  const Assignment *find(const IdentityKey &key) const;
  // Unique cached payload bytes. Caller budgets transport copies separately.
  std::size_t bytes() const { return bytes_; }
  std::size_t size() const { return content_.size(); }  // Includes staged resources.

 private:
  using Content = std::map<Asset, Id>;
  struct Entry {
    Content::iterator content;
    std::size_t references;
  };
  bool acquire(const Asset &asset, Delta &delta);
  void release(const Assignment &binding);

  std::string scene_, owner_;
  std::size_t limit_, bytes_ = 0;
  Id next_ = 1, release_epoch_ = 0;
  Content content_;
  std::map<Id, Entry> entries_;
  std::map<std::string, Assignment> bindings_;
  std::optional<Delta> pending_;
};

}  // namespace bl::ll125::assets
