// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "api.h"

namespace bl::ac123 {

enum class InputIssue { None, Open, Degenerate, Invalid, Ambiguous, Intersection, Budget, Cancelled };

struct InputShell {
  std::vector<uint32_t> faces;
  bool watertight = false, thin = false;
  size_t depth = 0, holes = 0, boundaries = 0;
};

struct InputAnalysis {
  InputIssue issue = InputIssue::Invalid;
  std::vector<InputShell> shells;
  bool solid() const { return issue == InputIssue::None && !shells.empty(); }
};

// Depth counts enclosing closed surfaces (odd means cavity). Open surfaces have no interior.
// Thin means a sheet or a closed surface with 2 * volume / area <= 1 mm.
InputAnalysis analyze_input(const FitInput &input, const Cancellation &cancel = {});
}  // namespace bl::ac123
