// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_transport_queue.h"

#include <array>
#include <limits>

namespace bl::artist126::transport {

enum class Profile { Balanced, Maximum, Efficient, Custom };

struct Budget {
  uint32_t preview_interval_ms = 50;
  size_t queue_bytes = 64u << 20;
  size_t preview_bytes = 4u << 20;
  size_t geometry_faces = 8192;
  size_t texture_edge = 256;
};

struct Sample {
  double frame_ms = 0.0;
  size_t backlog_bytes = 0;
  size_t available_bytes = std::numeric_limits<size_t>::max();
};

struct Adjustment {
  Budget budget;
  bool changed;
  const char *reason;
};

// Call update with real samples on the scheduler owner. Publish changed
// budgets to Queue::set_byte_budget and log the reason once per change.
// Preview pacing never gates a deletion or an accurate release snapshot.
class Adaptive {
 public:
  void configure(Profile profile, Budget custom = {});
  Adjustment update(Sample sample);
  const Budget &budget() const { return budget_; }
  bool allow_preview(Stream stream, uint64_t now_ms, size_t bytes) const;
  void note_preview(Stream stream, uint64_t now_ms);

 private:
  struct Clock {
    uint64_t last_ms = 0;
    bool started = false;
  };
  Budget base_, budget_;
  unsigned pressure_ = 0, stable_samples_ = 0;
  std::array<Clock, 2> clocks_{};
};

}  // namespace bl::artist126::transport
