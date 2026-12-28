// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../core/core.h"
#include "../assets/a126_assets_service.h"
#include "../capabilities/a126_capabilities_exchange.h"
#include "../deletion/a126_deletion_policy.h"

namespace bl::artist126::recoverywire {

// Native adapter only. current checks trusted project, branch ticket, revision
// provider, inventory epoch and affected features. Repeat inside native commits
// and invalidate currentEpoch on revocation. No re-entry from callbacks.
struct Manifest {
  int client = -1;
  ll125::Binding binding;
  assets::Sync inventory;
  std::weak_ptr<const assets::Dispatch> storage;
  std::function<bool()> current;
  std::function<std::optional<deletion::RemovalEvidence>()> query;
  deletion::DestinationCommit commit;

  template<class Peers>
  bool accepts(const Peers &peers, std::string_view scene, const std::string &app) const {
    auto handle = storage.lock();
    if (!handle || !handle->enqueue || handle->endpoint.expired() || !inventory.complete ||
        inventory.project.empty() || inventory.branch.empty() || inventory.destination.empty() ||
        !inventory.epoch || inventory.epoch != handle->epoch || scene.empty() ||
        binding.scene != scene || !current || !current()) return false;
    // A card selects an app, not a session. Even distinct peer IDs under
    // that card are ambiguous. Never silently bind to the latest receipt.
    const auto selected = to_lower(app);
    if (selected.empty()) return false;
    bool found = false;
    for (const auto &peer : peers) {
      const bool same_app = to_lower(peer.app.substr(0, peer.app.find(' '))) == selected;
      if (!same_app && peer.binding.peer != binding.peer) continue;
      if (!same_app || peer.binding.peer != binding.peer) return false;
      if (found || peer.client != client || peer.paused || !peer.transport || !peer.persistent ||
          !capabilities::preflight(peer.offer, peer.binding, binding,
                                   {capabilities::Feature::Recovery}).supported) return false;
      found = true;
    }
    return found;
  }

  std::optional<deletion::RemovalEvidence> removal() const {
    if (!query || !commit || !current || !current()) return {};
    auto event = query();
    if (!event || event->key.project != inventory.project || event->key.branch != inventory.branch ||
        event->key.destination != inventory.destination || event->key.scene != binding.scene) return {};
    return event;
  }

  // A per-selection handle lets queued work expire on deselection. Only the
  // serialized worker may inspect the actual storage catalog and receipt.
  std::shared_ptr<const assets::Dispatch> dispatch(assets::Output refused) const {
    auto handle = storage.lock();
    if (!handle || !handle->enqueue || !refused) return {};
    auto guarded = std::make_shared<assets::Dispatch>(*handle);
    guarded->enqueue = [weak = storage, expected = inventory, refused = std::move(refused)](std::function<void()> job) {
      auto live = weak.lock();
      return live && live->enqueue([weak, expected, refused, job = std::move(job)] {
        auto handle = weak.lock();
        auto endpoint = handle ? handle->endpoint.lock() : nullptr;
        if (endpoint && assets::matches_sync(endpoint->catalog, expected, handle->epoch) &&
            assets::matches_sync(endpoint->catalog, endpoint->receipt, handle->epoch)) job();
        else refused("Recovery destination changed. Wait for a complete sync.");
      });
    };
    return guarded;
  }
};

}  // namespace bl::artist126::recoverywire
