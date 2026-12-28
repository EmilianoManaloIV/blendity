// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_capabilities_exchange.h"

#include <algorithm>

namespace bl::artist126::capabilities {
namespace {

struct FeatureSpec {
  Feature feature;
  const char *key;
  const char *name;
  uint16_t version;
};

constexpr std::array<FeatureSpec, 9> kFeatures{{
    {Feature::Geometry, "geometry126", "Geometry", 1},
    {Feature::Texture, "texture126", "Textures", 1},
    {Feature::Lighting, "lighting126", "Lighting", 1},
    {Feature::Collision, "collision126", "Collision", 1},
    {Feature::Recovery, "recovery126", "Recovery", 1},
    {Feature::Material, "material126", "Materials", 1},
    {Feature::Hdr, "hdr126", "HDR textures", 1},
    {Feature::Alpha, "alpha126", "Alpha textures", 1},
    {Feature::Volumes, "volumes126", "VRChat Light Volumes", 1},
}};

}  // namespace

std::array<ListedFeature, 9> list(const ll125::Offer &offer) {
  std::array<ListedFeature, 9> listing;
  std::transform(kFeatures.begin(), kFeatures.end(), listing.begin(), [&](const FeatureSpec &spec) {
    return ListedFeature{spec.feature, spec.key, spec.name, spec.version, ll125::check(offer, spec.key, spec.version)};
  });
  return listing;
}

ll125::Decision preflight(const ll125::Offer &offer, const ll125::Binding &active,
                          const ll125::Binding &requested, std::initializer_list<Feature> features) {
  if (features.size() == 0) return {false, "Choose at least one Live Link feature."};
  for (Feature feature : features) {
    const auto spec = std::find_if(kFeatures.begin(), kFeatures.end(),
                                   [feature](const FeatureSpec &entry) { return entry.feature == feature; });
    if (spec == kFeatures.end()) return {false, "Unknown Live Link feature."};
    auto decision = ll125::check(offer, spec->key, spec->version);
    if (!decision.supported) return decision;
  }
  if (offer.peer != active.peer || !ll125::matches(active, requested))
    return {false, "Live Link peer, scene or session changed. Retry on the current connection."};
  return {true, {}};
}

ll125::Decision preflight(const ll125::Offer &offer, const ll125::Binding &active,
                          const ll125::Binding &requested, std::string_view key, int version) {
  const auto spec = std::find_if(kFeatures.begin(), kFeatures.end(),
                                 [key](const FeatureSpec &entry) { return key == entry.key; });
  if (spec == kFeatures.end()) return {false, "Unknown Live Link feature."};
  if (spec->version != version)
    return {false, "Live Link feature requires version " + std::to_string(spec->version) + "."};
  return preflight(offer, active, requested, {spec->feature});
}

}  // namespace bl::artist126::capabilities
