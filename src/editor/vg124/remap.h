// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../scene/vg124/model.h"
#include <unordered_map>

namespace bl {
class Scene;
class GameObject;

namespace vg124 {

// One synchronous edit. Capture before folding scales or removing any source.
class VolumeRemap {
 public:
  VolumeRemap(const Scene &scene, const std::vector<GameObject *> &roots);
  void apply(Scene &scene, GameObject &destination, bool bake = false) const;

 private:
  struct Frame { Mat4 world; bool active; };
  std::unordered_map<OwnerId, Frame> frames_;
};

// Called after confirmation, while the original pieces holder still exists.
void restore_baked_volumes(Scene &scene, GameObject &owner);

} // namespace vg124
} // namespace bl
