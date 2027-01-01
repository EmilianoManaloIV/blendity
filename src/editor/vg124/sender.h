// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/wire.h"
#include <unordered_map>
#include <unordered_set>

namespace bl { class Scene; }

namespace bl::vg124 {

// Shared across clients. Undo or loading another scene can reuse a revision.
class VolumeInputs {
 public:
  bool refresh(const Scene &scene);
  const std::unordered_set<Id> &active() const { return active_; }

 private:
  Model model_;
  ProfileCatalog profiles_;
  std::unordered_set<Id> owners_, active_;
};

struct VolumeUpdate {
  std::vector<std::string> lines;
  uint64_t sets = 0, retirements = 0, pending = 0;
};

class VolumeSender {
 public:
  void offer(const std::string &hello);
  bool offered() const { return offered_; }
  bool scene(Id identity);
  bool dirty() const { return dirty_ || !recreated_.empty(); }
  void collider(Id owner, const std::vector<std::string> &lines);
  // Replay the complete set after pairing, even for labels without active members.
  void replay_groups() { if (offered_) dirty_ = replay_ = true; }
  void recreate(Id owner) { if (offered_) recreated_.insert(owner); }
  VolumeUpdate update(const Model &model, const ProfileCatalog &profiles,
                      const std::unordered_set<Id> &active);

 private:
  struct Snapshot {
    Id source = 0;
    std::unordered_set<Id> triggers;
  };
  bool resolve(Member &member) const;
  std::string greeting_;
  Id scene_ = 0;
  bool offered_ = false, dirty_ = true, reset_ = false, replay_ = false;
  std::unordered_map<Id, Snapshot> snapshots_;
  std::unordered_set<Id> changed_, recreated_;
  std::map<Id, WireEvent> sent_;
};

} // namespace bl::vg124
