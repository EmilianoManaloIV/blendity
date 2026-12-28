// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../ll125/ll125_emitters.h"

namespace bl::artist126::probes {

struct ReflectionCaptureStart {
  ll125::ProbePlacement placement;
  uint64_t scene_key = 0;
  AABB geometry{};  // Bounds of frozen scene meshes rendered into the cube.
};

struct ReflectionProbeTransfer;

class ReflectionCapture {
  uint64_t scene_key_;
  std::string placement_body_, capture_body_;

  ReflectionCapture(uint64_t scene_key, std::string placement_body, std::string capture_body);

 public:
  bool matches(uint64_t key, const std::string &placement) const {
    return key == scene_key_ && placement == placement_body_;
  }

  friend std::optional<ReflectionCapture> finish_reflection_capture(
      const ReflectionCaptureStart &, const ReflectionProbeBake &);
  friend ReflectionProbeTransfer reflection_probe_transfer(
      const ll125::ProbePlacement &, uint64_t, uint64_t, const ReflectionCapture *);
};

struct ReflectionProbeTransfer {
  std::string body;
  bool local_recapture = false;
};

// Gather on the scene thread, with the snapshot's reflection lighting key.
std::optional<ReflectionCaptureStart> begin_reflection_capture(const GameObject &owner, uint64_t scene_key);

// Encode only completed cubes on the worker, against the original placement.
std::optional<ReflectionCapture> finish_reflection_capture(
    const ReflectionCaptureStart &start, const ReflectionProbeBake &bake);

// Captures are scoped to the owning scene. Use wire revision 1 for change detection.
ReflectionProbeTransfer reflection_probe_transfer(const ll125::ProbePlacement &placement,
                                                  uint64_t scene_key, uint64_t wire_revision,
                                                  const ReflectionCapture *capture = nullptr);

}  // namespace bl::artist126::probes
