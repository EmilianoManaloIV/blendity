// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../ll125/ll125_textures.h"
#include "a126_material_effects.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace bl::artist126::material {

// One immutable chart per section or transition strip. A contact strip also
// depends on its neighbour. The geometry callback owns the frozen UV mapping.
struct BakeChart {
  std::string id, source, neighbour;
  std::shared_ptr<const ll125::TextureSlot> slot;
  ll125::TextureBake request;
  bool resources_ready = false;  // verified during extraction, including referenced axis parts
};

struct ChartResult {
  std::string source, neighbour;
  ll125::TextureBatch batch;
};

struct BakeCache {
  EffectRevision ticket;
  std::map<std::string, ChartResult> charts;
};

// Stage on a worker with a snapshot of the cache. Commit on the apply thread
// after rechecking the active receiver, source revision and binding generation.
template<class Render>
bool stage_charts(const BakeCache &cache, const std::vector<BakeChart> &charts,
                  const std::set<std::string> &changed, const EffectRevision &ticket,
                  BakeCache &output, Render render) {
  const auto revision = ticket.source_revision;
  if (charts.empty() || ticket.material_id.empty() || !ticket.binding_generation ||
      revision <= cache.ticket.source_revision ||
      (cache.ticket.binding_generation && cache.ticket.binding_generation != ticket.binding_generation)) return false;
  BakeCache next;
  next.ticket = ticket;
  for (const auto &chart : charts) {
    if (chart.id.empty() || chart.source.empty() || !chart.slot ||
        !chart.resources_ready || !next.charts.try_emplace(chart.id).second) return false;
    auto request = chart.request;
    if (request.cancelled && request.cancelled()) return false;
    auto &result = next.charts.at(chart.id);
    const auto old = cache.charts.find(chart.id);
    const bool same = old != cache.charts.end() && old->second.source == chart.source &&
                      old->second.neighbour == chart.neighbour;
    if (same) result = old->second;
    result.source = chart.source;
    result.neighbour = chart.neighbour;
    const bool dirty = !same || changed.count(chart.source) ||
                       (!chart.neighbour.empty() && changed.count(chart.neighbour));
    bool needed = dirty, active = false;
    for (size_t i = 0; i < request.revisions.size(); ++i) {
      auto &stamp = request.revisions[i];
      const auto &prior = result.batch.images[i];
      if (stamp) {
        active = true;
        if (dirty) stamp = revision;
        else if (prior && stamp < prior->revision) stamp = prior->revision;
        if (stamp > revision) return false;
      }
      if (stamp != (prior ? prior->revision : 0) || (prior && prior->size != request.size)) needed = true;
    }
    if (!active || (needed && !render(*chart.slot, request, result.batch))) return false;
    if (request.cancelled && request.cancelled()) return false;
  }
  output = std::move(next);
  return true;
}

inline bool commit_charts(BakeCache &live, BakeCache &&staged, const EffectRevision &wanted,
                          EffectAction current) {
  if (current != EffectAction::Bake || staged.charts.empty() ||
      !(staged.ticket == wanted) || wanted.source_revision <= live.ticket.source_revision ||
      (live.ticket.binding_generation && live.ticket.binding_generation != wanted.binding_generation)) return false;
  live = std::move(staged);
  return true;
}

inline bool bake_changes(const BakeCache &cache, const std::vector<BakeChart> &charts,
                         const EffectRevision &ticket, BakeCache &staged) {
  return stage_charts(cache, charts, {ticket.material_id}, ticket, staged, ll125::bake_textures);
}

}  // namespace bl::artist126::material
