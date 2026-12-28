// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_lighting_timing.h"

#include <algorithm>
#include <utility>

namespace bl::artist126::lighting {

std::optional<BakeTiming> parse_bake_timing(std::string_view value) {
  if (value == "smart") return BakeTiming::SmartAutomatic;
  if (value == "automatic") return BakeTiming::FullyAutomatic;
  if (value == "manual") return BakeTiming::Manual;
  return std::nullopt;
}

void BakeQueue::set_timing(BakeTiming timing) {
  if (timing_ == timing) return;
  timing_ = timing;
  offered_.reset();
  paused_ = false;
}

bool BakeQueue::mark_dirty(const DirtyLighting &change) {
  if (!valid_target(change.target) || !change.revision) return false;
  auto &seen = seen_[change.target];
  if (change.revision <= seen) return false;
  seen = change.revision;
  auto &slot = pending_[change.target];
  const auto cost = std::max(slot.cost, change.cost);
  slot = change;
  slot.cost = cost;
  if (active_) edited_while_running_ = true;
  offered_.reset();
  paused_ = false;
  return true;
}

std::optional<BakeOffer> BakeQueue::next(bool editing, bool bake_changes) {
  if (active_) return std::nullopt;
  if (bake_changes) paused_ = false;
  if (paused_ || (timing_ == BakeTiming::Manual && !bake_changes)) {
    if (editing && offered_ && offered_->cost != BakeCost::Cheap) offered_.reset();
    return std::nullopt;
  }

  BakeOffer offer;
  for (const auto &[target, change] : pending_) {
    if (editing && change.cost != BakeCost::Cheap) continue;
    offer.changes.push_back(change);
    offer.cost = std::max(offer.cost, change.cost);
  }
  if (offer.changes.empty()) {
    offered_.reset();
    return std::nullopt;
  }

  if (timing_ == BakeTiming::SmartAutomatic && offer.cost == BakeCost::FullScene) {
    // Resolve cheap updates independently while the full bake awaits approval.
    const bool cheap = std::any_of(offer.changes.begin(), offer.changes.end(), [](const DirtyLighting &change) {
      return change.cost == BakeCost::Cheap;
    });
    if (cheap) {
      offer.cost = BakeCost::Cheap;
      offer.changes.erase(std::remove_if(offer.changes.begin(), offer.changes.end(), [](const DirtyLighting &change) {
        return change.cost != BakeCost::Cheap;
      }), offer.changes.end());
    } else {
      offer.needs_approval = true;
    }
  }
  if (offered_ && offer.cost == offered_->cost && offer.needs_approval == offered_->needs_approval &&
      offer.changes.size() == offered_->changes.size())
    return offered_;
  if (last_ticket_ == UINT64_MAX) return std::nullopt;
  offer.ticket = ++last_ticket_;
  offered_ = std::move(offer);
  return offered_;
}

bool BakeQueue::start(uint64_t ticket, bool approved) {
  if (active_ || !offered_ || offered_->ticket != ticket || (offered_->needs_approval && !approved))
    return false;
  edited_while_running_ = false;
  active_ = std::move(offered_);
  offered_.reset();
  return true;
}

bool BakeQueue::cancel(uint64_t ticket) {
  if (active_ && active_->ticket == ticket) {
    active_.reset();
    paused_ = !edited_while_running_;
    return true;
  }
  if (offered_ && offered_->ticket == ticket) offered_.reset();
  else return false;
  paused_ = true;
  return true;
}

bool BakeQueue::current(const BakeOffer &offer) const {
  if (offer.cost == BakeCost::FullScene && pending_.size() != offer.changes.size()) return false;
  for (const auto &change : offer.changes) {
    const auto found = pending_.find(change.target);
    if (found == pending_.end() || found->second.revision != change.revision) return false;
  }
  return true;
}

bool BakeQueue::finish(uint64_t ticket, bool success) {
  if (!active_ || active_->ticket != ticket) return false;
  const bool landed = success && current(*active_);
  if (landed) {
    for (const auto &change : active_->changes)
      pending_.erase(change.target);
  } else if (!success) {
    // A backend error leaves dirty work for an explicit retry or the next edit.
    paused_ = !edited_while_running_;
  }
  active_.reset();
  return landed;
}

}  // namespace bl::artist126::lighting
