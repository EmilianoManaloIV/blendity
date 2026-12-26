// SPDX-License-Identifier: GPL-2.0-or-later

#include "a126_physics_timing.h"

namespace bl::artist126::physics {

namespace {

bool inactive(CollisionShape shape) {
  return shape == CollisionShape::Absent || shape == CollisionShape::Disabled;
}

bool during_edit(CollisionSource source) {
  return source == CollisionSource::Simplified || source == CollisionSource::AccurateDrag;
}

}  // namespace

CollisionActions CollisionTimingState::update(const CollisionUpdate &input) {
  CollisionActions actions;
  if (!input.revision || input.revision < revision_) return actions;

  const bool newer = input.revision > revision_;
  const bool was_inactive = inactive(shape_);
  const bool is_inactive = inactive(input.shape);
  if (is_inactive) {
    actions.clear = !revision_ || !was_inactive;
    actions.cancel_fit = pending_.has_value();
    pending_.reset();
    revision_ = input.revision;
    shape_ = input.shape;
    dirty_ = editing_ = false;
    return actions;
  }

  // A retirement wins over any equal-revision edit or delayed worker result.
  if (!newer && (was_inactive || input.shape != shape_ || input.timing != timing_ ||
                 input.source < source_ || source_ == CollisionSource::Cancelled))
    return actions;

  if (newer || input.source == CollisionSource::Cancelled) {
    actions.cancel_fit = pending_.has_value();
    pending_.reset();
  }
  if (newer) {
    revision_ = input.revision;
    seen_geometry_ = moved_ = failed_ = regenerated_ = false;
    if (was_inactive || input.shape != shape_) dirty_ = editing_ = false;
  }
  timing_ = input.timing;
  shape_ = input.shape;
  source_ = input.source;

  actions.move = input.pose_changed && !moved_;
  moved_ = moved_ || actions.move;

  if (source_ == CollisionSource::Cancelled) {
    if (editing_) dirty_ = dirty_before_edit_;
    editing_ = false;
    return actions;
  }
  if (during_edit(source_) && !editing_) dirty_before_edit_ = dirty_;
  editing_ = during_edit(source_);

  if (shape_ == CollisionShape::AuthoredPrimitive) return actions;
  if (input.geometry_changed && !seen_geometry_) dirty_ = seen_geometry_ = true;
  if (source_ == CollisionSource::Simplified || pending_) return actions;

  const bool regenerate = input.regenerate && (!regenerated_ || failed_);
  if (!regenerate && (!dirty_ || timing_ == CollisionTiming::Manual ||
                      (failed_ && !input.retry))) return actions;
  if (shape_ == CollisionShape::Complex && timing_ == CollisionTiming::Adaptive && editing_ &&
      !regenerate) return actions;

  failed_ = false;
  regenerated_ = regenerated_ || regenerate;
  const auto kind = shape_ == CollisionShape::Complex ? CollisionFit::PreviewComplex :
                                                       CollisionFit::ResizePrimitive;
  pending_ = CollisionFitRequest{revision_, ++ticket_, kind};
  actions.fit = pending_;
  return actions;
}

bool CollisionTimingState::is_current(const CollisionFitRequest &request) const {
  return pending_ && request.revision == pending_->revision && request.ticket == pending_->ticket &&
         request.kind == pending_->kind;
}

bool CollisionTimingState::finish(const CollisionFitRequest &request, bool success) {
  if (!is_current(request)) return false;
  pending_.reset();
  failed_ = !success;
  if (success) dirty_ = false;
  return true;
}

}  // namespace bl::artist126::physics
