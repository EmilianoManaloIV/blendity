// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_identity.h"
#include "../src/core/collab_succession_link.h"

namespace {
using namespace bl::collab;
const std::string offer_digest = bl::net::sha256("offer");
const std::string answer_digest = bl::net::sha256("answer");

VoterLinkConfig link_config(bool first) {
  const std::string seed_a(32, 'a'), seed_b(32, 'b');
  const auto key_a = identity_public_key(seed_a), key_b = identity_public_key(seed_b);
  VoterLinkConfig cfg;
  cfg.project = std::string(32, 'a');
  cfg.binding = bl::net::sha256("immutable configuration");
  cfg.self = first ? "A" : "B";
  cfg.peer = first ? "B" : "A";
  cfg.voters = {"A", "B"};
  cfg.pins = {{"A", bl::net::sha256(key_a)}, {"B", bl::net::sha256(key_b)}};
  cfg.public_key = first ? key_a : key_b;
  cfg.sign = [seed = first ? seed_a : seed_b](const std::string &s) { return identity_sign(seed, s); };
  return cfg;
}

std::string binary_frame() {
  std::string bytes = "BSV1" + link_config(true).binding;
  for (size_t i = 0; i < 3 * PeerTransport::max_message + 37; ++i) bytes.push_back(char(i % 251));
  return bytes;
}

std::string take_packet(VoterLinkProtocol &p) {
  std::vector<std::string> packets;
  p.flush([&](const std::string &bytes) { packets.push_back(bytes); return SendResult::sent; });
  CHECK(packets.size() == 1);
  return packets.empty() ? std::string{} : packets.front();
}

struct ProtocolPair {
  VoterLinkProtocol a, b;
  ProtocolPair(VoterLinkConfig left = link_config(true), VoterLinkConfig right = link_config(false))
      : a(std::move(left)), b(std::move(right)) {}
  void start(const std::string &answer_at_b = answer_digest) {
    CHECK(a.start(true, offer_digest, answer_digest));
    CHECK(b.start(false, offer_digest, answer_at_b));
  }
  void hellos() {
    auto from_a = take_packet(a), from_b = take_packet(b);
    CHECK(a.receive(from_b));
    CHECK(b.receive(from_a));
  }
  void admit() {
    start();
    hellos();
    auto proof_a = take_packet(a), proof_b = take_packet(b);
    CHECK(a.receive(proof_b));
    CHECK(b.receive(proof_a));
    CHECK(!a.ready() && !b.ready());
    auto ack_a = take_packet(a), ack_b = take_packet(b);
    CHECK(a.receive(ack_b));
    CHECK(b.receive(ack_a));
    auto ready_a = a.poll(), ready_b = b.poll();
    CHECK(ready_a.kind == VoterEventKind::ready && ready_a.peer == "B");
    CHECK(ready_b.kind == VoterEventKind::ready && ready_b.peer == "A");
  }
};

void disconnected(VoterLinkProtocol &p, const std::string &peer) {
  auto event = p.poll();
  CHECK(event.kind == VoterEventKind::disconnected && event.peer == peer && event.bytes.empty());
  CHECK(!p.ready() && p.poll().kind == VoterEventKind::none);
  CHECK(p.send("private") == SendResult::disconnected);
}

template<class F> bool wait_link(F predicate) {
  auto until = std::chrono::steady_clock::now() + std::chrono::seconds(12);
  do {
    if (predicate()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  } while (std::chrono::steady_clock::now() < until);
  return false;
}
} // namespace

void run_collab_succession_link_tests() {
  test("collab succession: dedicated associations authenticate pins, project, binding and ordered descriptions", [] {
    for (int mismatch = 0; mismatch < 5; ++mismatch) {
      auto right = link_config(false);
      if (mismatch == 0) right.pins["A"] = bl::net::sha256("different key");
      if (mismatch == 1) right.project = std::string(32, 'b');
      if (mismatch == 2) right.binding = bl::net::sha256("different configuration");
      if (mismatch == 3) right.voters = {"B", "A"};
      ProtocolPair p(link_config(true), right);
      p.start(mismatch == 4 ? bl::net::sha256("different answer") : answer_digest);
      auto hello_a = take_packet(p.a), hello_b = take_packet(p.b);
      CHECK(p.a.receive(hello_b));
      if (!mismatch) {
        CHECK(!p.b.receive(hello_a));
      } else {
        CHECK(p.b.receive(hello_a));
        CHECK(!p.b.receive(take_packet(p.a)));
      }
      disconnected(p.b, "A");
    }
  });

  test("collab succession: an association refuses captured proofs, reflected proofs and premature application data", [] {
    ProtocolPair prior;
    prior.start();
    prior.hellos();
    auto old_proof = take_packet(prior.a);
    ProtocolPair fresh;
    fresh.start();
    fresh.hellos();
    CHECK(!fresh.b.receive(old_proof));
    disconnected(fresh.b, "A");
    ProtocolPair reflected;
    reflected.start();
    reflected.hellos();
    CHECK(!reflected.a.receive(take_packet(reflected.a)));
    disconnected(reflected.a, "B");
    ProtocolPair admitted;
    admitted.admit();
    CHECK(admitted.a.send("protected") == SendResult::sent);
    auto data = take_packet(admitted.a);
    ProtocolPair premature;
    premature.start();
    CHECK(premature.a.send("protected") == SendResult::disconnected);
    CHECK(!premature.b.receive(data));
    disconnected(premature.b, "A");
  });

  test("collab succession: fragmentation preserves bytes and backpressure until the consumer drains its event", [] {
    ProtocolPair p;
    p.admit();
    auto frame = binary_frame();
    CHECK(p.a.send("") == SendResult::invalid);
    CHECK(p.a.send(std::string(17u << 20, 'x')) == SendResult::invalid);
    CHECK(p.a.send(frame) == SendResult::sent);
    CHECK(p.a.send("other") == SendResult::busy);
    std::string held;
    p.a.flush([&](const std::string &bytes) { held = bytes; return SendResult::busy; });
    size_t chunks = 0;
    for (; chunks < 32; ++chunks) {
      auto data = take_packet(p.a);
      if (chunks == 0) CHECK(!held.empty() && data == held);
      CHECK(!data.empty() && data.size() <= PeerTransport::max_message);
      CHECK(p.b.receive(data));
      // The receiver withholds the final credit until its consumer takes the event.
      std::string credit;
      p.b.flush([&](const std::string &bytes) { credit = bytes; return SendResult::sent; });
      if (credit.empty()) break;
      CHECK(p.b.poll().kind == VoterEventKind::none);
      CHECK(p.a.receive(credit));
    }
    CHECK(chunks >= 2 && chunks < 32);
    CHECK(p.a.send("other") == SendResult::busy);
    auto e = p.b.poll();
    CHECK(e.kind == VoterEventKind::frame && e.peer == "A" && e.bytes == frame);
    CHECK(p.b.poll().kind == VoterEventKind::none);
    CHECK(p.a.receive(take_packet(p.b)));
    CHECK(p.a.send("other") == SendResult::sent);
  });

  test("collab succession: repeated and incomplete fragments close the association before delivering a frame", [] {
    for (bool truncate : {true, false}) {
      ProtocolPair p;
      p.admit();
      CHECK(p.a.send(binary_frame()) == SendResult::sent);
      auto data = take_packet(p.a);
      if (truncate && !data.empty()) data.pop_back();
      else CHECK(p.b.receive(data));
      CHECK(!p.b.receive(data));
      disconnected(p.b, "A");
    }
  });

  if (!PeerTransport::available()) return;
  test("collab succession: native voter associations deliver authenticated multi-fragment frames on loopback", [] {
    VoterLink a(link_config(true)), b(link_config(false));
    TransportOptions options;
    options.bind_address = "127.0.0.1";
    CHECK(a.host(options));
    std::string offer, answer;
    CHECK(wait_link([&] { offer = a.local_invite(); return !offer.empty(); }));
    if (offer.empty()) return;
    CHECK(b.join(offer, PeerTransport::invite_digest(offer), options));
    CHECK(wait_link([&] { answer = b.local_invite(); return !answer.empty(); }));
    if (answer.empty()) return;
    CHECK(a.approve_answer(answer, PeerTransport::invite_digest(answer)));
    CHECK(a.send("too early") == SendResult::disconnected);
    bool ready_a = false, ready_b = false;
    CHECK(wait_link([&] {
      auto x = a.poll(), y = b.poll();
      if (x.kind == VoterEventKind::ready) ready_a = x.peer == "B";
      if (y.kind == VoterEventKind::ready) ready_b = y.peer == "A";
      return ready_a && ready_b;
    }));
    if (!ready_a || !ready_b) return;
    auto bytes = binary_frame();
    CHECK(a.send(bytes) == SendResult::sent);
    CHECK(b.send("reply") == SendResult::sent);
    bool got_a = false, got_b = false;
    CHECK(wait_link([&] {
      auto x = a.poll(), y = b.poll();
      if (x.kind == VoterEventKind::frame) got_a = x.peer == "B" && x.bytes == "reply";
      if (y.kind == VoterEventKind::frame) got_b = y.peer == "A" && y.bytes == bytes;
      return got_a && got_b;
    }));
    b.close();
    auto closed = b.poll();
    CHECK(closed.kind == VoterEventKind::disconnected && closed.peer == "A");
    CHECK(wait_link([&] { auto e = a.poll(); return e.kind == VoterEventKind::disconnected && e.peer == "B"; }));
    CHECK(a.send("late") == SendResult::disconnected);
  });
}
