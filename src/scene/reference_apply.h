// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/revision_journal.h"
#include "reference_geometry.h"
#include "scene.h"

#include <unordered_map>

namespace bl::reference_apply {

// Internal scene metadata. Never infer provenance from a name, mesh or material.
struct Marker : ComponentBase<Marker> {
  static constexpr const char *kName = "EngineReference";
  std::string placement;
  void reflect(Reflector &r) override { r.text("Placement", placement); }
};

bool is_reference(const GameObject &object);

// One per scene, on its transaction thread. Retain through disconnects and source reloads.
// After replacing the scene, load trusted checkpoints before admitting engine updates.
class References {
 public:
  explicit References(Scene &scene);
  References(const References &) = delete;
  References &operator=(const References &) = delete;

  GameObject *find(const std::string &placement) const;
  const RecoveryRecord *record(const std::string &placement) const;
  bool load(uint64_t object_id, const RecoveryRecord &checkpoint, bool deleted = false);

  // The adapter's content_id covers the operation, mesh identity, evaluated shape and matrix.
  RevisionResult apply(const ChangeRecord &change, const reference_geometry::Geometry &geometry);
  // Advance the same revision barrier when filtering changes visibility without replacing geometry.
  bool set_visible(const std::string &placement, uint64_t revision, bool visible);
  // Only after R6 confirmation. A local recovery never rewinds the source revision.
  RevisionResult confirm_deleted(const ChangeRecord &deletion, bool remove);
  bool detach(const std::string &placement, uint64_t deletion_revision);
  bool restore(const std::string &placement, uint64_t deletion_revision,
               const reference_geometry::Geometry &geometry);

 private:
  struct Binding {
    explicit Binding(const std::string &key) : journal(key) {}
    RevisionJournal journal;
    uint64_t id = 0;
    bool deleted = false;
  };
  Scene &scene_;
  std::unordered_map<std::string, Binding> bindings_;
  bool write(Binding &binding, const reference_geometry::Geometry &geometry);
  bool remove_object(Binding &binding, const std::string &placement);
  Binding *deletion_at(const std::string &placement, uint64_t revision);
};

}  // namespace bl::reference_apply
