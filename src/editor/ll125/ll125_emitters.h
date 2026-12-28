// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_radiometry.h"

#include <optional>
#include <string>

namespace bl {
class Scene;
class GameObject;
struct EnvironmentSettings;
struct ReflectionProbeBake;
struct ProbeVolumeData;

namespace ll125 {
// Dirty owners only, scene thread. Caller supplies negotiated binding and stable owner.
// Empty string means invalid input. An empty lights array retires managed copies.
std::string emitter_body(const GameObject &owner, bool render);
std::string environment_body(const EnvironmentSettings &settings, uint64_t hdri_asset);

std::string environment_body(const Scene &scene, uint64_t hdri_asset);

struct ProbePlacement {
  ProbeSpec spec;  // configuration only, revision covers lighting and geometry dependencies
  uint64_t owner = 0;
  Vec3 center{};  // world AABB center, independent of capture eye
  bool global = false, projection = false, hdr = true;
  float blend = 0, intensity = 1, near_clip = 0.3f, far_clip = 1000;
  int mode = 0, importance = 1, resolution = 128, mask = -1;
};

// Supply resolved scene bounds for a global volume.
std::optional<ProbePlacement> probe_placement(const GameObject &owner, ProbeKind kind,
                                              uint64_t revision, const AABB *bounds = nullptr);

// Freeze only at bake completion against the original job snapshot, within one scene.
// For native irradiance use the completed bake scene_key as spec.revision. Never pass imported data.
// Process detached data on the worker. Missing provenance requires native recapture.
class ProbeCapture {
 public:
  static std::optional<ProbeCapture> reflection(const ProbePlacement &, const ReflectionProbeBake &);
  static std::optional<ProbeCapture> irradiance(const ProbePlacement &, const ProbeVolumeData &);

 private:
  ProbeCapture(std::string placement, std::string data);
  std::string placement_, data_;
  friend std::string probe_body(const ProbePlacement &, const ProbeCapture *);
};
std::string probe_body(const ProbePlacement &, const ProbeCapture *capture = nullptr);

}  // namespace ll125
}  // namespace bl
