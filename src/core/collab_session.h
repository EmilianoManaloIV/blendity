// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace bl::collab {

struct Change {
  std::string key;
  std::optional<std::string> before;
  std::optional<std::string> after;
};

struct Edit {
  std::vector<Change> changes;
};

using SessionRecords = std::map<std::string, std::string>;

struct OrderedEdit {
  uint64_t sequence = 0;
  std::string author;
  Edit edit;
};

/* The durability callback runs before an edit becomes visible to other peers.
 * Its success means the caller can recover this sequence and its exact values. */
using PersistEdit = std::function<bool(const OrderedEdit &)>;

struct Lease {
  uint64_t token = 0;
  std::string peer;
  std::vector<std::string> resources;
};

/* The hosting peer owns this table. All calls occur on the session's owning thread.
 * Authentication and generation checks happen before calling the authority. */
class LeaseAuthority {
public:
  using Clock = std::chrono::steady_clock;
  static constexpr auto lifetime = std::chrono::seconds(12);

  std::optional<Lease> acquire(const std::string &peer, std::vector<std::string> resources, Clock::time_point now);
  bool renew(const std::string &peer, uint64_t token, Clock::time_point now);
  void release(const std::string &peer, uint64_t token);
  void disconnect(const std::string &peer);
  bool covers(const std::string &peer, uint64_t token, const Edit &edit, Clock::time_point now);
  std::vector<Lease> active(Clock::time_point now);

private:
  struct Entry {
    Lease lease;
    Clock::time_point expires;
  };
  void expire(Clock::time_point now);

  uint64_t next_token_ = 1;
  std::map<uint64_t, Entry> leases_;
};

class Replica {
public:
  Replica() = default;
  Replica(SessionRecords records, uint64_t sequence) : records_(std::move(records)), sequence_(sequence) {}

  const SessionRecords &records() const { return records_; }
  uint64_t sequence() const { return sequence_; }
  LeaseAuthority &leases() { return authority_; }
  std::optional<OrderedEdit> propose(const std::string &author, uint64_t token, const Edit &edit,
                                     LeaseAuthority::Clock::time_point now, const PersistEdit &persist);
  bool receive(const OrderedEdit &edit, const PersistEdit &persist);
  std::optional<std::string> value(const std::string &key) const;

private:
  SessionRecords records_;
  uint64_t sequence_ = 0;
  LeaseAuthority authority_;
};

using LookupRecord = std::function<std::optional<std::string>(const std::string &)>;
bool valid_record_key(const std::string &key);
bool matches_before(const Edit &edit, const LookupRecord &lookup);
Edit inverse_edit(const Edit &edit);

/* Internal binary edit format. Strings are length prefixed, and absence is distinct
 * from an empty value. Decode is transactional and rejects trailing data. */
constexpr size_t max_edit_bytes = 32 * 1024 * 1024;
bool encode_edit(const Edit &edit, std::string &bytes);
bool decode_edit(const std::string &bytes, Edit &edit);

}  // namespace bl::collab
