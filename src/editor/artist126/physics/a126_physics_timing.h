// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <optional>

namespace bl::artist126::physics {

enum class CollisionTiming { Adaptive, Continuous, Manual };
enum class CollisionSource { Simplified, AccurateDrag, AccurateFinal, Cancelled };
enum class CollisionShape { Absent, Disabled, Primitive, Complex, AuthoredPrimitive };
enum class CollisionFit { ResizePrimitive, PreviewComplex };

struct CollisionUpdate {
  uint64_t revision = 0;
  CollisionTiming timing = CollisionTiming::Adaptive;
  CollisionShape shape = CollisionShape::Absent;
  CollisionSource source = CollisionSource::Simplified;
  bool pose_changed = false;
  bool geometry_changed = false;
  bool regenerate = false;
  bool retry = false;
};

struct CollisionFitRequest {
  uint64_t revision;
  uint64_t ticket;
  CollisionFit kind;
};

struct CollisionActions {
  bool clear = false;
  bool move = false;
  bool cancel_fit = false;
  std::optional<CollisionFitRequest> fit;
};

// One state per identity-validated owner generation and component. Reset it and
// invalidate outstanding work on a generation or document change. The caller
// advances the revision for changed samples, poses, component state and timing.
class CollisionTimingState {
public:
  CollisionActions update(const CollisionUpdate &input);
  bool stale() const { return dirty_ && timing_ == CollisionTiming::Manual; }
  bool is_current(const CollisionFitRequest &request) const;

  // For a compound, report success when the candidate is applied. Keep it
  // current while the detached preview is open so it can be invalidated.
  bool finish(const CollisionFitRequest &request, bool success);

private:
  uint64_t revision_ = 0, ticket_ = 0;
  CollisionTiming timing_ = CollisionTiming::Adaptive;
  CollisionShape shape_ = CollisionShape::Absent;
  CollisionSource source_ = CollisionSource::Simplified;
  std::optional<CollisionFitRequest> pending_;
  bool dirty_ = false, seen_geometry_ = false, moved_ = false;
  bool editing_ = false, dirty_before_edit_ = false;
  bool failed_ = false, regenerated_ = false;
};

}  // namespace bl::artist126::physics
