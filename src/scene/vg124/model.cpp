// SPDX-License-Identifier: GPL-2.0-or-later
#include "model.h"

#include <charconv>
#include <cmath>
#include <unordered_set>

namespace bl::vg124 {

bool parse_id(std::string_view text, Id &id) {
  if (text.empty() || text.front() == '0') return false;
  Id value = 0;
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  if (result.ec != std::errc{} || result.ptr != end) return false;
  id = value;
  return true;
}

const Member *find_member(const Model &model, MemberId id) {
  for (const Member &member : model.members)
    if (id && member.id == id) return &member;
  return nullptr;
}

const Group *find_group(const Model &model, GroupId id) {
  for (const Group &group : model.groups)
    if (id && group.id == id) return &group;
  return nullptr;
}

namespace {

bool finite_point(Vec3 p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

bool valid_member(const Member &member) {
  if (!member.owner) return false;
  for (float f : member.local.m)
    if (!std::isfinite(f)) return false;
  const auto &m = member.local.m;
  if (m[3] || m[7] || m[11] || m[15] != 1) return false;
  for (Vec3 p : member.vertices)
    if (!finite_point(p)) return false;
  const Vec3 h = member.half_extents;
  if (!finite_point(h)) return false;
  switch (member.shape) {
    case Shape::Box: return !member.part && h.x > 0 && h.y > 0 && h.z > 0;
    case Shape::Convex: return !member.part && member.vertices.size() >= 4;
    case Shape::TriggerPart: return member.part != 0;
    case Shape::AllTriggers: return !member.part;
  }
  return false;
}

bool unit(float f) {
  return f >= 0 && f <= 1;
}

bool valid_group(const Group &group) {
  const Vec4 c = group.color;
  if (!unit(c.x) || !unit(c.y) || !unit(c.z) || !unit(c.w) || !unit(group.weight)) return false;
  if (!std::isfinite(group.blend_distance) || group.blend_distance < 0 ||
      !std::isfinite(group.transition_seconds) || group.transition_seconds < 0) return false;

  // Missing scene or catalog entries can arrive later. Keep their identities intact.
  std::unordered_set<MemberId> members;
  for (MemberId id : group.members)
    if (!id || !members.insert(id).second) return false;
  std::unordered_set<std::string_view> profiles;
  for (const auto &key : group.profile_keys)
    if (key.empty() || !profiles.insert(key).second) return false;
  return true;
}

} // namespace

bool valid_model(const Model &model) {
  std::unordered_set<Id> ids;
  for (const Member &member : model.members)
    if (!member.id || !ids.insert(member.id).second || !valid_member(member)) return false;
  ids.clear();
  for (const Group &group : model.groups)
    if (!group.id || !ids.insert(group.id).second || !valid_group(group)) return false;
  return true;
}

} // namespace bl::vg124
