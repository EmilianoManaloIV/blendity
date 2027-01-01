// SPDX-License-Identifier: GPL-2.0-or-later
#include "common_controls.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace bl::ui::common {
namespace {

const char *heading(Status state) {
  switch (state) {
    case Status::Ready: return "Ready";
    case Status::Warning: return "Warning";
    case Status::Error: return "Error";
    case Status::Info: return "Info";
  }
  return "Status";
}

void lines(Context &u, Layout &lay, const std::string &text) {
  const int width = lay.area.w - lay.indent;
  if (width <= 0) return;
  for (const auto &line : u.wrap_lines(text, width))
    u.label(lay.row(u.row_h()), text.substr(line.first, line.second - line.first));
}

bool replacement(Context &u, Id popup, bool enabled) {
  if (!u.popup_open(popup)) return false;
  // Normal menu rows accept a drag from another row. Replacement needs
  // its own press, even if the preview changes while the mouse is held.
  const Id press = u.id("replace-press");
  Recti target = u.popup_row(0);
  target.h = u.row_h();
  if (enabled && u.in.pressed[0] && u.hovered(target)) u.set_active(press);
  const bool valid = !u.in.released[0] || u.is_active(press);
  if (u.is_active(press) && (!enabled || u.in.released[0])) u.clear_active();
  return u.menu_item("Replace", nullptr, false, enabled && valid, Icon::None,
                     "Refresh the preview before replacing.");
}

}  // namespace

void status(Context &u, Layout &lay, Status state, const std::string &message) {
  std::string text = heading(state);
  if (!message.empty()) text += ": " + message;
  lines(u, lay, text);
}

bool search(Context &u, Layout &lay, Id field, std::string &query, const char *placeholder, bool *committed) {
  const bool changed = u.text_field(field, lay.row(std::max(lay.row_h, u.row_h())), query, committed, placeholder);
  u.tooltip("Type to filter. Escape restores the previous search.");
  return changed;
}

void progress(Context &u, Layout &lay, const std::string &task, float fraction) {
  const bool known = std::isfinite(fraction) && fraction >= 0;
  const float value = known ? std::min(fraction, 1.0f) : 0.0f;
  const std::string amount = known ? std::to_string(static_cast<int>(value * 100)) + "%" : "Working";
  lines(u, lay, task.empty() ? amount : amount + " - " + task);
  const Recti track = lay.row(u.px(5));
  if (track.empty()) return;
  u.canvas.fill_rect(track, u.theme.well);
  if (value > 0) u.canvas.fill_rect(track.cut_left(static_cast<int>(track.w * value)), u.theme.progress);
}

bool undo(Context &u, Layout &lay, bool available) {
  const bool pressed = u.button_enabled(lay.row(u.row_h()), "Undo", available, "Nothing to undo.");
  u.tooltip("Undo the last change.");
  return pressed;
}

void conflict(Context &u, Layout &lay, Id preview, const std::string &details, std::function<void()> apply) {
  const Recti anchor = lay.row(u.row_h());
  // A revision can recur in another panel. Fold in the caller before pushing a raw ID.
  u.push_id(u.id(preview));
  const Id popup = u.id("conflict");
  if (u.button(anchor, "Review Conflict")) {
    u.open_popup(popup, anchor);
    u.focus_enter_popup();
  }
  u.tooltip("Review the proposed replacement before changing anything.");
  u.pop_id();
  if (!u.popup_open(popup)) return;

  const int width = std::min(u.canvas.width(), u.px(360));
  u.popup(popup, width, [&u, popup, details, apply = std::move(apply)] {
    u.push_id(popup);
    const bool has_details = details.find_first_not_of(" \t\r\n") != std::string::npos;
    const std::string text = has_details ? "Conflict: " + details : "Conflict preview unavailable.";
    const int pad = u.px(6);
    for (const auto &line : u.wrap_lines(text, u.popup_width() - 2 * pad)) {
      Recti row = u.popup_row();
      row.x += pad;
      row.w -= 2 * pad;
      if (!row.empty()) u.label(row, text.substr(line.first, line.second - line.first));
    }
    u.menu_separator();
    // The safe choice is first, including on keyboard entry.
    u.menu_item("Keep Current");
    const bool enabled = has_details && apply;
    const bool replace = replacement(u, popup, enabled);
    u.pop_id();
    if (replace && enabled) apply();
  });
}

}  // namespace bl::ui::common
