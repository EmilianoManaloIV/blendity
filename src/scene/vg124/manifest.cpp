// SPDX-License-Identifier: GPL-2.0-or-later
#include "manifest.h"
#include "query.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <utility>

namespace bl::vg124 {
namespace {

constexpr std::string_view header = "BlendityVG 1";

std::string_view take(std::string_view &text, char delim) {
  const auto at = text.find(delim);
  auto word = text.substr(0, at);
  text.remove_prefix(at == text.npos ? text.size() : at + 1);
  return word;
}

bool object_ids(std::string_view line, ManifestObject &object) {
  return parse_id(take(line, ' '), object.owner) &&
         parse_id(take(line, ' '), object.token) && parse_id(line, object.fingerprint);
}

bool add_line(std::string &bytes, std::string_view line) {
  if (line.size() >= manifest_max_bytes - bytes.size()) return false;
  bytes.append(line);
  bytes.push_back('\n');
  return true;
}

bool same_member(const Member &a, const Member &b) {
  const auto same_point = [](const Vec3 &p, const Vec3 &q) {
    return p.x == q.x && p.y == q.y && p.z == q.z;
  };
  return a.owner == b.owner && a.part == b.part && a.shape == b.shape &&
         a.enabled == b.enabled && a.source_revision == b.source_revision &&
         std::equal(std::begin(a.local.m), std::end(a.local.m), std::begin(b.local.m)) &&
         same_point(a.half_extents, b.half_extents) &&
         std::equal(a.vertices.begin(), a.vertices.end(), b.vertices.begin(), b.vertices.end(),
                    same_point);
}

void match_owners(const std::map<OwnerId, ManifestObject> &source,
                  const std::vector<ManifestObject> &imported, ManifestReport &report) {
  std::map<Id, const ManifestObject *> by_token;
  std::map<OwnerId, size_t> counts;
  for (const auto &object : imported) {
    if (object.owner) ++counts[object.owner];
    if (!object.token) continue;
    auto result = by_token.emplace(object.token, &object);
    if (!result.second) result.first->second = nullptr;
  }

  for (const auto &[owner, object] : source) {
    const auto found = by_token.find(object.token);
    const std::string label = "Object " + std::to_string(owner) + ": ";
    if (found == by_token.end()) {
      report.issues.push_back(label + "missing imported token");
    } else if (!found->second || (found->second->owner && counts.at(found->second->owner) != 1)) {
      report.issues.push_back(label + "ambiguous imported mapping");
    } else if (!found->second->owner) {
      report.issues.push_back(label + "missing imported owner");
    } else if (found->second->fingerprint != object.fingerprint) {
      report.issues.push_back(label + "changed or unavailable content fingerprint");
    } else {
      report.owners.emplace(owner, found->second->owner);
    }
  }
}

void inspect_group(const WireEvent &event, ManifestReport &report) {
  const std::string label = "Group " + std::to_string(event.group) + ": ";
  std::map<std::string, BindingStatus> effects;
  for (const auto &profile : event.effects)
    effects.emplace(std::to_string(profile.id), profile_support(profile, ProfileTarget::Blendity));
  for (const auto &key : event.settings.profile_keys) {
    const auto found = effects.find(key);
    if (found == effects.end())
      report.issues.push_back(label + "missing, disabled or unsupported profile " + key);
    else if (found->second == BindingStatus::Unsupported)
      report.issues.push_back(label + "unsupported profile " + key);
    else if (found->second == BindingStatus::Unbound)
      report.issues.push_back(label + "local binding needs validation for profile " + key);
  }
  SpatialIndex geometry;
  for (const auto &member : event.members) {
    if (member.shape == Shape::TriggerPart || member.shape == Shape::AllTriggers) {
      report.issues.push_back(label + "trigger geometry needs validation for member " +
                              std::to_string(member.id));
      continue;
    }
    if (!member.enabled) continue;
    // Validate local geometry here. The receiving adapter validates its world transform.
    if (geometry.upsert(member, Mat4::identity())) geometry.erase(member.id);
    else report.issues.push_back(label + "invalid analytic geometry for member " +
                                 std::to_string(member.id));
  }
}

ManifestReport invalid(const char *reason) {
  ManifestReport result;
  result.issues.emplace_back(reason);
  return result;
}

} // namespace

std::string encode_manifest(const Model &model, const ProfileCatalog &catalog,
                            const std::vector<ManifestObject> &objects) {
  if (objects.size() > manifest_max_records || model.groups.size() > manifest_max_records ||
      !valid_model(model) || !valid_catalog(catalog)) return {};
  std::map<OwnerId, ManifestObject> source;
  std::set<Id> tokens;
  for (const auto &object : objects) {
    if (!object.owner || !object.token || !object.fingerprint ||
        !source.emplace(object.owner, object).second || !tokens.insert(object.token).second)
      return {};
  }

  std::string bytes = std::string(header) + '\n';
  for (const auto &[owner, object] : source) {
    if (!add_line(bytes, "O " + std::to_string(owner) + " " + std::to_string(object.token) +
                         " " + std::to_string(object.fingerprint))) return {};
  }

  std::map<MemberId, const Member *> members;
  for (const auto &member : model.members) members.emplace(member.id, &member);
  for (const auto &group : model.groups) {
    WireEvent event;
    event.group = group.id;
    event.seq = 1;
    event.settings = group;
    for (MemberId id : group.members) {
      const auto member = members.find(id);
      if (member == members.end() || !source.count(member->second->owner)) return {};
      event.members.push_back(*member->second);
    }
    for (const auto &key : group.profile_keys) {
      auto binding = resolve_binding(catalog, group.id, key, ProfileTarget::Blendity);
      if (binding.status == BindingStatus::Ready || binding.status == BindingStatus::Unbound)
        event.effects.push_back(std::move(binding.profile));
    }
    auto lines = wire_encode(event);
    if (lines.empty() || !add_line(bytes, "G " + std::to_string(group.id))) return {};
    for (const auto &line : lines)
      if (!add_line(bytes, line)) return {};
  }
  if (!add_line(bytes, "END")) return {};
  return bytes;
}

ManifestReport inspect_manifest(const std::string &bytes,
                                const std::vector<ManifestObject> &imported) {
  if (bytes.empty() || bytes.size() > manifest_max_bytes || bytes.back() != '\n' ||
      bytes.find('\r') != bytes.npos || bytes.find('\0') != bytes.npos)
    return invalid("Invalid manifest framing or size");
  std::string_view input(bytes);
  if (take(input, '\n') != header) return invalid("Unsupported manifest header");

  ManifestReport report;
  std::map<OwnerId, ManifestObject> source;
  std::set<Id> tokens;
  while (input.substr(0, 2) == "O ") {
    auto line = take(input, '\n');
    ManifestObject object;
    if (source.size() == manifest_max_records || !object_ids(line.substr(2), object) ||
        !source.emplace(object.owner, object).second ||
        !tokens.insert(object.token).second) return invalid("Invalid or duplicate manifest object");
  }

  std::set<GroupId> groups;
  std::map<MemberId, std::pair<size_t, size_t>> members;
  while (input.substr(0, 2) == "G ") {
    auto line = take(input, '\n');
    GroupId group = 0;
    if (groups.size() == manifest_max_records || !parse_id(line.substr(2), group) ||
        !groups.insert(group).second)
      return invalid("Invalid or duplicate manifest group");
    WireReceiver receiver(group);
    WireEvent event;
    WireStatus status;
    do {
      line = take(input, '\n');
      if (line.empty() || line.size() > (1u << 20) || line.front() != '{')
        return invalid("Incomplete or oversized manifest group");
      status = receiver.accept(std::string(line), event);
    } while (status == WireStatus::Pending);
    if (status != WireStatus::Complete || event.seq != 1 || event.op != WireOp::Set)
      return invalid("Invalid manifest group payload");

    for (size_t i = 0; i < event.members.size(); ++i) {
      const auto &member = event.members[i];
      if (!source.count(member.owner)) return invalid("Missing source object for manifest member");
      const auto result = members.emplace(member.id, std::make_pair(report.groups.size(), i));
      if (result.second) continue;
      const auto [group_index, member_index] = result.first->second;
      if (!same_member(member, report.groups[group_index].members[member_index]))
        return invalid("Conflicting manifest member identity");
    }
    report.groups.push_back(std::move(event));
  }
  if (input != "END\n") return invalid("Missing manifest terminator or unexpected record");

  report.valid = true;
  match_owners(source, imported, report);
  for (const auto &group : report.groups) inspect_group(group, report);
  return report;
}

} // namespace bl::vg124
