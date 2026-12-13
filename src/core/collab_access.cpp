// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_access.h"
#include "collab_project.h"

#include <algorithm>
#include <set>

namespace bl::collab {
namespace {
bool subject_id(const std::string &id) {
  return valid_record_key(id) && id.find('/') == id.npos;
}

bool object_uuid(const std::string &id) {
  if (id.size() != 36) return false;
  for (size_t i = 0; i < id.size(); ++i) {
    const char c = id[i];
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      if (c != '-') return false;
    } else if (!(c >= 'a' && c <= 'f') && !(c >= '0' && c <= '9')) return false;
  }
  return true;
}

bool valid_path(const AccessPath &path) {
  if (path.empty() || path.front() != "project") return false;
  std::set<std::string> seen;
  for (const auto &scope : path)
    if (!valid_record_key(scope) || !seen.insert(scope).second) return false;
  return true;
}
}  // namespace

AccessPath folder_access_path(const std::string &relative) {
  AccessPath path{"project", "assets"};
  if (relative.empty()) return path;
  if (!valid_record_key("assets/files/" + relative)) return {};
  size_t end = relative.find('/');
  while (end != relative.npos) {
    path.push_back("assets/" + relative.substr(0, end));
    end = relative.find('/', end + 1);
  }
  path.push_back("assets/" + relative);
  return path;
}

AccessPath scene_access_path(const std::string &scene, const std::vector<std::string> &ancestor_ids) {
  if (!collaboration_id(scene)) return {};
  const std::string prefix = "scenes/" + scene;
  AccessPath path{"project", "scenes", prefix};
  std::set<std::string> seen;
  for (const auto &id : ancestor_ids) {
    if (!object_uuid(id) || !seen.insert(id).second) return {};
    path.push_back(prefix + "/objects/" + id);
  }
  return path;
}

AccessPolicy::AccessPolicy() : epoch_(new_collaboration_id()) {}

AccessSession AccessPolicy::bind(const std::string &principal, const std::string &role) {
  if (!subject_id(principal) || !subject_id(role)) return {};
  auto entry = roles_.emplace(principal, role);
  if (!entry.second && entry.first->second != role) {
    epoch_ = new_collaboration_id();
    entry.first->second = role;
  }
  return {principal, role, epoch_};
}

bool AccessPolicy::current(const AccessSession &session) const {
  const auto found = roles_.find(session.principal);
  return session.epoch == epoch_ && found != roles_.end() && found->second == session.role;
}

bool AccessPolicy::set_rule(Rules &rules, const std::string &scope, const std::string &subject,
                            std::optional<AccessLevel> level) {
  if (!valid_record_key(scope) || !subject_id(subject) ||
      (level && (*level < AccessLevel::Hidden || *level > AccessLevel::Write))) return false;
  const auto key = std::make_pair(scope, subject);
  const auto old = rules.find(key);
  if (old == rules.end() ? !level : level && old->second == *level) return true;
  epoch_ = new_collaboration_id();
  if (level) rules[key] = *level;
  else rules.erase(key);
  return true;
}

bool AccessPolicy::set_role_rule(const std::string &scope, const std::string &role, std::optional<AccessLevel> level) {
  return set_rule(role_, scope, role, level);
}
bool AccessPolicy::set_named_rule(const std::string &scope, const std::string &principal, std::optional<AccessLevel> level) {
  return set_rule(named_, scope, principal, level);
}

AccessLevel AccessPolicy::effective(const AccessSession &session, const AccessPath &path) const {
  if (!current(session) || !valid_path(path)) return AccessLevel::Hidden;
  for (auto scope = path.rbegin(); scope != path.rend(); ++scope) {
    auto named = named_.find({*scope, session.principal});
    if (named != named_.end()) return named->second;
    auto role = role_.find({*scope, session.role});
    if (role != role_.end()) return role->second;
  }
  return AccessLevel::Hidden;
}

bool AccessPolicy::can_move(const AccessSession &session, const AccessPath &source, const AccessPath &destination) const {
  return effective(session, source) == AccessLevel::Write && effective(session, destination) == AccessLevel::Write;
}

AccessLevel AccessPolicy::shared_level(const AccessSession &session, const std::vector<AccessPath> &consumers) const {
  if (consumers.empty()) return AccessLevel::Hidden;
  AccessLevel level = AccessLevel::Write;
  for (const auto &consumer : consumers) level = std::min(level, effective(session, consumer));
  return level;
}

bool authorize_edit(const AccessPolicy &policy, const AccessSession &session, const Edit &edit,
                    const WriteScopes &resolve) {
  if (!policy.current(session) || edit.changes.empty() || !resolve) return false;
  std::set<std::string> seen;
  for (const Change &change : edit.changes) {
    if (!valid_record_key(change.key) || change.key == "project/id" || !seen.insert(change.key).second) return false;
    std::vector<AccessPath> scopes;
    if (!resolve(change, scopes) || policy.shared_level(session, scopes) != AccessLevel::Write) return false;
  }
  return policy.current(session);
}
}  // namespace bl::collab
