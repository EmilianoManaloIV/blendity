// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/core/collab_rendezvous.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>
#ifndef BL_RENDEZVOUS_PROBE
#  include "test_common.h"
#endif

namespace {
using namespace bl::collab;
using S = RendezvousStatus;
using E = RendezvousEventType;
#define RV_REQUIRE(expr) do { if (!(expr)) { std::cerr << "rendezvous check failed at line " << __LINE__ << '\n'; return false; } } while (0)

bool endpoint_checks() {
  for (const auto &url : {"http://example.org", "http://127.0.0.1", "https://localhost:0", "https://user@host",
                          "https://host/path", "https://host?", "https://host#passcode", "file:///tmp/data"}) {
    RV_REQUIRE(!Rendezvous({url}).valid());
  }
  RV_REQUIRE(Rendezvous({"https://example.org:8080"}).valid());
  RV_REQUIRE(Rendezvous({"http://127.0.0.1:9999", true}).valid());
  RV_REQUIRE(!Rendezvous({"http://127.0.0.1.example.org", true}).valid());
  return true;
}
bool event(RendezvousPump &pump, E type, RendezvousEvent &out) {
  auto until = std::chrono::steady_clock::now() + std::chrono::seconds(8);
  while (std::chrono::steady_clock::now() < until) {
    if (pump.poll(out)) return out.type == type;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
}
bool connected_checks(const std::string &origin) {
  RendezvousEndpoint endpoint{origin, true};
  Rendezvous client(endpoint);
  RendezvousRoom room;
  RendezvousRequest a, b;
  RV_REQUIRE(client.create(room) == S::ok);
  RV_REQUIRE(client.request(room.id, a) == S::ok && client.request(room.id, b) == S::ok);
  RV_REQUIRE(a.id != b.id && a.control != b.control);
  std::string id, bytes;
  RV_REQUIRE(client.next(room, id) == S::ok && id == a.id);
  RV_REQUIRE(client.read_offer(room.id, a, bytes) == S::pending && bytes.empty());
  const std::string sdp = "v=0\r\nm=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\n";
  std::string full = sdp;
  full.resize(32768, ' ');
  RV_REQUIRE(client.offer(room, id, full + "x") == S::invalid);
  RV_REQUIRE(client.offer(room, id, full) == S::ok);
  RV_REQUIRE(client.read_offer(room.id, {a.id, b.control}, bytes) == S::denied);
  RV_REQUIRE(client.read_offer(room.id, a, bytes) == S::ok && bytes == full);
  RV_REQUIRE(client.answer(room.id, a, sdp) == S::ok);
  RV_REQUIRE(client.read_answer(room, id, bytes) == S::ok && bytes == sdp);
  RV_REQUIRE(client.dismiss(room, id) == S::ok && client.close(room) == S::ok);
  RV_REQUIRE(client.read_offer(room.id, a, bytes) == S::missing && bytes.empty());

  RendezvousPump host, guest;
  RendezvousEvent e{};
  RV_REQUIRE(host.start_host(endpoint) && event(host, E::ready, e));
  const std::string public_id = e.id;
  RV_REQUIRE(guest.start_guest(endpoint, public_id) && event(guest, E::ready, e) && e.id == public_id);
  RV_REQUIRE(event(host, E::join_request, e));
  id = e.id;
  RV_REQUIRE(host.offer(id, sdp) && event(guest, E::offer, e) && e.id == id && e.sdp == sdp);
  RV_REQUIRE(guest.answer(id, full) && event(host, E::answer, e) && e.id == id && e.sdp == full);
  RV_REQUIRE(host.dismiss(id));
  host.close();
  RV_REQUIRE(!host.offer(id, sdp));
  return true;
}
}  // namespace

#ifdef BL_RENDEZVOUS_PROBE
int main(int argc, char **argv) {
  if (argc == 3 && std::string(argv[2]) == "--refuse") {
    RendezvousRoom room;
    return Rendezvous({argv[1], true}).create(room) == S::failed && room.control.empty() ? 0 : 1;
  }
  return argc == 2 && endpoint_checks() && connected_checks(argv[1]) ? 0 : 1;
}
#else
void run_collab_rendezvous_tests() {
  test("Rendezvous requires a configured HTTPS origin", [] { CHECK(endpoint_checks()); });
  if (const char *origin = std::getenv("BLENDITY_TEST_RENDEZVOUS_ORIGIN")) {
    test("Rendezvous exchanges exact offers and answers off the caller thread", [origin] { CHECK(connected_checks(origin)); });
  }
}
#endif
