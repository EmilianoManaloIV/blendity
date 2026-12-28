// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../render/light_volume_bake.h"

#include <array>
#include <optional>

namespace bl {

class GameObject;

namespace artist126::probes {

struct LightVolumeBakeStart {
  uint64_t owner = 0;
  uint64_t scene_key = 0;
  std::array<int, 3> resolution{};
  Mat4 world;
  Quat rotation;
};

enum class LightVolumePackage { Unknown, Missing, Incompatible };

// Silent legacy readers need the old frame before negotiation. Enhanced receivers defer it.
enum class VolumeRoute { PendingHello, Legacy, Refused, Verified };
VolumeRoute volume_route(const std::string &hello);
bool prefer_local_volume(bool engine, bool hybrid, bool missing_source);

struct LightVolumeTransfer {
  const LightVolumeSH *bake = nullptr;
  bool local_bake = false;
  std::string reason;
};

class LightVolumeBakeProof {
  LightVolumeBakeStart start_;
  uint32_t checksum_;

  LightVolumeBakeProof(const LightVolumeBakeStart &start, uint32_t checksum);

  friend std::optional<LightVolumeBakeProof> finish_light_volume_bake(
      const LightVolumeBakeStart &, const LightVolumeSH &);
  friend LightVolumeTransfer validate_light_volume_transfer(
      bool, bool, const GameObject &, uint64_t, const LightVolumeSH *,
      const LightVolumeBakeProof *, LightVolumePackage);
};

// Gather with the lighting snapshot, on the scene thread.
std::optional<LightVolumeBakeStart> begin_light_volume_bake(const GameObject &owner, uint64_t scene_key);

// Call on the worker only for a completed bake from the gathered inputs.
std::optional<LightVolumeBakeProof> finish_light_volume_bake(
    const LightVolumeBakeStart &start, const LightVolumeSH &bake);

// The caller supplies the negotiated capability pair and, when available, the destination's
// package diagnosis. Apply the selected lighting policy before acting on a local-bake request.
LightVolumeTransfer validate_light_volume_transfer(
    bool lighting126, bool volumes126, const GameObject &owner, uint64_t scene_key,
    const LightVolumeSH *bake, const LightVolumeBakeProof *proof,
    LightVolumePackage package = LightVolumePackage::Unknown);

}  // namespace artist126::probes
}  // namespace bl
