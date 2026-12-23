// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_delta.h"

namespace bl::ll125 {
namespace {

unsigned changes(const DeltaFields &before, const DeltaFields &after)
{
  unsigned bits = 0;
  if (before.mesh != after.mesh) bits |= DeltaMesh;
  if (before.transform != after.transform) bits |= DeltaTransform;
  if (before.uv != after.uv) bits |= DeltaUv;
  if (before.shader != after.shader) bits |= DeltaShader;
  if (before.image != after.image) bits |= DeltaImage;
  if (before.collider != after.collider) bits |= DeltaCollider;
  if (before.lighting != after.lighting) bits |= DeltaLighting;
  if (before.contributes_gi != after.contributes_gi) bits |= DeltaGi;
  return bits;
}

unsigned invalidations(unsigned bits, bool affects_gi)
{
  unsigned dirty = 0;
  if (bits & (DeltaTransform | DeltaMesh | DeltaCollider | DeltaDelete)) dirty |= DeltaPlacement;
  if (bits & (DeltaMesh | DeltaUv | DeltaDelete)) dirty |= DeltaMapping;
  if (bits & (DeltaMesh | DeltaCollider | DeltaDelete)) dirty |= DeltaFit;
  constexpr unsigned shading = DeltaMesh | DeltaTransform | DeltaUv | DeltaShader |
                               DeltaImage | DeltaLighting | DeltaGi | DeltaDelete;
  if (affects_gi && (bits & shading)) dirty |= DeltaBake;
  return dirty;
}

}  // namespace

DeltaTracker::DeltaTracker(const std::string &scene, const std::string &owner)
    : identities_(scene, owner)
{
}

SceneDelta DeltaTracker::apply(const IdentityUpdate &update, const DeltaFields &fields, bool restore)
{
  const auto key = identity_key(update.key);
  const auto found = live_.find(key);
  const bool live = found != live_.end();
  const DeltaFields before = live ? found->second : DeltaFields{};
  const unsigned bits = changes(before, fields);
  if (update.tombstone && changes({}, fields)) return {};

  // IdentityStore updates its record in place. Capture the old resource first.
  const auto *prior = identities_.find(update.key);
  const bool unknown = !prior;
  const std::string previous = live ? prior->update.asset : std::string{};
  SceneDelta delta;
  delta.result = identities_.apply(update, restore);
  if (delta.result == IdentityResult::Replay && bits) return {};
  if (delta.result != IdentityResult::Applied) return delta;

  if (update.tombstone) {
    // A first-seen tombstone must also reach a receiver with persisted data.
    if (live || unknown) delta.changed = DeltaDelete;
    if (live) live_.erase(found);
  }
  else {
    delta.changed = bits;
    if (previous != update.asset) {
      delta.changed |= DeltaAsset;
      if (fields.mesh) delta.changed |= DeltaMesh;
      if (fields.uv) delta.changed |= DeltaUv;
    }
    live_.insert_or_assign(key, fields);
  }
  if (delta.changed & (DeltaAsset | DeltaDelete)) delta.previous_asset = previous;
  // A cold deletion has no saved GI flag. Conservatively expire its bake.
  const bool affects_gi = before.contributes_gi || fields.contributes_gi ||
                          (unknown && update.tombstone);
  delta.invalidated = invalidations(delta.changed, affects_gi);
  return delta;
}

}  // namespace bl::ll125
