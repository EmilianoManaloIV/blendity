// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "blockout.h"
#include "material.h"

namespace bl {
class Scene;
class GameObject;

namespace blockout_reapply {

enum class Result { Unavailable, Applied, Conflict };

// Lives with the source's BlockoutState. Undo shares immutable inputs by mesh copy-on-write.
class Session {
 public:
  bool capture(const Scene &scene, const GameObject &member);  // once, at conversion
  Result refresh(const Scene &scene, const GameObject &member);  // after a successful landing
  const std::string &reason() const { return reason_; }
  const Mesh *candidate() const { return pending_.get(); }
  bool approve(const Scene &scene, const GameObject &member);
  void cancel();

 private:
  uint64_t source_ = 0, artist_ = 0;
  uint64_t base_version_ = 0, base_deform_ = 0;
  // A source slot may no longer have the same index after a replacement.
  std::vector<MaterialPtr> original_slots_, preview_slots_, artist_slots_;
  std::vector<int32_t> artist_index_;
  MeshPtr baseline_, pending_, edited_;
  std::shared_ptr<const blockout::Faces> origins_;
  uint64_t version_ = 0, deform_ = 0, hash_ = 0;
  uint64_t pending_version_ = 0, pending_deform_ = 0;
  std::string reason_;
};

}  // namespace blockout_reapply
}  // namespace bl
