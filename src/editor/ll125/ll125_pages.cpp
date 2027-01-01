// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_pages.h"
#include "../../render/lightmapper.h"
#include "../../image/lightmap_export.h"
#include <algorithm>
#include <utility>

namespace bl::ll125 {
namespace {

bool matches_page(const Lightmap &plane, const Lightmap &rgb) {
  return plane.width == rgb.width && plane.height == rgb.height &&
         plane.texels.size() == rgb.texels.size() &&
         (plane.alpha.empty() || plane.alpha.size() == rgb.texels.size());
}

bool encode_page(const LightingData &data, size_t index, bool direction, bool mask,
                 const export_preferences::Fields &lightmap, std::vector<uint8_t> &bytes,
                 export_results::Result &result) {
  const Lightmap &rgb = data.pages[index];
  if (rgb.width <= 0 || rgb.height <= 0 || rgb.width > 2048 || rgb.height > 2048 ||
      rgb.texels.size() != size_t(rgb.width) * rgb.height) return false;
  AtlasPage page;
  page.width = rgb.width;
  page.height = rgb.height;
  for (const auto &[id, mode] : data.light_modes) {
    if (mode == 2 || mode == 3) page.flags |= AtlasDirect;
    if (!mask || mode < 4 || mode > 7) continue;
    if (!id || page.lights[mode - 4]) return false;
    page.lights[mode - 4] = id;
    page.flags |= AtlasMask;
  }
  // Same bottom-first linear RGB as Link::Impl::lightmaps. Never apply view filters.
  page.color.reserve(3 * rgb.texels.size());
  for (Vec3 c : rgb.texels) page.color.insert(page.color.end(), {c.x, c.y, c.z});
  if (direction) {
    const Lightmap &dir = data.dir_pages[index];
    if (!matches_page(dir, rgb)) return false;
    // Old saved maps lack the surface-normal divisor. Keep colour usable.
    if (!dir.alpha.empty()) {
      page.flags |= AtlasDirection;
      page.direction.reserve(4 * dir.texels.size());
      for (size_t i = 0; i < dir.texels.size(); ++i) {
        // The local shader disables rebalancing near grazing/back-facing samples.
        if (dir.alpha[i] >= 0 && dir.alpha[i] <= 0.05f) {
          page.direction.insert(page.direction.end(), {0.5f, 0.5f, 0.5f, 0.5f});
          continue;
        }
        Vec3 d = dir.texels[i] * 0.5f + Vec3(0.5f);
        page.direction.insert(page.direction.end(), {d.x, d.y, d.z, dir.alpha[i]});
      }
    }
  }
  if (mask) {
    const Lightmap &m = data.mask_pages[index];
    if (!(page.flags & AtlasMask) || !matches_page(m, rgb) ||
        (page.lights[3] && m.alpha.empty())) return false;
    page.mask.reserve(4 * m.texels.size());
    for (size_t i = 0; i < m.texels.size(); ++i) {
      Vec3 v = m.texels[i];
      page.mask.insert(page.mask.end(), {v.x, v.y, v.z, m.alpha.empty() ? 1.0f : m.alpha[i]});
    }
  }
  auto copy = image_export::export_lightmap(page, lightmap, {});
  if (!copy.error.empty() || copy.atlas.empty()) return false;
  result = export_results::lightmap(copy, page, lightmap);
  bytes.swap(copy.atlas);
  return true;
}

}  // namespace

bool BakeTransfer::prepare(const LightingData &data, const std::vector<BakeOwner> &owners,
                           bool direction, bool mask, BakeDelta &out, bool complete,
                           const export_preferences::Fields &lightmap) {
  if (generation_ == UINT64_MAX) return false;
  direction = direction && !data.dir_pages.empty() && !owners.empty();
  mask = mask && !data.mask_pages.empty() && !owners.empty();
  if ((direction && data.dir_pages.size() != data.pages.size()) ||
      (mask && data.mask_pages.size() != data.pages.size())) return false;

  BakeDelta delta;
  Snapshot next;
  std::map<int, uint64_t> hashes;
  for (const BakeOwner &item : owners) {
    if (!item.owner || size_t(item.page) >= data.pages.size() || next.bindings.count(item.owner)) return false;
    auto &hash = hashes[item.page];
    if (!hash) {
      std::vector<uint8_t> bytes;
      if (!encode_page(data, item.page, direction, mask, lightmap, bytes, delta.results[item.page])) return false;
      hash = atlas_hash(bytes);
      next.pages.insert(hash);
      if (complete || !known_.pages.count(hash)) {
        auto inserted = delta.pages.try_emplace(hash, std::move(bytes));
        if (!inserted.second && inserted.first->second != bytes) return false;
      }
    }
    if (complete) next.indices.emplace(item.owner, item.page);
    AtlasBinding binding = item.binding;
    binding.page = hash;
    auto &encoded = next.bindings[item.owner];
    if (!encode_binding(binding, encoded)) return false;
    auto old = known_.bindings.find(item.owner);
    if (old == known_.bindings.end() || old->second != encoded || uncertain_.count(item.owner))
      delta.bindings.emplace(item.owner, encoded);
  }

  // Send every dependency on a change, even after a successful receipt.
  if (complete) {
    if (!awaiting_ && next.bindings == known_.bindings && next.indices == known_.indices)
      delta.pages.clear();
    else
      delta.bindings = next.bindings;
  }

  // An acknowledgement can be lost after application. Until the next confirmed
  // snapshot, explicitly repair every possibly changed owner, including clears.
  for (const auto &entry : known_.bindings)
    if (!next.bindings.count(entry.first)) uncertain_.insert(entry.first);
  for (const auto &entry : delta.bindings) uncertain_.insert(entry.first);
  for (uint64_t id : uncertain_)
    if (!next.bindings.count(id)) delta.clears.push_back(id);
  // A superseded transaction might have released the last reference to a page.
  for (auto it = known_.pages.begin(); it != known_.pages.end();) {
    if (!next.pages.count(*it)) it = known_.pages.erase(it);
    else ++it;
  }
  pending_ = std::move(next);
  awaiting_ = true;
  delta.generation = ++generation_;
  delta.page_content = std::move(hashes);
  out = std::move(delta);
  return true;
}

bool BakeTransfer::confirm(uint64_t generation) {
  if (!awaiting_ || generation != generation_) return false;
  known_ = std::move(pending_);
  uncertain_.clear();
  awaiting_ = false;
  return true;
}

}  // namespace bl::ll125
