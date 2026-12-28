// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <limits>

#include "../../core/math.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bl {
class Editor;
class GameObject;
namespace ui { class Context; struct Layout; }
namespace ac123 {
struct Part;
struct Diagnostic;
std::string fit_advice(const Diagnostic &diagnostic);
bool edit_part(ui::Context &, ui::Layout &, Part &);

// Transient controls. Never put these in the fit key or serialized options.
struct InspectorTools {
  bool route = false, parts = false, regions = false, limits = false;
  Vec3 start{0, 0, -1}, end{0, 0, 1};
  Vec3 low{-0.5f, -0.5f, -0.5f}, high{0.5f, 0.5f, 0.5f};
  int axis = 0, other = 2, face = 1;
  float snap = 0;
  std::optional<std::string> invalid_missed, invalid_excess;
};

struct InspectorOptions {
  int preset = 0, limit = std::numeric_limits<int>::max();
  float padding = 0, radius = 0.3f, height = 1.8f;
  double max_missed = 0.02, max_excess = 0.01;
  bool advanced = false, failures_only = false;
  InspectorTools tools;
  int stair_choice = 0;
  uint64_t choice_owner = 0;
  int saved_choice = 0;
};

void choose_preset(InspectorOptions &options, int preset);
std::string inspector_problem(const InspectorOptions &options);
std::string applied_label(bool saved, int active_parts);
// Explicit check of an enabled cc2, outside the per-frame draw path.
std::string checked_geometry_label(const GameObject &owner);
bool draw_settings(ui::Context &u, ui::Layout &lay, InspectorOptions &options);
void draw_batch_inspector(Editor &, ui::Context &, ui::Layout &, const std::vector<GameObject *> &);
void draw_inspector(Editor &editor, ui::Context &u, ui::Layout &lay, uint64_t owner, int &index);
}  // namespace ac123
}  // namespace bl
