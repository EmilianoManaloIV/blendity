// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_transport.h"
#include <chrono>
#include <thread>

namespace {
using namespace bl::collab;

template<class F> bool eventually(F predicate) {
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(12);
  do {
    if (predicate()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  } while (std::chrono::steady_clock::now() < until);
  return false;
}
void roundtrip(bool overflow = false) {
  PeerTransport host, guest;
  TransportOptions options;
  options.bind_address = "127.0.0.1";
  // A scratch TURN server can exercise the identical app entry point with relay-only policy.
  if (const char *url = std::getenv("BLENDITY_TEST_TURN_URL")) {
    options.ice_servers.emplace_back(url);
    options.relay_only = true;
  }
  CHECK(host.host(options));
  std::string offer, answer;
  CHECK(eventually([&] { offer = host.local_invite(); return !offer.empty(); }));
  if (offer.empty()) return;
  const auto host_digest = PeerTransport::invite_digest(offer);
  CHECK(!guest.join(offer + "x", host_digest, options));
  CHECK(guest.peer_id().empty());
  CHECK(guest.join(offer, host_digest, options));
  CHECK(eventually([&] { answer = guest.local_invite(); return !answer.empty(); }));
  if (answer.empty()) return;
  if (options.relay_only) {
    CHECK(offer.find(" typ relay") != std::string::npos && offer.find(" typ host") == std::string::npos);
    CHECK(answer.find(" typ relay") != std::string::npos && answer.find(" typ host") == std::string::npos);
  }
  const auto guest_digest = PeerTransport::invite_digest(answer);
  CHECK(!host.approve_answer(answer, host_digest));
  CHECK(host.peer_id().empty());
  CHECK(host.send("early") == SendResult::disconnected);
  CHECK(host.approve_answer(answer, guest_digest));
  CHECK(!host.approve_answer(answer, guest_digest));
  CHECK(host.peer_id() == guest_digest && guest.peer_id() == host_digest);
  bool connected = eventually([&] { return host.state() == PeerState::connected && guest.state() == PeerState::connected; });
  CHECK(connected);
  if (!connected) return;
  const std::string full(PeerTransport::max_message, '\0');
  CHECK(host.send(full + "x") == SendResult::invalid);
  CHECK(host.send(full) == SendResult::sent);
  CHECK(host.send("second") == SendResult::sent);
  CHECK(guest.send("reply") == SendResult::sent);
  std::string payload;
  CHECK(eventually([&] { return guest.receive(payload); }) && payload == full);
  CHECK(eventually([&] { return guest.receive(payload); }) && payload == "second");
  CHECK(eventually([&] { return host.receive(payload); }) && payload == "reply");
  if (overflow) {
    for (int i = 0; i < 257; ++i) CHECK(host.send("x") == SendResult::sent);
    CHECK(eventually([&] { return guest.state() == PeerState::failed; }));
    CHECK(!guest.receive(payload));
  }
  guest.close();
  CHECK(eventually([&] { return host.state() == PeerState::closed || host.state() == PeerState::failed; }));
  CHECK(guest.peer_id().empty() && !guest.receive(payload));
}
}

void run_collab_transport_tests() {
  test("Collaboration requires approval and has bounded invites", [] {
    PeerTransport peer;
    CHECK(PeerTransport::invite_digest(std::string("a\0b", 3)).empty());
    CHECK(PeerTransport::invite_digest(std::string(PeerTransport::max_invite + 1, 'x')).empty());
    CHECK(peer.send("") == SendResult::invalid);
    CHECK(!peer.approve_answer("x", ""));
    TransportOptions relay;
    relay.relay_only = true;
    CHECK(!peer.host(relay));
    CHECK(peer.state() == PeerState::failed);
    if (!PeerTransport::available()) {
      LanSignaling lan;
      CHECK(!lan.open(false));
      CHECK(!peer.host() && !peer.join("offer", "digest"));
    }
  });
  if (!PeerTransport::available()) return;
  test("Collaboration sends approved ordered binary messages both ways", [] { roundtrip(); });
  test("Collaboration fails closed when an approved peer overruns the receive queue", [] { roundtrip(true); });
  test("LAN discovery and direct invite exchange do not grant admission", [] {
    LanSignaling host, guest;
    CHECK(host.open(false));
    auto free_port = host.port();
    CHECK(host.open(true, free_port) && guest.open(false));
    LanAddress addr{"127.0.0.1", host.port()}, source;
    std::string invite;
    CHECK(guest.discover(addr));
    CHECK(eventually([&] { return host.poll(source, invite) == LanEvent::requested; }));
    CHECK(source.port == guest.port());
    CHECK(eventually([&] { return guest.poll(source, invite) == LanEvent::discovered; }));
    CHECK(source.ipv4 == addr.ipv4 && source.port == addr.port);
    CHECK(guest.send_invite(addr, "direct invite"));
    CHECK(eventually([&] { return host.poll(source, invite) == LanEvent::invite; }));
    CHECK(source.port == guest.port() && invite == "direct invite");
    CHECK(!guest.send_invite(addr, std::string(PeerTransport::max_invite + 1, 'x')));
    PeerTransport peer;
    CHECK(!peer.join(invite, ""));
    CHECK(peer.peer_id().empty());
  });
}
