// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"
#include <cstddef>
#include <functional>

namespace bl {
struct Mesh;
namespace vg124 {

struct InferenceBox {
  Vec3 lo, hi;
};

enum class InferenceState { Inferred, Uncertain, Unresolved, Cancelled };

struct InferenceRequest {
  OwnerId owner = 0;
  Id revision = 0;
  Vec3 seed{};
  int face = -1;  // Optional surface seed, directed along the face normal.
  // Owner-local rectangles with one zero extent and opposing edges supported by mesh faces.
  std::vector<InferenceBox> cuts;
  std::size_t max_cells = 250000;
  std::function<bool()> cancelled;
};

struct InferenceResult {
  OwnerId owner = 0;
  Id revision = 0;
  InferenceState state = InferenceState::Unresolved;
  std::vector<InferenceBox> boxes;
  std::string reason;
};

// One immutable mesh snapshot per call. Recheck revision before applying inferred boxes.
// Touching split-vertex shells may be uncertain if indexed closed components cannot be identified.
InferenceResult infer_region(const Mesh &mesh, const InferenceRequest &request);

} // namespace vg124
} // namespace bl
