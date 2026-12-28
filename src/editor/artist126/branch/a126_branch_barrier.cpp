// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_branch_barrier.h"

#include <utility>

namespace bl::artist126::branch {

Ticket Barrier::epoch() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return epoch_;
}

bool Barrier::allows(Ticket ticket) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_ == State::Live && ticket == epoch_;
}

Ticket Barrier::begin() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != State::Live) return 0;
  if (++epoch_ == 0) ++epoch_;
  state_ = State::Draining;
  return epoch_;
}

bool Barrier::advance(Ticket ticket, State from, State to) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (ticket != epoch_ || state_ != from) return false;
  if (to == State::Live) {
    // Jobs prepared while paused must never run after resuming.
    if (++epoch_ == 0) ++epoch_;
    delta_ = {};
  }
  state_ = to;
  return true;
}

bool Barrier::drained(Ticket ticket) {
  return advance(ticket, State::Draining, State::Checkout);
}

bool Barrier::ready(Ticket ticket, AssetDelta delta) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (ticket != epoch_ || state_ != State::Checkout) return false;
  delta_ = std::make_shared<const AssetDelta>(std::move(delta));
  state_ = State::AwaitingSync;
  return true;
}

bool Barrier::fail(Ticket ticket) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (ticket != epoch_ || state_ == State::Live || state_ == State::Paused) return false;
  delta_ = {};
  state_ = State::Paused;
  return true;
}

bool Barrier::rollback(Ticket ticket, bool verified) {
  return verified && advance(ticket, State::Paused, State::Live);
}

bool Barrier::sync(Ticket ticket) {
  return advance(ticket, State::AwaitingSync, State::Live);
}

State Barrier::state() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_;
}

AssetDelta Barrier::preview() const {
  auto delta = preview_view();
  return delta ? *delta : AssetDelta{};
}

std::shared_ptr<const AssetDelta> Barrier::preview_view() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return delta_;
}

}  // namespace bl::artist126::branch
