// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "collab_transport.h"
#include <deque>
#include <functional>
#include <map>

namespace bl::collab {
struct VoterLinkConfig {
  std::string project, binding, self, peer;
  std::vector<std::string> voters; // same ordered roster used in SuccessionChannel
  std::map<std::string, std::string> pins; // voter -> SHA-256 of its raw Ed25519 public key
  std::string public_key;
  std::function<std::string(const std::string &)> sign; // signs exact bytes, returns 64 raw bytes
};
enum class VoterEventKind { none, ready, frame, disconnected };
struct VoterEvent {
  VoterEventKind kind = VoterEventKind::none;
  std::string peer, bytes;
};

// One instance per dedicated reliable, ordered association. No reconnect/reuse.
// start() requires the local description digest and independently authenticated
// remote description digest in offer/answer order. flush must not reenter.
class VoterLinkProtocol {
 public:
  using Transmit = std::function<SendResult(const std::string &)>;
  explicit VoterLinkProtocol(VoterLinkConfig config);
  bool start(bool offerer, const std::string &offer_digest, const std::string &answer_digest);
  bool receive(const std::string &packet);
  void flush(const Transmit &transmit);
  SendResult send(const std::string &frame); // sent = queued, busy = retry
  VoterEvent poll();
  void close();
  bool ready() const { return ready_ && !closed_; }
 private:
  VoterLinkConfig config_;
  bool started_ = false, offerer_ = false, closed_ = false, ready_ = false;
  bool sent_ack_ = false, saw_ack_ = false, saw_proof_ = false, disconnected_ = false;
  std::string offer_, answer_, remote_key_, nonce_, remote_nonce_;
  std::deque<std::string> control_;
  std::deque<VoterEvent> events_;
  std::string outbound_, inbound_;
  size_t sent_ = 0, confirmed_ = 0, total_ = 0;
  std::string transcript(bool for_offerer, char phase) const;
  bool reject();
  void admit();
  bool consume(const std::string &packet);
};
class VoterLink {
 public:
  explicit VoterLink(VoterLinkConfig config);
  bool host(const TransportOptions &options = {});
  bool join(const std::string &offer, const std::string &approved_digest, const TransportOptions &options = {});
  bool approve_answer(const std::string &answer, const std::string &approved_digest);
  std::string local_invite();
  SendResult send(const std::string &frame) { return protocol_.send(frame); }
  VoterEvent poll();
  void close();
 private:
  PeerTransport transport_;
  VoterLinkProtocol protocol_;
  std::string offer_, answer_, local_;
  bool used_ = false, offerer_ = false, started_ = false;
};
} // namespace bl::collab
