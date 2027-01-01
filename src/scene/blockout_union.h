// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bl {

class Scene;
class GameObject;
struct BlockoutUnion;

// Wait for Blockout builds before capture. Only build runs on the worker.
// Apply once after joining the worker, in the editor's undo transaction.
std::shared_ptr<BlockoutUnion> blockout_union_prepare(const Scene &scene, const std::vector<uint64_t> &selected,
                                                       std::string &error);
bool blockout_union_build(BlockoutUnion &job, std::string &error);
GameObject *blockout_union_apply(Scene &scene, BlockoutUnion &job, const std::string &name, std::string &error);

}  // namespace bl
