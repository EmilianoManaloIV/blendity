// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_peers.h"

#include <algorithm>
#include <charconv>

namespace bl::collab {
namespace {

constexpr size_t chunk_header = 8;
constexpr size_t pending_limit = max_wire_bytes * 2;
constexpr char project_key[] = "project/id";

void write_size(std::string &frame, size_t value) {
  for (int shift : {24, 16, 8, 0}) frame.push_back(static_cast<char>((value >> shift) & 255));
}

size_t read_size(const std::string &frame, unsigned at) {
  size_t value = 0;
  for (unsigned i = 0; i < 4; ++i) value = (value << 8) | static_cast<unsigned char>(frame[at + i]);
  return value;
}

bool token(const std::string &text, uint64_t &value) {
  const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
  return result.ec == std::errc{} && result.ptr == text.data() + text.size() && value != 0;
}

std::string scope_for(const std::string &key) {
  // Project scene keys are scenes/<scene>/scene/<kind>/<identity>.
  if (key.compare(0, 7, "scenes/") == 0) {
    const size_t scene_end = key.find('/', 7);
    if (scene_end != std::string::npos && key.compare(scene_end, 7, "/scene/") == 0) {
      const size_t kind_end = key.find('/', scene_end + 7);
      if (kind_end != std::string::npos) {
        const size_t id_end = key.find('/', kind_end + 1);
        if (key.compare(scene_end + 7, kind_end - scene_end - 7, "transform") == 0)
          return key.substr(0, scene_end + 7) + "object" + key.substr(kind_end, id_end - kind_end);
        return key.substr(0, id_end);
      }
      return key.substr(0, scene_end);
    }
  }
  return key;
}

std::string scope_for(const Edit &edit) {
  std::set<std::string> keys;
  for (const Change &change : edit.changes) keys.insert(scope_for(change.key));
  if (keys.size() > 128) return "*";
  std::string scope;
  for (const std::string &key : keys) {
    if (!scope.empty()) scope += '\n';
    scope += key;
  }
  return scope;
}

std::vector<std::string> keys_for(const std::string &scope) {
  if (scope == "*") return {""};
  if (scope.empty()) return {};
  std::vector<std::string> keys;
  for (size_t at = 0;;) {
    const size_t end = scope.find('\n', at);
    const std::string key = scope.substr(at, end == std::string::npos ? end : end - at);
    if (!valid_record_key(key) || keys.size() == 128) return {};
    keys.push_back(key);
    if (end == std::string::npos) return keys;
    at = end + 1;
  }
}

Edit lock_intent(const Edit &edit) {
  Edit intent;
  std::set<std::string> keys;
  for (const auto &change : edit.changes) keys.insert(scope_for(change.key));
  for (const auto &key : keys) intent.changes.push_back({key, {}, "lock"});
  return intent;
}

RecordMap apply_to(RecordMap records, const Edit &edit) {
  for (const Change &change : edit.changes) {
    if (change.after) records[change.key] = *change.after;
    else records.erase(change.key);
  }
  return records;
}

}  // namespace

bool MessageChunks::queue(const Message &message) {
  std::string bytes;
  if (out_.size() >= 128 || !encode_message(message, bytes) || bytes.size() > pending_limit - queued_) return false;
  queued_ += bytes.size();
  out_.push_back(std::move(bytes));
  return true;
}

std::string MessageChunks::next() const {
  if (out_.empty()) return {};
  const std::string &bytes = out_.front();
  std::string frame;
  write_size(frame, bytes.size());
  write_size(frame, offset_);
  frame.append(bytes, offset_, frame_limit - chunk_header);
  return frame;
}

void MessageChunks::sent() {
  if (out_.empty()) return;
  offset_ += std::min(frame_limit - chunk_header, out_.front().size() - offset_);
  if (offset_ == out_.front().size()) {
    queued_ -= offset_;
    out_.pop_front();
    offset_ = 0;
  }
}

bool MessageChunks::receive(const std::string &frame, std::optional<Message> &message) {
  message.reset();
  if (frame.size() <= chunk_header || frame.size() > frame_limit) return false;
  const size_t size = read_size(frame, 0), offset = read_size(frame, 4);
  const size_t data = frame.size() - chunk_header;
  if (size > max_wire_bytes || offset != input_.size() || offset >= size ||
      data != std::min(frame_limit - chunk_header, size - offset)) return false;
  if (!offset) expected_ = size;
  if (size != expected_) return false;
  input_.append(frame, chunk_header, data);
  if (input_.size() != expected_) return true;
  Message result;
  const bool ok = decode_message(input_, result);
  input_.clear();
  expected_ = 0;
  if (ok) message = std::move(result);
  return ok;
}

void PeerProject::host() {
  if (!project_.id().empty() && host_.empty()) {
    role_ = Role::Host;
    status_ = "Hosting shared project";
  }
}

void PeerProject::offline() {
  while (!peers_.empty()) remove(peers_.begin()->first);
  role_ = Role::Offline;
  recover_pending();
}

bool PeerProject::add(const std::string &id, bool remote_is_host) {
  if (id.empty() || id.size() > 128 || peers_.size() >= 3 || peers_.count(id)) return false;
  if (remote_is_host) {
    if (role_ == Role::Host || !peers_.empty()) return false;
    host_ = id;
    role_ = Role::Guest;
  }
  else if (role_ != Role::Host) return false;
  auto inserted = peers_.emplace(id, Peer{});
  return inserted.first->second.wire.queue({MessageKind::Hello, {project_.id(), project_.head()}});
}

void PeerProject::remove(const std::string &id) {
  peers_.erase(id);
  leases_.disconnect(id);
  if (id != host_) return;
  host_.clear();
  role_ = Role::Offline;
  status_ = "Host left. Continue offline or host this copy.";
  recover_pending();
}

void PeerProject::recover_pending() {
  if (!pending_) return;
  std::string error;
  if (project_.apply(pending_->edit, error)) {
    pending_.reset();
    return;
  }
  Revision base;
  if (project_.store().read_revision(pending_->base, base, error) &&
      matches_before(pending_->edit, [&](const std::string &key) { return record_value(base.records, key); })) {
    Revision draft;
    draft.parents = {base.id};
    draft.records = apply_to(std::move(base.records), pending_->edit);
    draft.id = revision_id(draft.parents, draft.records);
    MergeResult preview;
    if (!draft.id.empty() && project_.store().import_revision(draft, error) && project_.integrate(draft.id, preview, error)) {
      if (!preview.conflicts.empty()) conflict_ = std::move(preview);
      pending_.reset();
      return;
    }
  }
  status_ = "Your uncommitted edit is waiting for recovery: " + error;
}

std::string PeerProject::next(const std::string &id) const {
  const auto it = peers_.find(id);
  return it == peers_.end() ? std::string() : it->second.wire.next();
}

void PeerProject::sent(const std::string &id) {
  auto it = peers_.find(id);
  if (it != peers_.end()) it->second.wire.sent();
}

bool PeerProject::receive(const std::string &id, const std::string &frame) {
  auto it = peers_.find(id);
  if (it == peers_.end()) return false;
  std::optional<Message> message;
  return it->second.wire.receive(frame, message) && (!message || handle(id, it->second, *message));
}

void PeerProject::publish(const Message &message) {
  // The caller closes associations that cannot read fast enough instead of
  // allowing their backlogs to grow with the project.
  std::vector<std::string> stalled;
  for (auto &entry : peers_)
    if (entry.second.ready && !entry.second.wire.queue(message)) stalled.push_back(entry.first);
  for (const std::string &id : stalled) remove(id);
}

bool PeerProject::want(Peer &peer, const std::string &id) {
  if (!valid_digest(id)) return false;
  if (peer.requested.count(id)) return true;
  if (peer.requested.size() >= 128 || !peer.wire.queue({MessageKind::Want, {id}})) return false;
  peer.requested.insert(id);
  return true;
}

bool PeerProject::sync(Peer &peer) {
  if (peer.tip.empty() || peer.tip == project_.head() || conflict_) return true;
  Revision remote;
  std::string error;
  if (!project_.store().read_revision(peer.tip, remote, error)) return want(peer, peer.tip);
  if (role_ == Role::Guest && !project_.contains(remote.id, project_.head(), error)) return error.empty();
  const std::string before = project_.head();
  MergeResult preview;
  if (!project_.integrate(remote.id, preview, error)) {
    status_ = error;
    return false;
  }
  if (!preview.conflicts.empty()) {
    conflict_ = std::move(preview);
    status_ = "Resolve the offline merge before publishing more changes";
  }
  else {
    status_ = "Project synced";
    if (role_ == Role::Host && before != project_.head()) publish({MessageKind::Tip, {project_.head()}});
  }
  return true;
}

bool PeerProject::accept_revision(Peer &peer, const std::string &bytes) {
  Revision revision;
  if (!decode_revision(bytes, revision) || !peer.requested.erase(revision.id) ||
      record_value(revision.records, project_key) != peer.project ||
      revision_id(revision.parents, revision.records) != revision.id ||
      bytes.size() > pending_limit - peer.waiting_bytes || peer.waiting.size() >= 128) return false;
  const std::string id = revision.id;
  peer.waiting.emplace(id, Peer::BufferedRevision{std::move(revision), bytes.size()});
  peer.waiting_bytes += bytes.size();
  bool imported = false;
  do {
    imported = false;
    for (auto it = peer.waiting.begin(); it != peer.waiting.end();) {
      bool complete = true;
      std::string error;
      for (const std::string &parent : it->second.revision.parents) {
        Revision found;
        if (project_.store().read_revision(parent, found, error)) continue;
        complete = false;
        if (!peer.waiting.count(parent) && !want(peer, parent)) return false;
      }
      if (!complete) {
        ++it;
        continue;
      }
      if (!project_.store().import_revision(it->second.revision, error)) return false;
      peer.waiting_bytes -= it->second.bytes;
      it = peer.waiting.erase(it);
      imported = true;
    }
  } while (imported && !peer.waiting.empty());
  return sync(peer);
}

bool PeerProject::commit(const Edit &edit, std::string &error) {
  const std::string before = project_.head();
  std::string encoded;
  if (!encode_edit(edit, encoded)) {
    error = "Edit exceeds the collaboration limit or contains invalid records";
    return false;
  }
  if (!project_.apply(edit, error)) return false;
  if (role_ == Role::Host)
    publish({MessageKind::Commit, {before, project_.head(), std::move(encoded)}});
  return true;
}

bool PeerProject::apply_commit(Peer &peer, const Message &message) {
  const auto &f = message.fields;
  if (!valid_digest(f[0]) || !valid_digest(f[1])) return false;
  peer.tip = f[1];
  if (project_.head() != f[0]) return sync(peer);
  Edit edit;
  if (!decode_edit(f[2], edit) ||
      !matches_before(edit, [&](const std::string &key) { return record_value(project_.records(), key); })) return false;
  Revision revision{f[1], {f[0]}, apply_to(project_.records(), edit)};
  if (record_value(revision.records, project_key) != peer.project ||
      revision_id(revision.parents, revision.records) != revision.id) return false;
  std::string error;
  if (!project_.store().import_revision(revision, error) || !sync(peer)) return false;
  if (pending_ &&
      std::all_of(pending_->edit.changes.begin(), pending_->edit.changes.end(), [&](const Change &change) {
        return record_value(project_.records(), change.key) == change.after;
      })) {
    pending_.reset();
    status_ = "Edit committed";
  }
  return true;
}

bool PeerProject::submit(Edit edit, std::string &error) {
  if (pending_ || conflict_) {
    error = "Finish the pending edit or resolve the conflict first";
    return false;
  }
  const std::string scope = scope_for(edit);
  if (scope.empty()) return true;
  if (role_ == Role::Offline) return commit(edit, error);
  if (role_ == Role::Host) {
    const auto lease = leases_.acquire("local", keys_for(scope), LeaseAuthority::Clock::now());
    if (!lease) {
      error = "Another participant holds a lock on that resource";
      return false;
    }
    const bool ok = commit(edit, error);
    leases_.release("local", lease->token);
    return ok;
  }
  auto it = peers_.find(host_);
  if (it == peers_.end() || !it->second.ready || project_.id().empty() ||
      !it->second.wire.queue({MessageKind::Lock, {scope}})) {
    error = "Waiting for the shared project to connect";
    return false;
  }
  pending_ = Pending{std::move(edit), project_.head(), scope, 0};
  status_ = "Waiting for the host to commit the edit";
  return true;
}

bool PeerProject::resolve(const std::map<std::string, Value> &choices, std::string &error) {
  if (!conflict_ || !project_.resolve(*conflict_, choices, error)) return false;
  conflict_.reset();
  status_ = "Conflict resolution saved";
  publish({MessageKind::Tip, {project_.head()}});
  return true;
}

bool PeerProject::handle(const std::string &id, Peer &peer, const Message &message) {
  const auto &f = message.fields;
  const bool from_host = role_ == Role::Guest && id == host_;
  const auto now = LeaseAuthority::Clock::now();
  uint64_t lease = 0;
  if (message.kind == MessageKind::Hello) {
    if (peer.ready || (!f[0].empty() && !collaboration_id(f[0])) ||
        (!f[1].empty() && (!valid_digest(f[1]) || f[0].empty())) ||
        (!project_.id().empty() && !f[0].empty() && f[0] != project_.id()) ||
        (from_host && f[0].empty())) return false;
    peer.ready = true;
    peer.project = f[0].empty() ? project_.id() : f[0];
    peer.tip = f[1];
    return sync(peer);
  }
  if (!peer.ready) return false;
  switch (message.kind) {
    case MessageKind::Hello: return false;
    case MessageKind::Tip:
      if (!valid_digest(f[0])) return false;
      peer.tip = f[0];
      return sync(peer);
    case MessageKind::Want: {
      Revision revision;
      std::string error, bytes;
      return valid_digest(f[0]) && project_.store().read_revision(f[0], revision, error) &&
             record_value(revision.records, project_key) == peer.project && encode_revision(revision, bytes) &&
             peer.wire.queue({MessageKind::Revision, {std::move(bytes)}});
    }
    case MessageKind::Revision: return accept_revision(peer, f[0]);
    case MessageKind::Commit: return from_host && apply_commit(peer, message);
    case MessageKind::Lock: {
      if (role_ != Role::Host) return false;
      const auto granted = leases_.acquire(id, keys_for(f[0]), now);
      if (!granted) return peer.wire.queue({MessageKind::Refused, {"Resource is locked by another participant"}});
      return peer.wire.queue({MessageKind::Granted, {std::to_string(granted->token), f[0]}});
    }
    case MessageKind::Granted: {
      if (!from_host || !pending_ || pending_->token || pending_->scope != f[1] || !token(f[0], lease)) return false;
      std::string encoded;
      if (!encode_edit(pending_->edit, encoded)) return false;
      pending_->token = lease;
      return peer.wire.queue({MessageKind::Propose, {f[0], std::move(encoded)}});
    }
    case MessageKind::Propose: {
      if (role_ != Role::Host || !token(f[0], lease)) return false;
      Edit edit;
      if (!decode_edit(f[1], edit)) return false;
      const bool permitted = leases_.covers(id, lease, lock_intent(edit), now);
      leases_.release(id, lease);
      std::string error;
      if (!permitted || conflict_ || !commit(edit, error))
        return peer.wire.queue({MessageKind::Refused, {"Edit could not be committed. Keep your local draft."}});
      return true;
    }
    case MessageKind::Refused:
      if (!from_host) return false;
      status_ = f[0] + " Disconnect to recover your draft offline.";
      return true;
    case MessageKind::Release:
      if (role_ != Role::Host || !token(f[0], lease)) return false;
      leases_.release(id, lease);
      return true;
    case MessageKind::Renew:
      return role_ == Role::Host && token(f[0], lease) && leases_.renew(id, lease, now);
    case MessageKind::Goodbye: return false;
  }
  return false;
}

}  // namespace bl::collab
