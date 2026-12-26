// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace bl::artist126::deletion {

struct Key {
  std::string project, branch, scene, destination, owner;
  bool operator<(const Key &other) const;
  bool operator==(const Key &other) const;
  bool valid() const;
};

enum class PartKind { object, lod, helper, collider, volume, queued_work };

struct Part {
  std::string id;
  PartKind kind;
  Key owner;
  std::string parent, asset;  // Stable native parent and optional catalog asset ID.
};

struct Retirement {
  std::vector<Part> parts;
  // Move these surviving children out of retired parents before removal, preserving world space.
  std::vector<std::string> preserve_children;
  std::vector<std::string> assets;  // Release references and recheck ownership, never delete files here.
};

struct Authority {
  bool committed = false;
  bool unpaused = false;
  bool unique_ownership = false;  // Native inventory for this scope is complete and unambiguous.
};

enum class SourceOp { live, remove, restore };
enum class Result { applied, stale, rejected, commit_failed };

// The adapter stages the checkpoint and effects together. Failure leaves all native state unchanged.
// Run on the owner thread, after checking the current branch barrier and before acknowledging the event.
using SourceCommit = std::function<bool(std::string_view checkpoint, const Retirement &retirement)>;

class SourceLedger {
 public:
  Result apply(const Key &key, uint64_t revision, SourceOp op, Authority authority,
               const std::vector<Part> &inventory, const SourceCommit &commit);
  bool allows_work(const Key &key, uint64_t revision, bool unpaused) const;
  std::string save() const;
  // Default-construct when a legacy project has no checkpoint.
  // A malformed checkpoint, including a zero-byte file, leaves existing records intact.
  bool load(std::string_view checkpoint);

 private:
  struct State {
    uint64_t revision;
    bool deleted;
  };
  std::map<Key, State> states_;
  bool committing_ = false;
};

}  // namespace bl::artist126::deletion
