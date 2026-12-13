// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_succession_channel.h"
#include "collab_succession_codec.h"
#include "collab_wire.h"
#include "net.h"
#include <algorithm>
#include <limits>

namespace bl::collab {
namespace {
using namespace succession_wire;
constexpr uint64_t heartbeat_ms = 250, election_ms = 1500;
uint64_t later(uint64_t now, uint64_t delay) {
  return now > std::numeric_limits<uint64_t>::max() - delay ? std::numeric_limits<uint64_t>::max() : now + delay;
}
std::string configuration(const SuccessionConfig &c, const SuccessionSnapshots &s) {
  std::string bytes = "Blendity private voter channel v1";
  if (c.voters.size() > 64) return {};
  for (const std::string *value : {&c.session, &c.genesis, &s.project(), &s.root()})
    if (!field(bytes, *value, 16384)) return {};
  if (!field(bytes, integer(c.voters.size()), 16384)) return {};
  for (const auto &id : c.voters)
    if (!field(bytes, id, 16384)) return {};
  return net::sha256(bytes);
}
std::string entries(const std::vector<SuccessionEntry> &log) {
  std::string bytes;
  bytes.reserve(log.size() * 80);
  for (const auto &entry : log) {
    bytes += integer(entry.term);
    bytes += entry.snapshot;
    bytes.push_back(static_cast<char>(entry.operation.size()));
    bytes += entry.operation;
  }
  return bytes;
}
bool parse_entries(const std::string &bytes, uint64_t term, std::vector<SuccessionEntry> &log) {
  size_t i = 0;
  uint64_t previous = 0;
  std::set<std::string> operations;
  while (i < bytes.size()) {
    if (log.size() == 65536 || bytes.size() - i < 73) return false;
    const auto length = static_cast<unsigned char>(bytes[i + 72]);
    if ((length && length != 64) || size_t(length) > bytes.size() - i - 73) return false;
    SuccessionEntry entry;
    number(bytes.substr(i, 8), entry.term);
    entry.snapshot = bytes.substr(i + 8, 64);
    entry.operation = bytes.substr(i + 73, length);
    if (!entry.term || entry.term < previous || entry.term > term || !valid_digest(entry.snapshot) ||
        (length && (!valid_digest(entry.operation) || !operations.insert(entry.operation).second))) return false;
    previous = entry.term;
    log.push_back(std::move(entry));
    i += 73 + length;
  }
  return true;
}
bool bit(const std::string &s) { return s == "0" || s == "1"; }
bool listed(const std::vector<std::string> &list, const std::string &id) {
  return std::find(list.begin(), list.end(), id) != list.end();
}
}

SuccessionChannel::SuccessionChannel(std::filesystem::path state, SuccessionSnapshots &snapshots,
                                     SuccessionConfig config, std::string self, Send send)
    : snapshots_(snapshots), config_(std::move(config)), self_(std::move(self)),
      binding_(configuration(config_, snapshots_)), send_(std::move(send)),
      node_(std::move(state), config_, self_, [this](const std::string &s) { return ready(s); },
            [this](const std::string &s) {
              TrustedManifest m;
              std::string error;
              if (!snapshots_.read(s, m, error)) return std::vector<std::string>{};
              return m.nominees;
            }) {}

bool SuccessionChannel::ready(const std::string &s) const {
  TrustedManifest m;
  std::string error;
  if (!snapshots_.read(s, m, error)) return false;
  for (const auto &id : m.nominees)
    if (!listed(config_.voters, id)) return false;
  return true;
}

bool SuccessionChannel::open(bool bootstrap, std::string &error) {
  active_ = started_ = false;
  now_ = heartbeat_ = election_ = 0;
  prefer_until_ = leader_until_ = attempting_ = elected_at_ = 0;
  contacts_.clear();
  preliminary_votes_.clear();
  peers_.clear();
  connected_.clear();
  wanted_from_.clear();
  wanted_snapshot_.clear();
  if (!send_ || binding_.empty()) { error = "Invalid voter channel"; return false; }
  // Clear process-local readiness caches and validate the restored committed bundle.
  active_ = snapshots_.open(error) && node_.open(bootstrap, error);
  return active_;
}

void SuccessionChannel::send_fields(const std::string &to, char kind, const std::vector<std::string> &fields) {
  if (!active_ || !node_.healthy() || !connected_.count(to) || to == self_ || !node_.voter(to)) return;
  std::string frame = "BSV1" + binding_ + kind;
  for (const auto &value : fields)
    if (!succession_wire::field(frame, value, succession_wire::packet_limit)) return;
  send_(to, frame);
}

void SuccessionChannel::ballots(const SuccessionVote &v) {
  std::vector<std::string> fields{integer(v.term), integer(v.last_term), integer(v.last_index)};
  if (!v.recovery_for.empty()) fields.push_back(v.recovery_for);
  for (const auto &id : connected_) send_fields(id, v.recovery_for.empty() ? 'V' : 'R', fields);
}

void SuccessionChannel::replicate() {
  if (connected_.size() + 1 <= config_.voters.size() / 2) return;
  for (const auto &id : connected_) {
    SuccessionAppend a;
    if (node_.append_for(id, a)) send_fields(id, 'A', {integer(a.term), integer(a.committed), entries(a.log)});
  }
}

std::string SuccessionChannel::recovery_target() const {
  if (node_.log().empty() || now_ < prefer_until_) return {};
  const auto local = std::make_pair(node_.log().back().term, uint64_t(node_.log().size()));
  const auto ranked = node_.nominees();
  if (listed(ranked, self_)) return {};
  std::string target;
  for (const auto &id : ranked) {
    auto peer = peers_.find(id);
    if (!connected_.count(id) || peer == peers_.end() || now_ - peer->second.when >= election_ms) continue;
    auto remote = std::make_pair(peer->second.last_term, peer->second.last_index);
    if (remote >= local && peer->second.eligible) return {};
    if (remote < local && target.empty()) target = id;
  }
  return target;
}

void SuccessionChannel::transfer_recovery() {
  if (!node_.replication_leader() || node_.is_leader()) return;
  // A transport ACK confirms the log bytes. The nominee's fresh advertisement
  // also confirms it can campaign from that installed tip with a reachable quorum.
  for (const auto &id : node_.nominees()) {
    auto it = peers_.find(id);
    if (it == peers_.end() || now_ - it->second.when >= election_ms || !it->second.eligible ||
        it->second.last_term != node_.term() || it->second.last_index != node_.log().size()) continue;
    if (transfer(id)) return;
  }
}

void SuccessionChannel::tick(uint64_t now, const std::set<std::string> &connected) {
  if (!active_ || !node_.healthy() || now < now_) return;
  now_ = now;
  connected_.clear();
  for (const auto &id : config_.voters)
    if (id != self_ && connected.count(id)) connected_.insert(id);
  if (!started_) {
    started_ = true;
    election_ = later(now, election_ms);
    prefer_until_ = later(now, 2 * election_ms);
  }
  if (node_.replication_leader() && now - elected_at_ >= 2 * election_ms) {
    size_t reachable = 1;
    for (const auto &[id, when] : contacts_)
      if (connected_.count(id) && now - when < 2 * election_ms) ++reachable;
    if (reachable <= config_.voters.size() / 2) {
      node_.step_down();
      election_ = later(now, election_ms);
    }
  }
  auto &log = node_.log();
  uint64_t last = log.empty() ? 0 : log.back().term;
  auto nominees = node_.nominees();
  if (node_.replication_leader() && !node_.is_leader() &&
      std::none_of(nominees.begin(), nominees.end(), [&](const std::string &id) { return connected_.count(id); })) {
    node_.step_down();
    election_ = later(now, election_ms);
  }
  bool viable = connected_.size() + 1 > config_.voters.size() / 2 &&
                ready(log.empty() ? config_.genesis : log.back().snapshot);
  bool eligible = viable && listed(nominees, self_);
  bool recovering = viable && !eligible && !node_.replication_leader() && !recovery_target().empty();
  if (now >= heartbeat_) {
    for (const auto &id : connected_)
      send_fields(id, recovering ? 'Q' : 'S', {integer(last), integer(log.size()), eligible ? "1" : "0"});
    if (node_.replication_leader()) replicate();
    heartbeat_ = later(now, heartbeat_ms);
  }
  if (node_.replication_leader() || now < election_ || (!eligible && !recovering)) return;
  // Only peers recently advertising an equally current log compete on rank.
  // An unreachable or stale higher-priority nominee cannot block this election.
  auto local = std::make_pair(last, uint64_t(log.size()));
  uint64_t retry_delay = election_ms;
  if (recovering) {
    auto self = std::find(config_.voters.begin(), config_.voters.end(), self_);
    uint64_t stagger = uint64_t(self - config_.voters.begin() + 1) * (2 * heartbeat_ms);
    uint64_t first = later(prefer_until_, stagger);
    if (now < first) return;
    if (now < later(first, 2 * election_ms)) {
      for (auto it = config_.voters.begin(); it != self; ++it) {
        auto peer = peers_.find(*it);
        if (!connected_.count(*it) || peer == peers_.end() || !peer->second.recovery ||
            now - peer->second.when >= election_ms) continue;
        if (std::make_pair(peer->second.last_term, peer->second.last_index) >= local) return;
      }
    }
    // The preferred peer's status cannot postpone fallback indefinitely. Keep
    // distinct retry deadlines even after both recovery candidates split a vote.
    retry_delay += stagger;
  } else {
    auto rank = std::find(nominees.begin(), nominees.end(), self_) - nominees.begin();
    retry_delay += uint64_t(rank) * 71;
  }
  if (now < prefer_until_) {
    for (const auto &id : connected_) {
      auto it = peers_.find(id);
      if (it == peers_.end() || now - it->second.when >= election_ms || !it->second.eligible) continue;
      auto remote = std::make_pair(it->second.last_term, it->second.last_index);
      if (remote > local || (remote == local && std::find(nominees.begin(), nominees.end(), id) <
                                                std::find(nominees.begin(), nominees.end(), self_))) return;
    }
  }
  if (node_.term() == std::numeric_limits<uint64_t>::max()) return;
  attempting_ = node_.term() + 1;
  preliminary_votes_ = {self_};
  for (const auto &id : connected_)
    send_fields(id, 'P', {integer(attempting_), integer(last), integer(log.size())});
  election_ = later(now, retry_delay);
}

bool SuccessionChannel::receive(const std::string &sender, const std::string &bytes, uint64_t now) {
  using namespace succession_wire;
  if (!active_ || !node_.healthy() || now < now_ || !connected_.count(sender) || bytes.size() < 69 || bytes.size() > packet_limit ||
      bytes.compare(0, 4, "BSV1") || bytes.compare(4, 64, binding_)) return false;
  now_ = now;
  const char kind = bytes[68];
  Reader reader{bytes, 69};
  std::vector<std::string> f;
  while (!reader.done()) {
    std::string value;
    if (f.size() == (kind == 'R' ? 4u : 3u) || !reader.take(value, bundle_limit)) return false;
    f.push_back(std::move(value));
  }
  uint64_t a = 0, b = 0, c = 0;
  switch (kind) {
    case 'P': {
      if (f.size() != 3 || !number(f[0], a) || !number(f[1], b) || !number(f[2], c) ||
          !a || b >= a || c > 65536 || (!b != !c)) return false;
      const auto &log = node_.log();
      auto local = std::make_pair(log.empty() ? uint64_t(0) : log.back().term, uint64_t(log.size()));
      bool permit = !node_.replication_leader() && now >= leader_until_ && a > node_.term() && std::make_pair(b, c) >= local;
      send_fields(sender, 'p', {integer(a), integer(node_.term()), permit ? "1" : "0"});
      return true;
    }
    case 'p': {
      if (f.size() != 3 || !number(f[0], a) || !number(f[1], b) || !bit(f[2])) return false;
      if (b > node_.term()) node_.voted(sender, {b, false});
      if (!attempting_ || a != attempting_ || a != node_.term() + 1 || f[2] != "1" || now < leader_until_) return true;
      preliminary_votes_.insert(sender);
      if (preliminary_votes_.size() <= config_.voters.size() / 2) return true;
      attempting_ = 0;
      SuccessionVote vote;
      auto target = recovery_target();
      if (target.empty()) {
        if (node_.begin_election({self_}, vote)) ballots(vote);
      } else {
        const auto &peer = peers_.at(target);
        if (node_.begin_recovery(target, peer.last_term, peer.last_index, vote)) ballots(vote);
      }
      return true;
    }
    case 'Q':
    case 'S':
      if (f.size() != 3 || !number(f[0], a) || !number(f[1], b) || b > 65536 || (!a != !b) ||
          !bit(f[2]) || (kind == 'Q' && (f[2] != "0" || !b))) return false;
      peers_[sender] = {now, a, b, f[2] == "1", kind == 'Q'};
      transfer_recovery();
      return true;
    case 'R':
    case 'V': {
      if (f.size() != (kind == 'R' ? 4u : 3u) || !number(f[0], a) || !number(f[1], b) || !number(f[2], c) ||
          (kind == 'R' && !node_.voter(f[3]))) return false;
      auto reply = node_.vote(sender, {a, b, c, kind == 'R' ? f[3] : std::string{}});
      if (reply.accepted) election_ = later(now, election_ms);
      send_fields(sender, 'v', {integer(reply.term), reply.accepted ? "1" : "0"});
      return true;
    }
    case 'v':
      if (f.size() != 2 || !number(f[0], a) || !bit(f[1])) return false;
      if (node_.voted(sender, {a, f[1] == "1"})) {
        elected_at_ = now;
        contacts_.clear();
        replicate();
      }
      return true;
    case 'A': {
      SuccessionAppend request;
      if (f.size() != 3 || !number(f[0], request.term) || !number(f[1], request.committed) ||
          !parse_entries(f[2], request.term, request.log) || request.committed > request.log.size()) return false;
      auto reply = node_.append(sender, request);
      if (reply.accepted) {
        leader_until_ = election_ = later(now, election_ms);
        prefer_until_ = later(now, 2 * election_ms);
        attempting_ = 0;
      }
      else if (reply.term == request.term && !node_.replication_leader()) {
        // Pull one missing snapshot at a time; the next heartbeat retries after loss.
        for (const auto &e : request.log) {
          if (ready(e.snapshot)) continue;
          wanted_from_ = sender;
          wanted_snapshot_ = e.snapshot;
          send_fields(sender, 'W', {e.snapshot});
          election_ = later(now, election_ms);
          break;
        }
      }
      send_fields(sender, 'a', {integer(reply.term), reply.accepted ? "1" : "0", integer(reply.index)});
      return true;
    }
    case 'a':
      if (f.size() != 3 || !number(f[0], a) || !bit(f[1]) || !number(f[2], b)) return false;
      if (node_.replication_leader() && node_.term() == a) contacts_[sender] = now;
      if (node_.acknowledged(sender, {a, f[1] == "1", b})) replicate();
      transfer_recovery();
      return true;
    case 'W': {
      SuccessionAppend allowed;
      if (f.size() != 1 || !valid_digest(f[0]) || !node_.append_for(sender, allowed) ||
          std::none_of(allowed.log.begin(), allowed.log.end(), [&](const SuccessionEntry &e) { return e.snapshot == f[0]; }))
        return false;
      std::string body, error;
      if (!snapshots_.bundle(f[0], body, error)) return false;
      send_fields(sender, 'B', {f[0], body});
      return true;
    }
    case 'B': {
      if (f.size() != 2 || sender != wanted_from_ || f[0] != wanted_snapshot_) return false;
      std::string error;
      if (!snapshots_.install(f[0], f[1], error)) return false;
      wanted_from_.clear();
      wanted_snapshot_.clear();
      return true;
    }
    case 'T': {
      SuccessionVote vote;
      if (f.size() != 1 || !number(f[0], a) || !node_.accept_transfer(sender, a, vote)) return false;
      ballots(vote);
      election_ = later(now, election_ms);
      return true;
    }
    default: return false;
  }
}

bool SuccessionChannel::transfer(const std::string &target) {
  uint64_t term;
  if (!active_ || !connected_.count(target) || !node_.transfer(target, term)) return false;
  send_fields(target, 'T', {integer(term)});
  election_ = later(now_, election_ms);
  return true;
}

bool SuccessionChannel::has_authority() const {
  return active_ && node_.has_authority() && connected_.size() + 1 > config_.voters.size() / 2;
}

bool SuccessionChannel::submit(const std::string &op, const std::string &snapshot, SuccessionReceipt &out) {
  if (!has_authority() || !valid_digest(op) || !valid_digest(snapshot)) return false;
  const auto &log = node_.log();
  for (size_t i = 0; i < log.size(); ++i) {
    if (log[i].operation != op) continue;
    if (log[i].snapshot != snapshot) return false;
    out = {binding_, op, snapshot, log[i].term, i + 1};
    return true;
  }
  if (log.size() != node_.committed_index() || !node_.propose(snapshot, op)) return false;
  out = {binding_, log.back().operation, log.back().snapshot, log.back().term, log.size()};
  replicate();
  return true;
}

bool SuccessionChannel::committed(const SuccessionReceipt &r) const {
  if (!active_ || r.binding != binding_ || !valid_digest(r.operation) || !r.index || r.index > node_.committed_index())
    return false;
  const auto &e = node_.log()[size_t(r.index - 1)];
  return e.term == r.term && e.operation == r.operation && e.snapshot == r.snapshot;
}

bool SuccessionChannel::read_committed(TrustedManifest &m, std::string &error) const {
  return active_ && snapshots_.read(node_.committed_snapshot(), m, error);
}

bool SuccessionChannel::begin_read(const std::string &operation, SuccessionReceipt &receipt) {
  for (const auto &entry : node_.log())
    if (entry.operation == operation) return false;
  return submit(operation, node_.committed_snapshot(), receipt);
}

bool SuccessionChannel::finish_read(const SuccessionReceipt &receipt, TrustedManifest &m, std::string &error) const {
  return has_authority() && receipt.term == node_.term() && committed(receipt) &&
         snapshots_.read(receipt.snapshot, m, error);
}
} // namespace bl::collab
