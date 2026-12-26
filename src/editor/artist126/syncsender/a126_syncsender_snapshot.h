// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../material/a126_material_surfaces.h"
#include "../mesh/a126_mesh_changes.h"
#include "../mesh/a126_mesh_channels.h"
#include "../mesh/a126_mesh_identity.h"

#include <algorithm>
#include <optional>
#include <unordered_set>

namespace bl::artist126::syncsender {

// No wire or sender side effects. The caller emits the checked preorder on
// the same editor tick, or keeps all clients on their previous baseline.
struct Snapshot {
  std::unordered_set<uint64_t> seen;
  std::string error;

  bool accept(uint64_t id, bool transferable, const Mesh *evaluated, bool generated,
              std::optional<size_t> slots, const Mesh *rest, const Mat4 &world) {
    if (!error.empty()) return false;
    auto fail = [&](const char *why) {
      error = "owner " + std::to_string(id) + " " + why;
      return false;
    };
    // The legacy object frame uses a JSON number even for paired recipients.
    if (!id || id > 9007199254740991ULL || !seen.insert(id).second)
      return fail("has an invalid or duplicate identity");
    if (!transferable) return fail("has an unresolved material identity");
    if (!evaluated) return true;  // Lights, empty objects and other non-mesh owners.
    if (generated && evaluated->face_offsets.size() > 1 &&
        (!slots || !material::valid_blockout_surface(*evaluated, *slots)))
      return fail("needs complete Blockout corner UVs and valid material slots");
    if (!mesh::valid_geometry(*evaluated) || !mesh::valid_corner_uv(*evaluated, nullptr) ||
        mesh::parity_of(world) == mesh::Parity::Invalid)
      return fail("has invalid geometry, UVs or transform");
    if (rest && (!mesh::valid_geometry(*rest) || !mesh::valid_corner_uv(*rest, nullptr)))
      return fail("has invalid rig geometry or UVs");
    return true;
  }

  bool complete(size_t expected) {
    if (error.empty() && seen.size() != expected) error = "hierarchy is missing scene owners";
    return error.empty();
  }
};

// Retry failed preflights at most four times a second. A reset clock must
// not strand a waiting snapshot behind a timestamp from another session.
struct SnapshotRetry {
  std::string error;
  double failed_at = 0;

  bool waiting(double now) const {
    return !error.empty() && now >= failed_at && now - failed_at < 0.25;
  }
};

// Missing pixels never invalidate object membership. Keep explicit recipients
// until a complete image can be queued, even for a previously sent pixel hash.
struct PendingClients {
  std::vector<int> ids;
  void remember(const std::vector<int> &clients) {
    for (int id : clients)
      if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
  }
  template<class Connected> void resume(std::vector<int> &clients, Connected connected) {
    for (int id : ids)
      if (connected(id) && std::find(clients.begin(), clients.end(), id) == clients.end())
        clients.push_back(id);
    ids.clear();
  }
};

inline bool complete_pixels(int width, int height, size_t count) {
  return width > 0 && height > 0 && uint64_t(width) * uint64_t(height) == count;
}

}  // namespace bl::artist126::syncsender
