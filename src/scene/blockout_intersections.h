// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bl {
class Scene;
class GameObject;

enum class BlockoutJoinChoice { Keep, Consolidate, Remove, Doorway, Arch };
struct BlockoutIntersection {
  uint64_t first = 0, second = 0;  // piece IDs, negative then positive side of the wall
  int axis = 0;                     // world X (0) or Z (2)
  float plane = 0, across = 0, bottom = 0, span = 0, clearance = 0, depth = 0;
  std::string warning;             // nonempty means Keep only
  std::string first_material, second_material;
  // Retain the source values separately from editable material choices.
  std::string source_first, source_second;
  float first_wall = 0, second_wall = 0, gap = 0;
  BlockoutJoinChoice choice = BlockoutJoinChoice::Keep;
  float width = 0.9f, head = 2.1f, offset = 0, rise = 0.45f;
};
struct BlockoutJoinInput;
struct BlockoutJoinPreview {
  std::shared_ptr<const BlockoutJoinInput> input;
  std::shared_ptr<const std::vector<BlockoutIntersection>> original;
  std::vector<uint64_t> selected, parents, owners;
  std::vector<BlockoutIntersection> walls;
};
// Capture and validate on the editor thread. Only build reads the detached input on a worker.
bool blockout_preview_capture(const Scene &, const std::vector<uint64_t> &, BlockoutJoinPreview &, std::string &);
bool blockout_preview_build(BlockoutJoinPreview &, std::string &);
bool blockout_preview_current(const Scene &, const BlockoutJoinPreview &, std::string &);
bool blockout_preview_intersections(const Scene &scene, const std::vector<uint64_t> &selected,
                                    BlockoutJoinPreview &preview, std::string &error);
GameObject *blockout_smart_combine(Scene &scene, const BlockoutJoinPreview &preview, std::string &error);
}  // namespace bl
