// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../render/probe_sh.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bl {
struct LightingSettings;
struct LightProbeGroupComponent;

namespace artist126::probes {

struct LightProbeGroupBake {
  uint64_t scene_key = 0;
  std::vector<Vec3> positions;
  std::vector<ProbeSH> sh;
};

// Pass detached, native bake data captured for this group. The caller resolves transfer policy.
// An empty return signals invalid placement or settings. Missing or stale samples yield placement only.
std::string light_probe_group_body(const LightProbeGroupComponent &group, const Mat4 &local_to_world,
                                   const LightingSettings &settings, uint64_t scene_key = 0,
                                   const LightProbeGroupBake *bake = nullptr);
std::string light_probe_group_retire_body();

}  // namespace artist126::probes
}  // namespace bl
