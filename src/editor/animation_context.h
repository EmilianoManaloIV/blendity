// SPDX-License-Identifier: GPL-2.0-or-later
// Read-only labels for the pose and timeline windows. Resolve targets in the owning window.
#pragma once

#include "ui.h"
#include "../scene/scene.h"

namespace bl {
namespace animation_context {

inline std::string object(const GameObject &g) { return "#" + std::to_string(g.id) + " " + g.name; }

inline void label(ui::Context &u, const Recti &r, const char *panel, const std::string &text, const std::string &detail = {}) {
  u.label(r, text, u.theme.text_bright);
  // A changing frame number would restart the hover timer on every playback tick.
  u.tooltip(detail.empty() ? text : detail);
  if (u.record_buttons) u.button_rects[std::string(panel) + ":context:" + text] = r;
}

inline std::string playhead(float frame, bool playing, bool preview) {
  return "Frame " + std::to_string((int)frame) + (playing ? "  Playing" : preview ? "  Preview" : "  Stopped");
}

}  // namespace animation_context
}  // namespace bl
