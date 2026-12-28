// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_deletion_source.h"
#include <set>
#include <utility>

namespace bl::artist126::deletion {

// Catalog and native scene effects share the checkpoint transaction. Only references are changed.
// The asset recovery adapter uses separate proof before moving or expiring any unreferenced file.
template<typename Catalog, typename Commit>
Result apply_with_catalog(SourceLedger &source, const Key &key, uint64_t revision, SourceOp op,
                          Authority authority, const std::vector<Part> &inventory,
                          Catalog &catalog, Commit &&commit)
{
  if (catalog.project() != key.project || catalog.branch() != key.branch ||
      catalog.destination() != key.destination)
    return Result::rejected;

  Catalog staged = catalog;
  const Result result = source.apply(key, revision, op, authority, inventory,
      [&](std::string_view checkpoint, const Retirement &retirement) {
    for (const auto &asset_id : retirement.assets) {
      const auto *asset = staged.find(asset_id);
      if (!asset) return false;
      if (asset->users.count({key.scene, key.owner}) &&
          !staged.release(asset_id, {key.scene, key.owner}))
        return false;
    }
    if (op == SourceOp::restore) {
      std::set<std::string> restored_assets;
      for (const auto &part : inventory) {
        if (part.owner == key && !part.asset.empty()) restored_assets.insert(part.asset);
      }
      for (const auto &asset_id : restored_assets) {
        const auto *asset = staged.find(asset_id);
        if (!asset || (!asset->users.count({key.scene, key.owner}) &&
                       !staged.add(asset_id, {key.scene, key.owner})))
          return false;
      }
    }
    return commit(checkpoint, retirement, staged);
  });
  if (result == Result::applied) catalog = std::move(staged);
  return result;
}

}  // namespace bl::artist126::deletion
