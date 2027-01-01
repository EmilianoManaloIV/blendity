// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "link_identity.h"
#include "link_instances.h"
#include "scene.h"
#include <array>
#include <unordered_map>
#include "../core/revision_journal.h"

namespace bl::link_update {

std::string source(uint64_t owner);
// Attach routing to a completed sender JSON object for a negotiated managed peer.
struct Route {
  uint64_t member = 0;
  std::array<uint64_t, LODGroupComponent::kMax> owners{};
  link_instances::Mode mode = link_instances::Mode::Follow;
  bool operator==(const Route &other) const {
    return member == other.member && owners == other.owners && mode == other.mode;
  }
};
using Routes = std::unordered_map<uint64_t, Route>;

// Build from this scene snapshot. A pointer is only evidence of sharing within
// the snapshot. The transmitted identity always belongs to a persistent placement.
Routes routes(const Scene &scene, const artist126::settings::Store &settings,
              const link_identity::Scope &scope, const Routes &previous);
uint64_t placement(const GameObject &member);
GameObject *visible(const Scene &scene, uint64_t id);
std::string frame(const std::string &line, const Route &route, int level);
bool valid_geometry(const Mesh &mesh);

// Only for an exclusively managed, decoded static resource. Never pass an editor
// source, undo snapshot or artist-owned mesh. The host verifies ownership first.
// Bind the journal to the active C2 level_mesh. UV1 here is per polygon corner,
// distinct from the sender's per-triangle lightmap attachment.
struct Destination {
  Mesh &mesh;
  std::vector<Vec2> &uv1;
  size_t slots;
  RevisionJournal &journal;
};

RevisionResult upsert(Destination destination, const link_identity::Scope &trusted,
                      const link_identity::Target &target, int level, const ChangeRecord &change,
                      const Mesh &incoming, const std::vector<Vec2> *uv1 = nullptr);

}  // namespace bl::link_update
