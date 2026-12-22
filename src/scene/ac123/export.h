// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../export.h"
#include "model.h"

namespace bl { class GameObject; }

namespace bl::ac123 {

// Capture on the editor thread. source and dependencies describe the mesh being
// exported, apply_modifiers describes the fit. Resolve inherited flags first.
struct ExportSnapshot {
  Compound compound;
  uint64_t source = 0;
  std::string dependencies;
  bool apply_modifiers = true;
  std::string name;
};

struct ExportBatch {
  std::vector<ExportItem> items;
  std::vector<std::shared_ptr<Mesh>> meshes;
};

// True also for stale cc2, so callers never fall through to a legacy shape.
bool attach_export(const GameObject &owner, const std::string &name, ExportItem &item);
bool export_bounds_match(const Part &authored, const Part &decoded, const Mat4 &world);
// Returns an empty diagnostic on success. Output changes only on success.
std::string prepare_export(const std::vector<ExportItem> &items, const ExportOptions &options, ExportBatch &output);

}  // namespace bl::ac123
