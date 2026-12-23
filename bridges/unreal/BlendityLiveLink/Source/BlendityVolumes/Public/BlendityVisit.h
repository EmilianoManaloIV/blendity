// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>

namespace blendity_volume {
enum class Change { None, Enter, Stay, Exit, Cancel };

struct Trigger {
  bool enter = true, stay = false, exit = true, once = false;
  double cooldown = 0;
};

struct TriggerClock {
  double next = 0;
  bool fired = false;

  bool allow(const Trigger& policy, Change event, double now, bool listening) {
    if (event == Change::Enter) fired = false;
    if (!listening || !std::isfinite(now) || now < next || (policy.once && fired)) return false;
    if (!(event == Change::Enter ? policy.enter : event == Change::Stay ? policy.stay :
          event == Change::Exit && policy.exit)) return false;
    fired = true;
    next = now + policy.cooldown;
    return true;
  }
};
// Supply one maximum depth per actor over the completed physics step.
// Negative depth means no supporting overlap. Keep the last spatial value while fading out.
struct Visit {
  bool inside = false;
  float envelope = 0;
  float spatial = 0;
  float amount() const { return envelope * spatial; }

  Change advance(float depth, float weight, float distance, float transition, float dt,
                 bool restoring = false, bool cancelled = false) {
    const bool was = inside;
    if (cancelled || !std::isfinite(depth) || !std::isfinite(weight) ||
        !std::isfinite(distance) || !std::isfinite(transition) || !std::isfinite(dt)) {
      *this = {};
      return was ? Change::Cancel : Change::None;
    }
    inside = depth >= 0;
    const float step = transition > 0 ? std::max(0.f, dt) / transition : 1.f;
    envelope = std::clamp(envelope + (inside ? step : -step), 0.f, 1.f);
    if (!inside) return was ? Change::Exit : Change::None;
    spatial = std::clamp(weight, 0.f, 1.f) * (distance > 0 ? std::min(1.f, depth / distance) : 1.f);
    return was || restoring ? Change::Stay : Change::Enter;
  }
};
} // namespace blendity_volume
