// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "collab_store.h"
#include <cstdint>
#include <functional>
#include <set>

namespace bl::collab {

// Session, voter order and genesis snapshot are provisioned identically at all voters.
// Transport must bind every RPC to that configuration and supply the authenticated
// sender separately. Ordered voters are trusted devices, highest priority first.
struct SuccessionConfig {
  std::string session, genesis;
  std::vector<std::string> voters;
};
struct SuccessionEntry {
  uint64_t term = 0;
  std::string snapshot; // immutable full project + history + control/permissions manifest
  std::string operation; // unique client operation digest; empty for election barriers
};
struct SuccessionVote {
  uint64_t term = 0, last_term = 0, last_index = 0;
  std::string recovery_for; // nonempty elections may only replicate and transfer
};
struct SuccessionReply {
  uint64_t term = 0;
  bool accepted = false;
  uint64_t index = 0; // append replies only; highest matching durable entry
};
struct SuccessionAppend {
  uint64_t term = 0, committed = 0;
  std::vector<SuccessionEntry> log; // bounded full metadata prefix, no snapshot payload
};

// Drive on one serialized worker. A snapshot predicate returns true only after
// verifying and durably installing the complete trusted snapshot and dependencies.
class Succession {
 public:
  using Ready = std::function<bool(const std::string &)>;
  // Optional ordered nominees read from the committed full snapshot (subset of voters).
  using Ranking = std::function<std::vector<std::string>(const std::string &)>;
  Succession(std::filesystem::path private_root, SuccessionConfig config, std::string self, Ready ready,
             Ranking ranking = {});
  Succession(const Succession &) = delete;
  Succession &operator=(const Succession &) = delete;
  // Bootstrap only for initial provisioning. Restart with bootstrap=false fails closed on missing state.
  bool open(bool bootstrap, std::string &error);
  bool begin_election(const std::set<std::string> &available_ready, SuccessionVote &request);
  bool begin_recovery(const std::string &nominee, uint64_t peer_last_term, uint64_t peer_last_index,
                      SuccessionVote &request);
  SuccessionReply vote(const std::string &candidate, const SuccessionVote &request);
  bool voted(const std::string &voter, const SuccessionReply &reply);
  bool propose(const std::string &full_snapshot, const std::string &operation = {});
  bool append_for(const std::string &voter, SuccessionAppend &request) const;
  SuccessionReply append(const std::string &leader, const SuccessionAppend &request);
  bool acknowledged(const std::string &voter, const SuccessionReply &reply);
  // Send the returned term to the named target as an authenticated transfer instruction.
  bool transfer(const std::string &target, uint64_t &term);
  bool accept_transfer(const std::string &leader, uint64_t term, SuccessionVote &request);
  bool is_leader() const;
  bool replication_leader() const;
  bool has_authority() const;
  bool healthy() const { return open_; }
  void step_down() { follow(); }
  const std::vector<SuccessionEntry> &log() const {
    static const std::vector<SuccessionEntry> empty;
    return open_ ? log_ : empty;
  }
  std::vector<std::string> nominees() const;
  bool voter(const std::string &id) const;
  uint64_t term() const { return term_; }
  uint64_t committed_index() const { return open_ ? committed_ : 0; }
  const std::string &committed_snapshot() const;
  const std::string &error() const { return error_; }

 private:
  Store store_;
  SuccessionConfig config_;
  std::string self_;
  Ready ready_;
  Ranking ranking_;
  enum class Role { Follower, Candidate, Leader } role_ = Role::Follower;
  bool open_ = false;
  uint64_t term_ = 0, committed_ = 0;
  std::string vote_, leader_, error_;
  bool recovery_ = false;
  std::vector<SuccessionEntry> log_;
  std::string received_; // one durable byte per index: '1' when installed from another leader
  std::set<std::string> votes_;
  std::map<std::string, uint64_t> matches_;
  void follow();
  bool observe(uint64_t term);
  bool persist();
  bool campaign(SuccessionVote &request, const std::string &recovery_for = {});
  bool elect();
  bool advance_commit();
  bool record(const std::string &snapshot, const std::string &operation);
  size_t visible_to(const std::string &voter) const;
};
} // namespace bl::collab
