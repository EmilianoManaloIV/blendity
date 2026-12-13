// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "collab_session.h"

namespace bl::collab {

enum class AccessLevel { Hidden, View, Read, Write };
// Ordered host-resolved scopes, starting with "project". Scene object scopes
// follow actual parent UUIDs, independent of displayed names and guest claims.
using AccessPath = std::vector<std::string>;
AccessPath folder_access_path(const std::string &relative);
AccessPath scene_access_path(const std::string &scene, const std::vector<std::string> &ancestor_ids = {});

struct AccessSession {
  std::string principal, role, epoch;
};

class AccessPolicy {
public:
  AccessPolicy();
  AccessPolicy(const AccessPolicy &) = delete;
  AccessPolicy &operator=(const AccessPolicy &) = delete;
  // The host supplies a stable, authenticated identity and trusted role.
  // A role change or any changed rule rotates the epoch for all sessions.
  AccessSession bind(const std::string &principal, const std::string &role);
  bool current(const AccessSession &session) const;
  bool set_named_rule(const std::string &scope, const std::string &principal, std::optional<AccessLevel> level);
  bool set_role_rule(const std::string &scope, const std::string &role, std::optional<AccessLevel> level);
  AccessLevel effective(const AccessSession &session, const AccessPath &path) const;
  bool can_move(const AccessSession &session, const AccessPath &source, const AccessPath &destination) const;
  // Use for shared dependencies with the complete host-resolved consumer set.
  AccessLevel shared_level(const AccessSession &session, const std::vector<AccessPath> &consumers) const;

private:
  using Rules = std::map<std::pair<std::string, std::string>, AccessLevel>;
  bool set_rule(Rules &rules, const std::string &scope, const std::string &subject, std::optional<AccessLevel> level);
  std::string epoch_;
  std::map<std::string, std::string> roles_;
  Rules named_, role_;
};

// Decode both full authoritative states on the host. Return every affected
// owner, including old and new parents for moves and all consumers of shared
// resources. Reject unknown keys, opaque data, malformed values, and guest
// attempts to write canonical structure through a lossy representation.
using WriteScopes = std::function<bool(const Change &, std::vector<AccessPath> &)>;
bool authorize_edit(const AccessPolicy &policy, const AccessSession &session, const Edit &edit,
                    const WriteScopes &resolve);

}  // namespace bl::collab
