// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <vector>

namespace bl {
class Scene;
struct Recti;
namespace ui { class Context; }

// Draw only. The caller owns the disposable scene, selection and conflict controls.
void draw_blockout_preview_view(ui::Context &u, Recti rect, Scene &scene,
                                const std::vector<uint64_t> &focus, uint64_t highlight);
void draw_blockout_preview_view(ui::Context &u, Recti rect, Scene &scene,
                                const std::vector<uint64_t> &focus, uint64_t highlight, uint64_t pivot);
}  // namespace bl
