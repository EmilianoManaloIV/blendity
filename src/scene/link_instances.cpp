// SPDX-License-Identifier: GPL-2.0-or-later
#include "link_instances.h"

#include "../editor/artist126/settings/a126_settings_store.h"

namespace bl::link_instances {

const char *name(Mode mode)
{
  switch (mode) {
    case Mode::Follow: return "follow";
    case Mode::Frozen: return "frozen";
    case Mode::Unlinked: return "unlinked";
  }
  return "";
}

std::optional<Mode> requested(const artist126::settings::Store &settings,
                              const link_identity::Scope &trusted, const link_identity::Target &placement)
{
  const auto keys = link_identity::keys(trusted, placement);
  if (!keys) return std::nullopt;
  const auto value = settings.get(artist126::settings::Scope::Object, keys->placement, "instance_mode");
  for (const auto mode : {Mode::Follow, Mode::Frozen, Mode::Unlinked})
    if (value == name(mode)) return mode;
  return std::nullopt;
}

bool apply(const link_identity::Scope &trusted, const link_identity::Target &placement,
           Mode desired, const MeshPtr &active, MeshPtr &placed, Mode &current)
{
  if (!link_identity::keys(trusted, placement) || !placed || &active == &placed ||
      !*name(current) || !*name(desired)) return false;
  if (current == Mode::Unlinked) return desired == current && placed != active;
  if (!active || (current == Mode::Follow) != (placed == active)) return false;

  if (desired == Mode::Follow) placed = active;
  else if (current == Mode::Follow) {
    // Copy once, before the shared mesh changes. Never refresh a frozen copy on replay.
    placed = mesh_copy(*placed);
  }
  current = desired;
  return true;
}

}  // namespace bl::link_instances
