// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_peers.h"

#include <algorithm>
#include <charconv>

namespace bl::collab {
namespace {

constexpr size_t chunk_header = 8;
constexpr size_t pending_limit = max_wire_bytes * 2;
constexpr size_t ancestry_limit = 10000;
constexpr char project_key[] = "project/id";
constexpr char projected_key[] = "project/view-only";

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
  if (!project_.id().empty() && host_.empty() && record_value(project_.records(), projected_key) != std::string("1")) {
    role_ = Role::Host;
    status_ = "Hosting shared project";
  }
}

bool PeerProject::open(std::string &error, bool recover_draft) {
  std::string journal;
  if (!view_selection_.open(error) || !view_selection_.read_draft(selected_view_, error)) return false;
  if (!selected_view_.empty()) {
    if (!collaboration_id(selected_view_)) {
      error = "The local shared view selection is invalid";
      return false;
    }
    project_ = Project(root_ / "views" / selected_view_);
  }
  if (!project_.open(error) || !project_.store().read_draft(journal, error)) return false;
  if (!selected_view_.empty() && (project_.id() != selected_view_ ||
      record_value(project_.records(), projected_key) != std::string("1"))) {
    error = "The local shared view does not match its selection";
    return false;
  }
  if (journal.empty() || !recover_draft) return true;
  const std::string base = journal.substr(0, 64);
  Edit edit;
  if (!valid_digest(base) || !decode_edit(journal.substr(64), edit)) {
    error = "Local collaboration draft is damaged; keep the project copy for recovery";
    return false;
  }
  std::string scope = scope_for(edit);
  pending_ = Pending{std::move(edit), base, std::move(scope), std::move(journal), 0};
  recover_pending();
  return true;
}

bool PeerProject::select_original(std::string &error) {
  if (role_ != Role::Offline || !peers_.empty() || pending_ || conflict_) {
    error = "Finish any pending change and disconnect before opening the original copy";
    return false;
  }
  if (selected_view_.empty()) return true;
  Project original(root_);
  if (!original.open(error)) return false;
  if (original.id().empty()) {
    error = "This folder contains only a shared view";
    return false;
  }
  if (!view_selection_.write_draft({}, selected_view_, error)) return false;
  selected_view_.clear();
  project_ = std::move(original);
  return true;
}

void PeerProject::offline() {
  while (!peers_.empty()) remove(peers_.begin()->first);
  role_ = Role::Offline;
  recover_pending();
}

bool PeerProject::connected(const std::string &id) const {
  const auto it = peers_.find(id);
  return it != peers_.end() && (!it->second.feed || it->second.feed->current());
}

bool PeerProject::add(const std::string &id, bool remote_is_host, std::shared_ptr<const GuestFeed> feed,
                      bool projected_host) {
  if (id.empty() || id.size() > 128 || peers_.size() >= guest_limit_ || peers_.count(id)) return false;
  if (projected_host && (!remote_is_host || pending_ || conflict_)) return false;
  if (remote_is_host) {
    if (feed || authority_commit_ || role_ == Role::Host || !peers_.empty()) return false;
    host_ = id;
    role_ = Role::Guest;
  }
  else if (role_ != Role::Host) return false;
  auto inserted = peers_.emplace(id, Peer{});
  inserted.first->second.projected_host = projected_host;
  if (projected_host) return inserted.first->second.wire.queue({MessageKind::Hello, {"", ""}});
  if (feed) {
    auto &peer = inserted.first->second;
    peer.feed = std::move(feed);
    const bool queued = peer.feed->current() && peer.feed->refresh(peer.project, peer.tip) &&
                        peer.wire.queue({MessageKind::Hello, {peer.project, peer.tip}});
    if (!queued) peers_.erase(inserted.first);
    return queued;
  }
  return inserted.first->second.wire.queue({MessageKind::Hello, {project_.id(), project_.head()}});
}

void PeerProject::remove(const std::string &id) {
  // Going offline can pass the key from the map entry being removed.
  const bool was_host = id == host_;
  leases_.disconnect(id);
  peers_.erase(id);
  if (!was_host) return;
  host_.clear();
  role_ = Role::Offline;
  status_ = "Host left. Continue offline or host this copy.";
  recover_pending();
}

bool PeerProject::clear_pending() {
  std::string error;
  if (!project_.store().write_draft({}, pending_->journal, error)) {
    status_ = "Could not clear the saved local edit: " + error;
    return false;
  }
  pending_.reset();
  return true;
}

void PeerProject::refresh_pending() {
  if (!pending_ || conflict_) return;
  if (std::all_of(pending_->edit.changes.begin(), pending_->edit.changes.end(), [&](const Change &change) {
        return record_value(project_.records(), change.key) == change.after;
      }) && clear_pending()) status_ = "Edit committed";
}

void PeerProject::recover_pending() {
  refresh_pending();
  if (!pending_ || conflict_) return;
  std::string error;
  Revision base;
  if (project_.store().read_revision(pending_->base, base, error) &&
      matches_before(pending_->edit, [&](const std::string &key) { return record_value(base.records, key); })) {
    // The draft retains its original parent even when the current values still
    // match the edit. A published resolution can then recognize this exact draft.
    Revision draft;
    draft.parents = {base.id};
    draft.records = apply_to(std::move(base.records), pending_->edit);
    draft.id = revision_id(draft.parents, draft.records);
    MergeResult preview;
    if (!draft.id.empty() && revision_fits(1, draft.records) &&
        project_.store().import_revision(draft, error) && project_.integrate(draft.id, preview, error)) {
      if (!preview.conflicts.empty()) {
        draft_conflict_ = true;
        conflict_ = std::move(preview);
        status_ = "Resolve conflicts to recover your local edit";
      }
      else if (clear_pending()) status_ = "Local edit recovered";
      return;
    }
  }
  if (error.empty()) error = "The saved edit does not match its base or exceeds the snapshot limit";
  status_ = "Your uncommitted edit is waiting for recovery: " + error;
}

std::string PeerProject::next(const std::string &id) const {
  const auto it = peers_.find(id);
  return !connected(id) ? std::string() : it->second.wire.next();
}

void PeerProject::sent(const std::string &id) {
  auto it = peers_.find(id);
  if (it != peers_.end()) it->second.wire.sent();
}

bool PeerProject::receive(const std::string &id, const std::string &frame) {
  auto it = peers_.find(id);
  if (!connected(id)) return false;
  std::optional<Message> message;
  return it->second.wire.receive(frame, message) && (!message || handle(id, it->second, *message));
}

void PeerProject::publish(const Message &message) {
  // The caller closes associations that cannot read fast enough instead of
  // allowing their backlogs to grow with the project.
  std::vector<std::string> stalled;
  for (auto &entry : peers_) {
    auto &peer = entry.second;
    if (peer.feed) {
      std::string project, head;
      if (!peer.feed->current() || !peer.feed->refresh(project, head) || project != peer.project ||
          (head != peer.tip && !peer.wire.queue({MessageKind::Tip, {head}}))) {
        stalled.push_back(entry.first);
        continue;
      }
      peer.tip = std::move(head);
    }
    else if (peer.ready && !peer.wire.queue(message)) stalled.push_back(entry.first);
  }
  for (const std::string &id : stalled) remove(id);
}

Project &PeerProject::incoming_project(Peer &peer) {
  return peer.staged_view ? *peer.staged_view : project_;
}

bool PeerProject::activate_view(Peer &peer, std::string &error) {
  if (!peer.staged_view) return true;
  if (selected_view_ != peer.project && !view_selection_.write_draft(peer.project, selected_view_, error))
    return false;
  selected_view_ = peer.project;
  project_ = std::move(*peer.staged_view);
  peer.staged_view.reset();
  return true;
}

bool PeerProject::sync(Peer &peer) {
  if (peer.feed || authority_commit_ || !peer.fetch.empty() || peer.tip.empty() || conflict_) return true;
  Project &target = incoming_project(peer);
  std::string error;
  if (peer.tip == target.head()) {
    if (!activate_view(peer, error)) { status_ = error; return false; }
    if (pending_ && pending_->token) refresh_pending();
    return true;
  }
  Revision remote;
  if (!target.store().read_revision(peer.tip, remote, error)) return fetch_revision(peer, peer.tip);
  if (role_ == Role::Guest && !target.contains(remote.id, target.head(), error)) return error.empty();
  const std::string before = target.head();
  MergeResult preview;
  if (!target.integrate(remote.id, preview, error)) {
    status_ = error;
    return false;
  }
  if (!preview.conflicts.empty()) {
    conflict_ = std::move(preview);
    status_ = "Resolve the offline merge before publishing more changes";
  }
  else {
    if (!activate_view(peer, error)) { status_ = error; return false; }
    status_ = "Project synced";
    if (pending_ && pending_->token) refresh_pending();
    if (role_ == Role::Host && before != project_.head()) publish({MessageKind::Tip, {project_.head()}});
  }
  return true;
}

bool PeerProject::fetch_revision(Peer &peer, const std::string &id) {
  if (!valid_digest(id) || peer.discovered == ancestry_limit || !peer.fetch_path.insert(id).second ||
      !peer.wire.queue({MessageKind::WantParents, {id}})) return false;
  ++peer.discovered;
  peer.fetch.push_back({id, {}, 0});
  return true;
}

bool PeerProject::fetch_next(Peer &peer) {
  if (peer.fetch.empty()) {
    peer.discovered = 0;
    return sync(peer);
  }
  auto &fetch = peer.fetch.back();
  for (; fetch.next < fetch.parents->size();) {
    const std::string &id = (*fetch.parents)[fetch.next++];
    std::vector<std::string> known;
    std::string error;
    if (!incoming_project(peer).store().read_parents(id, known, error, peer.project)) return fetch_revision(peer, id);
  }
  return peer.wire.queue({MessageKind::Want, {fetch.id}});
}

bool PeerProject::accept_parents(Peer &peer, const std::string &id, const std::string &bytes) {
  if (peer.fetch.empty() || peer.fetch.back().parents || peer.fetch.back().id != id ||
      (bytes.size() != 0 && bytes.size() != 64 && bytes.size() != 128)) return false;
  std::vector<std::string> parents;
  for (size_t n = 0; n < bytes.size(); n += 64) {
    std::string parent = bytes.substr(n, 64);
    if (!valid_digest(parent) || peer.fetch_path.count(parent) ||
        (!parents.empty() && parents.front() == parent)) return false;
    parents.push_back(std::move(parent));
  }
  peer.fetch.back().parents = std::move(parents);
  return fetch_next(peer);
}

bool PeerProject::accept_revision(Peer &peer, const std::string &bytes) {
  if (peer.fetch.empty() || !peer.fetch.back().parents) return false;
  const auto &fetch = peer.fetch.back();
  Revision revision;
  if (!decode_revision(bytes, revision) || revision.id != fetch.id || revision.parents != *fetch.parents ||
      fetch.next != fetch.parents->size() || record_value(revision.records, project_key) != peer.project ||
      (peer.projected_host && record_value(revision.records, projected_key) != std::string("1"))) return false;
  std::string error;
  // Import verifies the complete hash and that every parent is present.
  if (!incoming_project(peer).store().import_revision(revision, error)) return false;
  peer.fetch_path.erase(fetch.id);
  peer.fetch.pop_back();
  if (!peer.fetch.empty()) return fetch_next(peer);
  peer.discovered = 0;
  return sync(peer);
}

bool PeerProject::defer_commits(CommitGate gate) {
  if (!gate || authority_commit_ || role_ == Role::Guest || pending_ || conflict_) return false;
  authority_commit_ = std::move(gate);
  return true;
}

bool PeerProject::activate_committed(const std::string &head, std::string &error, bool announce) {
  if (!authority_commit_ || !valid_digest(head)) {
    error = "A verified majority publication is required";
    return false;
  }
  if (head == project_.head()) return true;
  const std::string before = project_.head();
  if (!project_.contains(head, before, error)) {
    if (error.empty()) error = "The committed project does not descend from this copy";
    return false;
  }
  MergeResult preview;
  if (!project_.integrate(head, preview, error) || !preview.conflicts.empty() || project_.head() != head)
    return false;
  authority_pending_ = false;
  authority_failed_ = false;
  status_ = "Project revision committed by the voters";
  if (announce) announce_committed();
  return true;
}

void PeerProject::announce_committed() {
  if (authority_commit_ && role_ == Role::Host && !project_.head().empty())
    publish({MessageKind::Tip, {project_.head()}});
}

void PeerProject::abandon_deferred() {
  if (!authority_pending_) return;
  authority_pending_ = false;
  authority_failed_ = true;
  status_ = "Waiting for host authority. Your uncommitted edit stays local.";
}

bool PeerProject::commit(const Edit &edit, std::string &error) {
  const std::string before = project_.head();
  if (authority_commit_) {
    if (role_ != Role::Host || authority_pending_) {
      error = "Waiting for the trusted host to commit this edit";
      return false;
    }
    Revision next;
    if (!project_.prepare_edit(edit, next.records, error)) return false;
    next.parents = {before};
    next.id = revision_id(next.parents, next.records);
    if (next.id.empty()) {
      error = "Could not create a majority publication candidate";
      return false;
    }
    authority_failed_ = false;
    authority_pending_ = authority_commit_(next, error);
    return authority_pending_;
  }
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
  if (!decode_edit(f[2], edit) || conflict_) return false;
  std::string error;
  if (!project_.apply(edit, error, f[1])) return false;
  status_ = "Project synced";
  if (pending_ && pending_->token) refresh_pending();
  return true;
}

bool PeerProject::submit(Edit edit, std::string &error) {
  if (editing() || conflict_) {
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
  if (it == peers_.end() || !it->second.ready || project_.id().empty() || it->second.staged_view) {
    error = "Waiting for the shared project to connect";
    return false;
  }
  std::string encoded;
  if (!encode_edit(edit, encoded)) {
    error = "Edit exceeds the collaboration limit or contains invalid records";
    return false;
  }
  RecordMap validated;
  if (!project_.prepare_edit(edit, validated, error)) return false;
  std::string journal = project_.head() + encoded;
  if (!project_.store().write_draft(journal, {}, error)) return false;
  pending_ = Pending{std::move(edit), project_.head(), scope, std::move(journal), 0};
  if (!it->second.wire.queue({MessageKind::Lock, {scope}})) {
    const std::string disconnected = host_;
    remove(disconnected);
    return true;
  }
  status_ = "Waiting for the host to commit the edit";
  return true;
}

bool PeerProject::resolve(const std::map<std::string, Value> &choices, std::string &error) {
  if (authority_commit_) {
    error = "Keep the offline draft until the trusted host can review it";
    return false;
  }
  if (!conflict_ || !project_.resolve(*conflict_, choices, error)) return false;
  conflict_.reset();
  status_ = "Conflict resolution saved";
  if (draft_conflict_) {
    draft_conflict_ = false;
    clear_pending();
  }
  publish({MessageKind::Tip, {project_.head()}});
  // Other peers could have announced tips while the first conflict held the head.
  std::vector<std::string> ready;
  for (const auto &entry : peers_)
    if (entry.second.ready) ready.push_back(entry.first);
  for (const auto &id : ready) {
    if (conflict_) break;
    auto peer = peers_.find(id);
    if (peer != peers_.end() && !sync(peer->second)) remove(id);
  }
  return true;
}

bool PeerProject::handle_feed(Peer &peer, const Message &message) {
  const auto &f = message.fields;
  if (message.kind == MessageKind::Hello) {
    if (peer.ready || (!f[0].empty() && f[0] != peer.project) || (!f[1].empty() && !valid_digest(f[1])))
      return false;
    peer.ready = true;
    return true;
  }
  if (!peer.ready || f.empty() || !valid_digest(f[0])) return false;
  if (message.kind == MessageKind::Tip) return true;
  if (message.kind != MessageKind::Want && message.kind != MessageKind::WantParents) return false;
  const Revision *revision = peer.feed->find(f[0]);
  if (!revision) return false;
  std::string bytes;
  if (message.kind == MessageKind::WantParents) {
    for (const auto &parent : revision->parents) bytes += parent;
    return peer.wire.queue({MessageKind::Parents, {f[0], std::move(bytes)}});
  }
  return encode_revision(*revision, bytes) && peer.wire.queue({MessageKind::Revision, {std::move(bytes)}});
}

bool PeerProject::handle(const std::string &id, Peer &peer, const Message &message) {
  const auto &f = message.fields;
  if (peer.feed && message.kind != MessageKind::Lock && message.kind != MessageKind::ScopedPropose &&
      message.kind != MessageKind::Release && message.kind != MessageKind::Renew)
    return handle_feed(peer, message);
  const bool from_host = role_ == Role::Guest && id == host_;
  const auto now = LeaseAuthority::Clock::now();
  uint64_t lease = 0;
  if (message.kind == MessageKind::Hello) {
    if (peer.ready || (!f[0].empty() && !collaboration_id(f[0])) ||
        (!f[1].empty() && (!valid_digest(f[1]) || f[0].empty())) ||
        (!peer.projected_host && !project_.id().empty() && !f[0].empty() && f[0] != project_.id()) ||
        (from_host && f[0].empty())) return false;
    if (peer.projected_host) {
      if (!from_host || f[0].empty() || f[1].empty()) return false;
      if (project_.id() != f[0] || record_value(project_.records(), projected_key) != std::string("1")) {
        Project copy(root_ / "views" / f[0]);
        std::string error;
        if (!copy.open(error) || (!copy.id().empty() && (copy.id() != f[0] ||
            record_value(copy.records(), projected_key) != std::string("1")))) return false;
        peer.staged_view = std::move(copy);
      }
    }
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
    case MessageKind::WantParents: {
      if (peer.projected_host) return false;
      std::vector<std::string> parents;
      std::string error, packed;
      if (!valid_digest(f[0]) || !project_.store().read_parents(f[0], parents, error, peer.project)) return false;
      for (const auto &parent : parents) packed += parent;
      return peer.wire.queue({MessageKind::Parents, {f[0], std::move(packed)}});
    }
    case MessageKind::Parents: return accept_parents(peer, f[0], f[1]);
    case MessageKind::Want: {
      if (peer.projected_host) return false;
      Revision revision;
      std::string error, bytes;
      return valid_digest(f[0]) && project_.store().read_revision(f[0], revision, error) &&
             record_value(revision.records, project_key) == peer.project && encode_revision(revision, bytes) &&
             peer.wire.queue({MessageKind::Revision, {std::move(bytes)}});
    }
    case MessageKind::Revision: return accept_revision(peer, f[0]);
    case MessageKind::Commit: return from_host && !peer.projected_host && apply_commit(peer, message);
    case MessageKind::Lock: {
      if (role_ != Role::Host) return false;
      const auto keys = keys_for(f[0]);
      if (peer.feed && (!peer.feed->lock || !peer.feed->write || !peer.feed->lock(keys)))
        return peer.wire.queue({MessageKind::Refused, {"This session has no write access to the requested resources"}});
      const auto granted = leases_.acquire(id, keys, now);
      if (!granted) return peer.wire.queue({MessageKind::Refused, {"Resource is locked by another participant"}});
      return peer.wire.queue({MessageKind::Granted, {std::to_string(granted->token), f[0]}});
    }
    case MessageKind::Granted: {
      if (!from_host || !pending_ || pending_->token || pending_->scope != f[1] || !token(f[0], lease)) return false;
      std::string encoded;
      if (!encode_edit(pending_->edit, encoded)) return false;
      pending_->token = lease;
      if (record_value(project_.records(), "project/view-only") == std::string("1"))
        return peer.wire.queue({MessageKind::ScopedPropose, {f[0], pending_->base, std::move(encoded)}});
      return peer.wire.queue({MessageKind::Propose, {f[0], std::move(encoded)}});
    }
    case MessageKind::Propose:
    case MessageKind::ScopedPropose: {
      const bool scoped = message.kind == MessageKind::ScopedPropose;
      if (role_ != Role::Host || scoped != static_cast<bool>(peer.feed) || !token(f[0], lease)) return false;
      Edit proposal;
      if (!decode_edit(f.back(), proposal)) return false;
      Edit edit;
      if (!scoped) edit = std::move(proposal);
      const bool authorized = !scoped || (peer.feed->write && valid_digest(f[1]) &&
                                         f[1] == peer.tip && peer.feed->write(f[1], proposal, edit));
      const bool permitted = authorized && leases_.covers(id, lease, lock_intent(edit), now);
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
