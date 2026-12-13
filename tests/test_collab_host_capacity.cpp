// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_admission.h"
#include "../src/core/collab_project.h"
#include "../src/core/collab_transport.h"
#include "../src/editor/editor_collaboration.h"

#include <chrono>
#include <memory>
#include <thread>
#include <vector>

namespace {

using namespace bl::collab;

template<class Predicate> bool wait_for_session(Predicate predicate) {
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(12);
  do {
    if (predicate()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while (std::chrono::steady_clock::now() < until);
  return false;
}

unsigned short isolated_lan_port() {
  LanSignaling probe;
  return probe.open(false) ? probe.port() : 0;
}

bool start_private_session(EditorCollaboration &host, unsigned short port) {
  auto scene = std::make_unique<Scene>();
  scene->name = "Capacity test scene";
  scene->create("Capacity test cube");
  return host.enqueue({Action::Create, {"Private capacity test"}, std::move(scene)}) &&
         host.enqueue({Action::StartHosting, {"4", std::to_string(port)}, {}}) &&
         wait_for_session([&] { return host.view().hosting; });
}

std::string next_private_link(EditorCollaboration &host) {
  const std::string previous = host.view().session_link;
  std::string link;
  if (!host.enqueue({Action::IssueSessionInvite, {}, {}}) ||
      !wait_for_session([&] {
        link = host.view().session_link;
        return !link.empty() && link != previous;
      })) return {};
  return link;
}

}  // namespace

void run_collab_host_capacity_tests() {
  using namespace bl::collab;
  test("Collaboration: the host and guest proofs match independent HMAC-SHA-256 vectors", [] {
    const std::string code = "e0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6f7f8f9fafbfcfdfeff";
    const std::string session =
      "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    const std::string offer(64, 'a'), answer(64, 'b');
    // Python hmac.digest over the ASCII domain label and three digests, with the decoded code as key.
    CHECK(admission_proof(code, session, offer, answer, false) ==
          "0efff7209f581223371d19b1918f50af17d517fc12212497fd7ed6fe65ed5b19");
    CHECK(admission_proof(code, session, offer, answer, true) ==
          "70280911c004deb7908076316724b6029df53cf4be3f375219badedfdf7dd606");
  });
  if (!PeerTransport::available()) return;

  test("Collaboration: eight users can edit and a lowered capacity keeps connected guests", [] {
    const auto port = isolated_lan_port();
    CHECK(port != 0);
    if (!port) return;
    const auto root = std::filesystem::u8path(test_dir()) / ("lan-capacity-" + new_collaboration_id());
    EditorCollaboration host(root / "host");
    const bool started = start_private_session(host, port);
    CHECK(started);
    if (!started) return;
    CHECK(host.view().seats == 4);
    CHECK(host.enqueue({Action::SessionLimit, {"8"}, {}}));
    CHECK(wait_for_session([&] { return host.view().seats == 8; }));

    std::vector<std::unique_ptr<EditorCollaboration>> guests;
    std::vector<std::string> links;
    const size_t eight_participants = 8;
    for (size_t i = 1; i < eight_participants; ++i) {
      guests.push_back(std::make_unique<EditorCollaboration>(root / ("guest-" + std::to_string(i))));
      auto link = next_private_link(host);
      CHECK(!link.empty());
      if (link.empty()) return;
      links.push_back(std::move(link));
    }
    for (size_t i = 0; i < guests.size(); ++i)
      CHECK(guests[i]->enqueue({Action::JoinHosted, {links[i], "127.0.0.1"}, {}}));

    const auto converged = [&](const std::string &note) {
      const auto view = host.view();
      if (view.head.empty() || view.peers != guests.size() || view.pending_joins != 0 ||
          view.project_note != note) return false;
      for (const auto &guest : guests) {
        const auto copy = guest->view();
        if (copy.project != "Private capacity test" || copy.scenes.size() != 1 ||
            copy.head != view.head || copy.project_note != note || copy.peers != 1) return false;
      }
      return true;
    };
    const bool all_joined = wait_for_session([&] { return converged(""); });
    CHECK(all_joined);
    if (!all_joined) return;

    CHECK(host.enqueue({Action::SessionLimit, {"2"}, {}}));
    CHECK(wait_for_session([&] { return host.view().seats == 2 && converged(""); }));
    EditorCollaboration newcomer(root / "newcomer");
    const auto extra_link = next_private_link(host);
    CHECK(!extra_link.empty());
    if (extra_link.empty()) return;
    CHECK(newcomer.enqueue({Action::JoinHosted, {extra_link, "127.0.0.1"}, {}}));
    CHECK(wait_for_session([&] { return newcomer.view().status == "Looking for the invited host"; }));

    const std::string guest_note = "A guest edit reaches all eight participants";
    const auto base = guests.back()->view().head;
    CHECK(guests.back()->enqueue({Action::Note, {"", guest_note, base}, {}}));
    CHECK(wait_for_session([&] { return converged(guest_note); }));
    CHECK(newcomer.view().head.empty() && newcomer.view().scenes.empty() && newcomer.view().peers == 0);

    CHECK(host.enqueue({Action::SessionLimit, {"8"}, {}}));
    CHECK(wait_for_session([&] { return host.view().seats == 8 && converged(guest_note); }));
    CHECK(guests.back()->enqueue({Action::Offline, {}, {}}));
    CHECK(wait_for_session([&] {
      const auto view = newcomer.view();
      return view.peers == 1 && view.project == "Private capacity test" &&
             view.project_note == guest_note && host.view().peers == guests.size();
    }));
  });

  test("Collaboration: an open LAN transport cannot receive project frames before admission", [] {
    const auto port = isolated_lan_port();
    CHECK(port != 0);
    if (!port) return;
    const auto root = std::filesystem::u8path(test_dir()) / ("lan-admission-" + new_collaboration_id());
    EditorCollaboration host(root / "host");
    const bool started = start_private_session(host, port);
    CHECK(started);
    if (!started) return;
    const auto link = next_private_link(host);
    const std::string link_prefix = "blendity:join:";
    CHECK(link.compare(0, link_prefix.size(), link_prefix) == 0 && link.size() > link_prefix.size() + 64);
    if (link.compare(0, link_prefix.size(), link_prefix) != 0 ||
        link.size() <= link_prefix.size() + 64) return;
    const std::string session = link.substr(link_prefix.size(), 64);
    const LanAddress host_address{"127.0.0.1", port};
    LanSignaling signaling;
    const bool requested = signaling.open(false) && signaling.send_invite(host_address, "BL0736?" + session);
    CHECK(requested);
    if (!requested) return;

    const std::string offer_prefix = "BL0736O" + session;
    std::string offer;
    const bool has_offer = wait_for_session([&] {
      LanAddress source;
      std::string packet;
      if (signaling.poll(source, packet) != LanEvent::invite || source.port != port ||
          source.ipv4 != host_address.ipv4 || packet.compare(0, offer_prefix.size(), offer_prefix) != 0) return false;
      offer = packet.substr(offer_prefix.size());
      return !offer.empty();
    });
    CHECK(has_offer);
    if (!has_offer) return;
    PeerTransport guest;
    TransportOptions options;
    options.bind_address = "127.0.0.1";
    const bool answered = guest.join(offer, PeerTransport::invite_digest(offer), options) &&
      wait_for_session([&] {
        const auto answer = guest.local_invite();
        return !answer.empty() && signaling.send_invite(host_address, "BL0736A" + session + answer);
      });
    CHECK(answered);
    if (!answered) return;

    const bool connected = wait_for_session([&] { return guest.state() == PeerState::connected; });
    CHECK(connected);
    if (!connected) return;
    CHECK(host.view().peers == 0 && host.view().pending_joins == 1);
    // Wait for a host action to be handled while this data channel is open and unauthenticated.
    CHECK(host.enqueue({Action::SessionLimit, {"5"}, {}}));
    CHECK(wait_for_session([&] { return host.view().seats == 5; }));
    std::string frame;
    CHECK(!guest.receive(frame));
    CHECK(guest.send("BL6G" + std::string(64, '0')) == SendResult::sent);
    CHECK(wait_for_session([&] { return guest.receive(frame); }) && frame == "BL6N");
    CHECK(wait_for_session([&] { return host.view().pending_joins == 0 && host.view().peers == 0; }));
    CHECK(!guest.receive(frame));
  });
}
