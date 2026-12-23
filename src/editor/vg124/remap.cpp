// SPDX-License-Identifier: GPL-2.0-or-later
#include "remap.h"
#include "../../core/core.h"
#include "../../scene/blockout_object.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace bl::vg124 {
namespace {

constexpr std::string_view bake_prefix = "vg-bake:";

void repair(const Member &member) {
  Log::warn("Volume member %llu needs repair: check its source object, transform and trigger in Volume Groups",
            static_cast<unsigned long long>(member.id));
}

bool can_remap(const Model &model) {
  if (model.revision != std::numeric_limits<Id>::max() && valid_model(model)) return true;
  Log::warn("Repair invalid Volume Groups or exhausted revision before remapping owners");
  return false;
}

bool analytic(const Member &member) {
  return member.shape == Shape::Box || member.shape == Shape::Convex;
}

bool close_frame(const Mat4 &a, const Mat4 &b) {
  for (int i = 0; i < 16; ++i)
    if (!std::isfinite(a.m[i]) || !std::isfinite(b.m[i]) ||
        std::fabs(a.m[i] - b.m[i]) > 0.0001f * (1 + std::fabs(b.m[i]))) return false;
  return true;
}

bool rebase(Member &member, const Mat4 &before, const GameObject &target) {
  const Mat4 &after = target.world_matrix();
  const Mat4 inverse = after.inverse();
  // inverse() returns identity for a singular matrix. Never accept that fallback.
  Mat4 check = after * inverse;
  check.m[12] = check.m[13] = check.m[14] = 0;  // translation is checked in the world round trip
  if (!close_frame(check, Mat4::identity())) return false;
  const Mat4 world = before * member.local;
  Mat4 local = inverse * world;
  local.m[15] = 1;  // exact affine row even after reciprocal rounding
  if (!close_frame(after * local, world)) return false;
  member.owner = target.id;
  member.local = local;
  return true;
}

GameObject *pieces_holder(const GameObject &owner) {
  if (!owner.get<BlockoutBaked>()) return nullptr;
  // Duplicates may still store the original holder ID. Use Unbake's resolved child,
  // then require both independently remapped IDs (holder and piece) below.
  GameObject *holder = blockout_pieces_holder(owner);
  if (!holder || holder->active || holder->get<Blockout>()) return nullptr;
  const Mat4 local = holder->local_matrix(), identity;
  return std::equal(local.m, local.m + 16, identity.m) ? holder : nullptr;
}

} // namespace

VolumeRemap::VolumeRemap(const Scene &scene, const std::vector<GameObject *> &roots) {
  const Model &model = scene.volume_groups;
  if (model.members.empty() || roots.empty()) return;
  if (!can_remap(model)) return;
  const std::unordered_set<GameObject *> selected(roots.begin(), roots.end());
  for (const Member &member : model.members) {
    if (frames_.count(member.owner)) continue;
    GameObject *owner = scene.find(member.owner);
    for (GameObject *p = owner; p; p = p->parent)
      if (selected.count(p)) {
        frames_.emplace(member.owner, Frame{owner->world_matrix(), owner->active_in_hierarchy()});
        break;
      }
  }
}

void VolumeRemap::apply(Scene &scene, GameObject &destination, bool bake) const {
  if (frames_.empty()) return;
  Model &model = scene.volume_groups;
  GameObject *holder = bake ? pieces_holder(destination) : nullptr;
  bool changed = false;
  for (Member &member : model.members) {
    const auto frame = frames_.find(member.owner);
    if (frame == frames_.end()) continue;
    GameObject *source = scene.find(member.owner);
    const bool hidden = holder && source && scene.is_ancestor(holder, source);
    if (hidden) {
      bool inactive = false;
      for (GameObject *p = source; p != holder; p = p->parent) inactive |= !p->active;
      if (inactive) continue;  // never activate a deliberately hidden branch by promotion
    }
    // Reparenting out of an inactive branch must not arm a surviving trigger or box.
    if (source && member.enabled && !frame->second.active && source->active_in_hierarchy()) {
      member.enabled = false;
      changed = true;
    }
    if (!analytic(member)) {
      if (!source || hidden) repair(member);
      continue;
    }
    // Surviving children retain identity, even when a live join folds scale into piece dimensions.
    GameObject &target = source && !hidden ? *source : destination;
    const Id old = member.owner;
    if (old == target.id && std::equal(frame->second.world.m, frame->second.world.m + 16, target.world_matrix().m)) continue;
    if (!rebase(member, frame->second.world, target)) {
      repair(member);
      continue;
    }
    if (!source && !frame->second.active && target.active_in_hierarchy()) member.enabled = false;
    if (hidden) {
      // copy_volumes remaps consecutive vg-bake tags, including the holder of a duplicate.
      member.provenance = std::string(bake_prefix) + std::to_string(old) + ":vg-bake:" +
                          std::to_string(holder->id) + ":" + member.provenance;
    }
    changed = true;
  }
  if (changed) ++model.revision;
}

void restore_baked_volumes(Scene &scene, GameObject &owner) {
  Model &model = scene.volume_groups;
  if (model.members.empty() || !can_remap(model)) return;
  GameObject *holder = pieces_holder(owner);
  bool changed = false;
  for (Member &member : model.members) {
    if (member.owner != owner.id || !analytic(member) || member.provenance.compare(0, bake_prefix.size(), bake_prefix)) continue;
    std::string_view tag(member.provenance);
    tag.remove_prefix(bake_prefix.size());
    const auto end = tag.find(':');
    Id id;
    GameObject *piece = end != tag.npos && parse_id(tag.substr(0, end), id) ? scene.find(id) : nullptr;
    const std::string branch = holder ? ":vg-bake:" + std::to_string(holder->id) + ":" : "";
    if (!holder || !piece || piece == holder || tag.substr(end, branch.size()) != branch ||
        !scene.is_ancestor(holder, piece) ||
        !rebase(member, owner.world_matrix(), *piece)) {
      repair(member);
      continue;
    }
    member.provenance.erase(0, bake_prefix.size() + end + branch.size());
    changed = true;
  }
  if (changed) ++model.revision;
}

} // namespace bl::vg124
