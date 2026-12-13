// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace bl::collab {
struct TransportOptions {
  std::vector<std::string> ice_servers;  // Optional stun: or turn: URLs, including temporary TURN credentials.
  bool relay_only = false;
  std::string bind_address;  // Optional local interface address.
};
enum class PeerState { idle, gathering, awaiting_peer, connecting, connected, closed, failed };
enum class SendResult { sent, busy, invalid, disconnected };

// One instance per peer. Call from one application thread. Destruction closes the association.
class PeerTransport {
 public:
  static constexpr size_t max_message = 64 * 1024;
  static constexpr size_t max_invite = 32 * 1024;
  PeerTransport();
  ~PeerTransport();
  static bool available();
  bool host(const TransportOptions &options = {});
  bool join(const std::string &offer, const std::string &approved_digest, const TransportOptions &options = {});
  bool approve_answer(const std::string &answer, const std::string &approved_digest);
  // Poll for the complete offer/answer. Exchange its digest through an authenticated channel.
  std::string local_invite() const;
  static std::string invite_digest(const std::string &invite);
  std::string peer_id() const;  // Approved session digest, empty before admission.
  PeerState state() const;
  SendResult send(const std::string &bytes);
  bool receive(std::string &bytes);
  void close();
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
struct LanAddress {
  std::string ipv4;
  unsigned short port = 0;
};
enum class LanEvent { none, requested, discovered, invite };
class LanSignaling {
 public:
  static constexpr unsigned short discovery_port = 45874;
  LanSignaling();
  ~LanSignaling();
  // A host listens on discovery_port. A client binds an ephemeral port by default.
  bool open(bool advertise, unsigned short port = 0);
  unsigned short port() const;
  bool discover(const LanAddress &destination = {"255.255.255.255", discovery_port});
  bool send_invite(const LanAddress &destination, const std::string &invite);
  // Source and invite are untrusted. Only PeerTransport can admit a verified description.
  LanEvent poll(LanAddress &source, std::string &invite);
  void close();
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace bl::collab
