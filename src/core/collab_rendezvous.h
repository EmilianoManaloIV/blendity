// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
#include <memory>

namespace bl::collab {
// Blocking, bounded HTTPS operations. Call only from a background worker.
// The endpoint is an origin (no path); loopback HTTP requires explicit opt-in.
struct RendezvousEndpoint {
  std::string origin;
  bool loopback_test = false;
};
struct RendezvousRoom { std::string id, control; };
struct RendezvousRequest { std::string id, control; };
enum class RendezvousStatus { ok, pending, missing, denied, full, invalid, failed };
class Rendezvous {
 public:
  explicit Rendezvous(RendezvousEndpoint endpoint);
  bool valid() const;
  RendezvousStatus create(RendezvousRoom &room) const;
  RendezvousStatus request(const std::string &room, RendezvousRequest &guest) const;
  // First pending request, stable until offered or dismissed. Empty on pending.
  RendezvousStatus next(const RendezvousRoom &room, std::string &id) const;
  RendezvousStatus offer(const RendezvousRoom &room, const std::string &id, const std::string &sdp) const;
  RendezvousStatus read_offer(const std::string &room, const RendezvousRequest &guest, std::string &sdp) const;
  RendezvousStatus answer(const std::string &room, const RendezvousRequest &guest, const std::string &sdp) const;
  RendezvousStatus read_answer(const RendezvousRoom &room, const std::string &id, std::string &sdp) const;
  RendezvousStatus dismiss(const RendezvousRoom &room, const std::string &id) const;
  RendezvousStatus close(const RendezvousRoom &room) const;
 private:
  std::string origin_;
};
enum class RendezvousEventType { ready, join_request, offer, answer, failed };
struct RendezvousEvent {
  RendezvousEventType type;
  std::string id, sdp;  // Ready: room ID. Other events: request ID if known.
  RendezvousStatus status = RendezvousStatus::ok;
};
// One pump per hosting/joining attempt. All public commands and poll are
// nonblocking. Destruction joins the HTTP thread: retire it off the UI thread.
class RendezvousPump {
 public:
  RendezvousPump();
  ~RendezvousPump();
  bool start_host(RendezvousEndpoint endpoint);
  bool start_guest(RendezvousEndpoint endpoint, std::string room);
  bool poll(RendezvousEvent &event);
  bool offer(std::string id, std::string sdp);
  bool answer(std::string id, std::string sdp);
  bool dismiss(std::string id);
  void close();
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace bl::collab
