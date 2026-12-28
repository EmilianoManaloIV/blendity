// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../scene/ll125/ll125_protocol.h"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string_view>

namespace bl::artist126::capabilities {

enum class Feature { Geometry, Texture, Lighting, Collision, Recovery, Material, Hdr, Alpha, Volumes };

struct ListedFeature {
  Feature feature;
  std::string_view key;
  std::string_view name;
  uint16_t version;  // Required wire version.
  ll125::Decision decision;
};

// Present every known feature, including unsupported features, in display order.
std::array<ListedFeature, 9> list(const ll125::Offer &offer);

// Use the live per-connection offer and binding. Repeat at asynchronous completion.
// Transport, acknowledgements and operation-specific permissions have their own checks.
ll125::Decision preflight(const ll125::Offer &offer, const ll125::Binding &active,
                          const ll125::Binding &requested, std::initializer_list<Feature> features);

// String-key entry point for the existing session feature gate.
ll125::Decision preflight(const ll125::Offer &offer, const ll125::Binding &active,
                          const ll125::Binding &requested, std::string_view key, int version);

}  // namespace bl::artist126::capabilities
