// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_interface_panel.h"

#include <algorithm>

namespace bl::artist126::ui126 {
namespace {

bool draw_action(ui::Context &ui, const Recti &rect, const Control &control, ui::Icon icon) {
  const ui::Id id = ui.id(control.id);
  if ((!control.enabled || ui.in.cancelled) && ui.is_active(id)) ui.clear_active();
  const int focus = control.enabled ? ui.focus_stop(id, rect, ui::Context::StopStable) : 0;
  const bool hot = ui.hovered(rect);
  if (hot && ui.in.pressed[0]) {
    if (control.enabled) ui.set_active(id);
    else ui.consume_click();
  }
  const bool held = ui.is_active(id);
  const bool released = held && ui.in.released[0];
  if (released) ui.clear_active();

  const auto &theme = ui.theme;
  const uint32_t fill = !control.enabled ? theme.strip :
                        held && hot ? theme.button_active : hot ? theme.button_hover : theme.button;
  const uint32_t ink = control.enabled ? theme.text_bright : theme.text_dim;
  const int pad = ui.px(4);
  Recti label{rect.x + pad, rect.y, std::max(0, rect.w - 2 * pad), rect.h};
  ui.canvas.push_clip(rect);
  ui.frame(rect, fill, theme.border, ui.px(3));
  if (icon != ui::Icon::None && label.w > 0) {
    const int side = std::min({label.w, rect.h, ui.font.line_height()});
    if (label.w >= side + pad + ui.font.text_width(control.label) || label.w < ui.font.text_width("...")) {
      ui.draw_icon(icon, {label.x, rect.y + (rect.h - side) / 2, side, side}, ink);
      label.x += side + pad;
      label.w = std::max(0, label.w - side - pad);
    }
  }
  ui.label(label, control.label, ink, ui::Align::Center);
  ui.canvas.pop_clip();

  ui.mark_widget(rect);
  if (ui.record_buttons) {
    ui.button_rects[control.label] = rect;
    auto &record = ui.controls.back();
    record.kind = "button";
    record.tab_stop = control.enabled;
    record.label = control.label;
    if (!control.enabled) ui.disabled_reasons[control.label] = control.detail;
    else ui.disabled_reasons.erase(control.label);
  }
  const bool cut = ui.font.text_width(control.label) > label.w;
  std::string help = control.detail;
  if (cut) help = help.empty() ? control.label : control.label + "\n" + help;
  ui.tooltip(help);
  if (focus == ui::Context::kFocused && !help.empty()) ui.keyboard_help(rect, help);
  return !ui.in.cancelled && (focus == ui::Context::kActivated || (released && hot));
}

void detail_rows(ui::Context &ui, ui::Layout &layout, const std::string &text) {
  if (text.empty()) return;
  const int width = std::max(1, layout.area.w - layout.indent);
  for (const auto &line : ui.wrap_lines(text, width)) {
    ui.label(layout.row(ui.font.line_height()), text.substr(line.first, line.second - line.first), ui.theme.text);
  }
}

bool customize_row(ui::Context &ui, ui::Layout &layout, WorkspaceLayout &preferences,
                   const std::string &workspace, const std::string &panel, const std::vector<Control> &controls,
                   const Control &control, bool can_move_up, bool can_move_down) {
  const bool pinned = preferences.pinned(workspace, panel, control.id);
  const bool hidden = preferences.hidden(workspace, panel, control.id) && !control.critical;
  const std::string pin = pinned ? "Unpin" : "Pin";
  const std::string hide = hidden ? "Show" : "Hide";
  detail_rows(ui, layout, control.label);
  if (control.critical || !control.enabled) detail_rows(ui, layout, control.detail);

  const Control actions[]{{"pin", pin, "Keep this control visible in Simple mode"},
                               {"hide", hide, control.critical ? "This control must stay visible" : "",
                                false, false, !control.critical},
                               {"up", "Move up", {}, false, false, can_move_up},
                               {"down", "Move down", {}, false, false, can_move_down}};
  const auto cells = ui.button_cells(layout, {pin, hide, "Move up", "Move down"});
  bool changed = false;
  ui.push_id(control.id.c_str());
  if (draw_control(ui, cells[0], actions[0])) changed |= preferences.set_pinned(workspace, panel, control.id, !pinned);
  if (draw_control(ui, cells[1], actions[1])) changed |= preferences.set_hidden(workspace, panel, control.id, !hidden);
  if (draw_control(ui, cells[2], actions[2])) changed |= preferences.move(workspace, panel, controls, control.id, -1);
  if (draw_control(ui, cells[3], actions[3])) changed |= preferences.move(workspace, panel, controls, control.id, 1);
  ui.pop_id();
  return changed;
}

}  // namespace

bool draw_control(ui::Context &ui, const Recti &rect, const Control &control, ui::Icon icon) {
  if (control.id.empty() || rect.empty()) return false;
  return draw_action(ui, rect, control, icon);
}

PanelResult draw_panel(ui::Context &ui, ui::Layout &layout, PanelState &state, Mode &mode, WorkspaceLayout &preferences,
                       const std::string &workspace, const std::string &panel, const std::vector<Control> &controls) {
  PanelResult result;
  if (layout.area.w <= layout.indent || controls.empty()) return result;
  ui.push_id(workspace.c_str());
  ui.push_id(panel.c_str());
  ui.push_id("panel toolbar");
  const std::string mode_text = mode == Mode::Simple ? "Simple" : "Advanced";
  const std::string detail_text = state.expanded ? "Hide details" : "Show details";
  const std::string customize_text = state.customizing ? "Done" : "Customize";
  const auto header = ui.button_cells(layout, {mode_text, detail_text, customize_text});
  if (draw_control(ui, header[0], {"mode", mode_text, "Switch between Simple and Advanced controls"})) {
    mode = mode == Mode::Simple ? Mode::Advanced : Mode::Simple;
    result.mode_changed = true;
  }
  if (draw_control(ui, header[1], {"details", detail_text, "Show additional actions and inline help"})) {
    state.expanded = !state.expanded;
  }
  if (draw_control(ui, header[2], {"customize", customize_text, "Pin, hide, reorder or restore controls"})) {
    state.customizing = !state.customizing;
  }
  if (state.customizing && draw_control(ui, layout.row(ui.row_h()), {"reset", "Restore defaults", "Reset this workspace panel"})) {
    result.layout_changed = preferences.reset(workspace, panel);
  }
  ui.pop_id();

  const auto ordered = preferences.ordered(workspace, panel, controls);
  for (size_t i = 0; i < ordered.size(); ++i) {
    const Control &control = *ordered[i];
    if (state.customizing) {
      result.layout_changed |= customize_row(ui, layout, preferences, workspace, panel, controls,
                                             control, i != 0, i + 1 < ordered.size());
      // Critical recovery actions remain available while arranging the panel.
      if (!control.critical) continue;
    }
    if (!visible(control, mode, state.expanded, preferences.pinned(workspace, panel, control.id),
                 preferences.hidden(workspace, panel, control.id))) continue;
    if (draw_control(ui, layout.row(ui.row_h()), control)) result.activated = control.id;
    if (!state.customizing && (control.critical || !control.enabled || state.expanded)) {
      detail_rows(ui, layout, control.detail);
    }
  }
  ui.pop_id();
  ui.pop_id();
  return result;
}

}  // namespace bl::artist126::ui126
