// SPDX-License-Identifier: GPL-2.0-or-later
#include "link_identity.h"

#include "scene.h"

namespace bl::link_identity {

std::optional<Keys> keys(const Scope &trusted, const Target &target, int lod)
{
  if (!(trusted == target.scope) || lod < 0 || lod >= LODGroupComponent::kMax) return std::nullopt;

  Keys result;
  result.placement = route_key(target);
  result.mesh = asset_key(trusted, target.asset);
  if (result.placement.empty() || result.mesh.empty()) return std::nullopt;

  // Keep the level outside the persistent token so even a full-length asset ID works.
  const std::string suffix = "/lod/" + std::to_string(lod);
  result.binding = result.placement + suffix;
  result.level_mesh = result.mesh + suffix;
  return result;
}

}  // namespace bl::link_identity
