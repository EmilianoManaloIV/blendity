// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_transport_profile.h"

#include <algorithm>
#include <cmath>

namespace bl::artist126::transport {
namespace {

Budget preset(Profile profile, Budget custom) {
  constexpr size_t mib = 1u << 20;
  switch (profile) {
    case Profile::Maximum: return {16, 128 * mib, 12 * mib, 32768, 512};
    case Profile::Efficient: return {100, 24 * mib, mib, 3072, 128};
    case Profile::Custom:
      custom.preview_interval_ms = std::clamp(custom.preview_interval_ms, 8u, 1000u);
      custom.queue_bytes = std::clamp(custom.queue_bytes, size_t{64u << 10}, 256 * mib);
      custom.preview_bytes = std::min(custom.preview_bytes, custom.queue_bytes);
      custom.geometry_faces = std::min(custom.geometry_faces, size_t{131072});
      custom.texture_edge = std::min(custom.texture_edge, size_t{1024});
      return custom;
    case Profile::Balanced: return {};
  }
  return {};
}

Budget scaled(const Budget &base, unsigned pressure) {
  const unsigned scale = 1u << pressure;
  return {std::min(base.preview_interval_ms * scale, 1000u), base.queue_bytes / scale,
          base.preview_bytes / scale, base.geometry_faces / scale, base.texture_edge / scale};
}

size_t clock_index(Stream stream) {
  return stream == Stream::Mesh ? 0 : 1;
}

}  // namespace

void Adaptive::configure(Profile profile, Budget custom) {
  base_ = preset(profile, custom);
  budget_ = base_;
  pressure_ = stable_samples_ = 0;
  clocks_ = {};
}

Adjustment Adaptive::update(Sample sample) {
  if (!std::isfinite(sample.frame_ms) || sample.frame_ms < 0) {
    return {budget_, false, "invalid frame sample"};
  }

  const bool low_memory = sample.available_bytes < budget_.queue_bytes * 2;
  const bool heavy_frame = sample.frame_ms > 33.0;
  const bool high_backlog = sample.backlog_bytes >= budget_.queue_bytes - budget_.queue_bytes / 4;
  const char *reason = "within current limits";
  const unsigned previous = pressure_;

  if (low_memory || heavy_frame || high_backlog) {
    stable_samples_ = 0;
    pressure_ = std::min(pressure_ + 1, 3u);
    if (low_memory) reason = "available memory below two queue budgets";
    else if (heavy_frame) reason = "editor frame over 33 ms";
    else reason = "receiver backlog at least three quarters of budget";
  } else if (pressure_ && sample.frame_ms <= 25.0 && sample.backlog_bytes <= budget_.queue_bytes / 4 &&
             sample.available_bytes >= budget_.queue_bytes * 4) {
    if (++stable_samples_ == 8) {
      --pressure_;
      stable_samples_ = 0;
      reason = "editor frames, memory and backlog stable for eight samples";
    }
  } else {
    stable_samples_ = 0;
  }

  if (pressure_ == previous) return {budget_, false, reason};
  budget_ = scaled(base_, pressure_);
  return {budget_, true, reason};
}

bool Adaptive::allow_preview(Stream stream, uint64_t now_ms, size_t bytes) const {
  if (!budget_.preview_bytes || bytes > budget_.preview_bytes) return false;
  const Clock &clock = clocks_[clock_index(stream)];
  return !clock.started || (now_ms >= clock.last_ms && now_ms - clock.last_ms >= budget_.preview_interval_ms);
}

void Adaptive::note_preview(Stream stream, uint64_t now_ms) {
  Clock &clock = clocks_[clock_index(stream)];
  if (!clock.started || now_ms >= clock.last_ms) clock = {now_ms, true};
}

}  // namespace bl::artist126::transport
