// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "model.h"
#include "../blockout.h"

namespace bl { class Scene; }

namespace bl::vg124 {
struct SourcePiece {
  OwnerId owner = 0;  // Blockout root, also the sensor owner
  Id source = 0;      // authored piece object
  std::vector<Id> path;
  Mat4 world;         // owner to world, multiply by piece.to_blockout
  blockout::Piece piece;
  int opening = 0;    // 1 door, 2 window
  int style = 0;
  float door_open = 0;
  Id revision = 0;
};

struct SourceMesh {
  OwnerId owner = 0;
  std::vector<Id> path;
  Mat4 world;
  std::shared_ptr<const Mesh> mesh;
  Id revision = 0;
  bool baked = false;
};

struct SourceSnapshot {
  std::vector<Id> selection;
  std::vector<SourcePiece> pieces;
  std::vector<SourceMesh> meshes;
  Id revision = 0;
  std::string error;
  explicit operator bool() const { return revision != 0 && error.empty(); }
};

// Scene thread only. Hand the completed value to workers as const.
SourceSnapshot capture_sources(const Scene &scene, const std::vector<Id> &selection,
                               const std::atomic<bool> *cancel = nullptr);
bool sources_current(const Scene &scene, const SourceSnapshot &snapshot);
}  // namespace bl::vg124
