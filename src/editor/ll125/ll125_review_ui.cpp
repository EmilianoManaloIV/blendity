// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_review_ui.h"

#include "../ui.h"

namespace bl::ll125 {
namespace {
ReviewProvider provider = nullptr;

EditResult disabled() { return {EditStatus::Disabled, 0, {}}; }

const EditField *current(const EditContext &context, const EditChange &change) {
  auto it = context.fields.find({change.target, change.field});
  return it == context.fields.end() ? nullptr : &it->second;
}

bool eligible(const EditField *field, const EditChange &change) {
  return field && !field->local_override && field->authority != EditAuthority::Locked &&
         field->revision == change.base && field->value != change.value;
}

// Narrow authority only while staging. The adapter cannot reenter the inbox.
struct ReviewScope {
  std::vector<EditField *> narrowed;
  ~ReviewScope() {
    for (auto *field : narrowed) field->authority = EditAuthority::Trusted;
  }
};
}  // namespace

bool ReviewProject::connect(const std::string &origin, std::function<ReviewBinding()> resolve) {
  disconnect(origin);
  if (origin.empty() || origin.size() > 64 || !resolve || peers_.size() >= max_peers) return false;
  peers_[origin].resolve = std::move(resolve);
  return true;
}

ReviewBinding ReviewProject::binding(const std::string &origin) {
  auto it = peers_.find(origin);
  if (it == peers_.end() || policy_ == ReviewPolicy::Stopped) return {};
  auto b = it->second.resolve();
  if (!b.context || !b.context->enabled || b.context->project != project_ ||
      b.context->origin != origin || !b.adapter.can_edit) {
    it->second.selected.clear();
    return {};
  }
  return b;
}

void ReviewProject::set_policy(ReviewPolicy policy) {
  if (policy == policy_) return;
  policy_ = policy;
  for (auto &entry : peers_) entry.second.selected.clear();
}

EditResult ReviewProject::record(Peer &peer, const std::string &origin, const char *action, EditResult result) {
  if (result.status == EditStatus::Applied) {
    peer.can_undo = true;
    peer.can_redo = false;
  }
  std::string line = origin + " " + action + " " + edit_status_name(result.status) +
                     " (r" + std::to_string(result.revision) + ", " + std::to_string(result.writes.size()) + " writes)";
  if (result.status == EditStatus::Conflict) line += " - keep local and request a fresh change";
  history_.push_front(std::move(line));
  if (history_.size() > 16) history_.pop_back();
  return result;
}

EditResult ReviewProject::stage(const EditProposal &proposal) {
  const auto &origin = proposal.origin;
  auto b = binding(origin);
  if (!b.context || proposal.project != project_) return disabled();
  auto &peer = peers_.at(origin);
  ReviewScope scope;
  if (proposal.changes.size() <= 256) {
    for (const auto &change : proposal.changes) {
      if (policy_ == ReviewPolicy::TrustedTransforms && change.field == "transform") continue;
      if (change.target.size() > 518 || change.field.size() > 32) continue;
      auto it = b.context->fields.find({change.target, change.field});
      if (it == b.context->fields.end() || it->second.authority != EditAuthority::Trusted) continue;
      scope.narrowed.push_back(&it->second);
      it->second.authority = EditAuthority::Review;
    }
  }
  auto result = record(peer, origin, "Incoming", peer.inbox.stage(*b.context, proposal, b.adapter));
  if (result.status != EditStatus::Conflict) return result;
  if (peer.inbox.pending()) {
    history_.front() = origin + " - finish the pending review first";
    return result;
  }
  // A stale base at intake never enters the inbox. Identify the first conflicting row.
  for (const auto &row : proposal.changes) {
    const auto *field = current(*b.context, row);
    if (!field || field->revision == row.base) continue;
    history_.front() = origin + " conflict on " + row.field + " (base " + std::to_string(row.base) +
                       ", local " + std::to_string(field->revision) + ") - kept local, resubmit " + row.target;
    break;
  }
  return result;
}

bool ReviewProject::select(const std::string &origin, std::size_t row, bool selected) {
  auto b = binding(origin);
  if (!b.context) return false;
  auto &peer = peers_.at(origin);
  const auto *p = peer.inbox.pending();
  if (!p || row >= p->changes.size()) return false;
  peer.selected.erase(row);
  if (!selected) return true;
  const auto &change = p->changes[row];
  const auto *field = current(*b.context, change);
  if (!eligible(field, change)) return false;
  peer.selected.emplace(row, field->value);
  return true;
}

EditResult ReviewProject::accept(const std::string &origin) {
  auto b = binding(origin);
  if (!b.context) return disabled();
  auto &peer = peers_.at(origin);
  const auto *p = peer.inbox.pending();
  if (!p || peer.selected.empty()) return {EditStatus::Invalid, b.context->revision, {}};
  auto selection = std::move(peer.selected);
  peer.selected.clear();
  std::vector<std::size_t> rows;
  for (const auto &item : selection) {
    const auto &change = p->changes.at(item.first);
    const auto *field = current(*b.context, change);
    if (!eligible(field, change) || field->value != item.second)
      return record(peer, origin, "Accept", {EditStatus::Conflict, b.context->revision, {}});
    rows.push_back(item.first);
  }
  return record(peer, origin, "Accept", peer.inbox.approve(*b.context, b.adapter, rows));
}

EditResult ReviewProject::reject(const std::string &origin) {
  auto b = binding(origin);
  if (!b.context) return disabled();
  auto &peer = peers_.at(origin);
  peer.selected.clear();
  return record(peer, origin, "Reject", peer.inbox.reject(*b.context, b.adapter));
}

EditResult ReviewProject::undo(const std::string &origin) {
  auto b = binding(origin);
  if (!b.context) return disabled();
  auto &peer = peers_.at(origin);
  peer.selected.clear();
  auto result = record(peer, origin, "Undo", peer.inbox.undo(*b.context, b.adapter));
  if (result.status == EditStatus::Applied) {
    peer.can_undo = false;
    peer.can_redo = true;
  }
  return result;
}

EditResult ReviewProject::redo(const std::string &origin) {
  auto b = binding(origin);
  if (!b.context) return disabled();
  auto &peer = peers_.at(origin);
  peer.selected.clear();
  return record(peer, origin, "Redo", peer.inbox.redo(*b.context, b.adapter));
}

namespace {
void detail(ui::Context &u, ui::Layout &lay, const std::string &prefix, const std::string &value) {
  std::string text = prefix + value.substr(0, 512);
  if (value.size() > 512) text += "... (preview)";
  for (char &c : text) if (static_cast<unsigned char>(c) < 32) c = ' ';
  const auto r = lay.row();
  u.label(r, text);
  u.note_widget(r);
  u.tooltip(text);
}
}  // namespace

void ReviewProject::draw_peer(ui::Context &u, ui::Layout &lay, const std::string &origin, Peer &peer) {
  detail(u, lay, "From ", origin);
  auto b = binding(origin);
  if (!b.context) {
    peer.selected.clear();
    u.label(lay.row(), "Editing unavailable");
    return;
  }
  if (peer.can_undo && u.button(lay.row(), "Undo incoming batch")) {
    undo(origin);
    return;
  }
  if (peer.can_redo && u.button(lay.row(), "Redo incoming batch")) {
    redo(origin);
    return;
  }
  const auto *p = peer.inbox.pending();
  if (!p) {
    u.label(lay.row(), "No pending changes", u.theme.text_dim);
    return;
  }
  u.push_id(std::to_string(p->sequence).c_str());
  for (std::size_t i = 0; i < p->changes.size(); ++i) {
    const auto &change = p->changes[i];
    const auto *field = current(*b.context, change);
    detail(u, lay, change.field + "  ", change.target);
    if (field) detail(u, lay, "Local  ", field->value);
    detail(u, lay, "Incoming  ", change.value);
    auto it = peer.selected.find(i);
    if (!eligible(field, change)) {
      peer.selected.erase(i);
      u.label(lay.row(), field && field->revision != change.base ? "Conflict - keeping local" : "Protected or unchanged");
      continue;
    }
    if (it != peer.selected.end() && it->second != field->value) {
      peer.selected.erase(it);
      u.label(lay.row(), "Local value changed - review again");
      continue;
    }
    u.push_id(std::to_string(i).c_str());
    const bool selected = it != peer.selected.end();
    if (u.button(lay.row(), selected ? "Selected" : "Select change", selected)) {
      if (selected) peer.selected.erase(i);
      else peer.selected.emplace(i, field->value);
    }
    u.pop_id();
  }
  u.label(lay.row(), "Unchecked changes stay local.");
  if (!peer.selected.empty() && u.button(lay.row(), "Accept selected (" + std::to_string(peer.selected.size()) + ")"))
    accept(origin);
  else if (u.button(lay.row(), "Reject all and keep local"))
    reject(origin);
  u.pop_id();
}

void ReviewProject::draw(ui::Context &u, ui::Layout &lay, bool playing) {
  detail(u, lay, "Incoming changes for ", project_);
  u.push_id(project_.c_str());
  if (policy_ != ReviewPolicy::Stopped && u.button(lay.row(), "Stop reverse sync"))
    set_policy(ReviewPolicy::Stopped);
  if (playing) {
    for (auto &entry : peers_) entry.second.selected.clear();
    u.label(lay.row(), "Exit Play to review changes.");
  }
  else {
    if (policy_ == ReviewPolicy::Stopped) u.label(lay.row(), "Reverse sync stopped");
    if (u.button(lay.row(), "Review every change", policy_ == ReviewPolicy::Review))
      set_policy(ReviewPolicy::Review);
    if (u.button(lay.row(), "Auto-apply trusted transforms", policy_ == ReviewPolicy::TrustedTransforms))
      set_policy(ReviewPolicy::TrustedTransforms);
    if (policy_ != ReviewPolicy::Stopped) {
      if (peers_.empty()) u.label(lay.row(), "Waiting for an editing peer");
      for (auto &entry : peers_) {
        u.push_id(entry.first.c_str());
        draw_peer(u, lay, entry.first, entry.second);
        u.pop_id();
      }
    }
  }
  if (!history_.empty()) u.label(lay.row(), "Recent decisions");
  for (const auto &line : history_) detail(u, lay, "", line);
  u.pop_id();
}

void set_review_provider(ReviewProvider resolve) { provider = resolve; }

void draw_review(Editor &editor, ui::Context &u, ui::Layout &lay, bool playing) {
  auto *project = provider ? provider(editor) : nullptr;
  if (project) project->draw(u, lay, playing);
  else u.label(lay.row(), "Incoming changes - no editing session", u.theme.text_dim);
}

}  // namespace bl::ll125
