// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_assets.h"

#include <limits>
#include <utility>

namespace bl::ll125::assets {

bool Asset::operator<(const Asset &other) const
{
  return kind == other.kind ? bytes < other.bytes : kind < other.kind;
}

PeerAssets::PeerAssets(std::string scene, std::string owner, std::size_t payload_limit)
    : scene_(std::move(scene)), owner_(std::move(owner)), limit_(payload_limit)
{
}

const Assignment *PeerAssets::find(const IdentityKey &key) const
{
  const auto it = bindings_.find(identity_key(key));
  return it == bindings_.end() ? nullptr : &it->second;
}

static bool valid_instance(const Instance &instance, bool tombstone)
{
  const auto &slots = instance.assets;
  if (tombstone)
    return slots.empty() && instance.transform.empty() && instance.triggers.empty();
  if (instance.transform.empty() || slots.empty() || slots.front().kind != Kind::Geometry)
    return false;
  for (std::size_t i = 0; i < slots.size(); ++i) {
    const Kind kind = slots[i].kind;
    if (slots[i].bytes.empty() || kind < Kind::Geometry || kind > Kind::Material ||
        (i && kind == Kind::Geometry)) return false;
  }
  return true;
}

const Delta *PeerAssets::stage(const IdentityUpdate &update, const Instance &instance, bool restore) try
{
  if (pending_ || !valid_instance(instance, update.tombstone)) return nullptr;

  // Validate only this transition, without advancing the committed revision on cancel.
  const Assignment *old = find(update.key);
  IdentityStore check(scene_, owner_);
  if (old) check.apply(old->update);
  if (check.apply(update, restore) != IdentityResult::Applied) return nullptr;
  if (instance.assets.size() > (std::numeric_limits<Id>::max)() - next_) return nullptr;

  auto &delta = pending_.emplace();
  delta.binding = {update, instance.transform, instance.triggers, {}};
  // Acquire before dropping old slots so an unchanged resource never briefly retires.
  delta.binding.ids.reserve(instance.assets.size());
  for (const Asset &asset : instance.assets) {
    if (!acquire(asset, delta)) {
      cancel();
      return nullptr;
    }
  }
  if (old) {
    std::map<Id, std::size_t> removed;
    for (Id id : old->ids) {
      if (++removed[id] == entries_.at(id).references) delta.retire.push_back(id);
    }
  }
  return &delta;
}
catch (...) {
  cancel();
  throw;
}

bool PeerAssets::acquire(const Asset &asset, Delta &delta)
{
  auto it = content_.lower_bound(asset);
  if (it == content_.end() || asset < it->first) {
    if (asset.bytes.size() > limit_ - bytes_) return false;
    const Id id = next_++;  // Never recycle even a cancelled ID within a session.
    delta.create.push_back({id, asset});
    it = content_.emplace_hint(it, asset, id);
    try {
      entries_.emplace(id, Entry{it, 0});
    }
    catch (...) {
      content_.erase(it);
      throw;
    }
    bytes_ += asset.bytes.size();
  }
  // Reserved by stage, so tracking the acquisition cannot allocate.
  const Id id = it->second;
  delta.binding.ids.push_back(id);
  ++entries_.at(id).references;
  return true;
}

const Delta *PeerAssets::stage_placement(const IdentityUpdate &update, std::string transform,
                                         std::string triggers)
{
  if (pending_ || update.tombstone || transform.empty()) return nullptr;
  const Assignment *old = find(update.key);
  if (!old || old->update.tombstone || old->update.asset != update.asset ||
      old->update.owner != update.owner || update.revision <= old->update.revision) return nullptr;

  Assignment binding{update, std::move(transform), std::move(triggers), old->ids};
  auto &delta = pending_.emplace();
  delta.binding = std::move(binding);
  for (Id id : old->ids) ++entries_.at(id).references;
  return &delta;
}

std::vector<std::string> PeerAssets::material_keys(const Assignment &binding) const
{
  std::vector<std::string> keys;
  for (Id id : binding.ids) {
    const auto found = entries_.find(id);
    if (found == entries_.end()) return {};
    const Kind kind = found->second.content->first.kind;
    if (kind == Kind::Material) keys.push_back(std::to_string(id));
    else if (kind == Kind::Texture && !keys.empty()) keys.back() += "/" + std::to_string(id);
  }
  return keys;
}

void PeerAssets::release(const Assignment &binding)
{
  for (Id id : binding.ids) {
    auto entry = entries_.find(id);
    if (--entry->second.references == 0) {
      bytes_ -= entry->second.content->first.bytes.size();
      content_.erase(entry->second.content);
      entries_.erase(entry);
    }
  }
}

bool PeerAssets::commit()
{
  if (!pending_) return false;
  auto &binding = pending_->binding;
  auto &current = bindings_[identity_key(binding.update.key)];
  release(current);
  if (!pending_->retire.empty()) ++release_epoch_;
  current = std::move(binding);
  pending_.reset();
  return true;
}

void PeerAssets::cancel()
{
  if (!pending_) return;
  release(pending_->binding);
  pending_.reset();
}

}  // namespace bl::ll125::assets
