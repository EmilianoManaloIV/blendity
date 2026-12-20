// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_succession_link.h"
#include "collab_identity.h"
#include "collab_project.h"
#include "collab_succession_codec.h"
#include "collab_wire.h"
#include "net.h"
#include <algorithm>
#include <set>

namespace bl::collab {
namespace {
constexpr size_t chunk_bytes = 48 * 1024;
std::string packet(char kind, const std::string &payload) { return std::string("BVL1") + kind + payload; }
std::string u32(size_t n) {
  std::string s;
  for (int shift : {24, 16, 8, 0}) s.push_back(static_cast<char>((n >> shift) & 255));
  return s;
}
size_t read32(const std::string &s, size_t at) {
  size_t n = 0;
  for (size_t i = at; i < at + 4; ++i) n = (n << 8) | static_cast<unsigned char>(s[i]);
  return n;
}
bool valid_config(const VoterLinkConfig &c) {
  if (!collaboration_id(c.project) || !valid_digest(c.binding) || c.self == c.peer || c.public_key.size() != 32 ||
      !c.sign || c.voters.size() < 2 || c.voters.size() > 64 || c.pins.size() != c.voters.size() ||
      !c.pins.count(c.self) || !c.pins.count(c.peer) || c.pins.at(c.self) != net::sha256(c.public_key)) return false;
  std::set<std::string> keys;
  for (const auto &id : c.voters) {
    auto pin = c.pins.find(id);
    if (id.empty() || id.size() > 128 || pin == c.pins.end() || !valid_digest(pin->second) ||
        !keys.insert(pin->second).second) return false;
  }
  return true;
}
}

VoterLinkProtocol::VoterLinkProtocol(VoterLinkConfig config) : config_(std::move(config)) {}

bool VoterLinkProtocol::start(bool offerer, const std::string &offer, const std::string &answer) {
  if (started_ || closed_ || !valid_config(config_) || !valid_digest(offer) || !valid_digest(answer) || offer == answer)
    return reject();
  offerer_ = offerer;
  offer_ = offer;
  answer_ = answer;
  started_ = true;
  nonce_ = new_collaboration_id();
  control_.push_back(packet('H', config_.public_key + nonce_));
  return true;
}

std::string VoterLinkProtocol::transcript(bool for_offerer, char phase) const {
  std::string out = "Blendity dedicated voter association v1";
  auto add = [&](const std::string &s) { succession_wire::field(out, s, identity_transcript_limit); };
  add(for_offerer ? "offerer" : "answerer");
  add(phase == 'P' ? "device identity proof" : "verified peer proof acknowledgement");
  add(config_.project);
  add(config_.binding);
  add(offer_);
  add(answer_);
  add(offerer_ ? config_.self : config_.peer);
  add(offerer_ ? config_.peer : config_.self);
  add(offerer_ ? config_.public_key : remote_key_);
  add(offerer_ ? remote_key_ : config_.public_key);
  add(offerer_ ? nonce_ : remote_nonce_);
  add(offerer_ ? remote_nonce_ : nonce_);
  add(succession_wire::integer(config_.voters.size()));
  for (const auto &id : config_.voters) { add(id); add(config_.pins.at(id)); }
  return out;
}

void VoterLinkProtocol::close() {
  closed_ = true;
  control_.clear();
  events_.clear();
  inbound_.clear();
  outbound_.clear();
}
bool VoterLinkProtocol::reject() { close(); return false; }
void VoterLinkProtocol::admit() {
  if (ready_ || !sent_ack_ || !saw_ack_ || !saw_proof_) return;
  ready_ = true;
  events_.push_back({VoterEventKind::ready, config_.peer, {}});
}

bool VoterLinkProtocol::consume(const std::string &s) {
  const char kind = s[4];
  if (kind == 'H' || kind == 'P' || kind == 'A') {
    if (ready_) return false;
    char response = 'P';
    if (kind == 'H') {
      if (s.size() != 69 || !remote_key_.empty() || net::sha256(s.substr(5, 32)) != config_.pins.at(config_.peer) ||
          !collaboration_id(s.substr(37))) return false;
      remote_key_ = s.substr(5, 32);
      remote_nonce_ = s.substr(37);
    } else {
      if (s.size() != 69 || remote_key_.empty() || (kind == 'P' && saw_proof_) ||
          (kind == 'A' && (!saw_proof_ || saw_ack_)) ||
          !identity_verify(remote_key_, transcript(!offerer_, kind), s.substr(5))) return false;
      if (kind == 'A') { saw_ack_ = true; admit(); return true; }
      saw_proof_ = true;
      response = 'A';
    }
    auto message = transcript(offerer_, response);
    auto signature = config_.sign(message);
    if (signature.size() != 64 || !identity_verify(config_.public_key, message, signature)) return false;
    control_.push_back(packet(response, signature));
    return true;
  }
  if (!ready_) return false;
  if (kind == 'K') {
    if (s.size() != 9 || sent_ <= confirmed_ || read32(s, 5) != sent_) return false;
    confirmed_ = sent_;
    if (sent_ == outbound_.size()) { outbound_.clear(); sent_ = confirmed_ = 0; }
    return true;
  }
  if (kind != 'D' || s.size() <= 13 || s.size() > 13 + chunk_bytes) return false;
  size_t total = read32(s, 5), offset = read32(s, 9), payload = s.size() - 13;
  if (!total || total > succession_wire::packet_limit || offset != inbound_.size() ||
      (total_ && total != total_) || offset >= total || payload != std::min(total - offset, chunk_bytes)) return false;
  if (!events_.empty() && events_.back().kind == VoterEventKind::frame) return false;
  total_ = total;
  inbound_.append(s, 13, payload);
  if (inbound_.size() == total) {
    events_.push_back({VoterEventKind::frame, config_.peer, std::move(inbound_)});
    inbound_.clear();
    total_ = 0;
  } else {
    control_.push_back(packet('K', u32(inbound_.size())));
  }
  return true;
}

bool VoterLinkProtocol::receive(const std::string &packet_bytes) {
  if (!started_ || closed_ || packet_bytes.size() < 5 || packet_bytes.size() > PeerTransport::max_message ||
      packet_bytes.compare(0, 4, "BVL1") || control_.size() >= 4 || !consume(packet_bytes)) return reject();
  return true;
}

void VoterLinkProtocol::flush(const Transmit &transmit) {
  if (!started_ || closed_ || !transmit) return;
  while (!control_.empty()) {
    const auto &s = control_.front();
    auto result = transmit(s);
    if (result == SendResult::busy) return;
    if (result != SendResult::sent) { close(); return; }
    if (s[4] == 'A') { sent_ack_ = true; admit(); }
    control_.pop_front();
  }
  if (!ready() || outbound_.empty() || sent_ != confirmed_) return;
  auto count = std::min(chunk_bytes, outbound_.size() - sent_);
  auto result = transmit(packet('D', u32(outbound_.size()) + u32(sent_) + outbound_.substr(sent_, count)));
  if (result == SendResult::sent) sent_ += count;
  else if (result != SendResult::busy) close();
}

SendResult VoterLinkProtocol::send(const std::string &frame) {
  if (!ready()) return SendResult::disconnected;
  if (frame.empty() || frame.size() > succession_wire::packet_limit) return SendResult::invalid;
  if (!outbound_.empty()) return SendResult::busy;
  outbound_ = frame;
  return SendResult::sent;
}

VoterEvent VoterLinkProtocol::poll() {
  if (closed_ && !disconnected_) {
    disconnected_ = true;
    return {VoterEventKind::disconnected, config_.peer, {}};
  }
  if (events_.empty()) return {};
  auto event = std::move(events_.front());
  events_.pop_front();
  // Withhold the final ACK until the consumer takes the completed frame.
  if (event.kind == VoterEventKind::frame) control_.push_back(packet('K', u32(event.bytes.size())));
  return event;
}

VoterLink::VoterLink(VoterLinkConfig c) : protocol_(std::move(c)) {}
bool VoterLink::host(const TransportOptions &options) {
  if (used_) return false;
  used_ = offerer_ = true;
  if (transport_.host(options)) return true;
  close();
  return false;
}
bool VoterLink::join(const std::string &offer, const std::string &digest, const TransportOptions &options) {
  if (used_) return false;
  used_ = true;
  if (transport_.join(offer, digest, options)) { offer_ = digest; return true; }
  close();
  return false;
}
std::string VoterLink::local_invite() {
  if (!local_.empty()) return local_;
  local_ = transport_.local_invite();
  if (!local_.empty()) (offerer_ ? offer_ : answer_) = PeerTransport::invite_digest(local_);
  return local_;
}
bool VoterLink::approve_answer(const std::string &answer, const std::string &digest) {
  if (!offerer_ || !answer_.empty() || local_invite().empty() || !transport_.approve_answer(answer, digest)) return false;
  answer_ = digest;
  return true;
}
void VoterLink::close() { used_ = true; protocol_.close(); transport_.close(); }
void VoterLink::flush() {
  protocol_.flush([&](const std::string &s) { return transport_.send(s); });
}
SendResult VoterLink::send(const std::string &frame) {
  auto result = protocol_.send(frame);
  if (result == SendResult::sent) flush();  // Submit now, retaining busy packets for poll.
  return result;
}
VoterEvent VoterLink::poll() {
  auto state = transport_.state();
  if (state == PeerState::failed || state == PeerState::closed) protocol_.close();
  if (state == PeerState::connected && !started_) {
    local_invite();
    started_ = protocol_.start(offerer_, offer_, answer_);
    if (!started_) close();
  }
  if (started_ && state == PeerState::connected) {
    std::string bytes;
    while (transport_.receive(bytes)) {
      if (!protocol_.receive(bytes)) { close(); break; }
    }
    flush();
  }
  auto event = protocol_.poll();
  // Consumption queues the final ACK. Avoid another idle worker interval.
  if (event.kind == VoterEventKind::frame) flush();
  if (event.kind == VoterEventKind::disconnected) transport_.close();
  return event;
}
} // namespace bl::collab
