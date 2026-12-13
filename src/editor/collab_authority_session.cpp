// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_authority_session.h"
#include "../core/collab_identity.h"
#include "../core/collab_project.h"
#include "../core/collab_succession_codec.h"
#include "../core/collab_wire.h"
#include "../core/net.h"
#include <algorithm>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bl::collab {
namespace {
bool fail(std::string &error, const char *reason) { error = reason; return false; }
std::filesystem::path authority_path(const std::filesystem::path &input) {
  if (input.empty() || input.native().find(std::filesystem::path::value_type{}) != input.native().npos) return {};
#ifdef _WIN32
  // Resolve the caller's Win32 drive-relative, separator and dot-component
  // semantics before selecting the extended namespace used by all child Stores.
  DWORD size = GetFullPathNameW(input.c_str(), 0, nullptr, nullptr);
  if (!size || size > 32767) return {};
  std::wstring full(size, L'\0');
  DWORD count = GetFullPathNameW(input.c_str(), size, full.data(), nullptr);
  if (!count || count >= size) return {};
  full.resize(count);
  const std::wstring extended = LR"(\\?\)";
  const std::wstring unc = LR"(\\?\UNC\)";
  if (full.compare(0, 4, LR"(\\.\)") == 0) return {};
  if (full.compare(0, 4, extended) != 0) {
    if (full.compare(0, 2, LR"(\\)") == 0) full = unc + full.substr(2);
    else full = extended + full;
  }
  size_t first_name = 7; // Skip the extended drive prefix and its root separator.
  if (full.size() >= unc.size() && CompareStringOrdinal(full.data(), int(unc.size()), unc.data(), int(unc.size()), TRUE) == CSTR_EQUAL) {
    first_name = unc.size();
    auto server_end = full.find(L'\\', first_name);
    if (server_end == full.npos || server_end == first_name || server_end + 1 == full.size() ||
        full[server_end + 1] == L'\\') return {};
  } else {
    if (full.size() < first_name || full[5] != L':' || full[6] != L'\\' ||
        !((full[4] >= L'A' && full[4] <= L'Z') || (full[4] >= L'a' && full[4] <= L'z'))) return {};
  }
  if (full.find_first_of(L"<>:\"|?*/", first_name) != full.npos) return {};
  while (full.size() > first_name && full.back() == L'\\') full.pop_back();
  return std::filesystem::path(std::move(full));
#else
  std::error_code ec;
  auto full = std::filesystem::absolute(input, ec);
  return ec ? std::filesystem::path{} : full;
#endif
}
bool identifier(const std::string &s) {
  return !s.empty() && s.size() <= 128 && s.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.:") == s.npos;
}
bool same(const TrustedManifest &a, const TrustedManifest &b) {
  return a.head == b.head && a.administration == b.administration && a.nominees == b.nominees;
}
bool valid_roster(const AuthorityRoster &r, const AuthorityDevice &d, std::string &error) {
  if (!identifier(r.session) || !collaboration_id(r.project) || !valid_digest(r.root) ||
      r.voters.size() < 2 || r.voters.size() > 64 || r.pins.size() != r.voters.size() ||
      d.public_key.size() != 32 || !d.sign || !r.pins.count(d.id) || r.pins.at(d.id) != net::sha256(d.public_key))
    return fail(error, "Invalid authority roster or local device pin");
  std::set<std::string> keys;
  for (const auto &id : r.voters) {
    auto pin = r.pins.find(id);
    if (!identifier(id) || pin == r.pins.end() || !valid_digest(pin->second) || !keys.insert(pin->second).second)
      return fail(error, "Invalid or duplicated voting identity");
  }
  auto challenge = "Blendity local authority device enrollment v1/" + new_collaboration_id();
  if (!identity_verify(d.public_key, challenge, d.sign(challenge))) return fail(error, "Local signing identity unavailable");
  return true;
}
bool valid_nominees(const AuthorityRoster &r, const std::vector<std::string> &ids) {
  if (ids.empty() || ids.size() > r.voters.size()) return false;
  std::set<std::string> seen;
  for (const auto &id : ids)
    if (!r.pins.count(id) || !seen.insert(id).second) return false;
  return true;
}
RecordMap settings(const AuthorityRoster &r, const std::string &genesis, const std::string &self) {
  RecordMap values{{"format", "BVA1"}, {"self", self}, {"session", r.session}, {"project", r.project},
                   {"root", r.root}, {"genesis", genesis}};
  for (size_t i = 0; i < r.voters.size(); ++i) {
    const auto &id = r.voters[i];
    values["voter/" + std::to_string(i)] = id;
    values["pin/" + id] = r.pins.at(id);
  }
  return values;
}
std::string operation() { return net::sha256("Blendity authority operation v1/" + new_collaboration_id()); }
bool create_root(const std::filesystem::path &root, std::string &error) {
  if (AuthoritySession::configured(root)) return fail(error, "Authority directory already exists or is inaccessible");
  std::error_code ec;
  if (!root.parent_path().empty()) std::filesystem::create_directories(root.parent_path(), ec);
  if (ec || !std::filesystem::create_directory(root, ec)) return fail(error, "Cannot reserve a fresh authority directory");
#ifndef _WIN32
  std::filesystem::permissions(root, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace, ec);
  if (ec) return fail(error, "Cannot restrict authority directory");
#endif
  return true;
}
// Validate the entire bootstrap before reserving the enrollment path. A bad
// inbound bundle or source history must allow a corrected enrollment retry.
struct BootstrapCheck {
  std::filesystem::path directory;
  std::unique_ptr<SuccessionSnapshots> archive;
  ~BootstrapCheck() {
    if (directory.empty()) return;
    archive.reset();
    std::error_code ec;
    std::filesystem::remove_all(directory, ec);
  }
  bool open(const std::filesystem::path &root, const AuthorityRoster &r, std::string &error) {
    if (AuthoritySession::configured(root)) return fail(error, "Authority directory already exists or is inaccessible");
    std::error_code ec;
    auto parent = root.parent_path();
    std::filesystem::create_directories(parent, ec);
    auto path = parent / (".blendity-enrollment-" + new_collaboration_id());
    if (ec || !std::filesystem::create_directory(path, ec)) return fail(error, "Cannot create private bootstrap workspace");
    directory = path;
#ifndef _WIN32
    std::filesystem::permissions(path, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace, ec);
    if (ec) return fail(error, "Cannot restrict private bootstrap workspace");
#endif
    archive = std::make_unique<SuccessionSnapshots>(path, r.project, r.root);
    return archive->open(error);
  }
};
constexpr size_t queue_budget = 2 * succession_wire::packet_limit;
constexpr size_t max_queued_per_peer = 16;
char message_kind(const std::string &s) { return s.size() >= 69 ? s[68] : 0; }
bool status(char k) { return k == 'S' || k == 'Q'; }
bool retryable(char k) { return status(k) || k == 'A' || k == 'a' || k == 'W' || k == 'B'; }
} // namespace

struct AuthoritySession::Impl {
  struct Association {
    std::unique_ptr<VoterLink> link;
    std::deque<std::string> queue;
    bool ready = false, failed = false;
  };
  std::filesystem::path root;
  AuthorityDevice device;
  AuthorityRoster roster;
  std::string genesis;
  std::unique_ptr<SuccessionSnapshots> archive;
  std::unique_ptr<Store> staging;
  std::unique_ptr<SuccessionChannel> channel;
  std::map<std::string, Association> links;
  size_t queued_bytes = 0;
  uint64_t now = 0, applied_term = 0;
  std::string applied_snapshot, replica_snapshot;
  TrustedManifest installed;
  std::optional<SuccessionReceipt> pending;
  std::deque<SuccessionReceipt> tickets;
  std::optional<AuthorityEvent> activation;
  bool delivered = false, restored = false, lost = false;
  AuthorityState state = AuthorityState::closed;

  Impl(const std::filesystem::path &path, AuthorityDevice local) : root(authority_path(path)), device(std::move(local)) {}
  bool stores(std::string &error) {
    archive = std::make_unique<SuccessionSnapshots>(root / "archive", roster.project, roster.root);
    staging = std::make_unique<Store>(root / "staging");
    return archive->open(error) && staging->open(error);
  }
  bool start(bool bootstrap, std::string &error) {
    TrustedManifest initial;
    if (!archive->read(genesis, initial, error) || !valid_nominees(roster, initial.nominees))
      return fail(error, "Invalid provisioned genesis snapshot");
    channel = std::make_unique<SuccessionChannel>(root / "consensus", *archive,
        SuccessionConfig{roster.session, genesis, roster.voters}, device.id,
        [this](const std::string &to, const std::string &bytes) { enqueue(to, bytes); });
    if (!channel->open(bootstrap, error)) return false;
    state = AuthorityState::follower;
    refresh();
    return true;
  }
  bool save_enrollment(std::string &error) {
    Store store(root / "enrollment");
    Revision revision;
    return store.open(error) && store.head().empty() &&
           store.commit(settings(roster, genesis, device.id), revision, error);
  }
  bool load_enrollment(std::string &error) {
    Store store(root / "enrollment");
    Revision revision;
    std::error_code ec;
    if (std::filesystem::symlink_status(root, ec).type() != std::filesystem::file_type::directory ||
        !std::filesystem::is_regular_file(root / "enrollment" / "HEAD", ec) || !store.open(error) ||
        !store.read_revision(store.head(), revision, error)) return fail(error, "Missing or unreadable authority enrollment");
    const auto &r = revision.records;
    const auto value = [&](const std::string &key) {
      auto it = r.find(key);
      return it != r.end() ? it->second : std::string{};
    };
    roster.session = value("session");
    roster.project = value("project");
    roster.root = value("root");
    genesis = value("genesis");
    if (!revision.parents.empty() || value("format") != "BVA1" || value("self") != device.id ||
        !valid_digest(genesis) || r.size() > 134) return fail(error, "Incompatible authority enrollment or device");
    for (size_t i = 0; i < 64; ++i) {
      auto id = value("voter/" + std::to_string(i));
      if (id.empty()) break;
      roster.voters.push_back(id);
      roster.pins[id] = value("pin/" + id);
    }
    if (!valid_roster(roster, device, error)) return false;
    if (r != settings(roster, genesis, device.id)) return fail(error, "Malformed authority enrollment");
    return true;
  }
  std::set<std::string> ready_peers() const {
    std::set<std::string> ids;
    for (const auto &[id, association] : links)
      if (association.ready && !association.failed) ids.insert(id);
    return ids;
  }
  std::unique_ptr<VoterLink> make_link(const std::string &peer, std::string &error) const {
    if (!channel || !channel->node().healthy() || peer == device.id || !roster.pins.count(peer) || links.count(peer)) {
      fail(error, "Unavailable or already connected voter");
      return {};
    }
    return std::make_unique<VoterLink>(VoterLinkConfig{roster.project, channel->binding(), device.id, peer,
                                                       roster.voters, roster.pins, device.public_key, device.sign});
  }
  void enqueue(const std::string &to, const std::string &s) {
    auto it = links.find(to);
    if (it == links.end() || !it->second.ready || it->second.failed) return;
    auto &peer = it->second;
    const auto kind = message_kind(s);
    if ((kind == 'W' || kind == 'B') && std::find(peer.queue.begin(), peer.queue.end(), s) != peer.queue.end()) return;
    // Append and status heartbeats supersede their queued predecessors. Keep a
    // busy transmission inside the link and retry the queue front on later ticks.
    if (status(kind) || kind == 'A' || kind == 'a') {
      for (auto q = peer.queue.begin(); q != peer.queue.end(); ++q) {
        auto old = message_kind(*q);
        if (old != kind && !(status(old) && status(kind))) continue;
        queued_bytes -= q->size();
        peer.queue.erase(q);
        break;
      }
    }
    if (s.size() > queue_budget - queued_bytes || peer.queue.size() >= max_queued_per_peer) {
      if (!retryable(kind)) peer.failed = true;
      return;
    }
    peer.queue.push_back(s);
    queued_bytes += s.size();
  }
  void drop(const std::string &peer) {
    auto it = links.find(peer);
    if (it == links.end()) return;
    for (const auto &s : it->second.queue) queued_bytes -= s.size();
    links.erase(it);
  }
  void fence() {
    if (applied_term || (activation && activation->kind == AuthorityEventKind::activate)) lost = true;
    applied_term = 0;
    applied_snapshot.clear();
    installed = {};
    pending.reset();
    tickets.clear();
    activation.reset();
    delivered = restored = false;
  }
  void close() {
    fence();
    replica_snapshot.clear();
    links.clear();
    queued_bytes = 0;
    channel.reset();
    archive.reset();
    staging.reset();
    state = AuthorityState::closed;
  }
  bool check_storage(std::string *error = nullptr) {
    if (!channel) return false;
    if (channel->node().healthy()) return true;
    if (error) *error = channel->node().error();
    close();
    return false;
  }
  bool tick_channel() {
    if (!channel) return false;
    channel->tick(now, ready_peers());
    return check_storage();
  }
  void refresh() {
    if (!check_storage()) return;
    const auto &node = channel->node();
    bool authority = channel->has_authority();
    if ((applied_term && (!authority || applied_term != node.term())) ||
        (activation && activation->kind == AuthorityEventKind::activate && (!authority || activation->term != node.term())))
      fence();
    auto kind = authority ? AuthorityEventKind::activate : AuthorityEventKind::replica;
    state = authority ? AuthorityState::applying :
            (node.replication_leader() ? AuthorityState::recovering : AuthorityState::follower);
    const auto &digest = node.committed_snapshot();
    if (activation && activation->kind == kind && activation->snapshot == digest && activation->term == node.term()) return;
    if ((authority && applied_snapshot == digest && applied_term == node.term()) ||
        (!authority && replica_snapshot == digest)) {
      if (authority) state = AuthorityState::host;
      activation.reset();
      return;
    }
    TrustedManifest manifest;
    std::string error;
    if (!channel->read_committed(manifest, error) || !archive->restore(digest, *staging, manifest, error)) {
      fence();
      if (authority) state = AuthorityState::recovering;
      return;
    }
    tickets.clear();
    delivered = restored = false;
    activation = AuthorityEvent{kind, digest, node.term(), std::move(manifest)};
  }
  bool event_matches(const AuthorityEvent &e) const {
    return delivered && activation && e.kind == activation->kind && channel && channel->node().healthy() &&
           ((e.kind == AuthorityEventKind::activate) == channel->has_authority()) &&
           e.term == channel->node().term() && e.term == activation->term && e.snapshot == activation->snapshot &&
           e.snapshot == channel->node().committed_snapshot() && same(e.manifest, activation->manifest);
  }
  bool host() const {
    return state == AuthorityState::host && channel && channel->has_authority() && applied_term == channel->node().term() &&
           applied_snapshot == channel->node().committed_snapshot();
  }
  bool submit(const TrustedManifest &m, std::string &error) {
    std::string digest;
    if (!archive->stage(*staging, m, digest, error)) return false;
    SuccessionReceipt receipt;
    if (!channel->submit(operation(), digest, receipt)) {
      if (!check_storage(&error)) return false;
      return fail(error, "Authority proposal is busy or unavailable");
    }
    pending = std::move(receipt);
    tickets.clear();
    return true;
  }
};

AuthoritySession::AuthoritySession(std::filesystem::path root, AuthorityDevice device)
    : impl_(std::make_unique<Impl>(std::move(root), std::move(device))) {}
AuthoritySession::~AuthoritySession() = default;

bool AuthoritySession::configured(const std::filesystem::path &root) {
  auto path = authority_path(root);
  if (path.empty()) return true;
  std::error_code ec;
  auto status = std::filesystem::symlink_status(path, ec);
  if (ec) return ec != std::errc::no_such_file_or_directory;
  return status.type() != std::filesystem::file_type::not_found;
}

bool AuthoritySession::provision_host(const AuthorityRoster &roster, const Store &source, const TrustedManifest &m,
                                     std::string &digest, std::string &bundle, std::string &error) {
  digest.clear();
  bundle.clear();
  auto next = std::make_unique<Impl>(impl_->root, impl_->device);
  if (!valid_roster(roster, next->device, error)) return false;
  if (!valid_nominees(roster, m.nominees) || std::find(m.nominees.begin(), m.nominees.end(), next->device.id) == m.nominees.end())
    return fail(error, "Genesis must nominate the hosting device");
  BootstrapCheck check;
  std::string bytes;
  if (!check.open(next->root, roster, error) || !check.archive->stage(source, m, next->genesis, error) ||
      !check.archive->bundle(next->genesis, bytes, error) || !create_root(next->root, error)) return false;
  next->roster = roster;
  if (!next->stores(error) || !next->archive->install(next->genesis, bytes, error) || !next->start(true, error) ||
      !next->save_enrollment(error)) return false;
  digest = next->genesis;
  bundle = std::move(bytes);
  impl_ = std::move(next);
  return true;
}

bool AuthoritySession::provision_backup(const AuthorityRoster &roster, const std::string &digest,
                                       const std::string &bundle, std::string &error) {
  auto next = std::make_unique<Impl>(impl_->root, impl_->device);
  if (!valid_roster(roster, next->device, error)) return false;
  if (!valid_digest(digest)) return fail(error, "Invalid verified genesis digest");
  BootstrapCheck check;
  TrustedManifest m;
  if (!check.open(next->root, roster, error) || !check.archive->install(digest, bundle, error) ||
      !check.archive->read(digest, m, error)) return false;
  if (!valid_nominees(roster, m.nominees)) return fail(error, "Invalid genesis nominees");
  if (!create_root(next->root, error)) return false;
  next->roster = roster;
  next->genesis = digest;
  if (!next->stores(error) || !next->archive->install(digest, bundle, error) || !next->start(true, error) ||
      !next->save_enrollment(error)) return false;
  impl_ = std::move(next);
  return true;
}

bool AuthoritySession::reopen(std::string &error) {
  if (impl_->channel) return fail(error, "Close the existing authority session first");
  auto next = std::make_unique<Impl>(impl_->root, impl_->device);
  if (!next->load_enrollment(error) || !next->stores(error) || !next->start(false, error)) return false;
  next->lost = impl_->lost;
  impl_ = std::move(next);
  return true;
}

bool AuthoritySession::export_genesis(std::string &digest, std::string &bundle, std::string &error) const {
  digest.clear();
  bundle.clear();
  if (!impl_->channel) return fail(error, "Authority enrollment is closed");
  if (!impl_->archive->bundle(impl_->genesis, bundle, error)) return false;
  digest = impl_->genesis;
  return true;
}

const AuthorityRoster &AuthoritySession::roster() const { return impl_->roster; }

bool AuthoritySession::offer(const std::string &id, const TransportOptions &options, std::string &error) {
  auto link = impl_->make_link(id, error);
  if (!link) return false;
  if (!link->host(options)) return fail(error, "Cannot open dedicated voter offer");
  impl_->links[id].link = std::move(link);
  return true;
}

bool AuthoritySession::join(const std::string &id, const std::string &offer, const std::string &digest,
                            const TransportOptions &options, std::string &error) {
  auto link = impl_->make_link(id, error);
  if (!link) return false;
  if (!link->join(offer, digest, options)) return fail(error, "Cannot verify or open dedicated voter offer");
  impl_->links[id].link = std::move(link);
  return true;
}

std::string AuthoritySession::local_invite(const std::string &id) {
  auto it = impl_->links.find(id);
  return it == impl_->links.end() ? std::string{} : it->second.link->local_invite();
}
bool AuthoritySession::approve_answer(const std::string &id, const std::string &answer, const std::string &digest) {
  auto it = impl_->links.find(id);
  return it != impl_->links.end() && it->second.link->approve_answer(answer, digest);
}
void AuthoritySession::disconnect(const std::string &id) {
  impl_->drop(id);
  if (impl_->tick_channel()) impl_->refresh();
}
void AuthoritySession::close() {
  impl_->close();
}

void AuthoritySession::tick(uint64_t now) {
  auto &s = *impl_;
  if (!s.channel || now < s.now) return;
  s.now = now;
  if (!s.tick_channel()) return;
  // Consume one typed event per association per turn. Mark readiness before
  // receiving any application frame, including the first frame after reconnect.
  for (auto it = s.links.begin(); it != s.links.end();) {
    auto current = it++;
    auto &peer = current->second;
    auto event = peer.link->poll();
    if (event.kind == VoterEventKind::ready) {
      peer.ready = true;
      if (!s.tick_channel()) return;
    } else if (event.kind == VoterEventKind::frame && peer.ready) {
      s.channel->receive(current->first, event.bytes, now);
      if (!s.check_storage()) return;
    } else if (event.kind == VoterEventKind::disconnected) peer.failed = true;
    if (!peer.failed && peer.ready && !peer.queue.empty()) {
      auto result = peer.link->send(peer.queue.front());
      if (result == SendResult::sent) {
        s.queued_bytes -= peer.queue.front().size();
        peer.queue.pop_front();
      } else if (result != SendResult::busy) peer.failed = true;
    }
    if (peer.failed) {
      s.drop(current->first);
      if (!s.tick_channel()) return;
    }
  }
  s.refresh();
}

AuthorityState AuthoritySession::state() const { return impl_->state; }
std::set<std::string> AuthoritySession::ready_peers() const { return impl_->ready_peers(); }
bool AuthoritySession::transfer(const std::string &id) {
  if (!impl_->host() || impl_->pending || !impl_->channel->transfer(id)) return false;
  impl_->refresh();
  return true;
}

bool AuthoritySession::stage_revision(const Revision &r, std::string &error) {
  auto &s = *impl_;
  if (!s.host() || s.pending || r.parents.size() != 1 || r.parents.front() != s.installed.head ||
      record_value(r.records, "project/id") != Value(s.roster.project) || !valid_digest(r.id) ||
      revision_id(r.parents, r.records) != r.id) return fail(error, "Invalid revision or inactive authority");
  if (!s.staging->import_revision(r, error)) return false;
  TrustedManifest next = s.installed;
  next.head = r.id;
  return s.submit(next, error);
}
bool AuthoritySession::stage_administration(const std::string &bytes, const std::vector<std::string> &nominees,
                                           std::string &error) {
  auto &s = *impl_;
  if (!s.host() || s.pending || !valid_nominees(s.roster, nominees)) return fail(error, "Invalid nominees or inactive authority");
  TrustedManifest next{s.installed.head, bytes, nominees};
  if (same(next, s.installed)) return fail(error, "Administration is already applied");
  return s.submit(next, error);
}

bool AuthoritySession::begin_admission(std::string &ticket, std::string &error) {
  ticket.clear();
  auto &s = *impl_;
  if (!s.host() || s.pending) return fail(error, "Active applied authority required for admission");
  SuccessionReceipt receipt;
  if (!s.channel->begin_read(operation(), receipt)) {
    if (!s.check_storage(&error)) return false;
    return fail(error, "Admission barrier is busy or unavailable");
  }
  ticket = receipt.operation;
  if (s.tickets.size() >= 64) s.tickets.pop_front();
  s.tickets.push_back(std::move(receipt));
  return true;
}
AuthorityAdmission AuthoritySession::finish_admission(const std::string &ticket) {
  auto &s = *impl_;
  auto it = std::find_if(s.tickets.begin(), s.tickets.end(), [&](const SuccessionReceipt &r) { return r.operation == ticket; });
  if (it == s.tickets.end()) return AuthorityAdmission::refused;
  bool current = s.host() && !s.pending && it->term == s.applied_term && it->snapshot == s.applied_snapshot;
  if (current && !s.channel->committed(*it)) return AuthorityAdmission::pending;
  TrustedManifest m;
  std::string error;
  bool accept = current && s.channel->finish_read(*it, m, error) && same(m, s.installed);
  s.tickets.erase(it);
  return accept ? AuthorityAdmission::approved : AuthorityAdmission::refused;
}

AuthorityEvent AuthoritySession::poll() {
  auto &s = *impl_;
  if (s.lost) { s.lost = false; return {AuthorityEventKind::lost, {}, 0, {}}; }
  if (!s.activation || s.delivered) return {};
  s.delivered = true;
  return *s.activation;
}
bool AuthoritySession::restore(const AuthorityEvent &event, Store &destination, std::string &error) {
  auto &s = *impl_;
  if (!s.event_matches(event)) return fail(error, "Expired or invalid authority activation");
  TrustedManifest m;
  std::vector<std::string> parents;
  s.restored = (destination.head().empty() || destination.read_parents(destination.head(), parents, error, s.roster.project)) &&
               s.archive->restore(event.snapshot, destination, m, error) && same(m, event.manifest);
  if (!s.restored) s.delivered = false;
  return s.restored;
}
bool AuthoritySession::applied(const AuthorityEvent &event) {
  auto &s = *impl_;
  if (!s.restored || !s.event_matches(event)) return false;
  if (s.pending && (!s.channel->committed(*s.pending) || s.pending->snapshot != event.snapshot)) return false;
  s.replica_snapshot = event.snapshot;
  if (event.kind == AuthorityEventKind::replica) {
    s.activation.reset();
    s.delivered = s.restored = false;
    return true;
  }
  s.installed = event.manifest;
  s.applied_snapshot = event.snapshot;
  s.applied_term = event.term;
  s.pending.reset();
  s.activation.reset();
  s.delivered = s.restored = false;
  s.state = AuthorityState::host;
  return true;
}
} // namespace bl::collab
