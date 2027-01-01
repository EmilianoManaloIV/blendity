// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "link_identity.h"
#include "mesh.h"

namespace bl::artist126::settings {
class Store;
}

namespace bl::link_instances {

enum class Mode { Follow, Frozen, Unlinked };
const char *name(Mode mode);

// One object setting governs every level. Hold delivery on invalid scope or unreadable policy.
std::optional<Mode> requested(const artist126::settings::Store &settings,
                              const link_identity::Scope &trusted, const link_identity::Target &placement);

// Resolve the local binding and its source under one stable snapshot. Apply holds before
// mutating a shared source. Persist current with the destination binding.
bool apply(const link_identity::Scope &trusted, const link_identity::Target &placement,
           Mode desired, const MeshPtr &active, MeshPtr &placed, Mode &current);

}  // namespace bl::link_instances
