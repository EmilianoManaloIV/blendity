// SPDX-License-Identifier: GPL-2.0-or-later
#include "reference_identity.h"

namespace bl::reference_identity {

std::optional<Placement> identify(std::string_view engine, const link_identity::Scope &trusted,
                                  const link_identity::Target &target, Origin origin, const Mat4 &world)
{
  if (origin != Origin::Native) return std::nullopt;
  if (engine != "Unity" && engine != "Unreal" && engine != "Godot" && engine != "Blender") return std::nullopt;
  for (float value : world.m)
    if (!finite_bits(value)) return std::nullopt;
  if (world.at(3, 0) != 0 || world.at(3, 1) != 0 || world.at(3, 2) != 0 || world.at(3, 3) != 1)
    return std::nullopt;

  const auto keys = link_identity::keys(trusted, target);
  if (!keys) return std::nullopt;
  const std::string prefix = std::string(engine) + "/";
  return Placement{prefix + keys->placement, prefix + keys->mesh, world};
}

}  // namespace bl::reference_identity
