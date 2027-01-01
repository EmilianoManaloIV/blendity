// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/math.h"
#include "link_identity.h"

#include <optional>
#include <string>
#include <string_view>

namespace bl::reference_identity {

enum class Origin { Unknown, Native, Blendity };

struct Placement {
  std::string placement, mesh;
  Mat4 world;  // Keep shear from nested transforms until extraction.
};

// The adapter supplies its canonical engine name and checks native ownership of the
// placement (including generated ancestors). Sharing a mesh does not imply ownership.
// A skipped row is never evidence that a previously seen placement was deleted.
std::optional<Placement> identify(std::string_view engine, const link_identity::Scope &trusted,
                                  const link_identity::Target &target, Origin origin, const Mat4 &world);

}  // namespace bl::reference_identity
