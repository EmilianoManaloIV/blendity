// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace bl::artist126::lighting {

// The persistent identity supplied by the scene and receiver, without a display
// name or an atlas page number. Numeric legacy owners can use their decimal token.
struct LightingTarget {
  std::string project, branch, scene, object, component;
  bool operator==(const LightingTarget &other) const;
  bool operator<(const LightingTarget &other) const;
};

bool valid_lighting_token(std::string_view token);
bool valid_target(const LightingTarget &target);

struct LightmapBinding {
  LightingTarget target;
  uint64_t mesh_revision = 0, atlas_revision = 0;
  uint32_t uv_channel = 0, page = 0;
  std::array<float, 4> st{1, 1, 0, 0};
};

struct BindingLimits {
  uint32_t uv_channels = 0, atlas_pages = 0;
};

std::optional<LightmapBinding> make_binding(const LightmapBinding &current, BindingLimits limits);
bool binding_matches(const LightmapBinding &incoming, const LightmapBinding &current, BindingLimits limits);

}  // namespace bl::artist126::lighting
