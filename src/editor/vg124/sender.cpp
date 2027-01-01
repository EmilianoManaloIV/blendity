// SPDX-License-Identifier: GPL-2.0-or-later
#include "sender.h"
#include "../../scene/ac123/wire.h"
#include "../../scene/scene.h"
#include <algorithm>
#include <tuple>

namespace bl::vg124 {
namespace {

// Compare the authored payload before JSON encoding. Editor-only fields do not
// invalidate an engine's contacts, and an idle link need not re-encode hulls.
auto settings(const Group &g) {
  return std::tie(g.label, g.members, g.profile_keys, g.enabled, g.priority, g.weight,
                  g.blend_distance, g.transition_seconds, g.layer_mask, g.actors, g.cameras,
                  g.listeners, g.color.x, g.color.y, g.color.z, g.color.w);
}

bool same_member(const Member &a, const Member &b) {
  return a.id == b.id && a.owner == b.owner && a.part == b.part && a.enabled == b.enabled &&
         a.source_revision == b.source_revision && a.shape == b.shape &&
         a.half_extents == b.half_extents && a.vertices == b.vertices &&
         std::equal(a.local.m, a.local.m + 16, b.local.m);
}

bool same_effect(const Profile &a, const Profile &b) {
  return a.id == b.id && a.label == b.label && a.purpose == b.purpose &&
         a.version == b.version && a.key == b.key && a.fields == b.fields;
}

bool same_catalog(const ProfileCatalog &a, const ProfileCatalog &b) {
  if (!std::equal(a.profiles.begin(), a.profiles.end(), b.profiles.begin(), b.profiles.end(), same_effect) ||
      a.bindings.size() != b.bindings.size()) return false;
  auto row = b.bindings.begin();
  for (const auto &[id, entries] : a.bindings) {
    if (row->first != id || entries.size() != row->second.size()) return false;
    auto other = row->second.begin();
    for (const auto &[key, binding] : entries) {
      const Binding &v = other->second;
      if (other->first != key || v.enabled != binding.enabled || v.profile_id != binding.profile_id ||
          v.overrides != binding.overrides) return false;
      ++other;
    }
    ++row;
  }
  return true;
}

bool unchanged(const WireEvent &a, const WireEvent &b) {
  if (a.op != b.op || !a.seq) return false;
  if (a.op != WireOp::Set) return true;
  return settings(a.settings) == settings(b.settings) &&
         std::equal(a.members.begin(), a.members.end(), b.members.begin(), b.members.end(), same_member) &&
         std::equal(a.effects.begin(), a.effects.end(), b.effects.begin(), b.effects.end(), same_effect);
}

void publish(WireEvent &old, WireEvent next, bool force, VolumeUpdate &out) {
  if (!force && unchanged(old, next)) return;
  if (old.seq == UINT64_MAX) return;
  next.seq = old.seq + 1;
  auto lines = wire_encode(next);
  if (lines.empty() && next.op == WireOp::Set) {
    next.op = WireOp::Unavailable;
    if (unchanged(old, next)) return;
    lines = wire_encode(next);
  }
  if (lines.empty()) return;
  for (auto &line : lines) out.lines.push_back(std::move(line));
  if (next.op == WireOp::Set) ++out.sets;
  else ++out.retirements;
  old = std::move(next);
}

} // namespace

bool VolumeInputs::refresh(const Scene &scene) {
  const auto &m = scene.volume_groups;
  const auto same_group = [](const Group &a, const Group &b) {
    return a.id == b.id && settings(a) == settings(b);
  };
  bool dirty = false;
  if (!std::equal(m.groups.begin(), m.groups.end(), model_.groups.begin(), model_.groups.end(), same_group) ||
      !std::equal(m.members.begin(), m.members.end(), model_.members.begin(), model_.members.end(), same_member)) {
    model_ = m;
    owners_.clear();
    active_.clear();
    for (const auto &member : m.members) owners_.insert(member.owner);
    dirty = true;
  }
  if (!same_catalog(profiles_, scene.volume_profiles)) {
    profiles_ = scene.volume_profiles;
    dirty = true;
  }
  for (Id id : owners_) {
    const auto *owner = scene.find(id);
    if (owner && owner->active_in_hierarchy()) dirty |= active_.insert(id).second;
    else dirty |= active_.erase(id) != 0;
  }
  return dirty;
}

void VolumeSender::offer(const std::string &hello) {
  if (offered_ || hello.empty() || hello == greeting_) return;
  greeting_ = hello;
  offered_ = wire_offered(hello);
}

bool VolumeSender::scene(Id identity) {
  const bool changed = scene_ && scene_ != identity;
  scene_ = identity;
  if (changed) reset_ = dirty_ = true;
  return changed;
}

void VolumeSender::collider(Id owner, const std::vector<std::string> &lines) {
  if (!offered_ || lines.empty()) return;
  // A legacy clear can precede the actual replacement. Only the last
  // queued record counts, including a downgrade to unavailable.
  dirty_ = true;
  snapshots_.erase(owner);
  ac123::WireEvent event;
  std::string error;
  if (!ac123::wire_decode(lines.back(), event, error) || event.owner != owner ||
      event.op != ac123::WireOp::Set) return;
  Snapshot &snapshot = snapshots_[owner];
  snapshot.source = event.source;
  for (const auto &part : event.parts)
    if (part.trigger) snapshot.triggers.insert(part.id);
  changed_.insert(owner);
}

bool VolumeSender::resolve(Member &member) const {
  if (member.shape != Shape::TriggerPart && member.shape != Shape::AllTriggers) return true;
  auto it = snapshots_.find(member.owner);
  if (it == snapshots_.end()) return false;
  const Snapshot &s = it->second;
  if (member.source_revision && member.source_revision != s.source) return false;
  member.source_revision = s.source;
  return member.shape == Shape::AllTriggers ? !s.triggers.empty() : s.triggers.count(member.part) != 0;
}

VolumeUpdate VolumeSender::update(const Model &model, const ProfileCatalog &profiles,
                                  const std::unordered_set<Id> &active) {
  VolumeUpdate out;
  if (!offered_) return out;
  std::unordered_map<Id, const Member *> members;
  for (const Member &m : model.members)
    if (!members.emplace(m.id, &m).second) members[m.id] = nullptr;
  std::map<Id, const Group *> groups;
  for (const Group &g : model.groups)
    if (g.id && !groups.emplace(g.id, &g).second) groups[g.id] = nullptr;

  for (auto &[id, old] : sent_) {
    // Scene-local IDs can repeat verbatim across files. Cancel occupancy
    // before reusing one, keeping the connection's sequence high-water mark.
    if ((!reset_ && groups.count(id)) || old.op == WireOp::Remove) continue;
    WireEvent remove;
    remove.group = id;
    remove.op = WireOp::Remove;
    publish(old, std::move(remove), false, out);
  }
  for (const auto &[id, group] : groups) {
    WireEvent next;
    next.group = id;
    bool force = replay_;
    if (!group || group->members.size() > 65535) {
      next.op = WireOp::Unavailable;
    } else {
      next.settings = *group;
      next.members.reserve(group->members.size());
      for (Id key : group->members) {
        const auto it = members.find(key);
        const Member *m = it == members.end() ? nullptr : it->second;
        if (!m || !active.count(m->owner) || !resolve(next.members.emplace_back(*m))) {
          next.op = WireOp::Unavailable;
          break;
        }
        const bool trigger = m->shape == Shape::TriggerPart || m->shape == Shape::AllTriggers;
        force |= recreated_.count(m->owner) || (trigger && changed_.count(m->owner));
      }
      for (const auto &key : group->profile_keys) {
        auto binding = resolve_binding(profiles, id, key, ProfileTarget::Blendity);
        if (binding.status == BindingStatus::Ready || binding.status == BindingStatus::Unbound)
          next.effects.push_back(std::move(binding.profile));
      }
    }
    WireEvent &old = sent_[id];
    force &= next.op == WireOp::Set;
    publish(old, std::move(next), force, out);
    if (old.op == WireOp::Unavailable) ++out.pending;
  }
  replay_ = reset_ = dirty_ = false;
  changed_.clear();
  recreated_.clear();
  return out;
}

} // namespace bl::vg124
