// SPDX-License-Identifier: GPL-2.0-or-later
#include "sender.h"

namespace bl::ac123 {

bool ColliderSender::offer(const std::string &hello) {
  if (caps_.version || hello.empty()) return false;
  caps_ = wire_caps(hello);
  return caps_.version == 2;
}

SenderUpdate ColliderSender::update(const SenderSnapshot &snapshot, bool recreate) {
  WireEvent event = snapshot.event;
  if (!event.owner || event.owner > 9007199254740991ULL) return {{}, "omitted: invalid owner"};
  if (snapshot.single) {
    event = {};
    event.owner = snapshot.event.owner;
    event.op = WireOp::Remove;
  }
  const bool absent = !snapshot.single && event.op == WireOp::Remove;
  if (absent && !owners_.count(event.owner)) return {};
  Owner &old = owners_[event.owner];
  if (absent && !old.active) return {};

  SenderUpdate result;
  const bool generated = !snapshot.single && !absent;
  bool unavailable = event.op == WireOp::Unavailable;
  const bool legacy = !caps_.version || snapshot.single || (absent && !old.generated);
  if (caps_.version == 2 && (!legacy || old.generated)) {
    // Compare at the previous sequence so an unchanged set has identical bytes.
    event.seq = old.seq ? old.seq : 1;
    auto encoded = wire_encode(event, caps_);
    if (encoded.line.empty()) {
      event = {};
      event.owner = snapshot.event.owner;
      event.seq = old.seq ? old.seq : 1;
      event.op = WireOp::Unavailable;
      event.reason = "invalid";
      unavailable = true;
      encoded = wire_encode(event, caps_);
    }
    if (!recreate && !snapshot.single && encoded.line == old.line) return {};
    if (old.seq == UINT64_MAX) return {{}, "omitted: sequence exhausted"};
    event.seq = old.seq + 1;
    if (old.seq) encoded = wire_encode(event, caps_);
    if (encoded.line.empty()) return {{}, "omitted: invalid event"};
    unavailable |= encoded.unsupported;
    if (generated && old.active && !old.generated) {
      result.lines.push_back("{\"t\":\"collider\",\"id\":" + std::to_string(event.owner) + ",\"shape\":\"none\"}");
    }
    old.seq = event.seq;
    old.line = encoded.line;
    old.matched = false;
    result.lines.push_back(std::move(encoded.line));
  }
  if (legacy) {
    unavailable |= generated && event.op == WireOp::Set && !snapshot.legacy_parts;
    const std::string diagnosis = snapshot.conflict ? "single overrides compound" :
        unavailable ? (event.reason.empty() ? "unsupported" : event.reason) : "";
    const bool changed = old.diagnosis != diagnosis;
    old.diagnosis = diagnosis;
    if (!recreate && result.lines.empty() && old.legacy == snapshot.legacy &&
        old.generated == generated && old.active == !absent) {
      if (changed && !diagnosis.empty()) result.status = diagnosis + " (unchanged, unconfirmed)";
      return result;
    }
    old.legacy = snapshot.legacy;
    result.lines.push_back(snapshot.legacy);
  }
  old.generated = generated;
  old.active = !absent;
  result.status = unavailable ? "unavailable: clear queued, unconfirmed" : "queued, unconfirmed";
  if (unavailable) result.status += " (" + (event.reason.empty() ? "unsupported" : event.reason) + ")";
  if (snapshot.conflict) result.status += " (single overrides compound)";
  return result;
}

SenderEvidence ColliderSender::compare_applied(const std::string &record) {
  WireEvent event;
  std::string error;
  if (!wire_decode(record, event, error)) return SenderEvidence::Unknown;
  auto it = owners_.find(event.owner);
  if (it == owners_.end() || !it->second.seq) return SenderEvidence::Unknown;
  Owner &old = it->second;
  if (event.seq < old.seq) return SenderEvidence::Stale;
  if (event.seq > old.seq || old.line != record) return SenderEvidence::Conflict;
  if (old.matched) return SenderEvidence::Duplicate;
  old.matched = true;
  return SenderEvidence::Match;
}

}  // namespace bl::ac123
