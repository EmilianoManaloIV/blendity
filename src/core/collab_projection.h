// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "collab_access.h"
#include "collab_store.h"

namespace bl::collab {

struct ProjectionCodecs {
  bool offer_transforms = true;
  // A trusted host codec may supply a dependency-free replacement file. Check
  // portable path/aliases and all consumers against the complete source state.
  // Never return original container bytes just because its extension is allowed.
  std::function<bool(const std::string &relative, const RecordMap &source, const AccessPolicy &,
                     const AccessSession &, std::string &replacement)> asset;
  // Only regenerated board/* fields are admitted. The board codec must check
  // each field and every embedded reference against current host permissions.
  std::function<bool(const RecordMap &source, const AccessPolicy &, const AccessSession &, RecordMap &board)> board;
};

// Use one instance per authenticated connection. Initialize the native scene
// component registry on the editor thread first (see collab_scene::apply_remote).
// Only returned derived revisions are eligible for outbound revision or parent
// requests. Check current() again before flushing frames and discard the entire
// queue and projection at disconnect/revocation. Start late joins at a fresh
// filtered snapshot. No canonical parent, operation, asset, or unknown record
// is forwarded. A removal or changed existing payload starts a fresh replica ID
// and retires the old history, except for in-place transform changes. On an
// unavailable head or changed replica ID, drop all queued frames, including
// partial messages, before serving the new root on a fresh transport stream.
class ReplicaProjection {
public:
  bool update(const AccessPolicy &policy, const AccessSession &session, const RecordMap &canonical,
              const ProjectionCodecs &codecs, std::string &error);
  std::string head(const AccessPolicy &policy, const AccessSession &session) const;
  const Revision *find(const AccessPolicy &policy, const AccessSession &session, const std::string &id) const;
  // access/transform/<scene-id>/<object-uuid> = "1" is a display hint. The
  // host revalidates every edit here, on the worker that pins canonical through
  // publication. Rejection leaves authorized and the guest draft untouched.
  bool authorize_transforms(const AccessPolicy &policy, const AccessSession &session, const RecordMap &canonical,
                            const std::string &expected_revision, const Edit &proposal, Edit &authorized,
                            std::string &error) const;

private:
  AccessSession owner_;
  std::string head_, project_, canonical_project_, alias_secret_;
  std::string canonical_snapshot_;
  std::map<std::string, Revision> revisions_;
  size_t bytes_ = 0;
  bool available_ = false;
};

}  // namespace bl::collab
