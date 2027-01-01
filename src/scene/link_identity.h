// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../editor/artist126/identity/a126_identity.h"

namespace bl::link_identity {

using artist126::identity::PlacementIds;
using artist126::identity::Scope;
using artist126::identity::Target;

struct Keys {
  std::string placement, mesh;     // Existing component route and shared asset (ADR 0221).
  std::string binding, level_mesh; // The same pair at one level of detail.
};

// The caller supplies the trusted local scope and a persisted, kind-qualified mesh asset.
// Keys are opaque. They do not establish native ownership or freshness.
std::optional<Keys> keys(const Scope &trusted, const Target &target, int lod = 0);

}  // namespace bl::link_identity
