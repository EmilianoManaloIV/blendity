// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../core/json.h"

#include <cstdint>
#include <limits>
#include <map>
#include <memory>

namespace bl::artist126::syncsender {

// One Live Link GLB exports one mesh. Read only its JSON chunk, after the
// exporter has dropped empty primitives and grouped triangles by source slot.
using SurfaceSlots = std::map<int, size_t>;
inline SurfaceSlots surface_slots(const std::string &glb) {
  auto word = [&](size_t i) {
    uint32_t value = 0;
    for (unsigned j = 0; j < 4; ++j) value |= uint32_t(uint8_t(glb[i + j])) << (8 * j);
    return value;
  };
  if (glb.size() < 20 || word(0) != 0x46546c67 || word(4) != 2 || word(8) != glb.size() ||
      word(16) != 0x4e4f534a || word(12) > glb.size() - 20) return {};
  const char *json = glb.data() + 20;
  JsonParser parser{json, json + word(12)};
  const Json root = parser.value();
  parser.ws();
  if (!parser.ok || parser.p != parser.e || root["meshes"].size() != 1) return {};
  SurfaceSlots result;
  for (const auto &primitive : root["meshes"][0]["primitives"].arr) {
    const double slot = primitive["extras"]["slot"].number(-1);
    if (!(slot >= 0 && slot <= std::numeric_limits<int>::max()) || slot != int(slot) ||
        !result.emplace(int(slot), result.size()).second) return {};
  }
  return result;
}

// Godot clears managed descriptors on every base mesh replacement, even
// when topology and slots are unchanged. Deduplicate only within a delivery.
class SurfaceRoutes {
  struct Layout {
    std::shared_ptr<const SurfaceSlots> slots;
    uint64_t generation;
  };
  std::map<int, std::map<uint64_t, Layout>> clients;
  uint64_t serial = 0;

 public:
  void reset(int client) { clients[client].clear(); }
  void forget(int client) { clients.erase(client); }
  void remove(uint64_t owner) {
    for (auto &entry : clients) entry.second.erase(owner);
  }
  void delivered(int client, uint64_t owner, const std::shared_ptr<const SurfaceSlots> &slots) {
    auto found = clients.find(client);
    if (found == clients.end()) return;  // disconnected while encoding
    found->second[owner] = {slots, ++serial};
  }
  uint64_t generation(int client, uint64_t owner, int slot) const {
    auto peer = clients.find(client);
    if (peer == clients.end()) return 0;
    auto mesh = peer->second.find(owner);
    if (mesh == peer->second.end()) return 0;
    const auto &layout = mesh->second;
    return layout.slots && layout.slots->count(slot) ? layout.generation : 0;
  }
};

}  // namespace bl::artist126::syncsender
