// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_identity.h"

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace bl::artist126::identity {

enum class Op { Preview, Final, Cancel, Delete, Restore, Ack };

struct Envelope {
  Target target;
  std::uint64_t revision = 0;
  Op op = Op::Final;
  Op ack_op = Op::Ack;  // Unused for ordinary messages.
};

std::string encode(const Envelope &message);
std::optional<Envelope> decode(std::string_view json);
std::optional<Envelope> make_ack(const Envelope &applied);

// Reserve this value against the producer's durable per-object high-water mark before sending.
// Undo and reconnect use the same mark. Exhaustion gives no revision.
std::optional<std::uint64_t> next_revision(std::uint64_t high_water);

enum class ApplyResult {
  Applied, Replay, Stale, Conflict, WrongScope, NotNegotiated, Deleted,
  Invalid, NativeFailed, Acknowledgement, Busy
};

struct ComponentState {
  std::uint64_t latest = 0;
  std::optional<Envelope> preview, final;
};

struct ObjectStatus {
  std::uint64_t high_water = 0, barrier = 0;
  bool deleted = false;
};

class RevisionStore {
 public:
  explicit RevisionStore(Scope scope);

  // Call on the native transaction thread using the current negotiated decision. The callback
  // applies the native operation and appends this v1 record to its scoped journal in one commit and persist the new count.
  // Returning false rolls back both. An exact replay requires no native work or journal append.
  using Transaction = std::function<bool(const Envelope &, std::string_view journal_record,
                                         std::size_t journal_count)>;
  ApplyResult apply(const Envelope &message, bool negotiated, const Transaction &commit);

  // Hydrate once from the trusted native journal, in native commit order. On any parse or
  // state error the store is untouched. Journal storage and atomicity belong to the native host.
  bool load_journal(const std::vector<std::string> &records, std::size_t committed_count);
  const ComponentState *inspect(const Target &target) const;
  ObjectStatus object_status(std::string_view object) const;

 private:
  struct Receipt {
    std::string component, asset;
    Op op;
  };

  struct ObjectState {
    ObjectStatus status;
    std::map<std::string, ComponentState, std::less<>> components;
    std::map<std::uint64_t, Receipt> receipts;
  };

  Scope scope_;
  std::map<std::string, ObjectState, std::less<>> objects_;
  std::size_t journal_count_ = 0;
  bool applying_ = false;
  bool loaded_ = false;
};

}  // namespace bl::artist126::identity
