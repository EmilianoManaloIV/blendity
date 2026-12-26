// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_interface_access.h"

namespace bl::artist126::ui126 {
namespace {

constexpr double kTextContrast = 4.5;

uint32_t contrasting_ink(uint32_t ink, uint32_t paper, double minimum) {
  if (ui::contrast_ratio(ink, paper) >= minimum) return ink;
  constexpr auto black = Color::hex(0x000000), white = Color::hex(0xffffff);
  return ui::contrast_ratio(black, paper) > ui::contrast_ratio(white, paper) ? black : white;
}

uint32_t readable_fill(uint32_t fill, uint32_t ink) {
  if (ui::contrast_ratio(fill, ink) >= kTextContrast) return fill;
  const Vec3 start = Color::to_vec(fill);
  const Vec3 end = Color::to_vec(contrasting_ink(fill, ink, kTextContrast));
  // Keep some of the hover or pressed tint when shifting its lightness.
  for (int step = 1; step < 8; ++step) {
    const uint32_t shade = Color::from(start + (end - start) * (step / 8.0f));
    if (ui::contrast_ratio(shade, ink) >= kTextContrast) return shade;
  }
  return Color::from(end);
}

class ScopedPanelTheme {
 public:
  explicit ScopedPanelTheme(ui::Context &ui) : ui_(ui), base_(ui.theme) { ui_.theme = accessible_theme(base_); }
  ~ScopedPanelTheme() { ui_.theme = base_; }

 private:
  ui::Context &ui_;
  ui::Theme base_;
};

}  // namespace

ui::Theme accessible_theme(const ui::Theme &base) {
  ui::Theme theme = base;
  theme.text_dim = contrasting_ink(theme.text_dim, theme.strip, kTextContrast);
  theme.text = contrasting_ink(theme.text, theme.panel, kTextContrast);
  theme.text_bright = contrasting_ink(theme.text_bright, theme.button, kTextContrast);
  theme.button_hover = readable_fill(theme.button_hover, theme.text_bright);
  theme.button_active = readable_fill(theme.button_active, theme.text_bright);
  // Context draws the focus ring with an outer line in text, which already
  // contrasts with the panel. Keep the inside line distinct from the action.
  theme.focus = contrasting_ink(theme.focus, theme.button, 3.0);
  return theme;
}

bool draw_accessible_control(ui::Context &ui, const Recti &rect, const Control &control, ui::Icon icon) {
  const ScopedPanelTheme theme(ui);
  return draw_control(ui, rect, control, icon);
}

PanelResult draw_accessible_panel(ui::Context &ui, ui::Layout &layout, PanelState &state, Mode &mode,
                                  WorkspaceLayout &preferences, const std::string &workspace,
                                  const std::string &panel, const std::vector<Control> &controls) {
  const ScopedPanelTheme theme(ui);
  return draw_panel(ui, layout, state, mode, preferences, workspace, panel, controls);
}

}  // namespace bl::artist126::ui126
