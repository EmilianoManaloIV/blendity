// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_probes_1201.h"

#include "../../../scene/scene.h"
#include "../../../scene/ll125/ll125_protocol.h"

#include <algorithm>
#include <cmath>

namespace bl::artist126::probes {
namespace {

bool valid_grid(const std::array<int, 3> &resolution) {
  size_t count = 1;
  for (int axis : resolution) {
    if (axis <= 0 || axis > 4096 || static_cast<size_t>(axis) > LightVolumeSH::kMaxVoxels / count)
      return false;
    count *= static_cast<size_t>(axis);
  }
  return true;
}

bool valid_world(const Mat4 &world) {
  for (float value : world.m)
    if (!std::isfinite(value)) return false;
  if (world.m[3] != 0 || world.m[7] != 0 || world.m[11] != 0 || world.m[15] != 1)
    return false;

  Vec3 axes[3];
  for (int i = 0; i < 3; ++i) {
    const auto axis = world.column(i);
    const float magnitude = length(axis);
    if (!(magnitude > 0) || !std::isfinite(magnitude)) return false;
    axes[i] = axis / magnitude;
  }
  return std::abs(dot(cross(axes[0], axes[1]), axes[2])) > 1e-6f;
}

// Fast floating-point builds can treat NaN as equal in both the norm and component checks.
bool finite_rotation(Quat q) {
  return finite_bits(q.x) && finite_bits(q.y) && finite_bits(q.z) && finite_bits(q.w);
}

bool valid_rotation(Quat q) {
  if (!finite_rotation(q)) return false;
  const float length_squared = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
  return std::abs(length_squared - 1.0f) <= 1e-4f;
}

bool same_rotation(Quat a, Quat b) {
  if (!finite_rotation(a) || !finite_rotation(b)) return false;
  return (a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w) ||
         (a.x == -b.x && a.y == -b.y && a.z == -b.z && a.w == -b.w);
}

bool same_grid(const LightVolumeSH &bake, const LightVolumeBakeStart &start) {
  return std::equal(start.resolution.begin(), start.resolution.end(), bake.res);
}

bool resolve_placement(const GameObject &owner, const LightVolumeComponent &volume,
                       LightVolumeBakeStart &start, std::string &reason) {
  start.world = owner.world_matrix();
  start.rotation = owner.world_rotation();
  if (!valid_world(start.world) || !valid_rotation(start.rotation)) {
    reason = "The Light Volume has an invalid world transform.";
    return false;
  }

  if (volume.adaptive_resolution ? !std::isfinite(volume.voxels_per_unit) || volume.voxels_per_unit <= 0
                                 : std::any_of(std::begin(volume.resolution), std::end(volume.resolution),
                                               [](int axis) { return axis <= 0; })) {
    reason = "The Light Volume has invalid voxel settings.";
    return false;
  }
  light_volume_resolution(owner, volume, start.resolution.data());
  if (!valid_grid(start.resolution)) {
    reason = "The Light Volume voxel grid exceeds the bake limits.";
    return false;
  }
  return true;
}

bool native_payload(const LightVolumeSH &bake, std::string &reason) {
  if (bake.from_unity || bake.unity_axes) {
    reason = "The Light Volume payload is missing a native Blendity bake.";
    return false;
  }
  if (!bake.valid(reason)) {
    reason = "Invalid Light Volume bake: " + reason;
    return false;
  }
  for (float value : bake.validity) {
    if (value >= 0 && value <= 1) continue;
    reason = "The Light Volume bake contains validity outside zero to one.";
    return false;
  }
  return true;
}

}  // namespace

VolumeRoute volume_route(const std::string &hello) {
  if (hello.empty()) return VolumeRoute::PendingHello;
  const auto offer = ll125::parse_offer(hello);
  if (!offer.extended)
    return hello.find("ll125") == std::string::npos ? VolumeRoute::Legacy : VolumeRoute::Refused;
  if (!offer.ready) return VolumeRoute::Refused;
  if (ll125::check(offer, "lighting126", 1).supported && ll125::check(offer, "volumes126", 1).supported)
    return VolumeRoute::Verified;
  for (const auto &item : offer.features) {
    const auto &name = item.first;
    if (name.size() >= 3 && name.compare(name.size() - 3, 3, "126") == 0) return VolumeRoute::Refused;
  }
  return VolumeRoute::Legacy;
}

bool prefer_local_volume(bool engine, bool hybrid, bool missing_source) {
  return engine || (hybrid && missing_source);
}

LightVolumeBakeProof::LightVolumeBakeProof(const LightVolumeBakeStart &start, uint32_t checksum)
    : start_(start), checksum_(checksum) {}

std::optional<LightVolumeBakeStart> begin_light_volume_bake(const GameObject &owner, uint64_t scene_key) {
  const auto *volume = owner.get<LightVolumeComponent>();
  if (!owner.id || !scene_key || !volume || !volume->enabled || !volume->bake_in_blendity ||
      !owner.active_in_hierarchy())
    return std::nullopt;

  LightVolumeBakeStart start;
  start.owner = owner.id;
  start.scene_key = scene_key;
  std::string reason;
  if (!resolve_placement(owner, *volume, start, reason)) return std::nullopt;
  return start;
}

std::optional<LightVolumeBakeProof> finish_light_volume_bake(
    const LightVolumeBakeStart &start, const LightVolumeSH &bake) {
  if (!start.owner || !start.scene_key || !valid_grid(start.resolution) ||
      !valid_world(start.world) || !valid_rotation(start.rotation) || !same_grid(bake, start) ||
      !same_rotation(start.rotation, bake.rotation))
    return std::nullopt;
  std::string reason;
  if (!native_payload(bake, reason)) return std::nullopt;
  return LightVolumeBakeProof(start, bake.checksum());
}

LightVolumeTransfer validate_light_volume_transfer(
    bool lighting126, bool volumes126, const GameObject &owner, uint64_t scene_key,
    const LightVolumeSH *bake, const LightVolumeBakeProof *proof, LightVolumePackage package) {
  if (package == LightVolumePackage::Missing)
    return {nullptr, false, "Install red.sim.lightvolumes 3.0.1 in the destination Unity project."};
  if (package == LightVolumePackage::Incompatible)
    return {nullptr, false, "The destination needs red.sim.lightvolumes 3.0.1 with SaveCustomProbesBaked."};
  if (!lighting126 || !volumes126)
    return {nullptr, false, "The destination has not confirmed compatible VRChat Light Volumes support."};

  const auto *volume = owner.get<LightVolumeComponent>();
  if (!volume || !volume->enabled || !owner.active_in_hierarchy())
    return {nullptr, false, "The Light Volume is inactive."};
  if (!volume->bake_in_blendity)
    return {nullptr, true, "This Light Volume is configured to bake in the destination."};

  LightVolumeBakeStart current;
  std::string reason;
  if (!resolve_placement(owner, *volume, current, reason)) return {nullptr, false, std::move(reason)};
  if (!bake)
    return {nullptr, true, "There is no completed Blendity bake for this Light Volume."};
  if (!proof)
    return {nullptr, false, "Bake this Light Volume again in Blendity to verify its original placement."};

  const LightVolumeBakeStart &baked = proof->start_;
  if (owner.id != baked.owner || scene_key != baked.scene_key)
    return {nullptr, false, "The Light Volume bake belongs to a different owner or scene lighting state."};
  if (current.resolution != baked.resolution || !same_grid(*bake, baked))
    return {nullptr, false, "The Light Volume voxel grid has changed. Bake again in Blendity."};
  if (!std::equal(std::begin(current.world.m), std::end(current.world.m), baked.world.m) ||
      !same_rotation(current.rotation, baked.rotation) || !same_rotation(bake->rotation, baked.rotation))
    return {nullptr, false, "The Light Volume world transform has changed. Bake again in Blendity."};
  if (!native_payload(*bake, reason)) return {nullptr, false, std::move(reason)};
  if (bake->checksum() != proof->checksum_)
    return {nullptr, false, "The Light Volume bake payload differs from the completed bake."};
  return {bake, false, {}};
}

}  // namespace bl::artist126::probes
