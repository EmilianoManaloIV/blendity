// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_cells.h"
#include <set>
#include <utility>

namespace bl::ll125::cells {

bool Registry::load(Scope scope, Id revision, const std::vector<Ref> &refs) {
  if (!scope.id || scope.kind > Kind::Cell || !revision || refs.size() > 65535) return false;
  auto it = entries_.find(scope);
  if (it == entries_.end() && entries_.size() >= 65535) return false;
  if (it != entries_.end() && revision <= it->second.revision) return false;
  std::set<Ref> seen;
  for (Ref ref : refs) {
    if (!ref.id || ref.kind > Resource::Profile || !seen.insert(ref).second) return false;
  }
  Entry &entry = entries_[scope];
  entry.pending = refs;
  entry.revision = revision;
  entry.state = State::Loading;
  return true;
}

bool Registry::unload(Scope scope, Id revision) {
  auto it = entries_.find(scope);
  if (it == entries_.end() || revision <= it->second.revision) return false;
  Entry &entry = it->second;
  entry.pending = std::vector<Ref>{};
  entry.revision = revision;
  entry.state = State::Unloading;
  return true;
}

Registry::Entry *Registry::transaction(Scope scope, Id revision) {
  auto it = entries_.find(scope);
  if (it == entries_.end() || revision != it->second.revision) return nullptr;
  Entry &entry = it->second;
  return entry.state == State::Loading || entry.state == State::Unloading ? &entry : nullptr;
}

bool Registry::commit(Scope scope, Id revision) {
  Entry *entry = transaction(scope, revision);
  if (!entry) return false;
  // Acquire first so replacement never drops a retained reference to zero.
  for (Ref ref : entry->pending) ++counts_[ref];
  for (Ref ref : entry->current) {
    auto it = counts_.find(ref);
    if (!--it->second) counts_.erase(it);
  }
  entry->current = std::move(entry->pending);
  entry->resident = entry->state == State::Loading;
  entry->state = entry->resident ? State::Loaded : State::Unloaded;
  return true;
}

bool Registry::cancel(Scope scope, Id revision) {
  Entry *entry = transaction(scope, revision);
  if (!entry) return false;
  entry->pending = std::vector<Ref>{};
  entry->state = entry->resident ? State::Loaded : State::Unloaded;
  return true;
}

State Registry::state(Scope scope) const {
  auto it = entries_.find(scope);
  return it == entries_.end() ? State::Unloaded : it->second.state;
}

std::size_t Registry::references(Ref ref) const {
  auto it = counts_.find(ref);
  return it == counts_.end() ? 0 : it->second;
}

bool eligible(Id group, const vg124::Profile &effect, const std::vector<LocalBinding> &local) {
  if (!group || effect.version != 1 || effect.key.empty())
    return false;
  // VG1 preserves unknown purposes for round trips. They cannot activate an adapter.
  if (vg124::profile_support(effect, vg124::ProfileTarget::Blendity) != vg124::BindingStatus::Unbound)
    return false;
  const LocalBinding *match = nullptr;
  for (const auto &binding : local) {
    if (binding.group != group || binding.approved.id != effect.id) continue;
    if (match) return false;
    match = &binding;
  }
  if (!match || !match->enabled) return false;
  const auto &trusted = match->approved;
  return trusted.purpose == effect.purpose && trusted.version == effect.version &&
         trusted.key == effect.key && trusted.fields == effect.fields;
}

} // namespace bl::ll125::cells
