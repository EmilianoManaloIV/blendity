// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_lighting_atlas.h"

namespace bl::artist126::lighting {

bool stage_atlas(const std::string &scene, const std::vector<ll125::BakeOwner> &owners,
                 uint32_t page_count, const ll125::BakeDelta &delta, PageSupport support,
                 const AtlasHistory &confirmed, AtlasHistory &candidate,
                 const std::function<bool(uint64_t)> &allow) {
  if (!valid_lighting_token(scene) || !delta.generation) return false;
  // An omitted owner can still be written by a clear, including repair after
  // a lost receipt. Check the actual delta before adopting any changes.
  if (allow) {
    for (auto id : delta.clears) if (!allow(id)) return false;
    for (const auto &item : owners) if (!allow(item.owner)) return false;
  }
  // Legacy atlas sessions have no project/branch fields. These local keys are
  // private to this adapter, never serialized as cross-project identity.
  AtlasHistory next = confirmed;
  std::set<std::string> available;
  for (const auto &[id, history] : confirmed) {
    const auto &record = history.record();
    if (record.target.scene != scene || !record.current || !record.current->binding ||
        record.latest_revision >= delta.generation) return false;
    available.insert(record.current->asset);
  }
  for (auto id : delta.clears) next.erase(id);
  const BindingLimits limits{2, page_count};
  std::set<uint64_t> decoded;
  std::set<uint64_t> seen;
  size_t checked = 0;
  for (const auto &owner : owners) {
    if (!owner.owner || !owner.binding.page || !seen.insert(owner.owner).second) return false;
    const LightingTarget target{"local", "linked", scene, std::to_string(owner.owner), "mesh"};
    const auto &expected = owner.binding;
    LightmapBinding live{target, expected.geometry, delta.generation, 1, uint32_t(owner.page), expected.st};
    auto bytes = delta.bindings.find(owner.owner);
    if (bytes == delta.bindings.end()) {
      const auto existing = next.find(owner.owner);
      if (existing == next.end() || !ll125::atlas_matches(existing->second.native, expected)) return false;
      const auto &ref = *existing->second.record().current;
      live.atlas_revision = ref.binding->atlas_revision;
      if (ref.asset != std::to_string(expected.page) || !binding_matches(*ref.binding, live, limits))
        return false;
      continue;
    }
    ll125::AtlasBinding wire;
    if (!ll125::decode_binding(bytes->second, wire)) return false;
    if (!ll125::atlas_matches(wire, expected)) return false;
    const LightmapBinding bound{target, wire.geometry, delta.generation, 1, uint32_t(owner.page), wire.st};
    if (!binding_matches(bound, live, limits)) return false;
    const auto asset = std::to_string(wire.page);
    auto page = delta.pages.find(wire.page);
    if (page != delta.pages.end() && decoded.insert(wire.page).second) {
      ll125::AtlasPage verified;
      if (read_bound_page(page->second, wire.page, bound, live, limits, support, verified) != PageStatus::Ready)
        return false;
      available.insert(asset);
    }
    auto &entry = next.try_emplace(owner.owner, target, scene).first->second;
    entry.native = wire;
    auto ticket = entry.history.begin(delta.generation, false);
    const auto valid = [&](const BakeReference &ref) { return available.count(ref.asset) != 0; };
    if (!ticket || !entry.history.replace(*ticket, {BakeAssetKind::Lightmap, asset, bound}, valid, false))
      return false;
    ++checked;
  }
  if (next.size() != owners.size() || checked != delta.bindings.size() || decoded.size() != delta.pages.size())
    return false;
  candidate.swap(next);
  return true;
}

}  // namespace bl::artist126::lighting
