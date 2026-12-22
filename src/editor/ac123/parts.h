// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ac123/api.h"

#include <functional>

namespace bl::ac123 {

enum class PartAction {
  Move, Rotate, Resize, Add, Delete, Split, Merge, Lock, Unlock, Protect, ToggleFace
};
struct PartEdit {
  PartAction action = PartAction::Move;
  Vec3 value, corner;  // Move delta, resize dimensions, or Protect corners in owner space.
  // Resize uses full box lengths, sphere radius X, capsule radius X and total height Y,
  // or positive hull scale factors. Rotate uses radians about an owner axis.
  int axis = 0;  // X, Y, Z. Local for Split and Merge.
  float radians = 0, snap = 0;  // Zero disables snapping.
  uint64_t other = 0;  // Merge partner or stable face ID.
  Part added;  // Add allocates its own ID.
};

struct PartState {
  Compound compound;
  std::vector<Part> protected_volumes;
  std::vector<uint64_t> excluded_faces;
  uint64_t selected = 0;
};

// One gesture. Advance the request on every scene edit (including Undo).
class PartTools {
 public:
  explicit PartTools(const FitInput &input);
  PartTools(const PartTools &) = delete;
  PartTools &operator=(const PartTools &) = delete;
  bool select(uint64_t id);
  bool preview(const PartEdit &edit);
  const PartState &result() const { return ready_ ? next_ : start_; }
  void cancel();
  // Synchronously validate openings and install with one scene Undo in the callback.
  bool commit(const RequestToken &current, const std::function<bool(const PartState &)> &install);

 private:
  PartState start_, next_;
  RequestToken token_;
  std::vector<uint64_t> faces_;
  uint64_t allocation_floor_ = 0;
  int limit_ = 0;
  bool active_ = false, ready_ = false;
};

enum class ConstraintKind { ProtectedBox, ExcludedFace };
using ConstraintLine = std::function<void(ConstraintKind, uint64_t, Vec3, Vec3)>;
// False if any constraint cannot be represented. Never draw a substitute shape.
bool draw_part_constraints(const FitInput &input, const PartState &state, const ConstraintLine &line);
}  // namespace bl::ac123
