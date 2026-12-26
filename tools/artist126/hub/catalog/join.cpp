// SPDX-License-Identifier: GPL-2.0-or-later
#include "LinkCatalogWire.h"
#include "editor/artist126/recoverywire/a126_recoverywire_remote.h"
#include <cstdlib>
#include <iostream>

namespace {
using namespace bl::artist126;
using namespace blendity_link::project126;
using blendity_link::Json;
constexpr uint64_t limit = 9007199254740991ULL;
const identity::Scope scope{std::string(32,'a'), std::string(32,'b'), std::string(32,'c')};
#define REQUIRE(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; std::exit(1); } } while (false)

Json parse(const std::string &line) {
  Json value;
  REQUIRE(blendity_link::parse_json(line.data(), line.size(), value));
  return value;
}

struct Link {
  syncsender::Peer peer;
  std::string session;

  Link(std::string name, std::string socket, const std::string &hello) {
    REQUIRE(!hello.empty());
    bl::ll125::Binding binding{name, scope.scene, socket};
    auto paired = syncsender::pair(scope, binding, hello);
    REQUIRE(paired);
    peer = *paired;
    session = bl::ll125::session_line(bl::ll125::parse_offer(hello), binding);
    REQUIRE(!session.empty());
  }
};

// Exercise the actual strict reader, including the period before the native
// destination is known. The caller supplies lines without their LF delimiter.
void verify(syncsender::Peer peer, uint64_t revision, uint64_t id, const std::string &ready,
            const std::string &request = {}, const std::string &cancel = {}) {
  recoverywire::Remote r;
  r.begin(1, peer, revision, {id});
  REQUIRE(!ready.empty() && !r.receive(ready.substr(0, ready.size()-1), peer, true));
  REQUIRE(!r.manifest.inventory.complete);
  if (!request.empty()) REQUIRE(!r.receive(request, peer, true));
  REQUIRE(r.receive(ready, peer, true) && r.manifest.inventory.complete && !r.owner);
  auto stale = peer;
  stale.binding.session += "x";
  recoverywire::Remote next;
  next.begin(2, stale, revision, {id});
  REQUIRE(!next.receive(ready, stale, true));
  next.begin(1, peer, revision+1, {id});
  REQUIRE(!next.receive(ready, peer, true));
  if (request.empty()) return;
  REQUIRE(!r.receive(request, peer, false));
  REQUIRE(!r.receive(request, peer, true, true));
  REQUIRE(r.receive(request, peer, true) && r.owner == id && r.event == 1);
  REQUIRE(!r.reverse_allowed(false) && r.reverse_allowed(true));
  REQUIRE(!r.receive(request, peer, true));
  auto reconnect = r;
  reconnect.begin(2, stale, revision, {id});
  REQUIRE(!reconnect.reverse_allowed(true) && !reconnect.receive(request, stale, true));
  REQUIRE(r.receive(cancel, peer, true) && !r.owner && !r.reverse_allowed(true));
  REQUIRE(!r.receive(request, peer, true));
}

std::string strip_lf(std::string line) {
  REQUIRE(!line.empty() && line.back() == '\n');
  line.pop_back();
  return line;
}

void unreal() {
  blendity_link::ReceiverSession receiver;
  auto hello = strip_lf(offer(receiver, "Unreal", "ue", {}, syncsender::code(scope)));
  Link link("ue", "conn1", hello);
  auto &peer = link.peer;
  receiver.bind(parse(link.session));
  const auto &binding = receiver.current();
  REQUIRE(peer.inventory("two_way", 10, {17, limit+1}).empty());
  REQUIRE(peer.inventory("two_way", 10, {limit+2}).empty());
  State state;
  state.pair = syncsender::code(scope);
  REQUIRE(state.bind(parse(peer.announcement("two_way")), binding));
  auto inventory = peer.inventory("two_way", 10, {limit});
  blendity_link::Stream stream;
  blendity_link::Message frame;
  stream.feed(reinterpret_cast<const uint8_t *>(inventory.data()), inventory.size());
  REQUIRE(!stream.next(frame));
  const uint8_t lf = 10;
  stream.feed(&lf, 1);
  REQUIRE(stream.next(frame) && !stream.pending());
  Json partial;
  REQUIRE(!inventory.empty() && !blendity_link::parse_json(inventory.data(), inventory.size()-1, partial));
  REQUIRE(!state.reconcile(parse(inventory), parse(Link("ue","conn2",hello).session)));
  REQUIRE(!state.inventory && state.records.empty());
  REQUIRE(state.reconcile(frame.json, binding) && state.records.at(limit).source);
  REQUIRE(!state.reconcile(parse(inventory), binding));
  Catalog c;
  c.pair = state.pair;
  c.destination = "ue_project";
  c.users[limit] = {"Meshes/" + std::to_string(limit)};
  c.meshes[limit] = {9,0,0,"private mesh"};
  REQUIRE(c.reconcile(state, 1, 7, false));
  auto ready = strip_lf(c.line(state, binding));
  REQUIRE(c.line(state, binding, limit).empty());
  auto &record = state.records.at(limit);
  record.missing = true;
  c.event = 1;
  record.unlinked = true;
  REQUIRE(c.line(state, binding, limit).empty());
  record.unlinked = false;
  verify(peer, 10, limit, ready, strip_lf(c.line(state, binding, limit)),
         strip_lf(c.line(state, binding, limit, true)));

  // Independent source operations, never triggered by receipt or cancellation.
  record.missing = false;
  for (bool restore : {false, true}) {
    uint64_t rev = restore ? 13 : 11;
    auto root = parse(peer.root("two_way", rev, limit, restore));
    Change change;
    REQUIRE(state.read(root, binding, change) && change.id == limit);
    state.commit(change);
    REQUIRE(!state.read(root, binding, change));
    auto ids = restore ? std::set<uint64_t>{limit} : std::set<uint64_t>{};
    REQUIRE(state.reconcile(parse(peer.inventory("two_way", rev+1, ids)), binding));
    if (restore) c.users[limit] = {"Meshes/" + std::to_string(limit)};
    else c.users.clear();
    REQUIRE(c.reconcile(state, rev, 7, false));
    REQUIRE(c.meshes.at(limit).removed == (restore ? 0 : 11));
    REQUIRE(c.meshes.at(limit).bytes == "private mesh");
  }
  std::cout << "Unreal wire and private mesh state passed (synthetic native enumeration)\n";
}
} // namespace

int main(int argc, char **argv) {
  if (argc == 1) { unreal(); return 0; }
  REQUIRE(argc == 6);
  std::string hello, command = argv[1], policy = argv[4];
  REQUIRE(std::getline(std::cin, hello) && !std::cin.eof());
  Link link(argv[2], argv[3], hello);
  auto revision = std::stoull(argv[5]);
  if (command == "emit") {
    std::cout << link.session << '\n' << link.peer.announcement(policy) << '\n'
              << link.peer.inventory(policy, revision, {17}) << '\n';
  } else {
    std::string ready, request, cancel, extra;
    REQUIRE(std::getline(std::cin, ready) && !std::cin.eof());
    if (command == "reverse") {
      REQUIRE(policy == "two_way" && std::getline(std::cin, request) && !std::cin.eof() && !request.empty());
      REQUIRE(std::getline(std::cin, cancel) && !std::cin.eof());
    } else REQUIRE(command == "ready");
    REQUIRE(!std::getline(std::cin, extra));
    verify(link.peer, revision, 17, ready, request, cancel);
  }
}
