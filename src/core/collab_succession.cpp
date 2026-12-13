// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_succession.h"
#include "collab_wire.h"
#include <algorithm>
#include <limits>
#include <tuple>
#include <utility>

namespace bl::collab {
namespace {
// Entries reference complete snapshots. Bound election and replication work;
// a full journal refuses new proposals until snapshot compaction is supported.
constexpr size_t max_entries = 65536;
constexpr size_t max_voters = 64;
bool identifier(const std::string &s) {
  return !s.empty() && s.size() <= 128 && s.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.:") == s.npos;
}
bool contains(const std::vector<std::string> &ids, const std::string &id) {
  return std::find(ids.begin(), ids.end(), id) != ids.end();
}
std::string number(uint64_t n) {
  std::string out(8, '\0');
  for (int i = 7; i >= 0; --i, n >>= 8) out[i] = static_cast<char>(n & 255);
  return out;
}
uint64_t read_number(const std::string &s, size_t offset = 0) {
  uint64_t n = 0;
  for (size_t i = offset; i < offset + 8; ++i) n = (n << 8) | static_cast<unsigned char>(s[i]);
  return n;
}
std::string roster(const std::vector<std::string> &ids) {
  std::string bytes;
  for (const auto &id : ids) bytes += id + "\n";
  return bytes;
}
bool valid_entries(const std::vector<SuccessionEntry> &entries, uint64_t term) {
  if (entries.size() > max_entries) return false;
  uint64_t previous = 0;
  std::set<std::string> operations;
  for (const auto &entry : entries) {
    if (!entry.term || entry.term < previous || entry.term > term || !valid_digest(entry.snapshot)) return false;
    if (!entry.operation.empty() && (!valid_digest(entry.operation) || !operations.insert(entry.operation).second)) return false;
    previous = entry.term;
  }
  return true;
}
bool same(const SuccessionEntry &a, const SuccessionEntry &b) {
  return a.term == b.term && a.snapshot == b.snapshot && a.operation == b.operation;
}
}

Succession::Succession(std::filesystem::path root, SuccessionConfig config, std::string self, Ready ready,
                       Ranking ranking)
    : store_(std::move(root)), config_(std::move(config)), self_(std::move(self)), ready_(std::move(ready)),
      ranking_(std::move(ranking)) {}

bool Succession::voter(const std::string &id) const { return contains(config_.voters, id); }

void Succession::follow() {
  role_ = Role::Follower;
  recovery_ = false;
  leader_.clear();
  votes_.clear();
  matches_.clear();
}

bool Succession::persist() {
  std::string bytes;
  bytes.reserve(137 * log_.size());
  for (const auto &entry : log_) {
    bytes += number(entry.term) + entry.snapshot;
    bytes.push_back(static_cast<char>(entry.operation.size()));
    bytes += entry.operation;
  }
  RecordMap records{{"format", "BRS3"}, {"received", received_}, {"session", config_.session}, {"genesis", config_.genesis},
                    {"voters", roster(config_.voters)}, {"self", self_}, {"term", number(term_)},
                    {"vote", vote_}, {"committed", number(committed_)}, {"log", std::move(bytes)}};
  Revision next;
  if (store_.commit(records, next, error_)) return true;
  // The disk publication may already have happened. Only a fresh open can resolve it.
  open_ = false;
  follow();
  return false;
}

bool Succession::open(bool bootstrap, std::string &error) {
  open_ = false;
  follow();
  error.clear();
  if (!identifier(config_.session) || !valid_digest(config_.genesis) || !ready_ || !voter(self_) ||
      config_.voters.size() < 2 || config_.voters.size() > max_voters ||
      !std::all_of(config_.voters.begin(), config_.voters.end(), identifier) ||
      std::set<std::string>(config_.voters.begin(), config_.voters.end()).size() != config_.voters.size()) {
    error = "Invalid voter configuration";
    return false;
  }
  if (!store_.open(error)) return false;
  term_ = committed_ = 0;
  vote_.clear();
  log_.clear();
  received_.clear();
  if (store_.head().empty()) {
    if (!bootstrap || !ready_(config_.genesis)) {
      error = "Missing provisioned state or trusted genesis snapshot";
      return false;
    }
  } else {
    Revision revision;
    if (!store_.read_revision(store_.head(), revision, error)) return false;
    auto &r = revision.records;
    bool legacy = r["format"] == "BRS1";
    bool origins = r["format"] == "BRS3";
    if (r.size() != (origins ? 10u : 9u) || (origins && !r.count("received")) ||
        (!origins && !legacy && r["format"] != "BRS2") || r["session"] != config_.session ||
        r["genesis"] != config_.genesis || r["voters"] != roster(config_.voters) || r["self"] != self_ ||
        r["term"].size() != 8 || r["committed"].size() != 8 || !r.count("vote") || !r.count("log")) {
      error = "Invalid succession state or different voter configuration";
      return false;
    }
    term_ = read_number(r["term"]);
    committed_ = read_number(r["committed"]);
    vote_ = r["vote"];
    const auto &bytes = r["log"];
    if (bytes.size() > 137 * max_entries ||
        (!vote_.empty() && (!term_ || !voter(vote_)))) {
      error = "Invalid durable election record";
      return false;
    }
    size_t i = 0;
    while (bytes.size() - i >= (legacy ? 72u : 73u) && log_.size() < max_entries) {
      size_t length = legacy ? 0 : static_cast<unsigned char>(bytes[i + 72]);
      size_t prefix = legacy ? 72 : 73;
      if ((length && length != 64) || length > bytes.size() - i - prefix) break;
      log_.push_back({read_number(bytes, i), bytes.substr(i + 8, 64), bytes.substr(i + prefix, length)});
      i += prefix + length;
    }
    // Older formats cannot prove that the local voter was a receiver. Retain
    // their entries and require fresh preparation for uncommitted transitions.
    received_ = origins ? std::move(r["received"]) : std::string(log_.size(), '0');
    if (i != bytes.size() || committed_ > log_.size() || !valid_entries(log_, term_) ||
        received_.size() != log_.size() || received_.find_first_not_of("01") != received_.npos) {
      error = "Invalid durable replication log";
      return false;
    }
  }
  if (!ready_(committed_ ? log_[size_t(committed_ - 1)].snapshot : config_.genesis)) {
    error = "Committed trusted snapshot is incomplete";
    return false;
  }
  // A new store revision fences any earlier instance's compare-and-swap writes,
  // even when restarting with exactly the same term, vote and log.
  open_ = persist();
  error = error_;
  return open_;
}

bool Succession::observe(uint64_t incoming) {
  if (!open_ || incoming < term_ || !incoming) return false;
  if (incoming == term_) return true;
  follow();
  term_ = incoming;
  vote_.clear();
  return persist();
}

const std::string &Succession::committed_snapshot() const {
  static const std::string empty;
  if (!open_) return empty;
  return committed_ ? log_[size_t(committed_ - 1)].snapshot : config_.genesis;
}

std::vector<std::string> Succession::nominees() const {
  if (!open_) return {};
  auto ids = ranking_ ? ranking_(log_.empty() ? config_.genesis : log_.back().snapshot) : config_.voters;
  if (ids.size() > config_.voters.size()) return {};
  std::set<std::string> seen;
  for (const auto &id : ids)
    if (!voter(id) || !seen.insert(id).second) return {};
  return ids;
}

bool Succession::campaign(SuccessionVote &request, const std::string &recovery_for) {
  if (!open_ || term_ == std::numeric_limits<uint64_t>::max() || log_.size() >= max_entries ||
      !ready_(log_.empty() ? config_.genesis : log_.back().snapshot)) return false;
  // A candidate must also be eligible in the inherited tip it would publish.
  if (contains(nominees(), self_) != recovery_for.empty()) return false;
  follow();
  ++term_;
  vote_ = self_;
  if (!persist()) return false;
  role_ = Role::Candidate;
  recovery_ = !recovery_for.empty();
  votes_.insert(self_);
  request = {term_, log_.empty() ? 0 : log_.back().term, log_.size(), recovery_for};
  return true;
}

bool Succession::begin_election(const std::set<std::string> &available, SuccessionVote &request) {
  if (!open_ || role_ == Role::Leader) return false;
  for (const auto &id : nominees())
    if (available.count(id)) return id == self_ && campaign(request);
  return false;
}

bool Succession::begin_recovery(const std::string &target, uint64_t last, uint64_t index, SuccessionVote &request) {
  if (!open_ || replication_leader() || log_.empty() || !contains(nominees(), target) ||
      (last == 0) != (index == 0) || index > max_entries ||
      std::make_pair(last, index) >= std::make_pair(log_.back().term, uint64_t(log_.size()))) return false;
  return campaign(request, target);
}

SuccessionReply Succession::vote(const std::string &candidate, const SuccessionVote &request) {
  if (!voter(candidate) || candidate == self_ || !observe(request.term)) return {term_, false};
  auto last = log_.empty() ? 0 : log_.back().term;
  if ((!vote_.empty() && vote_ != candidate) ||
      request.last_term > request.term || (request.last_term == 0) != (request.last_index == 0) ||
      request.last_index > max_entries || std::make_pair(request.last_term, request.last_index) <
          std::make_pair(last, uint64_t(log_.size()))) return {term_, false};
  // An up-to-date candidate may have inherited a new nomination that this
  // voter never received. With identical logs both see the same nominations.
  bool recovery = !request.recovery_for.empty();
  if (recovery && (!voter(request.recovery_for) || request.recovery_for == candidate)) return {term_, false};
  if (request.last_term == last && request.last_index == log_.size()) {
    auto ranked = nominees();
    if ((!recovery && !contains(ranked, candidate)) ||
        (recovery && (contains(ranked, candidate) || !contains(ranked, request.recovery_for)))) return {term_, false};
  }
  vote_ = candidate;
  return {term_, persist()};
}

bool Succession::elect() {
  if (votes_.size() <= config_.voters.size() / 2) return false;
  role_ = Role::Leader;
  leader_ = self_;
  // Raft only advances commit from replicas of an entry in this term. Replicate
  // the inherited tip first so its uncommitted prefix can safely become visible.
  const std::string snapshot = log_.empty() ? config_.genesis : log_.back().snapshot;
  if (record(snapshot, {})) return true;
  follow();
  return false;
}

bool Succession::voted(const std::string &id, const SuccessionReply &reply) {
  if (!voter(id) || id == self_ || !observe(reply.term) || role_ != Role::Candidate || !reply.accepted)
    return false;
  votes_.insert(id);
  return elect();
}

bool Succession::replication_leader() const { return open_ && role_ == Role::Leader; }
bool Succession::is_leader() const { return replication_leader() && !recovery_; }

bool Succession::has_authority() const {
  return is_leader() && committed_ && log_[size_t(committed_ - 1)].term == term_;
}

bool Succession::propose(const std::string &snapshot, const std::string &operation) {
  if (!has_authority() || (!operation.empty() && !valid_digest(operation))) return false;
  if (!ready_(snapshot)) return false;
  if (ranking_) {
    auto next = ranking_(snapshot);
    if (next != nominees() &&
        std::none_of(next.begin(), next.end(), [&](const std::string &id) { return id != self_ && voter(id); }))
      return false;
  }
  if (!operation.empty() && std::any_of(log_.begin(), log_.end(), [&](const SuccessionEntry &entry) {
    return entry.operation == operation;
  })) return false;
  return record(snapshot, operation);
}

bool Succession::record(const std::string &snapshot, const std::string &operation) {
  if (!replication_leader() || log_.size() >= max_entries || !valid_digest(snapshot) || !ready_(snapshot)) return false;
  log_.push_back({term_, snapshot, operation});
  received_.push_back('0');
  if (!persist()) return false;
  matches_[self_] = log_.size();
  return true;
}

size_t Succession::visible_to(const std::string &id) const {
  if (!ranking_ || committed_ == log_.size()) return log_.size();
  auto prior = ranking_(committed_snapshot());
  for (size_t i = size_t(committed_); i < log_.size(); ++i) {
    auto next = ranking_(log_[i].snapshot);
    bool changed = next != prior;
    prior = next;
    if (contains(next, id)) continue;
    // The elected nominee already holds this unchanged configuration. For a
    // transition, count self only if it durably received that exact entry from
    // a different leader. Re-electing its original author cannot bypass preparation.
    if (contains(next, self_) && (!changed || received_[i] == '1')) continue;
    bool prepared = std::any_of(next.begin(), next.end(), [&](const std::string &candidate) {
      auto ack = matches_.find(candidate);
      return candidate != self_ && ack != matches_.end() && ack->second > i;
    });
    if (!prepared) return i;
  }
  return log_.size();
}

bool Succession::append_for(const std::string &id, SuccessionAppend &request) const {
  if (!replication_leader() || !voter(id) || id == self_) return false;
  size_t count = visible_to(id);
  request = {term_, committed_, {log_.begin(), log_.begin() + count}};
  return true;
}

SuccessionReply Succession::append(const std::string &leader, const SuccessionAppend &request) {
  if (!voter(leader) || leader == self_ || !observe(request.term) || role_ == Role::Leader ||
      (!leader_.empty() && leader_ != leader) || request.committed > request.log.size() ||
      !valid_entries(request.log, request.term)) return {term_, false};
  follow();
  leader_ = leader;
  // Revalidate the installed tip before an ACK, including heartbeat retries
  // after restart when the durable metadata may outlive snapshot availability.
  if (!ready_(request.log.empty() ? config_.genesis : request.log.back().snapshot)) return {term_, false};
  size_t overlap = std::min(log_.size(), request.log.size()), first = 0;
  while (first < overlap && same(log_[first], request.log[first])) ++first;
  if (first < overlap && (first < committed_ || log_[first].term == request.log[first].term))
    return {term_, false};
  for (size_t i = first; i < request.log.size(); ++i)
    if (!ready_(request.log[i].snapshot)) return {term_, false};
  // A delayed shorter packet from this leader may still match. Never truncate
  // entries merely because a packet ends; only a conflicting entry replaces a suffix.
  bool changed = first < request.log.size() || request.committed > committed_;
  if (first < request.log.size()) {
    log_.resize(first);
    log_.insert(log_.end(), request.log.begin() + first, request.log.end());
    received_.resize(first);
    received_.resize(log_.size(), '1');
  }
  committed_ = std::max(committed_, request.committed);
  if (changed && !persist()) return {term_, false};
  return {term_, true, request.log.size()};
}

bool Succession::advance_commit() {
  std::vector<uint64_t> indices;
  for (const auto &id : config_.voters) indices.push_back(matches_[id]);
  std::sort(indices.begin(), indices.end(), std::greater<uint64_t>());
  uint64_t quorum = indices[indices.size() / 2];
  if (quorum <= committed_ || log_[size_t(quorum - 1)].term != term_) return false;
  committed_ = quorum;
  return persist();
}

bool Succession::acknowledged(const std::string &id, const SuccessionReply &reply) {
  if (!voter(id) || id == self_ || !observe(reply.term) || !replication_leader() || !reply.accepted ||
      reply.index > visible_to(id)) return false;
  matches_[id] = std::max(matches_[id], reply.index);
  return advance_commit();
}

bool Succession::transfer(const std::string &target, uint64_t &term) {
  if (!replication_leader() || target == self_ || !contains(nominees(), target) ||
      committed_ != log_.size() || matches_[target] != committed_) return false;
  term = term_;
  follow();
  return true;
}

bool Succession::accept_transfer(const std::string &leader, uint64_t term, SuccessionVote &request) {
  if (!open_ || leader_.empty() || leader != leader_ || term != term_ || !contains(nominees(), self_)) return false;
  return campaign(request);
}
} // namespace bl::collab
