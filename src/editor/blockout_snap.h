// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "artist126/placement/a126_placement_snap.h"
#include "artist126/settings/a126_settings_store.h"
#include "../scene/blockout_object.h"
#include "ui.h"

namespace bl::blockout_snap {

using artist126::placement::Mode;

inline int adjust_panel_width(ui::Context &u, const Recti &view) {
  return std::max(0, std::min(u.px(270), view.w - u.px(20)));
}

inline int adjust_header_height(ui::Context &u) {
  return u.px(3) + u.row_h() + u.px(2);
}

inline Recti placement_bar(ui::Context &u, const Recti &view, bool panel_visible = true) {
  const int width = std::min(view.w / 3, std::max(u.px(78), u.font.text_width("Blockout") + u.px(16))) * 3;
  const int margin = u.px(10);
  const int left = view.x + margin + adjust_panel_width(u, view) + margin;
  int x = view.x + (view.w - width) / 2;
  // The panel draws after the bar. Use the same space for painting and picking even on the first frame.
  const bool beside = left + width + margin <= view.right();
  if (panel_visible && beside) x = std::max(x, left);
  const int header = panel_visible && !beside ? adjust_header_height(u) : 0;
  const int height = u.row_h();
  if (view.h < header + height || width / 3 < height) return {};
  return {x, std::max(view.y + header, view.bottom() - height - u.px(8)), width, height};
}

inline Recti adjust_panel_bounds(ui::Context &u, Recti view) {
  const Recti bar = placement_bar(u, view);
  // In a narrow Scene the panel's existing scroll area ends above the buttons.
  if (!bar.empty() && bar.x < view.x + u.px(10) + adjust_panel_width(u, view)) view.h = bar.y - view.y;
  return view;
}

inline Mode mode(const artist126::settings::Store &settings) {
  return artist126::placement::mode(settings.get(artist126::settings::Scope::Project, "", "placement"));
}

inline bool selected(const Scene &scene, const std::vector<uint64_t> &ids) {
  for (uint64_t id : ids) {
    const GameObject *g = scene.find(id);
    if (g && (g->get<BlockoutPiece>() || g->get<Blockout>())) return true;
  }
  return false;
}

// Ctrl requests the editor grid for movement in Blockout mode. Drawing and resizing use Ctrl to bypass.
enum class MoveSnap { None, Architectural, Grid };

inline MoveSnap movement(Mode choice, bool magnet, bool ctrl) {
  if (choice == Mode::Free) return MoveSnap::None;
  if (ctrl) return MoveSnap::Grid;
  if (choice == Mode::Blockout) return MoveSnap::Architectural;
  return magnet ? MoveSnap::Grid : MoveSnap::None;
}

inline float grid(Mode choice, bool enabled, float step, bool bypass) {
  if (bypass || choice == Mode::Free) return 0.0f;
  if (choice == Mode::Blockout) return artist126::placement::architectural_grid;
  return enabled && finite_bits(step) && step > 0.0f ? step : 0.0f;
}

}  // namespace bl::blockout_snap
