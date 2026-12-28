// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_incoming.h"

#include "../editor.h"
#include "../../../extern/fast_float/fast_float.h"

#include <cmath>
#include <set>

namespace bl::ll125 {

bool incoming_transform(const std::string &value, Transform &out) {
  if (value.size() > 512) return false;
  const char *p = value.data(), *end = p + value.size();
  float v[10];
  for (int i = 0; i < 10; ++i) {
    if (p == end || *p++ != (i ? ',' : '[')) return false;
    auto parsed = fast_float::from_chars(p, end, v[i]);
    if (parsed.ec != std::errc{} || !std::isfinite(v[i])) return false;
    p = parsed.ptr;
  }
  if (end - p != 1 || *p != ']' || !v[7] || !v[8] || !v[9]) return false;
  float norm = v[3]*v[3] + v[4]*v[4] + v[5]*v[5] + v[6]*v[6];
  if (std::abs(norm - 1.f) > 0.0001f) return false;
  out.position = {v[0], v[1], v[2]};
  out.rotation = normalize(Quat{v[3], v[4], v[5], v[6]});
  out.euler_hint = out.rotation.to_euler();
  out.scale = {v[7], v[8], v[9]};
  return true;
}

static bool same_transform(const Transform &a, const Transform &b) {
  return a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z &&
         a.rotation.x == b.rotation.x && a.rotation.y == b.rotation.y &&
         a.rotation.z == b.rotation.z && a.rotation.w == b.rotation.w &&
         a.scale.x == b.scale.x && a.scale.y == b.scale.y && a.scale.z == b.scale.z;
}

IncomingAdapter incoming_transforms(Editor &editor, const EditContext &c, bool can_edit,
                                    const std::string &owner,
                                    std::function<IncomingTarget(const std::string &)> resolve,
                                    decltype(IncomingAdapter::commit) journal) {
  auto lookup = [&editor, &c, owner, resolve](const std::string &key) -> GameObject * {
    if (!resolve || owner.empty()) return nullptr;
    auto binding = resolve(key);
    if (!binding.record || !binding.record->native_override.empty()) return nullptr;
    const auto &id = binding.record->update;
    if (!id.revision || id.tombstone || id.owner != owner || id.key.scene != c.project ||
        identity_key(id.key) != key) return nullptr;
    return editor.scene().find(binding.object);
  };
  IncomingAdapter adapter;
  adapter.can_edit = can_edit;
  adapter.validate = [lookup, &c](const EditChange &row) {
    if (row.field != "transform") return false;
    auto *object = lookup(row.target);
    auto field = c.fields.find({row.target, row.field});
    Transform expected;
    return object && field != c.fields.end() && incoming_transform(field->second.value, expected) &&
           same_transform(expected, object->local());
  };
  adapter.commit = [lookup, journal, &editor](const EditAck &ack, const std::vector<EditWrite> &writes) {
    std::set<GameObject *> seen;
    std::vector<std::pair<GameObject *, Transform>> batch;
    for (const auto &write : writes) {
      auto *object = lookup(write.target);
      Transform before, after;
      if (!object || !seen.insert(object).second || write.field != "transform" ||
          !incoming_transform(write.before, before) || !same_transform(before, object->local()) ||
          !incoming_transform(write.after, after)) return false;
      batch.emplace_back(object, after);
    }
    if (!journal || !journal(ack, writes)) return false;
    for (auto &item : batch) item.first->set_local(item.second);
    if (!batch.empty()) editor.commit_change("Incoming Live Link transforms");
    return true;
  };
  return adapter;
}

static EditResult stop(const EditContext &c, EditStatus status = EditStatus::Invalid) {
  return {status, c.revision, {}};
}

EditResult IncomingChanges::apply(EditContext &c, const EditProposal &p, const IncomingAdapter &a,
                                  EditDecision decision, bool local) {
  if (!a.can_edit) return stop(c, EditStatus::Forbidden);
  // Local history is independent of the remote sequence space, even at UINT64_MAX.
  EditContext history;
  if (local) {
    history = {c.enabled, c.project, c.origin, c.revision, 0, {}};
    for (const auto &row : p.changes) {
      auto field = c.fields.find({row.target, row.field});
      if (field != c.fields.end()) history.fields.insert(*field);
    }
  }
  auto result = evaluate_edit(local ? history : c, p, decision);
  const auto status = result.status;
  if (status != EditStatus::Rejected) {
    if (status != EditStatus::Review && status != EditStatus::Applied && status != EditStatus::Unchanged)
      return result;
    for (const auto &row : p.changes) {
      Transform parsed;
      if (row.field == "transform" && !incoming_transform(row.value, parsed)) return stop(c);
      if (!a.validate || !a.validate(row)) return stop(c, EditStatus::Forbidden);
    }
    if (status == EditStatus::Review) {
      pending_ = p;
      return result;
    }
  }

  // Prepare every allocation before the adapter crosses its persistence boundary.
  EditAck ack{1, p.project, p.origin, local ? 0 : p.sequence, status, result.revision};
  EditProposal inverse{1, p.project, p.origin, 1, {}};
  std::vector<std::pair<EditField *, std::string>> updates;
  for (const auto &w : result.writes) {
    inverse.changes.push_back({w.target, w.field, result.revision, w.before});
    Transform parsed;
    if (w.before.empty() || w.before.find('\0') != std::string::npos ||
        (w.field == "transform" && !incoming_transform(w.before, parsed)) ||
        !a.validate({w.target, w.field, c.fields.at({w.target, w.field}).revision, w.before})) return stop(c);
    updates.emplace_back(&c.fields.at({w.target, w.field}), w.after);
  }
  if (!a.commit || !a.commit(ack, result.writes)) return stop(c);
  for (auto &update : updates) {
    update.first->value.swap(update.second);
    update.first->revision = result.revision;
  }
  c.revision = result.revision;
  if (!local) {
    c.last_sequence = ack.sequence;
    pending_.reset();
  }
  if (status == EditStatus::Applied) {
    inverse_ = std::move(inverse);
    undone_ = local && !undone_;
  }
  return result;
}

EditResult IncomingChanges::stage(EditContext &c, const EditProposal &p, const IncomingAdapter &a) {
  if (pending_) return stop(c, EditStatus::Conflict);
  return apply(c, p, a, EditDecision::Stage);
}

EditResult IncomingChanges::approve(EditContext &c, const IncomingAdapter &a) {
  if (!pending_) return stop(c);
  return apply(c, *pending_, a, EditDecision::Approve);
}

EditResult IncomingChanges::approve(EditContext &c, const IncomingAdapter &a,
                                    const std::vector<std::size_t> &rows) {
  if (!pending_ || rows.empty() || rows.size() > pending_->changes.size()) return stop(c);
  std::vector<bool> selected(pending_->changes.size());
  for (auto row : rows) {
    if (row >= selected.size() || selected[row]) return stop(c);
    selected[row] = true;
  }
  auto subset = *pending_;
  subset.changes.clear();
  for (std::size_t i = 0; i < selected.size(); ++i)
    if (selected[i]) subset.changes.push_back(pending_->changes[i]);
  return apply(c, subset, a, EditDecision::Approve);
}

EditResult IncomingChanges::reject(EditContext &c, const IncomingAdapter &a) {
  if (!pending_) return stop(c);
  return apply(c, *pending_, a, EditDecision::Reject);
}

EditResult IncomingChanges::undo(EditContext &c, const IncomingAdapter &a) {
  if (!inverse_ || undone_) return stop(c);
  return apply(c, *inverse_, a, EditDecision::Approve, true);
}

EditResult IncomingChanges::redo(EditContext &c, const IncomingAdapter &a) {
  if (!inverse_ || !undone_) return stop(c);
  return apply(c, *inverse_, a, EditDecision::Approve, true);
}

} // namespace bl::ll125
