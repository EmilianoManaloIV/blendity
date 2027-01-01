// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "reference_apply.h"
#include "reference_inventory.h"
#include "../core/project_settings.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace bl::reference_recovery {

enum class State { Missing, Review, Recoverable };
struct Entry {
  std::string placement;
  uint64_t revision = 0;  // Deletion watermark, also guards stale UI actions.
  State state = State::Missing;
  uint64_t expires = 0;  // Unix seconds, zero for retained objects.
};

// Supply a private, writable cache directory per project and scene. One writer on
// the scene transaction thread. Load the R4 bindings before listing or restoring.
class Store {
 public:
  Store(reference_apply::References &refs, const std::string &directory);

  // Pass the original R2 geometry and change from the same successful R4 update.
  bool confirm(reference_inventory::Result evidence, const ChangeRecord &source,
               const reference_geometry::Geometry &geometry, uint64_t deletion_revision,
               const project_settings::Store &settings, uint64_t now);
  bool list(uint64_t now, std::vector<Entry> &entries) const;
  std::optional<uint64_t> bytes(const Entry &entry) const;
  bool keep(const Entry &review);
  bool remove(const Entry &entry, const project_settings::Store &settings, uint64_t now);
  bool restore(const Entry &entry, uint64_t now);
  // Detached scene only. Preserve the original scene's recoverable cache entry.
  bool restore_copy(const Entry &entry, uint64_t now);
  // Scene save/undo owns the selected state. A detached copy is immutable until expiry.
  bool load(const Entry &entry, const std::string &mesh);
  const Entry *checkpoint(const std::string &placement) const;
  bool changed() const { return changed_; }
  // The closed-scene host verifies the exact immutable file used by restore.
  const std::string &restored_file() const { return restored_file_; }
  // Pass false for live or scratch scenes. A newer unsaved revision cannot retire a saved copy.
  bool expire(uint64_t now, bool published = true);

 private:
  reference_apply::References &refs_;
  std::string directory_, restored_file_;
  struct Selection { Entry entry; std::string mesh; };
  std::map<std::string, Selection> selections_;
  bool changed_ = false;
  bool matches(const Entry &entry) const;
};

}  // namespace bl::reference_recovery
