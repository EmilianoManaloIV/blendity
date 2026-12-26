// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_deletion_source.h"
#include <optional>

namespace bl::artist126::deletion {

enum class Policy { protected_sync, two_way, automatic_restore };
enum class Choice { restore, unlink, keep_source, delete_source };
enum class Effect { none, restore_destination, unlink_destination, remove_source };

struct RemovalEvidence {
  Key key;
  uint64_t local_event = 0;  // Durable increasing native-event sequence scoped to Key.
  uint64_t source_revision = 0;
  bool explicit_local_remove = false;
  bool connected = false;
  bool scene_open = false;
  bool inventory_complete = false;
  bool unique_ownership = false;
  bool sync_unpaused = false;
  bool source_live = false;
  bool still_missing = false;
};

struct Prompt {
  Key key;
  uint64_t local_event;
  uint64_t source_revision;
  Policy policy;
};

struct DestinationAction {
  Prompt event;
  Effect effect;
};

// Stage the proposed checkpoint and keyed effect together. For a queued effect, make the queue
// durable and idempotent on key + local event. Recheck the source revision before native removal.
using DestinationCommit =
    std::function<bool(std::string_view checkpoint, const DestinationAction &action)>;

class DestinationLedger {
 public:
  Result observe_removal(const Key &key, const RemovalEvidence &evidence, Policy policy,
                         const DestinationCommit &commit);
  Result resolve(const Prompt &prompt, const RemovalEvidence &evidence, Policy current_policy,
                 Choice choice, const DestinationCommit &commit);
  std::optional<Prompt> pending(const Key &key, uint64_t current_source_revision) const;
  bool linked(const Key &key) const;
  std::string save() const;
  // Default-construct when a legacy project has no checkpoint.
  // A malformed checkpoint, including a zero-byte file, leaves existing records intact.
  bool load(std::string_view checkpoint);

 private:
  enum class State { protected_prompt, reverse_prompt, finished, unlinked };
  struct Record {
    uint64_t local_event;
    uint64_t source_revision;
    State state;
  };

  Result persist(const Prompt &prompt, State state, Effect effect, const DestinationCommit &commit);
  std::map<Key, Record> records_;
  bool committing_ = false;
};

}  // namespace bl::artist126::deletion
