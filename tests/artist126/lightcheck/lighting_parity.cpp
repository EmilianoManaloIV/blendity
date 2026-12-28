// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone CPU probe for parity.py. Run against the production lighting sources.
#include "a126_lighting_policy.h"
#include "a126_lighting_timing.h"

#include <iostream>
#include <stdexcept>

using namespace bl::artist126::lighting;

namespace {

const char *status_name(PolicyStatus status) {
  switch (status) {
    case PolicyStatus::Unsupported: return "Unsupported";
    case PolicyStatus::Transfer: return "Transfer";
    case PolicyStatus::Rebuild: return "Rebuild";
    case PolicyStatus::NeedsSourceBake: return "NeedsSourceBake";
    case PolicyStatus::NeedsLocalBake: return "NeedsLocalBake";
    case PolicyStatus::PackageMissing: return "PackageMissing";
    case PolicyStatus::LocalOverride: return "LocalOverride";
    case PolicyStatus::Native: break;
  }
  throw std::runtime_error("Unexpected lighting policy status");
}

void policies() {
  for (auto project : {"hybrid", "blendity", "engine"}) {
    for (auto object : {"inherit", "hybrid", "blendity", "engine"}) {
      for (int mask = 0; mask < 32; ++mask) {
        const Support support{bool(mask & 1), bool(mask & 2), bool(mask & 4),
                              bool(mask & 8), bool(mask & 16)};
        const auto decision = resolve(parse_policy(project).value(), parse_policy(object), support);
        std::cout << "policy " << project << ' ' << object << ' ' << mask << ' '
                  << status_name(decision.status) << ' ' << decision.create_native << ' '
                  << decision.transfer << ' ' << decision.rebuild << '\n';
      }
    }
  }
}

const char *poll(BakeQueue &queue, bool editing, bool explicit_bake = false) {
  const auto offer = queue.next(editing, explicit_bake);
  if (!offer) {
    if (!queue.dirty()) throw std::runtime_error("Pending work was lost");
    return "deferred";
  }
  if (offer->needs_approval) {
    if (queue.start(offer->ticket) || !queue.cancel(offer->ticket) ||
        !queue.dirty() || queue.next(false))
      throw std::runtime_error("Cancellation did not retain pending work");
    return "prompted";
  }
  if (!queue.start(offer->ticket) || !queue.finish(offer->ticket, true) || queue.dirty())
    throw std::runtime_error("Work did not finish");
  return offer->cost == BakeCost::Cheap ? "updated" : "rebuilt";
}

void schedules() {
  const LightingTarget target{"project", "branch", "scene", "object", "light"};
  for (auto timing : {"smart", "automatic", "manual"}) {
    BakeQueue queue;
    queue.set_timing(parse_bake_timing(timing).value());
    if (!queue.mark_dirty({target, 1, BakeCost::Cheap})) throw std::runtime_error("Cheap edit");
    const auto cheap = poll(queue, true);
    if (!queue.mark_dirty({target, 2, BakeCost::Affected})) throw std::runtime_error("Affected edit");
    const auto affected = poll(queue, true);
    const auto released = poll(queue, false);
    if (!queue.mark_dirty({target, 3, BakeCost::FullScene})) throw std::runtime_error("Full edit");
    const auto full_drag = poll(queue, true);
    const auto full = poll(queue, false);
    std::cout << "timing " << timing << ' ' << cheap << ' ' << affected << ' ' << released
              << ' ' << full_drag << ' ' << full;
    if (queue.next(false, true)) std::cout << ' ' << poll(queue, false, true);
    std::cout << '\n';
  }
}

}  // namespace

int main() {
  policies();
  schedules();
}
