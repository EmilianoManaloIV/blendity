// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "a126_recoverywire_manifest.h"
#include "../syncsender/a126_syncsender.h"
#include <charconv>

namespace bl::artist126::recoverywire {

// Flat v1 records contain only tokens and the integer version. Reject duplicate
// keys, escapes, trailing input and extensions before consulting any editor state.
inline std::map<std::string, std::string> fields(std::string_view line) {
  std::map<std::string, std::string> out;
  if (line.size() > 2048) return {};
  auto eat = [&](char c) {
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t' || line.front() == '\r'))
      line.remove_prefix(1);
    if (line.empty() || line.front() != c) return false;
    line.remove_prefix(1);
    return true;
  };
  auto token = [&]() -> std::string {
    if (!eat('"')) return {};
    auto end = line.find('"');
    if (!end || end > 128) return {};
    std::string value(line.substr(0, end));
    if (value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.:") != value.npos)
      return {};
    line.remove_prefix(end + 1);
    return value;
  };
  if (!eat('{')) return {};
  do {
    auto key = token();
    if (key.empty() || !eat(':') || out.size() >= 12) return {};
    auto value = key == "v" ? (eat('1') ? "1" : "") : token();
    if (value.empty() || !out.emplace(key, value).second) return {};
  } while (eat(','));
  if (!eat('}')) return {};
  if (line.find_first_not_of(" \t\r") != line.npos) return {};
  return out;
}

inline uint64_t number(std::string_view s) {
  if (s.empty() || s.front() == '0') return 0;
  uint64_t result = 0;
  auto end = s.data() + s.size();
  auto parsed = std::from_chars(s.data(), end, result);
  return parsed.ec == std::errc{} && parsed.ptr == end ? result : 0;
}

// A network receipt supplies only the identity/inventory portion of Manifest.
// Never construct a storage dispatch, filesystem transaction or grant from it.
struct Remote {
  Manifest manifest;
  std::set<uint64_t> owners;
  std::map<uint64_t, uint64_t> high;
  deletion::SourceLedger source;
  uint64_t owner = 0, event = 0;
  bool restore = false;

  void begin(int client, const syncsender::Peer &peer, uint64_t revision, const std::set<uint64_t> &ids) {
    manifest.client = client;
    manifest.binding = peer.binding;
    manifest.inventory = {peer.scope.project, manifest.inventory.destination, peer.scope.branch, revision, false};
    owners = ids;
    clear();
  }

  void clear() {
    owner = event = 0;
    restore = false;
    source = {};
  }

  deletion::Key key(uint64_t id) const {
    const auto &s = manifest.inventory;
    return {s.project, s.branch, manifest.binding.scene, s.destination, std::to_string(id)};
  }

  bool receive(std::string_view line, const syncsender::Peer &peer, bool two_way, bool editing = false) {
    auto f = fields(line);
    auto &s = manifest.inventory;
    const auto count = f.size();
    if (!peer.accepts(manifest.binding) || !s.epoch || s.project != peer.scope.project ||
        s.branch != peer.scope.branch || f["t"] != "catalog126" || f["v"] != "1" ||
        f["project"] != s.project || f["branch"] != s.branch || f["scene"] != peer.scope.scene ||
        f["peer"] != peer.binding.peer || f["session"] != peer.binding.session ||
        number(f["revision"]) != s.epoch || !identity::valid_token(f["destination"]) ||
        (!s.destination.empty() && s.destination != f["destination"])) return false;
    auto action = f["action"];
    if (action == "ready" && count == 10) {
      s.destination = f["destination"];
      s.complete = true;
      return true;
    }
    auto id = number(f["owner"]), sequence = number(f["event"]);
    if (!s.complete || count != 12 || !sequence || !id || id > INT64_MAX || !owners.count(id)) return false;
    if (action == "cancel" && owner == id && event == sequence) {
      clear();
      return true;
    }
    if (editing || owner || sequence <= high[id] || (action != "restore" && !(two_way && action == "reverse"))) return false;
    // Local receipt of a live source revision. Native retirement is exclusively
    // a receiver operation. The editor rechecks the source again on confirmation.
    if (source.apply(key(id), s.epoch, deletion::SourceOp::live, {true, true, true}, {},
                     [](auto, const auto &) { return true; }) != deletion::Result::applied) return false;
    owner = id;
    event = high[id] = sequence;
    restore = action == "restore";
    return true;
  }

  bool pending_restore(const syncsender::Peer &peer, bool inbound) const {
    const auto &s = manifest.inventory;
    return restore && owner && event && !inbound && !peer.inventory_due &&
           peer.accepts(manifest.binding) && peer.scope.project == s.project && peer.scope.branch == s.branch &&
           s.complete && owners.count(owner) && source.allows_work(key(owner), s.epoch, true);
  }

  bool reverse_allowed(bool current) const {
    using namespace deletion;
    const auto &s = manifest.inventory;
    return current && s.complete && owner && event && !restore && owners.count(owner) &&
           accepts_reverse_removal({{key(owner), event, s.epoch, Policy::two_way}, Effect::remove_source},
                                   source, current);
  }
};

}  // namespace bl::artist126::recoverywire
