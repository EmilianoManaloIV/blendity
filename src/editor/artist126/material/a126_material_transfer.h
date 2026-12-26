// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_material_bake.h"
#include "a126_material_maps.h"

#include <future>

namespace bl::artist126::material {

// Per sender material. A new source, policy or peer set detaches old work.
// Task destruction never waits for a receiver or a worker thread.
struct Transfer {
  EffectRevision ticket, approved;
  std::string peers, preference;
  uint64_t hash = 0;
  bool asking = false, cancelled = false;
  int texture = 0;
  uint64_t attempt = 0;
  MapSlot<std::string> images;
  std::future<std::string> pending;

  EffectDecision refresh(const Material &source, const std::string &identity, uint64_t source_hash,
                         const std::string &policy, const std::string &sessions) {
    if (!ticket.source_revision || ticket.material_id != identity || hash != source_hash ||
        preference != policy || peers != sessions) {
      if (peers != sessions) ++ticket.binding_generation;
      if (ticket.material_id != identity) images = {};
      ticket.material_id = identity;
      ++ticket.source_revision;
      hash = source_hash;
      preference = policy;
      peers = sessions;
      asking = cancelled = false;
      texture = 0;
      attempt = 0;
      pending = {};
    }
    auto decision = decide_effects(source, !sessions.empty(), preference, ticket, &approved);
    if (cancelled) decision.action = EffectAction::KeepPrevious;
    asking = decision.action == EffectAction::Ask;
    return decision;
  }

  bool answer(const EffectRevision &shown, bool accept) {
    if (!asking || !(shown == ticket)) return false;
    asking = false;
    cancelled = !accept;
    if (accept) approved = ticket;
    return true;
  }

  MapRequest request() const {
    return {ticket.material_id, ticket.material_id, "base", "generated:uv", ticket.source_revision, false, attempt};
  }

  template<class Enqueue, class Encode>
  bool start(const Material &source, Enqueue enqueue, Encode encode) {
    // Point-dependent effects require evaluated geometry. Do not flatten them
    // onto an arbitrary plane or strip transforms from unrelated channels.
    if (pending.valid() || texture || !source.procedural || source.mapping || source.axis_mode ||
        source.wrap || source.vertex_color || !source.metallic_map.empty() ||
        !source.roughness_map.empty() || !source.normal_map.empty() || !source.emission_map.empty() ||
        decide_effects(source, !peers.empty(), preference, ticket, &approved).action != EffectAction::Bake ||
        cancelled || attempt >= 3) return false;
    auto frozen = std::make_shared<ll125::TextureSlot>();
    auto copy = source;
    copy.freeze_textures();
    if (!ll125::extract_slot(copy, copy.textures(), {}, *frozen)) return false;
    if (!images.request(request())) return false;
    auto task = std::make_shared<std::packaged_task<std::string()>>([frozen, revision = ticket, encode] {
      ll125::TextureBake job;
      job.size = 256;
      job.revisions[0] = revision.source_revision;
      BakeCache staged;
      BakeChart chart{"uv", revision.material_id, {}, frozen, job, true};
      if (!bake_changes({}, {chart}, revision, staged)) return std::string{};
      return encode(*staged.charts.at("uv").batch.images[0]);
    });
    pending = task->get_future();
    enqueue([task] { (*task)(); });
    return true;
  }

  bool finish() {
    if (!pending.valid() || pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    std::string bytes;
    try { bytes = pending.get(); }
    catch (const std::exception &) { bytes.clear(); }
    const bool ok = images.deliver(request(), bytes.empty() ? nullptr : std::make_shared<std::string>(std::move(bytes)));
    if (!ok) ++attempt;
    return ok;
  }
};

}  // namespace bl::artist126::material
