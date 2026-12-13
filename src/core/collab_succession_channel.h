// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "collab_succession.h"

namespace bl::collab {
struct TrustedManifest {
  std::string head, administration;
  std::vector<std::string> nominees;
};

// Each device provisions the same immutable project id and root revision id.
// Call open(), then stage() a genesis bundle before constructing the channel.
// This private archive must never be exposed through the ordinary project store.
class SuccessionSnapshots {
 public:
  SuccessionSnapshots(std::filesystem::path directory, std::string project, std::string root);
  bool open(std::string &error);
  bool stage(const Store &project_store, const TrustedManifest &manifest, std::string &digest, std::string &error);
  bool read(const std::string &digest, TrustedManifest &manifest, std::string &error) const;
  // Imports complete history parent-first without moving destination HEAD.
  bool restore(const std::string &digest, Store &destination, TrustedManifest &manifest, std::string &error) const;
  bool bundle(const std::string &digest, std::string &bytes, std::string &error) const;
  bool install(const std::string &digest, const std::string &bytes, std::string &error);
  const std::string &project() const { return project_; }
  const std::string &root() const { return root_; }
 private:
  Store archive_;
  std::string project_, root_;
  mutable std::map<std::string, TrustedManifest> verified_;
};

struct SuccessionReceipt {
  std::string binding, operation, snapshot;
  uint64_t term = 0, index = 0;
};

// Worker owns the channel and its open snapshots archive. Send must enqueue
// bytes (no synchronous reentry); receive's identity must come from the
// authenticated transport. tick uses monotonic milliseconds and live pinned links.
class SuccessionChannel {
 public:
  using Send = std::function<void(const std::string &, const std::string &)>;
  SuccessionChannel(std::filesystem::path state, SuccessionSnapshots &snapshots,
                    SuccessionConfig config, std::string self, Send send);
  bool open(bool bootstrap, std::string &error);
  void tick(uint64_t now, const std::set<std::string> &connected);
  bool receive(const std::string &sender, const std::string &bytes, uint64_t now);
  bool transfer(const std::string &target);
  // operation is a globally unique SHA-256 digest; retry with identical arguments.
  // submit only stages an operation. committed is the publication boundary.
  bool submit(const std::string &operation, const std::string &snapshot, SuccessionReceipt &receipt);
  bool committed(const SuccessionReceipt &receipt) const;
  bool read_committed(TrustedManifest &manifest, std::string &error) const;
  // For a linearizable admin read, start begin_read with a fresh operation ID
  // after the request arrives, then complete with finish_read after majority ACK.
  bool begin_read(const std::string &operation, SuccessionReceipt &receipt);
  bool finish_read(const SuccessionReceipt &receipt, TrustedManifest &manifest, std::string &error) const;
  bool has_authority() const;
  const std::string &binding() const { return binding_; }
  const Succession &node() const { return node_; }
 private:
  SuccessionSnapshots &snapshots_;
  SuccessionConfig config_;
  std::string self_, binding_;
  Send send_;
  Succession node_;
  struct Peer { uint64_t when, last_term, last_index; bool eligible, recovery; };
  std::map<std::string, Peer> peers_;
  std::set<std::string> connected_;
  std::string wanted_from_, wanted_snapshot_;
  uint64_t now_ = 0, heartbeat_ = 0, election_ = 0;
  uint64_t prefer_until_ = 0, leader_until_ = 0, attempting_ = 0, elected_at_ = 0;
  std::set<std::string> preliminary_votes_;
  std::map<std::string, uint64_t> contacts_;
  bool active_ = false, started_ = false;
  void ballots(const SuccessionVote &vote);
  void replicate();
  std::string recovery_target() const;
  void transfer_recovery();
  void send_fields(const std::string &to, char kind, const std::vector<std::string> &fields);
  bool ready(const std::string &snapshot) const;
};
} // namespace bl::collab
