// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_lighting_binding.h"
#include "../../../core/math.h"
#include <tuple>

namespace bl::artist126::lighting {

bool LightingTarget::operator==(const LightingTarget &other) const {
  return std::tie(project, branch, scene, object, component) ==
         std::tie(other.project, other.branch, other.scene, other.object, other.component);
}

bool LightingTarget::operator<(const LightingTarget &other) const {
  return std::tie(project, branch, scene, object, component) <
         std::tie(other.project, other.branch, other.scene, other.object, other.component);
}

bool valid_lighting_token(std::string_view token) {
  if (token.empty() || token.size() > 128) return false;
  for (char c : token) {
    if (c >= 'a' && c <= 'z') continue;
    if (c >= 'A' && c <= 'Z') continue;
    if (c >= '0' && c <= '9') continue;
    if (c != '_' && c != '-') return false;
  }
  return true;
}

bool valid_target(const LightingTarget &target) {
  return valid_lighting_token(target.project) && valid_lighting_token(target.branch) &&
         valid_lighting_token(target.scene) && valid_lighting_token(target.object) &&
         valid_lighting_token(target.component);
}

namespace {

bool valid_binding(const LightmapBinding &b, BindingLimits limits) {
  if (!valid_target(b.target) || !b.mesh_revision || !b.atlas_revision ||
      b.uv_channel >= limits.uv_channels || b.page >= limits.atlas_pages)
    return false;
  for (size_t axis = 0; axis < 2; ++axis) {
    const float scale = b.st[axis], offset = b.st[axis + 2];
    if (!finite_bits(scale) || !finite_bits(offset) ||
        !(scale > 0 && offset >= 0 && scale <= 1 - offset && offset + scale > offset))
      return false;
  }
  return true;
}

}  // namespace

std::optional<LightmapBinding> make_binding(const LightmapBinding &current, BindingLimits limits) {
  if (!valid_binding(current, limits)) return std::nullopt;
  return current;
}

bool binding_matches(const LightmapBinding &incoming, const LightmapBinding &current, BindingLimits limits) {
  return valid_binding(incoming, limits) && incoming.target == current.target &&
         incoming.mesh_revision == current.mesh_revision && incoming.atlas_revision == current.atlas_revision &&
         incoming.uv_channel == current.uv_channel && incoming.page == current.page && incoming.st == current.st;
}

}  // namespace bl::artist126::lighting
