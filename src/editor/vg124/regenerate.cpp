// SPDX-License-Identifier: GPL-2.0-or-later
#include "regenerate.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <tuple>

namespace bl::vg124 {
namespace {

bool same_box(const Member &a, const Member &b) {
  return a.half_extents == b.half_extents && std::equal(a.local.m, a.local.m + 16, b.local.m);
}

auto member_fields(const Member &m) {
  return std::tie(m.id, m.owner, m.part, m.shape, m.vertices, m.label, m.enabled,
                  m.source_revision, m.provenance);
}

auto group_fields(const Group &g) {
  return std::tie(g.id, g.label, g.members, g.profile_keys, g.enabled, g.locked,
                  g.color.x, g.color.y, g.color.z, g.color.w, g.priority, g.weight,
                  g.blend_distance, g.transition_seconds, g.layer_mask, g.actors, g.cameras, g.listeners);
}

// Also detect edits made without bumping the model revision (including Undo).
bool same_model(const Model &a, const Model &b) {
  if (a.revision != b.revision || a.members.size() != b.members.size() ||
      a.groups.size() != b.groups.size()) return false;
  for (size_t i = 0; i < a.members.size(); ++i) {
    const Member &x = a.members[i], &y = b.members[i];
    if (!same_box(x, y) || member_fields(x) != member_fields(y)) return false;
  }
  for (size_t i = 0; i < a.groups.size(); ++i)
    if (group_fields(a.groups[i]) != group_fields(b.groups[i])) return false;
  return true;
}

Regeneration conflict(const char *reason) {
  Regeneration result;
  result.error = reason;
  return result;
}

bool is_leaf(const std::string &key, const std::string &prefix) {
  return key.size() > prefix.size() && key.compare(0, prefix.size(), prefix) == 0 &&
         key.find('/', prefix.size()) == std::string::npos;
}

bool numbered_room(const std::string &prefix) {
  const std::string_view key(prefix);
  const auto split = key.find('/', 5);
  Id owner, source;
  return key.substr(0, 5) == "room/" && split != key.npos && split + 1 < key.size() &&
         parse_id(key.substr(5, split - 5), owner) &&
         parse_id(key.substr(split + 1, key.size() - split - 2), source);
}

bool changed(const Regeneration &p) {
  return !p.added.empty() || !p.updated.empty() || !p.retired.empty();
}

} // namespace

Regeneration preview_regeneration(const Model &model, GroupId group, const std::string &prefix,
                                  const std::vector<Member> &generated, Id geometry_revision) {
  if (!geometry_revision || prefix.size() < 2 || prefix.back() != '/' || !valid_model(model))
    return conflict("Invalid region, snapshot or volume model.");
  const Group *target = find_group(model, group);
  if (!target || target->locked) return conflict("Missing or locked target group.");

  // Never fill a dangling reference during a partial load.
  Id high = 0;
  std::map<Id, size_t> index;
  std::set<Id> shared;
  for (size_t i = 0; i < model.members.size(); ++i) {
    high = std::max(high, model.members[i].id);
    index.emplace(model.members[i].id, i);
  }
  for (const Group &g : model.groups)
    for (Id id : g.members) {
      high = std::max(high, id);
      if (g.id != group) shared.insert(id);
    }

  std::map<std::string, size_t> existing;
  for (Id id : target->members) {
    auto it = index.find(id);
    if (it == index.end()) return conflict("Resolve missing group members before regeneration.");
    const Member &m = model.members[it->second];
    if (!is_leaf(m.provenance, prefix)) continue;
    if (m.shape != Shape::Box || !existing.emplace(m.provenance, it->second).second)
      return conflict("Review ambiguous generated shapes.");
  }

  // Validate even excluded replacements before interpreting any omissions as deletions.
  Model input;
  input.members = generated;
  Id temporary = 0;
  for (Member &box : input.members) {
    box.id = ++temporary;
    const Mat4 &m = box.local;
    for (float value : m.m)
      if (!finite_bits(value)) return conflict("Invalid box transform.");
    const Vec3 h = box.half_extents;
    if (!finite_bits(h.x) || !finite_bits(h.y) || !finite_bits(h.z))
      return conflict("Invalid box size.");
    const float det = dot(m.column(0), cross(m.column(1), m.column(2)));
    if (!finite_bits(det) || std::fabs(det) < 1e-30f)
      return conflict("Degenerate box transform.");
  }
  if (!valid_model(input)) return conflict("Invalid generated geometry.");

  Regeneration result;
  // Numbered fits can reorder after a split or removal. Match unchanged
  // pieces first to avoid moving a label or exclusion to a different box.
  if (numbered_room(prefix) && !existing.empty() && !generated.empty()) {
    size_t anchors = 0;
    std::set<std::string> keys;
    for (const Member &box : generated) {
      if (!keys.insert(box.provenance).second) return conflict("Duplicate room box key.");
      auto match = existing.find(box.provenance);
      if (match != existing.end() && same_box(model.members[match->second], box)) ++anchors;
    }
    if (anchors < existing.size() && anchors < generated.size() &&
        (existing.size() - anchors > 1 || generated.size() - anchors > 1))
      return conflict("Review changed room pieces before reassigning labels or exclusions.");
  }
  result.geometry_revision = geometry_revision;
  result.after = model;
  auto &members = result.after.members;
  auto &links = result.after.groups[target - model.groups.data()].members;
  std::set<std::string> seen;
  for (Member box : generated) {
    if (box.shape != Shape::Box || !box.vertices.empty() || !is_leaf(box.provenance, prefix) ||
        !seen.insert(box.provenance).second)
      return conflict("Expected unique box keys within this region.");
    auto match = existing.find(box.provenance);
    if (match == existing.end()) {
      if (high == std::numeric_limits<Id>::max()) return conflict("Member IDs exhausted.");
      box.id = ++high;
      if (!box.source_revision) box.source_revision = geometry_revision;
      result.added.push_back(box.id);
      links.push_back(box.id);
      members.push_back(std::move(box));
      continue;
    }
    Member &old = members[match->second];
    if (old.owner != box.owner || box.part) return conflict("Review changed box ownership.");
    if (!old.enabled) continue;
    if (same_box(old, box) && (!box.source_revision || box.source_revision == old.source_revision))
      continue;
    if (shared.count(old.id)) return conflict("Review edits to shared boxes.");
    old.local = box.local;
    old.half_extents = box.half_extents;
    old.source_revision = box.source_revision ? box.source_revision : geometry_revision;
    result.updated.push_back(old.id);
  }

  std::set<Id> retired;
  for (const auto &entry : existing) {
    const Member &old = members[entry.second];
    if (!old.enabled || seen.count(entry.first)) continue;
    if (shared.count(old.id)) return conflict("Review removal of shared boxes.");
    retired.insert(old.id);
    result.retired.push_back(old.id);
  }
  links.erase(std::remove_if(links.begin(), links.end(),
                             [&](Id id) { return retired.count(id); }), links.end());
  members.erase(std::remove_if(members.begin(), members.end(),
                               [&](const Member &m) { return retired.count(m.id); }), members.end());
  if (changed(result) && !++result.after.revision) return conflict("Model revision exhausted.");
  if (!valid_model(result.after)) return conflict("Invalid generated geometry.");
  result.before = model;
  result.valid = true;
  return result;
}

bool apply_regeneration(Model &model, const Regeneration &preview, Id current_geometry_revision) {
  if (!preview.valid || !changed(preview) || !current_geometry_revision ||
      current_geometry_revision != preview.geometry_revision || !same_model(model, preview.before) ||
      !valid_model(preview.after)) return false;
  Model next = preview.after;
  model = std::move(next);
  return true;
}

void RegenerationQueue::request(GroupId group, const std::string &prefix, Id geometry_revision) {
  Key key{group, prefix};
  running_.erase(key);
  pending_[key] = {group, prefix, geometry_revision, ++serial_};
}

bool RegenerationQueue::pop(RegenerationJob &job) {
  if (pending_.empty()) return false;
  auto it = pending_.begin();
  job = it->second;
  running_[it->first] = job;
  pending_.erase(it);
  return true;
}

bool RegenerationQueue::finish(const RegenerationJob &job, Id current_geometry_revision) {
  auto it = running_.find({job.group, job.prefix});
  if (it == running_.end() || it->second.ticket != job.ticket) return false;
  const Id expected = it->second.geometry_revision;
  running_.erase(it);
  return expected && expected == job.geometry_revision && expected == current_geometry_revision;
}

void RegenerationQueue::cancel() {
  pending_.clear();
  running_.clear();
}

} // namespace bl::vg124
