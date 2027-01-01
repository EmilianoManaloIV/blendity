// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui.h"
#include "../render/display.h"

#include "../core/core.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <ctime>
#include <unordered_map>
#include <vector>

namespace bl::ui {

const char *const kThemeNames[kThemeCount] = {"Dark", "Light", "Emiliano Light", "Emiliano Dark", "High Contrast"};

static double relative_luminance(uint32_t c) {
  auto lin = [](int v8) {
    const double v = v8 / 255.0;
    return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * lin((c >> 16) & 255) + 0.7152 * lin((c >> 8) & 255) + 0.0722 * lin(c & 255);
}

double contrast_ratio(uint32_t a, uint32_t b) {
  const double la = relative_luminance(a), lb = relative_luminance(b);
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

/* The themes. Emiliano's from the site's variables: background F1EEE5 / 292927, text 292927 / F1EEE5 (75 % for the
 * light text), accent D7882B and A65E1E, signal mint 45E8A2, magenta ED24C7, blue 4C76FF, red E6533C, amber FF9A00,
 * yellow FFE44D, supporting stone D8D3C9, slate 6B6B63, silver 9A9992, charcoal 1A1A1A. */
int theme_index(const std::string &name) {
  const std::string want = to_lower(name);
  for (int k = 0; k < kThemeCount; k++)
    if (want == to_lower(kThemeNames[k])) return k;
  return -1;
}

Theme theme_named(const std::string &name) {
  Theme t;  // Dark: the defaults
  auto h = [](uint32_t rgb) { return Color::hex(rgb); };
  if (name == "Light") {
    t.window = t.panel = h(0xC8C8C8), t.panel_alt = h(0xC2C2C2), t.toolbar = h(0xA5A5A5), t.menubar = h(0xD6D6D6);
    t.tabbar = h(0xB8B8B8), t.tab_active = h(0xC8C8C8), t.tab_hover = h(0xBEBEBE), t.border = h(0x8C8C8C), t.separator = h(0xA8A8A8);
    t.text = h(0x101010), t.text_dim = h(0x505050), t.text_bright = h(0x000000);
    t.field = h(0xEDEDED), t.field_border = h(0x9A9A9A), t.field_hover = h(0x7A7A7A), t.focus = h(0x3A79BB);
    t.button = h(0xE4E4E4), t.button_hover = h(0xF2F2F2), t.button_active = h(0x9BB8D8), t.selection = h(0x8FB4DC), t.selection_dim = h(0xB0B0B0);
    t.header = h(0xD2D2D2), t.popup = h(0xE6E6E6);
    t.row_alt = h(0xBEBEBE), t.strip = h(0xB4B4B4), t.row_hover = h(0xD8D8D8), t.key = h(0x505050), t.key_group = h(0x202020);
    t.key_selected = h(0x2B6CC4), t.canvas_bg = h(0xA8A8A8);
    t.tooltip = h(0xF5F5F5), t.tooltip_border = h(0x8C8C8C), t.scroll_track = h(0xC2C2C2), t.scroll_thumb = h(0x9A9A9A);
    t.bar = h(0xB8B8B8), t.pane = h(0xC2C2C2), t.stripe = h(0xBEBEBE), t.well = h(0xB0B0B0), t.playhead = h(0x202020);
    t.note_text = h(0x5A4020), t.link = h(0x2B5C8C), t.link_icon = h(0x3A79BB);
    t.note = h(0xE8DCC8), t.question = h(0xD8DEE6), t.question_hover = h(0xCED6E0), t.question_border = h(0x9AA6B4);
  }
  else if (name == "Emiliano Light") {
    t.window = t.panel = h(0xF1EEE5), t.panel_alt = h(0xEAE6DB), t.toolbar = h(0xD8D3C9), t.menubar = h(0xD8D3C9);
    t.tabbar = h(0xD8D3C9), t.tab_active = h(0xF1EEE5), t.tab_hover = h(0xE4DFD3), t.border = h(0x9A9992), t.separator = h(0xC9C4B9);
    t.text = h(0x292927), t.text_dim = h(0x6B6B63), t.text_bright = h(0x1A1A1A);
    t.field = h(0xFBFAF6), t.field_border = h(0x9A9992), t.field_hover = h(0x6B6B63), t.focus = h(0xD7882B);
    t.button = h(0xE4DFD3), t.button_hover = h(0xEFEBE1), t.button_active = h(0xEBB57A), t.selection = h(0xEFB27A), t.selection_dim = h(0xD8D3C9);
    t.header = h(0xE4DFD3), t.popup = h(0xF6F4EE);
    t.accent = t.progress = h(0xD7882B), t.warning = h(0xFF9A00), t.error = h(0xE6533C), t.ok = h(0x2FB57D);
    t.axis_x = h(0xE6533C), t.axis_y = h(0x2FB57D), t.axis_z = h(0x4C76FF), t.axis_hot = h(0xFF9A00);
    t.row_alt = h(0xEAE6DB), t.strip = h(0xE0DBCF), t.row_hover = h(0xE4DFD3), t.key = h(0x6B6B63), t.key_group = h(0x292927);
    t.key_selected = h(0xD7882B), t.canvas_bg = h(0xD8D3C9);
    t.tooltip = h(0xFBFAF6), t.tooltip_border = h(0x9A9992), t.scroll_track = h(0xE4DFD3), t.scroll_thumb = h(0x9A9992);
    t.bar = h(0xD8D3C9), t.pane = h(0xEAE6DB), t.stripe = h(0xE4DFD3), t.well = h(0xD8D3C9), t.playhead = h(0xE6533C);
    t.note_text = h(0x6B4A1E), t.link = h(0x3557C2), t.link_icon = h(0x4C76FF);
    t.note = h(0xF6E3C8), t.question = h(0xE4DFD3), t.question_hover = h(0xD8D3C9), t.question_border = h(0x9A9992);
  }
  else if (name == "Emiliano Dark") {
    t.window = t.panel = h(0x292927), t.panel_alt = h(0x2E2E2C), t.toolbar = h(0x1A1A1A), t.menubar = h(0x1A1A1A);
    t.tabbar = h(0x222220), t.tab_active = h(0x33332F), t.tab_hover = h(0x2C2C29), t.border = h(0x3D3D39), t.separator = h(0x1F1F1D);
    t.text = h(0xF1EEE5), t.text_dim = h(0x9A9992), t.text_bright = h(0xFFFFFF);
    t.field = h(0x1F1F1D), t.field_border = h(0x4A4A45), t.field_hover = h(0x6B6B63), t.focus = h(0x45E8A2);
    t.button = h(0x3D3D39), t.button_hover = h(0x4A4A45), t.button_active = h(0xA65E1E), t.selection = h(0xA65E1E), t.selection_dim = h(0x3D3D39);
    t.header = h(0x33332F), t.popup = h(0x222220);
    t.accent = t.progress = h(0xD7882B), t.warning = h(0xFF9A00), t.error = h(0xE6533C), t.ok = h(0x45E8A2);
    t.axis_x = h(0xE6533C), t.axis_y = h(0x45E8A2), t.axis_z = h(0x4C76FF), t.axis_hot = h(0xFFE44D);
    t.row_alt = h(0x242422), t.strip = h(0x2A2A27), t.row_hover = h(0x3D3D39), t.key = h(0x9A9992), t.key_group = h(0xF1EEE5);
    t.key_selected = h(0xD7882B), t.canvas_bg = h(0x1A1A1A);
    t.tooltip = h(0x1A1A1A), t.tooltip_border = h(0x6B6B63), t.scroll_track = h(0x222220), t.scroll_thumb = h(0x6B6B63);
    t.bar = h(0x222220), t.pane = h(0x2E2E2C), t.stripe = h(0x2E2E2C), t.well = h(0x1F1F1D), t.playhead = h(0xF1EEE5);
    t.note_text = h(0xF6E3C8), t.link = h(0x9FB5FF), t.link_icon = h(0x4C76FF);
    t.note = h(0x3A3024), t.question = h(0x33332F), t.question_hover = h(0x3D3D39), t.question_border = h(0x6B6B63);
  }
  else if (name == "High Contrast") {  // (task 0261: white on near-black, every text at 4.5:1 or more, a yellow focus ring; contrast_ratio measures it)
    t.window = t.panel = h(0x101010), t.panel_alt = h(0x161616), t.toolbar = h(0x000000), t.menubar = h(0x000000);
    t.tabbar = h(0x080808), t.tab_active = h(0x1C1C1C), t.tab_hover = h(0x141414), t.border = h(0x9A9A9A), t.separator = h(0x6A6A6A);
    t.text = h(0xFFFFFF), t.text_dim = h(0xC8C8C8), t.text_bright = h(0xFFFFFF);
    t.field = h(0x000000), t.field_border = h(0xC8C8C8), t.field_hover = h(0xFFFFFF), t.focus = h(0x00E5FF);  // (cyan: apart from the yellow warning)
    t.button = h(0x404040), t.button_hover = h(0x505050), t.button_active = h(0x0046B0), t.selection = h(0x0046B0), t.selection_dim = h(0x404040);
    t.header = h(0x1C1C1C), t.popup = h(0x080808);
    t.accent = h(0xFFB000), t.text_on_accent = h(0x000000), t.progress = h(0x0046B0), t.warning = h(0xFFD600), t.error = h(0xFF6B5E), t.ok = h(0x4CE07A);
    t.axis_x = h(0xFF6B5E), t.axis_y = h(0x4CE07A), t.axis_z = h(0x6FA8FF), t.axis_hot = h(0xFFD600);
    t.row_alt = h(0x161616), t.strip = h(0x101010), t.row_hover = h(0x303030), t.key = h(0xFFFFFF), t.key_group = h(0xFFFFFF);
    t.key_selected = h(0x00E5FF), t.canvas_bg = h(0x000000);  // (task 0269: cyan, apart from the warning's yellow; selected keys are outlined as well)
    t.tooltip = h(0x000000), t.tooltip_border = h(0xFFFFFF), t.scroll_track = h(0x161616), t.scroll_thumb = h(0xC8C8C8);
    t.bar = h(0x080808), t.pane = h(0x141414), t.stripe = h(0x1A1A1A), t.well = h(0x000000), t.playhead = h(0xFFFFFF);
    t.note_text = h(0xFFE9A8), t.link = h(0x8FD3FF), t.link_icon = h(0x8FD3FF);
    t.note = h(0x2A2000), t.question = h(0x141414), t.question_hover = h(0x202020), t.question_border = h(0xC8C8C8);
  }
  return t;
}

using namespace platform;

/* ===================================================================== */
/* Frame                                                                  */
/* ===================================================================== */

void Context::begin_frame(Image *target, double now) {
  panel_visits = {};
  if (record_buttons) button_rects.clear(), tooltip_texts.clear(), controls.clear();  // (tests: only what this frame drew)
  elided_key_ = 0, elided_label_.clear();  // (task 0293: a cut label belongs to the frame that drew it)
  if (!in.down[0] && !in.released[0]) touch_candidate_ = touch_scroll_id_ = 0, finger_widget_drag_ = false;  // (task 0215)
  if (in.pressed[0]) touch_scrolled_ = finger_widget_drag_ = false, finger_press_y_ = in.my;
  if (popups_.empty() || (!in.down[0] && !in.released[0])) popup_bar_drag_ = false;  // (round 560: a drag whose popup closed, or whose release went unseen, ends)
  reason_key_ = 0;
  reason_text_.clear();
  activated_button_ = 0;
  if (returning_focus_ != focus_request_) returning_focus_ = 0;
  if (in.pressed[0] || (!in.down[0] && !in.released[0])) menu_press_refused_ = false;
  canvas.begin(target);
  frame_++;
  order_last_ = 0;
  time = now;
  cursor = Cursor::Arrow;
  overlays_.clear();
  current_layer_ = 0;
  tooltip_text_.clear();
  keyboard_tip_ = false;
  last_hovered_ = false;
  edit_seen_ = false;
  redraw = false;
  next_wakeup = 0;
  id_stack_.clear();
  cancel_scrub_ = scrub_id_ && active_ == scrub_id_ && in.key_pressed[KEY_ESCAPE];
  if (cancel_scrub_) in.key_pressed[KEY_ESCAPE] = false;
  focus_capture_keys();  // (before the popups' Esc below: a focused control takes it first)
  /* Escape or a click outside closes popups; the click is consumed. */
  if (!popups_.empty()) {
    bool inside = false;
    for (const Recti &r : popup_rects_prev_)
      if (r.contains(in.mx, in.my)) inside = true;
    if ((in.pressed[0] || in.pressed[1] || in.pressed[2]) && !inside) {
      close_popups();
      consume_click();
    }
    else if (in.key_pressed[KEY_ESCAPE] && !wants_keyboard()) {
      close_popups();
      in.key_pressed[KEY_ESCAPE] = false;
    }
  }
  if (!in.down[0] && !in.down[1] && !in.down[2] && !in.released[0] && !in.released[1] && !in.released[2])
    active_ = 0;  // safety: never stay captured without a button held
}

void Context::end_frame() {
  menu_step_ = 0;  // (a step asked for last frame was the menu bar's to take while it drew)
  draw_popups();
  for (auto &fn : overlays_) fn();
  draw_tooltip();
  if (focus_id_ && !focus_seen_) focus_id_ = 0;  // (its control was not drawn: the window closed, the object went)
  focus_resolve_walk();
  if (edit_id_ && !edit_seen_) edit_id_ = 0;
  if (edit_id_) {
    double blink = (std::floor(time * 2.0) + 1.0) / 2.0;
    if (next_wakeup == 0 || blink < next_wakeup) next_wakeup = blink;
  }
}

Id Context::id(const char *label) const {
  const uint64_t h = fnv1a_str(label, id_stack_.empty() ? kFnvBasis : id_stack_.back());
  return h ? h : 1;
}

Id Context::id(uint64_t n) const {
  const uint64_t h = fnv1a(&n, 8, id_stack_.empty() ? kFnvBasis : id_stack_.back());
  return h ? h : 1;
}

bool Context::covered(int x, int y) const {
  for (size_t k = 0; k < popup_rects_prev_.size(); k++)
    if ((int)k + 1 > current_layer_ && popup_rects_prev_[k].contains(x, y)) return true;
  return false;
}

bool Context::hovered(const Recti &r) const {
  if (in.cancelled) return false;  // (a press taken back: task 0213)
  if (popup_bar_drag_) return false;  // (round 560: a popup's scrollbar is being dragged - no row under the pointer lights, opens or takes the release)
  return r.contains(in.mx, in.my) && canvas.clip().contains(in.mx, in.my) && !covered(in.mx, in.my) &&
         (active_ == 0 || current_layer_ > 0 || true);
}

void Context::frame(const Recti &r, uint32_t fill, uint32_t border, int radius) {
  canvas.fill_round_rect(r, radius, fill);
  if (border) canvas.round_rect_outline(r, radius, border);
}

void Context::separator(const Recti &r) { canvas.hline(r.x, r.right(), r.y + r.h / 2, theme.separator); }

/* ===================================================================== */
/* Keyboard focus (round 509, ADR 0145)                                   */
/* ===================================================================== */

/* The frame's start: what the focus takes of this frame's keys, and which layer the walk runs on. Decided from the state
 * the last frame left, so it holds whatever the editor does with the keys before or after the widgets draw. */
void Context::focus_capture_keys() {
  fk_ = FocusKeys{};
  focus_idle_ = false;
  stop_seen_.clear();
  walk_first_ = walk_last_ = 0;
  focus_seen_ = false;
  const bool mouse = in.pressed[0] || in.pressed[1] || in.pressed[2];
  if (mouse) {  // (a press anywhere lets it go: the mouse user never sees the ring)
    focus_id_ = 0;
    focus_request_ = 0;
    focus_next_ = focus_wrap_back_ = focus_area_pending_ = false;
    reveal_id_ = 0;
    returning_focus_ = 0;
    for (auto &p : popups_) p.opener = 0;  // pointer input takes over from the keyboard
  }
  focus_start_id_ = focus_id_;
  pending_at_start_ = focus_request_ != 0 || focus_area_pending_;
  /* In a dialog or a popup nothing else wants Tab: it puts the focus on the first control (Shift+Tab: the last). */
  const bool waiting = focus_id_ || focus_request_ || focus_next_ || focus_wrap_back_ || focus_area_pending_;
  if (!waiting && !mouse && !popups_.empty() && edit_id_ == 0 && (in.chord(KEY_TAB, 0) || in.chord(KEY_TAB, MOD_SHIFT))) {  // (round 548: Tab's own chord - Shift let go in the same frame was a bare Tab)
    in.key_pressed[KEY_TAB] = false;
    ((in.chord_mods(KEY_TAB) & MOD_SHIFT) ? focus_wrap_back_ : focus_next_) = true;
    pending_layer_ = (int)popups_.size();
    redraw = true;
  }
  focus_idle_ = focus_idle_now();  // (after the popup's Tab above, which asks for the first stop)
  if (focus_request_ || focus_next_ || focus_wrap_back_ || focus_area_pending_) walk_layer_ = pending_layer_;
  else if (focus_id_ || edit_id_) walk_layer_ = focus_layer_;
  else walk_layer_ = (int)popups_.size();
  const bool holds = focus_id_ || focus_request_ || focus_next_ || focus_wrap_back_ || focus_area_pending_;
  if (!holds || mouse) return;
  auto take = [&](int key, bool &out) {
    if (!in.key_pressed[key]) return;
    if (in.chord_mods(key) & (MOD_CTRL | MOD_ALT)) return;  // (round 548: the key's own chord, not the frame's last event's)
    out = true;
    in.key_pressed[key] = false;
    in.key_down[key] = false;
  };
  fk_.shift = in.key_pressed[KEY_TAB] ? (in.chord_mods(KEY_TAB) & MOD_SHIFT) != 0 : in.shift();  // (round 548: Shift+Tab as the Tab went down)
  take(KEY_TAB, fk_.tab);
  take(KEY_UP, fk_.up), take(KEY_DOWN, fk_.down), take(KEY_LEFT, fk_.left), take(KEY_RIGHT, fk_.right);
  if (fk_.shift) return;  // (Shift+Space, Shift+Enter, Shift+Esc stay the keymap's)
  auto take_plain = [&](int key, bool &out) {  // (round 548: Shift as that key went down)
    if (!(in.chord_mods(key) & MOD_SHIFT)) take(key, out);
  };
  take_plain(KEY_SPACE, fk_.activate), take_plain(KEY_ENTER, fk_.activate);
  take_plain(KEY_ESCAPE, fk_.esc);
  if (fk_.esc && !focus_id_) focus_request_ = 0, focus_next_ = focus_wrap_back_ = focus_area_pending_ = false;  // (Esc while the focus was on its way: it stays where it is)
}

/* Nothing focused, edited or asked for when the frame began (nearly every frame): the stops are not named or walked, so a
 * control costs no table entry. What is asked for during such a frame (F6, a click in a field) is taken up by the next. */
bool Context::focus_idle_now() const { return !focus_id_ && !edit_id_ && !focus_request_ && !focus_next_ && !focus_wrap_back_ && !focus_area_pending_; }

/* A name for a stop that stays when the control scrolls: its base id and how many stops before it this frame had it. */
Id Context::stop_id(Id base) {
  if (focus_idle_) return base ? base : 1;  // (not looked at this frame)
  const uint64_t n = (uint64_t)stop_seen_[base]++;
  const uint64_t h = fnv1a(&n, 8, base);
  return h ? h : 1;
}

/* A stop in the Tab walk: true when it takes the focus now (Tab landed here, Shift+Tab or a wrap asked for it, or it is
 * the first inside the area F6 named). `before` gets the stop drawn before it in the walk's layer, for Shift+Tab. */
bool Context::walk_stop(Id i, const Recti &r, Id *before) {
  if (before) *before = 0;
  if (focus_idle_ || r.w <= 0 || r.h <= 0) return false;
  if (edit_id_ == i && current_layer_ != walk_layer_) walk_layer_ = current_layer_;  // (a field clicked on another layer than the walk was on)
  if (edit_id_ == i) focus_layer_ = current_layer_;
  if (current_layer_ != walk_layer_) return false;
  stop_before_ = order_last_;
  if (before) *before = order_last_;
  order_last_ = i;
  if (!walk_first_) walk_first_ = i;
  walk_last_ = i;
  const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
  const bool first_in_area = focus_area_pending_ && current_layer_ == 0 && focus_area_.contains(cx, cy) && canvas.clip().contains(cx, cy);
  const bool take = focus_next_ || focus_request_ == i || first_in_area;
  if (take) {
    focus_next_ = focus_area_pending_ = false;
    focus_request_ = 0;
    focus_id_ = 0;  // (a control takes it again in focus_stop; a field starts editing)
    reveal_id_ = i;
    reveal_left_ = 4;
  }
  if (reveal_id_ == i) focus_reveal(r);
  return take;
}

/* A control scrolled out of its area's clip is scrolled to: the enclosing scroll area's offset, else the popup's. */
void Context::focus_reveal(const Recti &r) {
  const Recti clip = canvas.clip();
  const bool seen = r.y >= clip.y && r.bottom() <= clip.bottom();  // (cut at a side only: scrolling up or down would not help)
  const bool popup_scrolled = current_layer_ > 0 && current_layer_ <= (int)popups_.size() &&
                              popups_[(size_t)current_layer_ - 1].scrolled_by_input;
  if (seen || reveal_left_-- <= 0 || popup_scrolled ||
      std::any_of(scroll_stack_.begin(), scroll_stack_.end(), [](const ScrollState &s) { return s.scrolled_by_input; })) {
    reveal_id_ = 0;
    return;
  }
  const int pad = px(2);
  int dy = r.y < clip.y ? r.y - clip.y - pad : std::min(r.bottom() - clip.bottom() + pad, r.y - clip.y - pad);
  if (!scroll_stack_.empty()) {
    scroll_[scroll_stack_.back().id] = std::max(0, scroll_stack_.back().offset + dy);
    redraw = true;
  }
  else if (current_layer_ > 0 && current_layer_ <= (int)popups_.size()) {
    popups_[(size_t)current_layer_ - 1].scroll = std::max(0, popups_[(size_t)current_layer_ - 1].scroll + dy);
    redraw = true;
  }
  else reveal_id_ = 0;
}

/* Keep a previously visible focus stop in view when its layout changes. Scroll gestures win. */
void Context::focus_watch(Id i, const Recti &r) {
  const Recti clip = canvas.clip();
  const bool seen = r.y >= clip.y && r.bottom() <= clip.bottom();
  /* Every level it sits in - each enclosing scroll area and its popup - because the clip is all of theirs together: a wheel on the popup round a list is the user's scroll too
   * (the review: only the innermost was read, and the list was then scrolled against the wheel). */
  int offset = 0, layout_clamp = 0;
  if (current_layer_ > 0 && current_layer_ <= (int)popups_.size()) {
    const Popup &popup = popups_[(size_t)current_layer_ - 1];
    offset = popup.scroll;
    layout_clamp = popup.layout_clamp;
  }
  for (const ScrollState &s : scroll_stack_) {
    offset += s.offset;
    layout_clamp += s.layout_clamp;
  }
  const bool pushed_out = watch_id_ == i && watch_seen_ && !seen && offset + layout_clamp == watch_offset_;
  watch_id_ = i, watch_seen_ = seen, watch_offset_ = offset;
  if (!pushed_out || reveal_id_ == i) return;
  reveal_id_ = i;
  reveal_left_ = 4;
  focus_reveal(r);
}

void Context::focus_ring(const Recti &r) {
  const Recti clip = canvas.clip();
  const uint32_t color = theme.focus, outline = theme.text;
  const int t = std::max(2, px(2)), o = std::max(1, px(1));
  /* Two tones: the focus colour is each theme's own and is only 2.4-2.7:1 on the panel in three of them, so a line of the
   * text colour directly outside it carries the contrast. */
  overlay([this, r, clip, color, outline, t, o] {  // (drawn last: a neighbour does not paint over it)
    canvas.push_clip(clip);
    canvas.rect_outline(r, color, t);
    canvas.rect_outline({r.x - o, r.y - o, r.w + 2 * o, r.h + 2 * o}, outline, o);
    canvas.pop_clip();
  });
}

/* The focus moves on: Tab to the next stop drawn (this frame, if one follows), Shift+Tab to the one before. */
void Context::focus_walk(bool back) {
  focus_from_ = focus_id_;
  focus_from_field_ = false;
  focus_id_ = 0;
  pending_layer_ = current_layer_;
  if (!back) focus_next_ = true;
  else if (stop_before_) focus_request_ = stop_before_;
  else focus_wrap_back_ = true;
  redraw = true;
}

/* After the whole frame drew: a Tab with no stop after it wraps to the first, a Shift+Tab with none before to the last;
 * what was asked for last frame and never drawn is forgotten (or the keys would stay taken for good). */
void Context::focus_resolve_walk() {
  if (focus_idle_) return;  // (what was asked for during an idle frame waits for the next, whole, one)
  if (pending_at_start_) focus_request_ = 0, focus_area_pending_ = false;
  /* (A lone field that let go with Tab is not edited again at once: the wrap skips the field it came from.) */
  auto wrap_to = [&](Id target) {
    if (!target || (target == focus_from_ && focus_from_field_)) return;
    focus_request_ = target;
    redraw = true;
  };
  if (focus_next_) wrap_to(walk_first_);
  if (focus_wrap_back_) wrap_to(walk_last_);
  focus_next_ = focus_wrap_back_ = false;
}

int Context::focus_stop(Id i, const Recti &r, StopKind kind) {
  if (focus_idle_) return 0;
  if (walk_stop(i, r)) focus_id_ = i;
  /* A button named by its label changes its name when a press changes the label (Fold / Unfold, Pin / Pinned): the stop
   * drawn in the focused one's place, before the focused one is seen, is that control - the focus stays on it. */
  const bool same_place = r.x == focus_rect_.x && r.y == focus_rect_.y && r.w == focus_rect_.w && r.h == focus_rect_.h && current_layer_ == focus_layer_;
  // A reveal can move the preceding row exactly onto the focused row's old bounds.
  // Stable actions can move or disappear during customization. Never transfer focus by position
  // when either stop has its own stable ID, even after the scroll reveal has finished.
  if (focus_id_ && focus_id_ != i && !focus_seen_ && focus_start_id_ == focus_id_ && same_place &&
      kind != StopStable && focus_id_ != stable_focus_ && reveal_id_ != focus_id_) {
    focus_id_ = focus_start_id_ = i;
  }
  if (focus_id_ != i) return 0;
  stable_focus_ = kind == StopStable ? i : 0;
  focus_seen_ = true;
  focus_rect_ = r;
  focus_layer_ = current_layer_;
  focus_watch(i, r);
  if (focus_start_id_ == i) {  // (it had the focus when the frame began: the keys are its)
    if (fk_.tab) return focus_walk(fk_.shift), 0;
    if (kind == StopMenuRow && (fk_.up || fk_.down)) return focus_walk(fk_.up), 0;
    if (kind == StopMenuBar && (fk_.left || fk_.right)) return focus_walk(fk_.left), 0;
    if (fk_.esc && kind == StopMenuRow) return menu_escape(), 0;
    if (fk_.esc) return focus_id_ = 0, 0;
  }
  focus_ring(r);
  return focus_start_id_ == i && fk_.activate ? kActivated : kFocused;
}

void Context::focus_first_in(const Recti &area) {
  if (!popups_.empty()) return;
  focus_area_ = area;
  focus_area_pending_ = true;
  pending_layer_ = walk_layer_ = 0;
  redraw = true;  // (the focus moves when that stop is drawn: with none in the area it stays where it is)
}

void Context::focus_request(Id i, int layer) {
  focus_request_ = i;
  pending_layer_ = walk_layer_ = layer;
  focus_id_ = 0;
  redraw = true;
}

void Context::focus_enter_popup() {
  if (!popups_.empty() && focus_id_ && focus_layer_ == (int)popups_.size() - 1)
    popups_.back().opener = focus_id_;
  // The parent's last stop must not be the first child's reverse-Tab target.
  order_last_ = walk_first_ = walk_last_ = 0;
  focus_next_ = true;
  pending_layer_ = walk_layer_ = (int)popups_.size();  // (now: the window's stops drawn after this must not take it)
  focus_id_ = 0;
  redraw = true;
}

bool Context::menubar_stop(Id i, const Recti &r) {
  const int f = focus_stop(i, r, StopMenuBar);
  if (!f) return false;
  if (focus_start_id_ != i || (f != kActivated && !fk_.down)) return true;
  fk_.down = false;
  open_popup(i, r);
  focus_enter_popup();
  return false;
}

/* Esc on a menu row closes its menu, and the focus goes back to the row (or the menu bar's entry) that opened it. */
void Context::menu_escape() {
  const int layer = current_layer_;
  if (layer <= 0 || layer > (int)popups_.size()) {
    focus_id_ = 0;
    return;
  }
  const Popup &popup = popups_[(size_t)layer - 1];
  const Id opener = popup.opener ? popup.opener : popup.id;
  popups_.resize((size_t)layer - 1);
  focus_request(opener, layer - 1);
}

/* Left and Right on a menu row: Left closes a submenu back to its row (in a top menu it asks for the menu before), Right
 * asks for the menu after (a submenu row opens its own instead, in submenu()). */
void Context::menu_arrows(bool submenu_row) {
  const bool in_submenu = current_layer_ > 0 && current_layer_ <= (int)popups_.size() && popups_[(size_t)current_layer_ - 1].submenu;
  if (fk_.left) {
    fk_.left = false;
    if (in_submenu) menu_escape();
    else menu_step_ = -1, redraw = true;
  }
  else if (fk_.right && !submenu_row) {
    fk_.right = false;
    menu_step_ = 1;
    redraw = true;
  }
}

/* ===================================================================== */
/* Basic widgets                                                          */
/* ===================================================================== */

void Context::label(const Recti &r, const std::string &text, uint32_t color, Align align) {
  if (!color) color = theme.text;
  int ty = r.y + (r.h - font.line_height()) / 2;
  int tw = font.text_width(text);
  int tx = r.x;
  /* Round 560 (task 0542): centred or right-aligned text wider than its room started left of it and lost its first letters
   * (a disabled "Add Spring Bones" in a narrow Rigging window): it is drawn from the left and ends in "..." instead. */
  if (tw > r.w) align = Align::Left;
  if (align == Align::Center) tx = r.x + (r.w - tw) / 2;
  else if (align == Align::Right) tx = r.right() - tw;
  canvas.push_clip(r);
  if (align == Align::Left) canvas.text_ellipsis(font, tx, ty, r.w, text, color);
  else canvas.text(font, tx, ty, text, color);
  canvas.pop_clip();
  last_widget_ = r;
  last_hovered_ = hovered(r);
}

static uint64_t rect_key(const Recti &r) { return ((uint64_t)(uint16_t)r.x << 48) ^ ((uint64_t)(uint16_t)r.y << 32) ^ ((uint64_t)r.w << 16) ^ r.h; }

bool Context::button_enabled(const Recti &r, const std::string &label, bool enabled, const char *why, bool selected, Icon icon) {
  if (enabled) {
    disabled_reasons.erase(label);
    reason_key_ = 0;
    return button(r, label, selected, icon);
  }
  disabled_reasons[label] = why ? why : "";
  // If availability changed during the gesture, a later release cannot finish the old press.
  if (active_ == (id(label) ^ (rect_key(r) * 0x9E3779B97F4A7C15ull))) active_ = 0;
  if (record_buttons) button_rects[label] = r;
  record_control("button", r, label, true);
  const int focus = focus_stop(stop_id(id(label) ^ 0xB7), r);  // (it takes the focus, so its reason can be read - but is never pressed)
  const bool cut = paint_button(r, label, icon, theme.strip, theme.text_dim);
  note_widget(r);  // (the reason is this widget's tooltip; the caller's general tooltip waits until it is enabled)
  reason_key_ = rect_key(r), reason_text_ = why && *why ? why : (cut ? label : "");
  if (focus && (cut || !reason_text_.empty())) {
    keyboard_tip_ = true;
    tooltip_text_ = reason_text_;
    if (cut && label != reason_text_) tooltip_text_ = reason_text_.empty() ? label : label + "\n" + reason_text_;
    tooltip_anchor_ = r;
  }
  // Register help every frame. tooltip() handles hover and dwell using note_widget above.
  if (!reason_text_.empty()) tooltip(reason_text_);
  if (last_hovered_ && in.pressed[0]) consume_click();  // The reason is the answer.
  return false;
}

bool Context::button(const Recti &r, const std::string &text, bool selected, Icon icon) {
  if (record_buttons) button_rects[text] = r;
  record_control("button", r, text, true);
  Id i = id(text) ^ (rect_key(r) * 0x9E3779B97F4A7C15ull);
  bool hot = hovered(r);
  const int focus = focus_stop(stop_id(id(text) ^ 0xB7), r);
  bool clicked = focus == kActivated;
  if (clicked) activated_button_ = focus_id_;
  if (hot && in.pressed[0]) active_ = i;
  if (active_ == i && in.released[0]) {
    clicked = hot;
    active_ = 0;
  }
  uint32_t bg = selected || (active_ == i && hot) ? theme.button_active : (hot ? theme.button_hover : theme.button);
  const bool cut = paint_button(r, text, icon, bg, theme.text_bright);
  last_widget_ = r;
  last_hovered_ = hot;
  if (cut) {
    if (focus && tooltip_text_.empty()) tooltip_text_ = text, tooltip_anchor_ = r;
    tooltip(text);
  }
  return clicked;
}

/* Keep the caption stationary across availability changes. Fit the word before its optional icon. */
bool Context::paint_button(const Recti &r, const std::string &text, Icon icon, uint32_t fill, uint32_t ink) {
  const int pad = px(4), inset = px(3), line = font.line_height();
  const int room = std::max(0, r.w - 2 * pad);
  const std::string shown = elide(text, room);
  const int width = font.text_width(shown);
  const int side = icon == Icon::None ? 0 : std::max(0, std::min({room, r.h - 2 * inset, line}));
  const int advance = shown.empty() ? side : (side && width + side + pad <= room ? side + pad : 0);
  const int x = r.x + std::max(pad, (r.w - advance - width) / 2);
  if (r.w > 0 && r.h > 0) {
    canvas.push_clip(r);
    frame(r, fill, theme.border, inset);
    if (advance) draw_icon(icon, {x, r.y + (r.h - side) / 2, side, side}, ink);
    if (!shown.empty()) canvas.text(font, x + advance, r.y + (r.h - line) / 2, shown, ink);
    canvas.pop_clip();
  }
  if (shown != text) elided_key_ = rect_key(r), elided_label_ = text;
  else if (elided_key_ == rect_key(r)) elided_key_ = 0, elided_label_.clear();
  return shown != text;
}

/* `text` cut to fit `room` pixels with "..." at its end; as it is when it fits (task 0293). */
std::string Context::elide(const std::string &text, int room) {
  if (text.empty() || font.text_width(text) <= room) return text;
  // Match Font::text_width, including its float addition order. Scan once instead of
  // measuring every progressively shorter prefix of a long path or command.
  const char *begin = text.data(), *p = begin, *end = begin + text.size(), *fit = begin;
  const float dot = font.glyph('.').advance;
  float width = 0;
  while (p < end) {
    width += font.glyph(utf8_next(p, end)).advance;
    if (std::ceil(width + dot + dot + dot) > room) break;
    fit = p;
  }
  while (fit > begin && fit[-1] == ' ') --fit;
  return fit == begin ? std::string() : text.substr(0, fit - begin) + "...";
}

std::vector<Recti> Context::button_cells(Layout &lay, const std::vector<std::string> &labels, int row_height, int max_per_row, int extra) {
  std::vector<Recti> cells;
  const int n = (int)labels.size();
  if (n == 0) return cells;
  if (row_height < 0) row_height = row_h() + px(2);
  const int gap = px(4), avail = lay.area.w - lay.indent - px(8);
  int widest = 0;
  for (const std::string &s : labels) widest = std::max(widest, font.text_width(s) + extra);
  int per = max_per_row > 0 ? std::min(n, max_per_row) : n;
  while (per > 1 && (avail - gap * (per - 1)) / per < widest + px(8)) per--;  // (a button's own room is its width less 8 px)
  const int rows = (n + per - 1) / per;
  per = (n + rows - 1) / rows;  // (those rows, filled evenly)
  const int cw = std::max(1, (avail - gap * (per - 1)) / per);  // (an area narrower than its own margins: still a width, never none or less)
  for (int i = 0; i < n; i += per) {
    const Recti row = lay.row(row_height);
    for (int k = i; k < std::min(n, i + per); k++) cells.push_back({row.x + px(4) + (k - i) * (cw + gap), row.y, cw, row.h});
  }
  return cells;
}

bool Context::icon_button(const Recti &r, Icon icon, bool selected, const char *tip) {
  if (record_buttons) record_control("icon", r, tip ? tip : "", true);
  Id i = id((uint64_t)icon) ^ (rect_key(r) * 0x9E3779B97F4A7C15ull);
  bool hot = hovered(r);
  bool clicked = focus_stop(stop_id(id((uint64_t)icon) ^ 0x1C), r) == kActivated;
  if (hot && in.pressed[0]) active_ = i;
  if (active_ == i && in.released[0]) {
    clicked = hot;
    active_ = 0;
  }
  if (selected) frame(r, theme.button_active, 0, px(3));
  else if (hot) frame(r, theme.button_hover, 0, px(3));
  const int s = std::min(r.w, r.h) - 2 * px(3);
  if (s > 0) draw_icon(icon, {r.x + (r.w - s) / 2, r.y + (r.h - s) / 2, s, s}, selected ? theme.text_bright : theme.text);
  last_widget_ = r;
  last_hovered_ = hot;
  if (tip) tooltip(tip);
  return clicked;
}

bool Context::checkbox(const Recti &r, bool &v) { return checkbox_impl(r, nullptr, nullptr, v); }

/* `row`: the rectangle the whole row takes (toggle_row), for the focus and its ring; `text`: the row's label, its name. */
/* Round 560 (task 0542): the box drawn. It was the font's line less a pixel - 12-13 px, a small mark to aim at; it is now at
 * least 16 px (scaled) where the rectangle given is that tall. */
int Context::checkbox_side(const Recti &r) const { return std::min(r.h, std::max(font.line_height() - px(1), px(16))); }

bool Context::checkbox_impl(const Recti &r, const Recti *row, const std::string *text, bool &v) {
  int s = checkbox_side(r);
  Recti box{r.x, r.y + (r.h - s) / 2, s, s};
  /* What a click reaches is at least a row wide and tall (round 509: it was the box and 2 px, 15 px wide); the box drawn stays. */
  const int reach_w = std::max(s + px(2), row_h()), reach_h = std::max(r.h, row_h());
  const Recti reach{r.x, r.y + (r.h - reach_h) / 2, reach_w, reach_h};
  bool hot = hovered(box.intersect(r).empty() ? r : reach);
  record_control("checkbox", reach, {}, true);  // (what a click reaches; toggle_row widens it to its row)
  if (record_buttons && !controls.empty()) controls.back().mark = box;
  const Id base = text ? id(*text) ^ 0xCB : id((uint64_t)(uint32_t)r.x << 32 | (uint32_t)r.w) ^ 0xCB;
  const bool pressed = focus_stop(stop_id(base), row ? *row : reach) == kActivated;
  frame(box, theme.field, hot ? theme.field_hover : theme.field_border, px(2));
  if (v) draw_icon(Icon::Check, box.shrink(px(2)), theme.text_bright);
  bool changed = false;
  if (pressed || (hot && in.pressed[0])) {
    v = !v;
    changed = true;
    /* The reach is wider than the box: in a header the title starts 2-3 px inside it and folds on a press. The press
     * that ticked the box is the box's alone. */
    if (!pressed && !row) consume_click();
  }
  last_widget_ = box;
  last_hovered_ = hot;
  return changed;
}

bool Context::toggle_row(const Recti &r, const std::string &text, bool &v) {
  bool changed = checkbox_impl(r, &r, &text, v);
  if (record_buttons && !controls.empty()) controls.back().r = r, controls.back().label = text;  // (the whole row takes the click)
  int s = checkbox_side(r) + px(1);
  label({r.x + s + px(5), r.y, r.w - s - px(5), r.h}, text);
  if (!changed && hovered(r) && in.pressed[0]) {
    v = !v;
    changed = true;
  }
  return changed;
}

bool Context::foldout(const Recti &r, const std::string &text, bool &open, Icon icon) {
  bool hot = hovered(r);
  record_control("foldout", r, text, true);
  const bool pressed = focus_stop(stop_id(id(text) ^ 0xF0), r) == kActivated;
  int a = font.line_height() - px(4);
  draw_icon(open ? Icon::ArrowDown : Icon::ArrowRight, {r.x, r.y + (r.h - a) / 2, a, a}, theme.text);
  int x = r.x + a + px(3);
  if (icon != Icon::None) {
    draw_icon(icon, {x, r.y + (r.h - a) / 2, a, a}, theme.text);
    x += a + px(4);
  }
  label({x, r.y, r.right() - x, r.h}, text, theme.text_bright);
  if (pressed || (hot && in.pressed[0])) open = !open;
  last_widget_ = r;
  last_hovered_ = hot;
  return open;
}

void Context::note_lesson(const std::string &topic) {
  if (!focus_id_ || focus_layer_ != current_layer_ || rect_key(focus_rect_) != rect_key(last_widget_)) return;
  lesson_stop_ = focus_id_;
  lesson_frame_ = frame_;
  lesson_topic_ = topic;
}

const char *Context::focused_lesson() const {
  // Popup bodies run after shortcut dispatch. Their focused stop was drawn one frame earlier.
  if (!focus_id_ || lesson_stop_ != focus_id_ || lesson_topic_.empty()) return nullptr;
  if (focus_layer_ > 0 && (size_t)focus_layer_ > popups_.size()) return nullptr;
  return (lesson_frame_ == frame_ || (focus_layer_ > 0 && lesson_frame_ + 1 == frame_)) ? lesson_topic_.c_str() : nullptr;
}

void Context::keyboard_help(const Recti &anchor, const std::string &text) {
  keyboard_tip_ = true;
  tooltip_text_ = text;
  tooltip_anchor_ = anchor;
}

void Context::tooltip(const std::string &text) {
  if (record_buttons && !text.empty())  // (task 0293: the sweep asks which controls explain themselves)
    tooltip_texts[std::to_string(last_widget_.x) + "," + std::to_string(last_widget_.y) + "," + std::to_string(last_widget_.w) + "," + std::to_string(last_widget_.h)] = text;
  if (keyboard_tip_ || !last_hovered_ || active_ != 0 || text.empty()) return;
  // A pointer left on a combo arrow must not cover the choices it just opened.
  if (current_layer_ < (int)popups_.size()) return;
  if (reason_key_ != 0 && rect_key(last_widget_) == reason_key_ && text != reason_text_) return;  // (a disabled button: its reason, not its help)
  /* An elided button (task 0293): its whole label first, then what the caller says - one tooltip, one timer. */
  const bool elided = elided_key_ != 0 && rect_key(last_widget_) == elided_key_;
  // Brief help stops at an author's line break. Never abbreviate the original label or a disabled reason.
  const bool reason = reason_key_ && rect_key(last_widget_) == reason_key_;
  size_t end = std::string::npos;
  if (brief_tips && !reason && !elided) {
    // Older help uses manual wrapping inside sentences. Keep those lines together.
    for (size_t i = text.find('\n'); i != std::string::npos; i = text.find('\n', i + 1)) {
      if (i && (text[i - 1] == '.' || text[i - 1] == '?' || text[i - 1] == '!')) {
        end = i;
        break;
      }
    }
  }
  const std::string shown = elided && text != elided_label_ ? elided_label_ + "\n" + text :
                            end != std::string::npos && end > 0 ? text.substr(0, end) : text;
  Id key = elided ? rect_key(last_widget_) ^ 0x5BD1E995ull : rect_key(last_widget_) ^ (id(shown) << 1);
  if (key != hover_id_) {
    hover_id_ = key;
    hover_start_ = time;
  }
  double show_at = hover_start_ + 0.5;
  if (time >= show_at) {
    tooltip_text_ = shown;
    tooltip_anchor_ = last_widget_;
  }
  else if (next_wakeup == 0 || show_at < next_wakeup) {
    next_wakeup = show_at;
  }
}

void Context::draw_tooltip() {
  if (tooltip_text_.empty()) return;
  /* Word-wrap to a comfortable width. */
  int maxw = px(380);
  std::vector<std::string> lines;
  std::string cur;
  for (const std::string &para : [&] {
         std::vector<std::string> ps;
         size_t s = 0, e;
         while ((e = tooltip_text_.find('\n', s)) != std::string::npos) { ps.push_back(tooltip_text_.substr(s, e - s)); s = e + 1; }
         ps.push_back(tooltip_text_.substr(s));
         return ps;
       }()) {
    cur.clear();
    for (const std::string &w : split_ws(para)) {
      std::string t = cur.empty() ? w : cur + " " + w;
      if (font.text_width(t) > maxw && !cur.empty()) {
        lines.push_back(cur);
        cur = w;
      }
      else cur = t;
    }
    lines.push_back(cur);
  }
  int w = 0;
  for (auto &l : lines) w = std::max(w, font.text_width(l));
  int lh = font.line_height();
  Recti r{in.mx + px(12), in.my + px(18), w + px(12), (int)lines.size() * lh + px(8)};
  if (keyboard_tip_) r.x = tooltip_anchor_.x, r.y = tooltip_anchor_.bottom() + px(6);
  if (r.right() > canvas.width()) r.x = std::max(0, canvas.width() - r.w - px(2));
  if (r.bottom() > canvas.height()) r.y = std::max(0, (keyboard_tip_ ? tooltip_anchor_.y : in.my) - r.h - px(6));
  canvas.push_clip({0, 0, canvas.width(), canvas.height()});
  canvas.fill_rect({r.x + 2, r.y + 2, r.w, r.h}, Color::hex(0x000000, 90));
  frame(r, theme.tooltip, theme.tooltip_border, px(3));
  for (size_t i = 0; i < lines.size(); i++) canvas.text(font, r.x + px(6), r.y + px(4) + (int)i * lh, lines[i], theme.text_bright);
  canvas.pop_clip();
}

/* ===================================================================== */
/* Text editing                                                           */
/* ===================================================================== */

static size_t utf8_prev(const std::string &s, size_t i) {
  if (i == 0) return 0;
  i--;
  while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
  return i;
}
static size_t utf8_after(const std::string &s, size_t i) {
  if (i >= s.size()) return s.size();
  i++;
  while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
  return i;
}

int Context::edit_text(Id i, const Recti &r, std::string &buf) {
  edit_seen_ = true;
  edit_rect_ = r;
  int result = 0;
  if (in.pressed[0] && !r.contains(in.mx, in.my)) return 2;  // blur commits
  focus_watch(i, r);
  if (in.pressed[0] && r.contains(in.mx, in.my)) {
    edit_select_all_ = false;
    edit_cursor_ = font.hit_index(buf, in.mx - (r.x + px(4)) + edit_scroll_);
  }
  if (in.double_clicked[0] && r.contains(in.mx, in.my)) edit_select_all_ = true;
  auto erase_selection = [&]() {
    if (edit_select_all_) {
      buf.clear();
      edit_cursor_ = 0;
      edit_select_all_ = false;
      return true;
    }
    return false;
  };
  if (!in.text.empty()) {
    erase_selection();
    buf.insert(edit_cursor_, in.text);
    edit_cursor_ += in.text.size();
    result = 1;
  }
  const auto ctrl_key = [&](int key) { return in.key_pressed[key] && (in.chord_mods(key) & MOD_CTRL); };  // (round 548: Ctrl as that key went down)
  if (in.key_pressed[KEY_BACKSPACE]) {
    if (!erase_selection() && edit_cursor_ > 0) {
      size_t p = utf8_prev(buf, edit_cursor_);
      buf.erase(p, edit_cursor_ - p);
      edit_cursor_ = p;
    }
    result = 1;
  }
  if (in.key_pressed[KEY_DELETE]) {
    if (!erase_selection() && edit_cursor_ < buf.size()) buf.erase(edit_cursor_, utf8_after(buf, edit_cursor_) - edit_cursor_);
    result = 1;
  }
  if (in.key_pressed[KEY_LEFT]) { edit_select_all_ = false; edit_cursor_ = utf8_prev(buf, edit_cursor_); }
  if (in.key_pressed[KEY_RIGHT]) { edit_select_all_ = false; edit_cursor_ = utf8_after(buf, edit_cursor_); }
  if (in.key_pressed[KEY_HOME]) { edit_select_all_ = false; edit_cursor_ = 0; }
  if (in.key_pressed[KEY_END]) { edit_select_all_ = false; edit_cursor_ = buf.size(); }
  if (ctrl_key(KEY_A)) edit_select_all_ = true;
  if (ctrl_key(KEY_C) && clipboard_set) clipboard_set(buf);
  if (ctrl_key(KEY_X) && clipboard_set) {
    clipboard_set(buf);
    buf.clear();
    edit_cursor_ = 0;
    result = 1;
  }
  if (ctrl_key(KEY_V) && clipboard_get) {
    std::string clip = clipboard_get();
    for (char &c : clip)
      if (c == '\n' || c == '\r') c = ' ';
    erase_selection();
    buf.insert(edit_cursor_, clip);
    edit_cursor_ += clip.size();
    result = 1;
  }
  if (in.key_pressed[KEY_ENTER] || in.key_pressed[KEY_TAB]) result = 2;
  if (in.key_pressed[KEY_ESCAPE]) result = 3;
  edit_cursor_ = std::min(edit_cursor_, buf.size());

  /* Draw: field, selection, text (scrolled to keep the caret visible), caret. */
  frame(r, theme.field, theme.focus, px(3));
  int inner_w = r.w - px(8);
  int caret_px = font.text_width(buf.c_str(), edit_cursor_);
  if (caret_px - edit_scroll_ > inner_w) edit_scroll_ = caret_px - inner_w;
  if (caret_px - edit_scroll_ < 0) edit_scroll_ = caret_px;
  int tx = r.x + px(4) - edit_scroll_, ty = r.y + (r.h - font.line_height()) / 2;
  canvas.push_clip(r.shrink(px(1)));
  if (edit_select_all_ && !buf.empty())
    canvas.fill_rect({tx, ty, font.text_width(buf), font.line_height()}, theme.selection);
  canvas.text(font, tx, ty, buf, theme.text_bright);
  if (std::fmod(time, 1.0) < 0.5 || result) canvas.fill_rect({tx + caret_px, ty, std::max(1, px(1)), font.line_height()}, theme.text_bright);
  canvas.pop_clip();
  cursor = Cursor::IBeam;
  return result;
}

bool Context::text_field(Id i, const Recti &r, std::string &s, bool *committed, const char *placeholder) {
  if (committed) *committed = false;
  bool hot = hovered(r);
  last_widget_ = r;
  last_hovered_ = hot;
  if (record_buttons) record_control("text", r, placeholder ? placeholder : "", true);
  Id before = 0;
  if (walk_stop(i, r, &before) && edit_id_ != i) begin_edit(i, s, true);
  if (edit_id_ != i) {
    if (hot) cursor = Cursor::IBeam;
    frame(r, theme.field, hot ? theme.field_hover : theme.field_border, px(3));
    canvas.push_clip(r.shrink(px(1)));
    int ty = r.y + (r.h - font.line_height()) / 2;
    if (s.empty() && placeholder) canvas.text(font, r.x + px(4), ty, placeholder, theme.text_dim);
    else canvas.text_ellipsis(font, r.x + px(4), ty, r.w - px(8), s, theme.text);
    canvas.pop_clip();
    if (hot && in.pressed[0]) {
      edit_id_ = i;
      edit_seen_ = true;
      edit_buf_ = s;
      edit_original_ = s;
      edit_scroll_ = 0;
      edit_select_all_ = false;
      edit_cursor_ = font.hit_index(s, in.mx - (r.x + px(4)));
      redraw = true;
    }
    return false;
  }
  int res = edit_text(i, r, edit_buf_);
  bool changed = false;
  if (res == 2) tab_to(before, i);
  if (res == 1) {
    s = edit_buf_;
    changed = true;
  }
  else if (res == 2) {
    s = edit_buf_;
    edit_id_ = 0;
    changed = true;
    if (committed) *committed = true;
  }
  else if (res == 3) {
    changed = s != edit_original_;
    s = edit_original_;
    edit_id_ = 0;
  }
  return changed;
}

std::vector<std::pair<size_t, size_t>> Context::wrap_lines(const std::string &s, int width) {
  std::vector<std::pair<size_t, size_t>> out;
  size_t a = 0;
  while (a <= s.size()) {
    const size_t nl = s.find('\n', a);
    const size_t end = nl == std::string::npos ? s.size() : nl;
    size_t b = a;
    while (b < end) {  // (the longest run of words from a that fits; a word wider than the line is cut)
      size_t fit = b, sp = std::string::npos;
      while (fit < end && font.text_width(s.c_str() + b, utf8_after(s, fit) - b) <= width) {
        if (s[fit] == ' ') sp = fit;
        fit = utf8_after(s, fit);
      }
      if (fit < end && sp != std::string::npos && sp > b) fit = sp + 1;
      if (fit == b) fit = utf8_after(s, b);
      out.push_back({b, fit});
      b = fit;
    }
    if (b == a) out.push_back({a, a});  // (an empty line)
    if (nl == std::string::npos) break;
    a = nl + 1;
  }
  return out;
}

bool Context::text_area(Id i, const Recti &r, std::string &s, uint32_t paper, uint32_t ink) {
  record_control("textarea", r);
  const bool hot = hovered(r);
  last_widget_ = r;
  last_hovered_ = hot;
  const int pad = px(6), lh = font.line_height();
  canvas.fill_rect(r, paper);
  if (edit_id_ != i) {
    canvas.push_clip(r.intersect(canvas.clip()));
    int y = r.y + pad;
    for (const auto &l : wrap_lines(s, r.w - 2 * pad)) {
      canvas.text(font, r.x + pad, y, s.c_str() + l.first, l.second - l.first, ink);
      y += lh;
    }
    canvas.pop_clip();
    if (hot && in.double_clicked[0]) begin_edit(i, s, false);
    return false;
  }
  edit_seen_ = true;
  std::string &buf = edit_buf_;
  const auto lines = wrap_lines(buf, r.w - 2 * pad);
  size_t line = 0;
  for (size_t k = 0; k < lines.size(); k++)
    if (edit_cursor_ >= lines[k].first) line = k;
  auto caret_x = [&](size_t k, size_t at) { return font.text_width(buf.c_str() + lines[k].first, std::min(at, lines[k].second) - lines[k].first); };
  auto at_x = [&](size_t k, int x) { return lines[k].first + font.hit_index(buf.substr(lines[k].first, lines[k].second - lines[k].first), x); };
  if (in.pressed[0] && !r.contains(in.mx, in.my)) {  // (a click away keeps it)
    s = buf;
    edit_id_ = 0;
    return true;
  }
  if (in.pressed[0]) {
    const size_t k = std::min(lines.size() - 1, (size_t)std::max(0, (in.my - r.y - pad) / std::max(1, lh)));
    edit_cursor_ = at_x(k, in.mx - r.x - pad);
  }
  if (in.key_pressed[KEY_ESCAPE]) {
    edit_id_ = 0;
    in.key_pressed[KEY_ESCAPE] = false;
    return false;
  }
  if (in.key_pressed[KEY_ENTER] && (in.chord_mods(KEY_ENTER) & MOD_CTRL)) {  // (round 548: Ctrl as Enter went down)
    s = buf;
    edit_id_ = 0;
    return true;
  }
  if (!in.text.empty()) buf.insert(edit_cursor_, in.text), edit_cursor_ += in.text.size();
  if (in.key_pressed[KEY_ENTER]) buf.insert(edit_cursor_, "\n"), edit_cursor_++;
  if (in.key_pressed[KEY_BACKSPACE] && edit_cursor_ > 0) {
    const size_t p = utf8_prev(buf, edit_cursor_);
    buf.erase(p, edit_cursor_ - p);
    edit_cursor_ = p;
  }
  if (in.key_pressed[KEY_DELETE] && edit_cursor_ < buf.size()) buf.erase(edit_cursor_, utf8_after(buf, edit_cursor_) - edit_cursor_);
  if (in.key_pressed[KEY_LEFT]) edit_cursor_ = utf8_prev(buf, edit_cursor_);
  if (in.key_pressed[KEY_RIGHT]) edit_cursor_ = utf8_after(buf, edit_cursor_);
  if (in.key_pressed[KEY_UP] && line > 0) edit_cursor_ = at_x(line - 1, caret_x(line, edit_cursor_));
  if (in.key_pressed[KEY_DOWN] && line + 1 < lines.size()) edit_cursor_ = at_x(line + 1, caret_x(line, edit_cursor_));
  if (in.key_pressed[KEY_HOME]) edit_cursor_ = lines[line].first;
  if (in.key_pressed[KEY_END]) edit_cursor_ = lines[line].second;
  if (in.key_pressed[KEY_V] && (in.chord_mods(KEY_V) & MOD_CTRL) && clipboard_get) {  // (round 548: Ctrl as V went down)
    const std::string clip = clipboard_get();
    buf.insert(edit_cursor_, clip), edit_cursor_ += clip.size();
  }
  edit_cursor_ = std::min(edit_cursor_, buf.size());
  /* Drawn again with the edit, the caret on its line. */
  const auto drawn = wrap_lines(buf, r.w - 2 * pad);
  canvas.push_clip(r.intersect(canvas.clip()));
  int y = r.y + pad, cx = r.x + pad, cy = y;
  for (size_t k = 0; k < drawn.size(); k++, y += lh) {
    canvas.text(font, r.x + pad, y, buf.c_str() + drawn[k].first, drawn[k].second - drawn[k].first, ink);
    if (edit_cursor_ >= drawn[k].first && (edit_cursor_ <= drawn[k].second || k + 1 == drawn.size()))
      cx = r.x + pad + font.text_width(buf.c_str() + drawn[k].first, std::min(edit_cursor_, drawn[k].second) - drawn[k].first), cy = y;
  }
  if (std::fmod(time, 1.0) < 0.5) canvas.fill_rect({cx, cy, std::max(1, px(1)), lh}, ink);
  canvas.rect_outline(r, theme.focus, std::max(1, px(1)));
  canvas.pop_clip();
  cursor = Cursor::IBeam;
  redraw = true;
  return false;
}

/* Tab moves to the next number or text field, Shift+Tab to the previous one
 * (Unity). The key is consumed so the next field doesn't commit at once. */
void Context::tab_to(Id previous, Id self) {
  if (!in.key_pressed[KEY_TAB]) return;
  in.key_pressed[KEY_TAB] = false;
  in.text.clear();
  focus_from_ = self;
  focus_from_field_ = true;
  pending_layer_ = current_layer_;
  if (!(in.chord_mods(KEY_TAB) & MOD_SHIFT)) focus_next_ = true;  // (round 548: Shift as the Tab went down)
  else if (previous) focus_request_ = previous;
  else focus_wrap_back_ = true;
  redraw = true;
}

void Context::begin_edit(Id i, const std::string &text, bool select_all) {
  focus_id_ = 0;  // (one focus: the field being edited)
  edit_id_ = i;
  edit_seen_ = true;  // started after the field was drawn this frame: don't let end_frame() cancel it
  edit_buf_ = text;
  edit_original_ = text;
  edit_cursor_ = text.size();
  edit_scroll_ = 0;
  edit_select_all_ = select_all;
  redraw = true;
}

/* Number fields accept expressions, like Unity's and Blender's numeric inputs:
 *   2*3+1   (1+2)^2   10 % 3   sqrt(2)   sin(pi/4)   max(1, 2, 3)
 *   +=5  -=1  *=2  /=4      relative to the field's current value
 *   L(0, 10)                Unity: spread linearly across the selected objects
 *   R(-1, 1)                Unity: a random value per selected object
 * Functions: sin cos tan asin acos atan atan2 sqrt abs floor ceil round
 * min max pow exp log log10 clamp lerp deg rad; constants pi tau e. */
namespace {
struct Calc {
  const char *p;
  NumberUnit unit = NumberUnit::Scalar;
  double current = 0;
  int index = 0, count = 1;
  bool ok = true;
  void ws() {
    while (*p == ' ' || *p == '\t') p++;
  }
  bool eat(char c) {
    ws();
    if (*p != c) return false;
    p++;
    return true;
  }
  double call(const std::string &f, const std::vector<double> &a) {
    auto need = [&](size_t n) {
      if (a.size() != n) ok = false;
      return a.size() == n;
    };
    if (f == "sin" && need(1)) return std::sin(a[0]);
    if (f == "cos" && need(1)) return std::cos(a[0]);
    if (f == "tan" && need(1)) return std::tan(a[0]);
    if (f == "asin" && need(1)) return std::asin(a[0]);
    if (f == "acos" && need(1)) return std::acos(a[0]);
    if (f == "atan" && need(1)) return std::atan(a[0]);
    if (f == "atan2" && need(2)) return std::atan2(a[0], a[1]);
    if (f == "sqrt" && need(1)) return std::sqrt(a[0]);
    if (f == "abs" && need(1)) return std::fabs(a[0]);
    if (f == "floor" && need(1)) return std::floor(a[0]);
    if (f == "ceil" && need(1)) return std::ceil(a[0]);
    if (f == "round" && need(1)) return std::round(a[0]);
    if (f == "exp" && need(1)) return std::exp(a[0]);
    if (f == "log" && need(1)) return std::log(a[0]);
    if (f == "log10" && need(1)) return std::log10(a[0]);
    if (f == "pow" && need(2)) return std::pow(a[0], a[1]);
    if (f == "deg" && need(1)) return a[0] * 180.0 / 3.14159265358979323846;
    if (f == "rad" && need(1)) return a[0] * 3.14159265358979323846 / 180.0;
    if (f == "lerp" && need(3)) return a[0] + (a[1] - a[0]) * a[2];
    if (f == "clamp" && need(3)) return std::max(a[1], std::min(a[2], a[0]));
    if ((f == "min" || f == "max") && !a.empty()) {
      double v = a[0];
      for (double x : a) v = f == "min" ? std::min(v, x) : std::max(v, x);
      return v;
    }
    if (f == "l" && need(2)) return count > 1 ? a[0] + (a[1] - a[0]) * index / (double)(count - 1) : a[0];
    if (f == "r" && need(2)) {
      static uint32_t seed = 0x9E3779B9u ^ (uint32_t)std::time(nullptr);
      seed = seed * 1664525u + 1013904223u;
      return a[0] + (a[1] - a[0]) * ((seed >> 8) / 16777216.0);
    }
    ok = false;
    return 0;
  }
  double prim() {
    ws();
    if (eat('(')) {
      double v = expr();
      if (!eat(')')) ok = false;
      return v;
    }
    if (std::isalpha((unsigned char)*p)) {
      std::string name;
      while (std::isalnum((unsigned char)*p) || *p == '_') name += (char)std::tolower((unsigned char)*p++);
      if (eat('(')) {
        std::vector<double> args;
        if (!eat(')')) {
          do args.push_back(expr());
          while (eat(','));
          if (!eat(')')) ok = false;
        }
        return call(name, args);
      }
      if (name == "pi") return 3.14159265358979323846;
      if (name == "tau") return 6.28318530717958647692;
      if (name == "e") return 2.71828182845904523536;
      ok = false;
      return 0;
    }
    char *end;
    double v = std::strtod(p, &end);
    if (end == p) { ok = false; return 0; }
    p = end;
    // A suffix qualifies only the literal on its left. Relative expressions still
    // evaluate from each selected object's unconverted local value.
    ws();
    if (std::isalpha((unsigned char)*p)) {
      std::string suffix;
      while (std::isalpha((unsigned char)*p)) suffix += (char)std::tolower((unsigned char)*p++);
      if (unit == NumberUnit::Metres) {
        if (suffix == "mm") return v / 1000;
        if (suffix == "cm") return v / 100;
        if (suffix == "m") return v;
        if (suffix == "in") return v * 0.0254;
        if (suffix == "ft") return v * 0.3048;
      } else if (unit == NumberUnit::Degrees) {
        if (suffix == "deg") return v;
        if (suffix == "rad") return v * 180 / 3.14159265358979323846;
      }
      ok = false;
    }
    return v;
  }
  double unary() {
    ws();
    if (*p == '-') { p++; return -unary(); }
    if (*p == '+') { p++; return unary(); }
    return power();
  }
  double power() {
    double v = prim();
    ws();
    if (p[0] == '^' || (p[0] == '*' && p[1] == '*')) {
      p += p[0] == '^' ? 1 : 2;
      return std::pow(v, unary());  // right associative, binds tighter than unary minus on its left
    }
    return v;
  }
  double term() {
    double v = unary();
    for (;;) {
      ws();
      if (*p == '*' && p[1] != '*') { p++; v *= unary(); }
      else if (*p == '/') { p++; double d = unary(); v = d != 0 ? v / d : 0; }
      else if (*p == '%') { p++; double d = unary(); v = d != 0 ? std::fmod(v, d) : 0; }
      else return v;
    }
  }
  double expr() {
    double v = term();
    for (;;) {
      ws();
      if (*p == '+') { p++; v += term(); }
      else if (*p == '-') { p++; v -= term(); }
      else return v;
    }
  }
};
}  // namespace

bool eval_number(const std::string &s, double &out, double current, int index, int count, NumberUnit unit) {
  Calc c{s.c_str(), unit};
  c.current = current;
  c.index = index;
  c.count = std::max(1, count);
  c.ws();
  /* Cleared and confirmed: zero, as in Unity (the field's limits still apply). */
  if (!*c.p) {
    out = 0.0;
    return true;
  }
  /* Relative input: "+=2", "-=2", "*=2", "/=2" (Unity, Blender). */
  char rel = 0;
  if ((c.p[0] == '+' || c.p[0] == '-' || c.p[0] == '*' || c.p[0] == '/') && c.p[1] == '=') {
    rel = c.p[0];
    c.p += 2;
  }
  double v = c.expr();
  c.ws();
  if (!c.ok || *c.p || !std::isfinite(v)) return false;
  switch (rel) {
    case '+': v = current + v; break;
    case '-': v = current - v; break;
    case '*': v = current * v; break;
    case '/': v = v != 0 ? current / v : current; break;
    default: break;
  }
  if (!std::isfinite(v)) return false;
  out = v;
  return true;
}

bool Context::scrub(Id i, const Recti &r, float &v, float speed, float mn, float mx, bool *clicked) {
  bool hot = hovered(r);
  if (clicked) *clicked = false;
  if (hot) cursor = Cursor::ResizeH;
  if (hot && in.pressed[0] && active_ == 0) {
    active_ = i;
    dragging_value_ = false;
    scrub_id_ = i;
    scrub_preview_ = drag_start_value_ = v;
    drag_press_x_ = in.mx;
  }
  bool changed = false;
  if (active_ == i) {
    cursor = Cursor::ResizeH;
    if (cancel_scrub_ && scrub_id_ == i) {
      active_ = scrub_id_ = 0;
      dragging_value_ = false;
      if (defer_scrubs || v == drag_start_value_) return false;
      v = drag_start_value_;
      return true;
    }
    const bool finger = touch_scroll && in.touch;
    if (!finger && std::abs(in.mx - drag_press_x_) > px(3)) dragging_value_ = true;
    if (finger && in.down[0] && finger_sideways(drag_press_x_)) dragging_value_ = finger_widget_drag_ = true;  // (task 0215)
    if (dragging_value_) {
      float mod = in.shift() ? 4.0f : (in.alt() ? 0.25f : 1.0f);
      float nv = clampf(drag_start_value_ + (in.mx - drag_press_x_) * speed * mod, mn, mx);
      scrub_preview_ = nv;
      if ((!defer_scrubs || in.released[0]) && nv != v) {
        v = nv;
        changed = true;
      }
    }
    if (in.released[0]) {
      scrub_id_ = 0;
      if (!dragging_value_ && clicked) *clicked = true;
      active_ = 0;
    }
  }
  return changed;
}

bool Context::float_field(Id i, const Recti &r, float &v, float speed, float mn, float mx, const char *fmt, NumberUnit unit) {
  last_widget_ = r;
  last_hovered_ = hovered(r);
  record_control("number", r, "", true);
  Id before = 0;  // the stop drawn before this one (Shift+Tab)
  if (walk_stop(i, r, &before) && edit_id_ != i) begin_edit(i, strprintf("%g", v), true);
  if (edit_id_ == i) {
    int res = edit_text(i, r, edit_buf_);
    if (res == 2 || res == 3) {
      edit_id_ = 0;
      double d;
      if (res == 3) in.key_pressed[KEY_ESCAPE] = false;
      else tab_to(before, i);
      if (res == 2 && eval_number(edit_buf_, d, v, 0, 1, unit)) {
        commit_ = {i, edit_buf_, -1, frame_};
        float nv = (float)std::max(double(mn), std::min(double(mx), d));
        bool changed = nv != v;
        v = nv;
        return changed;
      }
    }
    return false;
  }
  bool clicked = false;
  bool changed = scrub(i, r, v, speed, mn, mx, &clicked);
  frame(r, theme.field, last_hovered_ || active_ == i ? theme.field_hover : theme.field_border, px(3));
  /* %.3g would show 2000 as "2e+03": large values get their digits. */
  const bool preview = defer_scrubs && dragging_value_ && active_ == scrub_id_ &&
                       (active_ == i || active_ == (i ^ 0x55) || active_ == (i ^ 0xAB));
  const float shown = preview ? clampf(scrub_preview_, mn, mx) : v;
  std::string s = strprintf(std::fabs(shown) >= 1000.0f && std::fabs(shown) < 1e9f && std::strcmp(fmt, "%.3g") == 0 ? "%.7g" : fmt, shown);
  canvas.push_clip(r.shrink(px(1)));
  // A narrow numeric field may need the padding to show all four digits.
  const int inset = std::max(px(1), std::min(px(4), r.w - px(1) - font.text_width(s)));
  canvas.text(font, r.x + inset, r.y + (r.h - font.line_height()) / 2, s, theme.text);
  canvas.pop_clip();
  if (clicked) begin_edit(i, strprintf("%g", v), true);
  return changed;
}

bool Context::int_field(Id i, const Recti &r, int &v, int mn, int mx) {
  float f = (float)v;
  bool changed = float_field(i, r, f, 0.1f, (float)mn, (float)mx, "%.0f");
  if (!changed) return false;
  int nv = f <= (float)mn ? mn : f >= (float)mx ? mx : (int)std::lround(f);
  if (nv != v) {
    v = std::max(mn, std::min(mx, nv));
    return true;
  }
  return false;
}

bool Context::drag_label(Id i, const Recti &r, const std::string &text, float &v, float speed, uint32_t color) {
  record_control("draglabel", r, text);
  bool changed = scrub(i, r, v, speed, -1e30f, 1e30f, nullptr);
  label(r, text, color ? color : theme.text);
  return changed;
}

/* The axis letter's column and the gap between the three (round 509: vec3_min_width and vec3_field agree on them). */
static int vec3_axis_width(Context &u) {
  int width = std::min(26, u.px(20));
  for (const char *n : {"X", "Y", "Z"}) width = std::max(width, u.font.text_width(n) + u.px(4));
  return width;
}
static int vec3_gap(const Context &u) { return u.px(3); }

int Context::vec3_min_width() {
  return 3 * (vec3_axis_width(*this) + font.text_width("0000") + px(6)) + 2 * vec3_gap(*this);
}

int Context::vec3_compact_width(int axes) {
  return axes * (vec3_axis_width(*this) + font.text_width("0000") + 2 * px(1)) + (axes - 1) * px(1);
}

bool Context::vec3_field(Id i, const Recti &r, Vec3 &v, float speed, NumberUnit unit, Recti first_axis) {
  bool changed = false;
  // Partition the row rather than expanding any hit box into its neighbour. Below
  // the preferred width, spend the gaps first and keep room for the numeric input.
  const int target = vec3_axis_width(*this), digits = font.text_width("0000");
  const int start = first_axis.empty() ? 0 : 1, count = 3 - start;
  const int gap = r.w < count * (target + digits + px(6)) + (count - 1) * vec3_gap(*this) ? px(1) : vec3_gap(*this);
  const int cw = (r.w - (count - 1) * gap) / count;
  if (cw < 2) return false;
  const char *names[3] = {"X", "Y", "Z"};
  uint32_t cols[3] = {theme.axis_x, theme.axis_y, theme.axis_z};
  for (int k = 0; k < 3; k++) {
    const Recti c = k < start ? first_axis : Recti{r.x + (k - start) * (cw + gap), r.y, cw, r.h};
    const int letter = font.text_width(names[k]) + px(1);
    const int lw = std::min(c.w / 2, std::max(letter, std::min(target, c.w - digits - 2 * px(1))));
    Id ki = i * 31 + k + 1;
    changed |= drag_label(ki ^ 0x55, {c.x, c.y, lw, c.h}, names[k], v[k], speed, Color::mix(theme.text, cols[k], 0.35f));
    changed |= float_field(ki, {c.x + lw, c.y, c.w - lw, c.h}, v[k], speed, -1e30f, 1e30f, "%.3g", unit);
    if (commit_.frame == frame_ && commit_.id == ki) commit_ = {i, commit_.expr, k, frame_};  // report as the vec3 field
  }
  return changed;
}

bool Context::number_committed(Id i, std::string *expr, int *component) const {
  if (commit_.frame != frame_ || commit_.id != i) return false;
  if (expr) *expr = commit_.expr;
  if (component) *component = commit_.component;
  return true;
}

/* A finger on a slider or a number in Tablet Mode (task 0215): has it gone sideways - 6 px, more across than up or down
 * - so it edits the value rather than scrolling? Once it has, the scroll can't take the press. */
bool Context::finger_sideways(int press_x) const {
  const int dx = std::abs(in.mx - press_x), dy = std::abs(in.my - finger_press_y_);
  return dx >= px(6) && dx > dy;
}

bool Context::slider(Id i, const Recti &r, float &v, float mn, float mx) {
  record_control("slider", r, {}, true);
  bool hot = hovered(r);
  bool changed = false;
  if (focus_stop(i, r) && focus_start_id_ == i && (fk_.left || fk_.right)) {  // (Left / Right: a twentieth of the range, Shift a hundredth)
    const float step = (mx - mn) * (fk_.shift ? 0.01f : 0.05f), nv = clampf(v + (fk_.right ? step : -step), std::min(mn, mx), std::max(mn, mx));
    if (nv != v) v = nv, changed = true;
    fk_.left = fk_.right = false;
  }
  if (hot && in.pressed[0]) active_ = i, slider_press_x_ = in.mx;
  const bool finger = touch_scroll && in.touch;
  if (active_ == i && finger && !finger_widget_drag_ && in.down[0] && finger_sideways(slider_press_x_)) finger_widget_drag_ = true;
  if (active_ == i && (!finger || finger_widget_drag_ || in.released[0])) {
    float t = saturate((in.mx - r.x) / (float)std::max(1, r.w));
    float nv = mn + (mx - mn) * t;
    if (nv != v) { v = nv; changed = true; }
    if (in.released[0]) active_ = 0;
  }
  int cy = r.y + r.h / 2;
  canvas.fill_round_rect({r.x, cy - px(2), r.w, px(4)}, px(2), theme.field);
  float t = mx > mn ? saturate((v - mn) / (mx - mn)) : 0;
  canvas.fill_round_rect({r.x, cy - px(2), (int)(r.w * t), px(4)}, px(2), theme.focus);
  canvas.fill_circle(r.x + r.w * t, (float)cy, (float)px(6), hot || active_ == i ? theme.text_bright : theme.text);
  last_widget_ = r;
  last_hovered_ = hot;
  return changed;
}

/* The first row past `from` in direction `dir` (+1 down, -1 up) that can be chosen, or -1 when there is none that way.
 * Headings and separators are not choices (round 513). */
static int combo_choosable_from(const char *const *options, int count, int from, int dir) {
  for (int step = 1; step <= count; step++) {
    const int k = from + dir * step;
    if (k < 0 || k >= count) break;
    if (Context::combo_choosable(options[k])) return k;
  }
  return -1;
}

static int combo_snap(const char *const *options, int count, int k) {
  k = std::max(0, std::min(count - 1, k));
  if (count <= 0 || Context::combo_choosable(options[k])) return k;
  const int down = combo_choosable_from(options, count, k, 1);
  return down >= 0 ? down : combo_choosable_from(options, count, k, -1);
}

bool Context::combo(Id i, const Recti &r, int &v, const char *const *options, int count) {
  bool changed = false;
  auto it = int_results_.find(i);
  if (it != int_results_.end()) {
    changed = v != it->second;
    v = it->second;
    int_results_.erase(it);
  }
  bool hot = hovered(r);
  combo_rects_[i] = r;
  const std::string cur = (v >= 0 && v < count && combo_choosable(options[v])) ? options[v] : "";  // (never a heading's text)
  if (record_buttons) record_control("combo", r, cur, true);
  if (focus_start_id_ == i && focus_id_ == i && popup_open(i)) combo_keys(i, options, count);  // (its list is open: Up / Down / Enter / Esc are the list's)
  const bool keyed_open = focus_stop(i, r) == kActivated && !popup_open(i);
  frame(r, theme.button, hot ? theme.field_hover : theme.border, px(3));
  label({r.x + px(5), r.y, r.w - r.h - px(5), r.h}, cur, theme.text_bright);
  int a = font.line_height() - px(6);
  if (r.w >= a + px(5)) draw_icon(Icon::ArrowDown, {r.right() - a - px(5), r.y + (r.h - a) / 2, a, a}, theme.text);  // (a combo narrower than its arrow and margin would draw it left of itself)
  if (keyed_open) {
    combo_open(i, r);
    combo_hi_[i] = combo_snap(options, count, v);  // (the highlight starts on the chosen row; a heading is not one)
  }
  if (hot && in.pressed[0]) {
    if (popup_open(i)) {
      /* Closing it again: only it when it sits on a dialog. */
      if (current_layer_ > 0) {
        for (size_t k = 0; k < popups_.size(); k++)
          if (popups_[k].id == i) {
            popups_.resize(k);
            break;
          }
        redraw = true;
      }
      else close_popups();
    }
    else combo_open(i, r);
    consume_click();
  }
  /* The list draws at the end of the frame, after the caller's option strings may be gone (a list built each frame,
   * like the Layout dropdown's): it keeps its own copy, made only while it is open. */
  if (popup_open(i)) {
    std::vector<std::string> opts(options, options + std::max(0, count));
    const int hi = focus_id_ == i ? combo_hi_[i] : -1;  // (opened by key: the row Enter would pick)
    /* Round 513: the list is as wide as its longest row (a menu row's check column, text and margins) - a long option in
     * a narrow combo was cut. The combo's own width and 120 px stay the least. */
    int list_w = std::max(r.w, px(120));
    for (const std::string &o : opts) {
      const char *t = o.c_str();
      if (combo_is_separator(t)) continue;
      if (combo_is_heading(t)) t += 1;
      list_w = std::max(list_w, font.text_width(t) + font.line_height() + px(24));
    }
    popup(i, list_w, [this, i, v, hi, opts = std::move(opts)] {
      for (int k = 0; k < (int)opts.size(); k++) {
        const char *o = opts[(size_t)k].c_str();
        if (combo_is_separator(o)) {
          menu_separator();
          continue;
        }
        if (combo_is_heading(o)) {
          if (k > 0) menu_separator();
          const Recti hr = popup_row();
          record_control("heading", hr, o + 1);
          canvas.text(font, hr.x + px(8), hr.y + (hr.h - font.line_height()) / 2, o + 1, theme.text_dim);
          continue;
        }
        if (k == hi) canvas.fill_rect({popup_area_.x, popup_cursor_y_, popup_area_.w, row_h()}, theme.selection);
        if (menu_item(opts[(size_t)k].c_str(), nullptr, k == v)) {
          int_results_[i] = k;
          redraw = true;
        }
        if (favorite_request == opts[(size_t)k]) favorite_request.clear();  // (an option, not a command: no favorite)
      }
    });
  }
  last_widget_ = r;
  last_hovered_ = hot;
  return changed;
}

/* A combo's list opened: inside a popup (a dialog such as Preferences) it stacks on it instead of closing it. */
void Context::combo_open(Id i, const Recti &r) {
  const bool nested = current_layer_ > 0;
  open_popup(i, r, nested);
  popups_.back().list = true;  // (task 0264)
  if (nested) {
    popups_.back().submenu = false;  // still drops down below the field
    popups_.back().dropdown = true;
  }
}

/* The keys of a combo that has the focus and an open list: Up / Down move the highlighted row, Enter or Space pick it, Esc
 * closes the list and the focus stays on the combo (Tab closes it and walks on). */
void Context::combo_keys(Id i, const char *const *options, int count) {
  int &hi = combo_hi_[i];
  hi = combo_snap(options, count, hi);
  /* Up / Down skip headings and separators and stop at the ends (round 513). */
  if (fk_.down) hi = std::max(hi, combo_choosable_from(options, count, hi, 1));
  if (fk_.up) {
    const int up = combo_choosable_from(options, count, hi, -1);
    if (up >= 0) hi = up;
  }
  fk_.up = fk_.down = false;
  if (fk_.activate && count > 0 && hi >= 0) int_results_[i] = hi;
  if (fk_.activate || fk_.esc || fk_.tab) close_popup(i);
  fk_.activate = fk_.esc = false;
  redraw = true;
}

/* HSV <-> RGB for the colour picker (h, s, v in 0..1). */
static Vec3 hsv_to_rgb(float h, float s, float v) {
  h = (h - std::floor(h)) * 6.0f;
  const int i = (int)h % 6;
  const float f = h - std::floor(h), p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  switch (i) {
    case 0: return {v, t, p};
    case 1: return {q, v, p};
    case 2: return {p, v, t};
    case 3: return {p, q, v};
    case 4: return {t, p, v};
    default: return {v, p, q};
  }
}
static Vec3 rgb_to_hsv(Vec3 c) {
  const float mx = std::max({c.x, c.y, c.z}), mn = std::min({c.x, c.y, c.z}), d = mx - mn;
  float h = 0;
  if (d > 1e-6f) {
    if (mx == c.x) h = (c.y - c.z) / d + (c.y < c.z ? 6.0f : 0.0f);
    else if (mx == c.y) h = (c.z - c.x) / d + 2.0f;
    else h = (c.x - c.y) / d + 4.0f;
    h /= 6.0f;
  }
  return {h, mx > 0 ? d / mx : 0.0f, mx};
}

/* A transparency checkerboard behind a colour with alpha. */
static void checker(Canvas &c, const Recti &r, int cell) {
  c.fill_rect(r, Color::hex(0xCCCCCC));
  c.push_clip(r);
  for (int y = r.y; y < r.bottom(); y += cell)
    for (int x = r.x + (((y - r.y) / cell) % 2) * cell; x < r.right(); x += cell * 2) c.fill_rect({x, y, cell, cell}, Color::hex(0x8C8C8C));
  c.pop_clip();
}

namespace {
uint32_t display(Vec3 c) {  // (a linear colour as the screen shows it)
  return 0xFF000000u | (uint32_t)display::linear_to_srgb8(c.x) << 16 | (uint32_t)display::linear_to_srgb8(c.y) << 8 | display::linear_to_srgb8(c.z);
}
constexpr size_t kWidgetPointsMax = 32;  // (as a ramp's or curve's text keeps)
}  // namespace

bool Context::color_ramp(Id i, const Recti &r, std::vector<RampStop> &st, int interp, int &sel) {
  record_control("ramp", r);
  if (st.size() < 2) st = {{0.0f, Vec3(0.0f)}, {1.0f, Vec3(1.0f)}};
  const int hh = px(10);
  const Recti bar{r.x, r.y, std::max(8, r.w), std::max(6, r.h - hh)};
  auto pos_x = [&](float p) { return (float)bar.x + p * (float)(bar.w - 1); };
  auto at_x = [&](int x) { return std::max(0.0f, std::min(1.0f, (x - bar.x) / (float)std::max(1, bar.w - 1))); };
  for (int x = bar.x; x < bar.right(); x++) canvas.vline(x, bar.y, bar.bottom() - 1, display(ramp_eval(st, at_x(x), interp)));
  canvas.rect_outline(bar, theme.border);
  bool changed = false;
  sel = std::max(0, std::min((int)st.size() - 1, sel));
  const bool remove = is_active(i) && in.my > r.bottom() + px(24) && st.size() > 2;
  for (size_t k = 0; k < st.size(); k++) {
    const float x = pos_x(st[k].pos);
    const Vec2 a{x, (float)bar.bottom()}, b{x - px(5), (float)bar.bottom() + hh}, c{x + px(5), (float)bar.bottom() + hh};
    const bool picked = (int)k == sel;
    canvas.fill_triangle(a, b, c, picked ? (remove ? theme.text_dim : theme.accent) : theme.text);
    canvas.fill_rect({(int)x - px(3), bar.bottom() + hh - px(3), px(6), px(3)}, display(st[k].color));
  }
  if (is_active(i)) {
    const bool finger = touch_scroll && in.touch;
    if (finger && !finger_widget_drag_ && in.down[0] && finger_sideways((int)(widget_grab_.x + pos_x(st[(size_t)sel].pos)))) finger_widget_drag_ = true;
    if (in.down[0] && !remove && (!finger || finger_widget_drag_)) {
      const float moved = at_x(in.mx - (int)widget_grab_.x);  // (from where it was taken: a click to pick doesn't move it - review 329)
      if (moved != st[(size_t)sel].pos) st[(size_t)sel].pos = moved, changed = true;
      /* kept in order: the dragged stop follows its colour past a neighbour */
      while (sel > 0 && st[(size_t)sel].pos < st[(size_t)sel - 1].pos) std::swap(st[(size_t)sel], st[(size_t)sel - 1]), sel--;
      while (sel + 1 < (int)st.size() && st[(size_t)sel].pos > st[(size_t)sel + 1].pos) std::swap(st[(size_t)sel], st[(size_t)sel + 1]), sel++;
    }
    if (!in.down[0]) {
      if (remove) st.erase(st.begin() + sel), sel = std::max(0, sel - 1), changed = true;
      clear_active();
    }
    redraw = true;
    return changed;
  }
  const Recti grab{r.x - px(6), r.y, r.w + px(12), r.h + px(2)};
  const bool finger = touch_scroll && in.touch;
  if (widget_tap_ == i && in.released[0]) {  // (a finger's tap on the bar, not a scroll: the stop now)
    widget_tap_ = 0;
    if (!touch_scrolled_ && hovered(bar)) return ramp_add_stop(st, at_x(in.mx), interp, sel);
  }
  if (!hovered(grab) || !in.pressed[0]) return false;
  int near = -1;
  float best = (float)px(7);
  for (size_t k = 0; k < st.size(); k++) {
    const float d = std::fabs(pos_x(st[k].pos) - in.mx);
    if (d < best) best = d, near = (int)k;
  }
  if (near < 0 && in.my >= bar.bottom()) return false;
  if (near < 0 && finger) return widget_tap_ = i, false;  // (a finger may be scrolling: it adds on release)
  if (near < 0) {  // (a click on the bar: a stop there, of the colour the ramp has there)
    changed = ramp_add_stop(st, at_x(in.mx), interp, sel);
    near = sel;
  }
  sel = near;
  widget_grab_ = {in.mx - pos_x(st[(size_t)sel].pos), 0.0f};
  set_active(i);
  if (!finger) consume_click();
  return changed;
}

/* A stop at t of the colour the ramp has there (no more than kWidgetPointsMax). */
bool Context::ramp_add_stop(std::vector<RampStop> &st, float t, int interp, int &sel) {
  if (st.size() >= kWidgetPointsMax) return false;
  RampStop s{t, ramp_eval(st, t, interp)};
  const auto it = std::upper_bound(st.begin(), st.end(), s, [](const RampStop &x, const RampStop &y) { return x.pos < y.pos; });
  sel = (int)(it - st.begin());  // (before the insert: `insert(...) - begin()` may read begin() first, from the old storage - GCC did)
  st.insert(it, s);
  return true;
}

bool Context::curve_field(Id i, const Recti &r, std::vector<Vec2> &pts, int &sel) {
  record_control("curve", r);
  if (pts.size() < 2) pts = {{0.0f, 0.0f}, {1.0f, 1.0f}};
  canvas.fill_rect(r, theme.field);
  for (int k = 1; k < 4; k++) {
    canvas.vline(r.x + r.w * k / 4, r.y, r.bottom() - 1, theme.border);
    canvas.hline(r.x, r.right() - 1, r.y + r.h * k / 4, theme.border);
  }
  canvas.rect_outline(r, theme.border);
  auto to_px = [&](Vec2 p) { return Vec2{r.x + p.x * (r.w - 1), r.bottom() - 1 - p.y * (r.h - 1)}; };
  auto from_px = [&](int x, int y) { return Vec2{std::max(0.0f, std::min(1.0f, (x - r.x) / (float)std::max(1, r.w - 1))), std::max(0.0f, std::min(1.0f, (r.bottom() - 1 - y) / (float)std::max(1, r.h - 1)))}; };
  Vec2 prev = to_px({0.0f, curve_eval(pts, 0.0f)});
  for (int x = 1; x < r.w; x++) {
    const float fx = x / (float)std::max(1, r.w - 1);
    const Vec2 p = to_px({fx, curve_eval(pts, fx)});
    canvas.line(prev.x, prev.y, p.x, p.y, theme.text, 1.5f);
    prev = p;
  }
  sel = std::max(0, std::min((int)pts.size() - 1, sel));
  const bool remove = is_active(i) && pts.size() > 2 && (in.mx < r.x - px(20) || in.mx > r.right() + px(20) || in.my < r.y - px(20) || in.my > r.bottom() + px(20));
  for (size_t k = 0; k < pts.size(); k++) {
    const Vec2 p = to_px(pts[k]);
    canvas.fill_circle(p.x, p.y, (float)px(4), (int)k == sel ? (remove ? theme.text_dim : theme.accent) : theme.text);
  }
  bool changed = false;
  if (is_active(i)) {
    const bool finger = touch_scroll && in.touch;
    if (finger && !finger_widget_drag_ && in.down[0] && finger_sideways((int)(widget_grab_.x + to_px(pts[(size_t)sel]).x))) finger_widget_drag_ = true;
    if (in.down[0] && !remove && (!finger || finger_widget_drag_)) {
      const Vec2 to = from_px(in.mx - (int)widget_grab_.x, in.my - (int)widget_grab_.y);
      if (to.x != pts[(size_t)sel].x || to.y != pts[(size_t)sel].y) pts[(size_t)sel] = to, changed = true;
      while (sel > 0 && pts[(size_t)sel].x < pts[(size_t)sel - 1].x) std::swap(pts[(size_t)sel], pts[(size_t)sel - 1]), sel--;
      while (sel + 1 < (int)pts.size() && pts[(size_t)sel].x > pts[(size_t)sel + 1].x) std::swap(pts[(size_t)sel], pts[(size_t)sel + 1]), sel++;
    }
    if (!in.down[0]) {
      if (remove) pts.erase(pts.begin() + sel), sel = std::max(0, sel - 1), changed = true;
      clear_active();
    }
    redraw = true;
    return changed;
  }
  const bool finger = touch_scroll && in.touch;
  if (widget_tap_ == i && in.released[0]) {  // (a finger's tap in the box: the point now)
    widget_tap_ = 0;
    if (!touch_scrolled_ && hovered(r)) return curve_add_point(pts, from_px(in.mx, in.my), sel);
  }
  if (!hovered(r) || !in.pressed[0]) return false;
  int near = -1;
  float best = (float)px(8);
  for (size_t k = 0; k < pts.size(); k++) {
    const float d = length(to_px(pts[k]) - Vec2{(float)in.mx, (float)in.my});
    if (d < best) best = d, near = (int)k;
  }
  if (near < 0 && finger) return widget_tap_ = i, false;
  if (near < 0) changed = curve_add_point(pts, from_px(in.mx, in.my), sel), near = sel;
  sel = near;
  widget_grab_ = Vec2{(float)in.mx, (float)in.my} - to_px(pts[(size_t)sel]);
  set_active(i);
  if (!finger) consume_click();
  return changed;
}

bool Context::curve_add_point(std::vector<Vec2> &pts, Vec2 p, int &sel) {
  if (pts.size() >= kWidgetPointsMax) return false;
  const auto it = std::upper_bound(pts.begin(), pts.end(), p, [](const Vec2 &a, const Vec2 &b) { return a.x < b.x; });
  sel = (int)(it - pts.begin());  // (before the insert, as in ramp_add_stop)
  pts.insert(it, p);
  return true;
}

bool Context::color_field(Id i, const Recti &r, Vec3 &c, float *alpha) {
  record_control("color", r, {}, true);
  bool changed = false;
  const bool keyed_open = focus_stop(i, r) == kActivated && !popup_open(i);
  auto it = color_results_.find(i);
  if (it != color_results_.end()) {
    const Vec4 res = it->second;
    changed = c != res.xyz() || (alpha && *alpha != res.w);
    c = res.xyz();
    if (alpha) *alpha = res.w;
    color_results_.erase(it);
  }
  bool hot = hovered(r);
  const Recti inner = r.shrink(px(1));
  canvas.fill_rect(inner, Color::from(c));
  if (alpha) {
    const int bh = std::max(2, px(3));
    Recti bar{inner.x, inner.bottom() - bh, inner.w, bh};
    canvas.fill_rect(bar, 0xFF000000);
    canvas.fill_rect({bar.x, bar.y, (int)(bar.w * saturate(*alpha) + 0.5f), bar.h}, 0xFFFFFFFF);
  }
  canvas.rect_outline(r, hot ? theme.text_bright : theme.border);
  if (keyed_open || (hot && in.pressed[0])) {
    color_edit_[i] = Vec4(c.x, c.y, c.z, alpha ? *alpha : 1.0f);
    color_has_alpha_[i] = alpha != nullptr;
    color_before_[i] = color_edit_[i];
    open_popup(i, r);
    if (keyed_open) focus_enter_popup();  // (opened by key: the picker's first control has the focus, its sliders are Left / Right's)
    else consume_click();
  }
  popup(i, px(270), [this, i] {
    Vec4 &e = color_edit_[i];
    const bool has_alpha = color_has_alpha_[i];
    Vec3 hsv = rgb_to_hsv(e.xyz());
    if (color_hue_.count(i) && hsv.y < 1e-4f) hsv.x = color_hue_[i];  // keep the hue of a grey
    bool ch = false;
    /* New colour beside the one it started as (click the old one to go back). */
    Recti sw = popup_row(px(28)).shrink(px(4));
    Recti now{sw.x, sw.y, sw.w / 2, sw.h}, was{sw.x + sw.w / 2, sw.y, sw.w - sw.w / 2, sw.h};
    checker(canvas, sw, px(5));
    canvas.fill_rect(now, Color::from(e.xyz(), has_alpha ? e.w : 1.0f));
    const Vec4 old = color_before_[i];
    canvas.fill_rect(was, Color::from(old.xyz(), has_alpha ? old.w : 1.0f));
    canvas.rect_outline(sw, theme.border);
    if (hovered(was) && in.pressed[0]) {
      e = old;
      ch = true;
      consume_click();
    }
    /* Saturation (across) and value (up) for the current hue, and the hue strip. */
    Recti area = popup_row(px(150)).shrink(px(4));
    const int strip = px(18);
    Recti sq{area.x, area.y, area.w - strip - px(6), area.h}, hue{area.right() - strip, area.y, strip, area.h};
    Image &img = color_square_;
    if (img.width != sq.w || img.height != sq.h || color_square_hue_ != hsv.x) {
      img.resize(sq.w, sq.h);
      for (int y = 0; y < sq.h; y++)
        for (int x = 0; x < sq.w; x++)
          img.row(y)[x] = Color::from(hsv_to_rgb(hsv.x, x / (float)std::max(1, sq.w - 1), 1.0f - y / (float)std::max(1, sq.h - 1)));
      color_square_hue_ = hsv.x;
    }
    canvas.blit(img, sq.x, sq.y);
    for (int y = 0; y < hue.h; y++) canvas.hline(hue.x, hue.right(), hue.y + y, Color::from(hsv_to_rgb(1.0f - y / (float)hue.h, 1, 1)));
    const Id sq_id = i ^ 0x5A5A1ull, hue_id = i ^ 0x5A5A2ull;
    if (hovered(sq) && in.pressed[0]) active_ = sq_id;
    if (hovered(hue) && in.pressed[0]) active_ = hue_id;
    if (active_ == sq_id || active_ == hue_id) {
      if (active_ == sq_id) {
        hsv.y = saturate((in.mx - sq.x) / (float)std::max(1, sq.w - 1));
        hsv.z = saturate(1.0f - (in.my - sq.y) / (float)std::max(1, sq.h - 1));
      }
      else hsv.x = saturate(1.0f - (in.my - hue.y) / (float)std::max(1, hue.h));
      color_hue_[i] = hsv.x;
      const Vec3 rgb = hsv_to_rgb(hsv.x, hsv.y, hsv.z);
      e = Vec4(rgb.x, rgb.y, rgb.z, e.w);
      ch = true;
      if (in.released[0] || !in.down[0]) active_ = 0;
    }
    /* Markers: a ring at the colour, a bar on the hue. */
    const float mx = sq.x + hsv.y * (sq.w - 1), my = sq.y + (1.0f - hsv.z) * (sq.h - 1);
    canvas.circle(mx, my, (float)px(5), hsv.z > 0.5f ? 0xFF000000 : 0xFFFFFFFF, (float)px(1.5f));
    const int hy = hue.y + (int)((1.0f - hsv.x) * hue.h);
    canvas.rect_outline({hue.x - px(2), hy - px(2), hue.w + px(4), px(4)}, 0xFFFFFFFF);
    /* Channels: RGB 0-255 (Unity's default), RGB 0-1, or HSV. */
    static const char *modes[] = {"RGB 0-255", "RGB 0-1.0", "HSV"};
    Recti mr = popup_row(row_h() + px(2));
    combo(i * 31 + 5, {mr.x + px(8), mr.y + px(1), mr.w - px(16), mr.h - px(2)}, color_mode_, modes, 3);
    const char *names[3] = {color_mode_ == 2 ? "H" : "R", color_mode_ == 2 ? "S" : "G", color_mode_ == 2 ? "V" : "B"};
    for (int k = 0; k < 3; k++) {
      Recti row = popup_row(row_h());
      label({row.x + px(8), row.y, px(16), row.h}, names[k]);
      Recti sl{row.x + px(26), row.y, row.w - px(90), row.h};
      /* The slider's track shows where that channel takes the colour. */
      Recti track = sl.shrink(px(5));
      for (int x = 0; x < track.w; x++) {
        const float t = x / (float)std::max(1, track.w - 1);
        Vec3 cc;
        if (color_mode_ == 2) {
          Vec3 h2 = hsv;
          h2[k] = t;
          cc = hsv_to_rgb(h2.x, h2.y, h2.z);
        }
        else {
          cc = e.xyz();
          cc[k] = t;
        }
        canvas.vline(track.x + x, track.y, track.bottom(), Color::from(cc));
      }
      float v = color_mode_ == 2 ? hsv[k] : e[k];
      bool cv = slider(i * 7 + k, sl, v, 0, 1);
      if (color_mode_ == 0) {
        int b = (int)(v * 255.0f + 0.5f);
        if (int_field(i * 13 + k, {row.right() - px(58), row.y + px(1), px(50), row.h - px(2)}, b, 0, 255)) {
          v = b / 255.0f;
          cv = true;
        }
      }
      else cv |= float_field(i * 13 + k, {row.right() - px(58), row.y + px(1), px(50), row.h - px(2)}, v, 0.005f, 0, 1, "%.3f");
      if (cv) {
        if (color_mode_ == 2) {
          hsv[k] = v;
          color_hue_[i] = hsv.x;
          const Vec3 rgb = hsv_to_rgb(hsv.x, hsv.y, hsv.z);
          e = Vec4(rgb.x, rgb.y, rgb.z, e.w);
        }
        else e[k] = v;
        ch = true;
      }
    }
    if (has_alpha) {
      Recti row = popup_row(row_h());
      label({row.x + px(8), row.y, px(16), row.h}, "A");
      Recti sl{row.x + px(26), row.y, row.w - px(90), row.h};
      Recti track = sl.shrink(px(5));
      checker(canvas, track, px(4));
      for (int x = 0; x < track.w; x++) canvas.vline(track.x + x, track.y, track.bottom(), Color::from(e.xyz(), x / (float)std::max(1, track.w - 1)));
      float a = e.w;
      bool ca = slider(i * 7 + 3, sl, a, 0, 1);
      if (color_mode_ == 0) {
        int b = (int)(a * 255.0f + 0.5f);
        if (int_field(i * 13 + 3, {row.right() - px(58), row.y + px(1), px(50), row.h - px(2)}, b, 0, 255)) {
          a = b / 255.0f;
          ca = true;
        }
      }
      else ca |= float_field(i * 13 + 3, {row.right() - px(58), row.y + px(1), px(50), row.h - px(2)}, a, 0.005f, 0, 1, "%.3f");
      if (ca) {
        e.w = a;
        ch = true;
      }
    }
    /* Hex, as Unity shows it: RRGGBB, plus AA when there is an alpha. */
    Recti hr = popup_row(row_h() + px(4));
    auto b8 = [](float v) { return (int)(saturate(v) * 255 + 0.5f); };
    std::string hex = has_alpha ? strprintf("%02X%02X%02X%02X", b8(e.x), b8(e.y), b8(e.z), b8(e.w))
                                : strprintf("%02X%02X%02X", b8(e.x), b8(e.y), b8(e.z));
    label({hr.x + px(8), hr.y, px(70), hr.h}, "Hexadecimal");
    bool done = false;
    if (text_field(i * 17, {hr.x + px(84), hr.y + px(2), hr.w - px(92), hr.h - px(4)}, hex, &done) && done) {
      std::string h = hex[0] == '#' ? hex.substr(1) : hex;
      unsigned v = 0;
      if ((h.size() == 6 || h.size() == 8) && std::sscanf(h.c_str(), "%x", &v) == 1) {
        if (h.size() == 8) {
          e = Vec4(((v >> 24) & 255) / 255.0f, ((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f);
          if (!has_alpha) e.w = 1.0f;
        }
        else e = Vec4(((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f, e.w);
        ch = true;
      }
    }
    /* Swatches: presets, then the colours used most recently. */
    static const uint32_t presets[] = {0xFFFFFF, 0x808080, 0x000000, 0xE53935, 0xFB8C00, 0xFDD835,
                                       0x43A047, 0x00ACC1, 0x1E88E5, 0x8E24AA, 0xD81B60, 0x795548};
    std::vector<Vec4> swatches;
    for (uint32_t p : presets) {
      Vec3 v = Color::to_vec(p);
      swatches.push_back(Vec4(v.x, v.y, v.z, 1.0f));
    }
    for (const Vec4 &rc : color_recent_) swatches.push_back(rc);
    const int cell = px(18), per_row = std::max(1, (px(270) - px(16)) / (cell + px(3)));
    for (size_t s = 0; s < swatches.size(); s += (size_t)per_row) {
      Recti row = popup_row(cell + px(3));
      for (size_t k = s; k < std::min(swatches.size(), s + (size_t)per_row); k++) {
        Recti b{row.x + px(8) + (int)(k - s) * (cell + px(3)), row.y + px(1), cell, cell};
        checker(canvas, b, px(3));
        canvas.fill_rect(b, Color::from(swatches[k].xyz(), has_alpha ? swatches[k].w : 1.0f));
        canvas.rect_outline(b, hovered(b) ? theme.text_bright : theme.border);
        if (hovered(b) && in.pressed[0]) {
          e = Vec4(swatches[k].x, swatches[k].y, swatches[k].z, has_alpha ? swatches[k].w : e.w);
          ch = true;
          consume_click();
        }
      }
    }
    if (ch) {
      color_results_[i] = e;
      /* Remember it among the recent colours (most recent first, 12 kept). */
      auto same = [&](const Vec4 &a) { return length(a.xyz() - e.xyz()) < 1e-3f && std::fabs(a.w - e.w) < 1e-3f; };
      color_recent_.erase(std::remove_if(color_recent_.begin(), color_recent_.end(), same), color_recent_.end());
      if (active_ != (i ^ 0x5A5A1ull) && active_ != (i ^ 0x5A5A2ull)) {  // not while dragging in the square
        color_recent_.insert(color_recent_.begin(), e);
        if (color_recent_.size() > 12) color_recent_.resize(12);
      }
      redraw = true;
    }
  });
  last_widget_ = r;
  last_hovered_ = hot;
  return changed;
}

/* ===================================================================== */
/* Scrolling                                                              */
/* ===================================================================== */

/* A finger scrolling this area (task 0215): see touch_scroll in ui.h. The innermost area under the press takes it (it
 * is begun last); the offset follows the finger from where it pressed, and a flick still moving glides on. */
void Context::touch_scroll_update(Id i, const Recti &r, int &off) {
  const double now = time;  // (the frame's clock: the editor's, which tests can fix)
  if (touch_glide_id_ == i) {
    /* (A glide whose area went undrawn for a while ends rather than jumping on.) */
    if (in.pressed[0] || in.wheel_y != 0.0f || !touch_scroll || now - touch_glide_last_ > 0.2) touch_glide_id_ = 0;
    else {
      const float dt = (float)std::min(now - touch_glide_last_, 0.1);
      touch_glide_last_ = now;
      off += (int)std::lround(touch_glide_vel_ * dt);
      touch_glide_vel_ *= std::exp(-3.0f * dt);
      if (std::fabs(touch_glide_vel_) < 30.0f) touch_glide_id_ = 0;
      redraw = true;
    }
  }
  if (!touch_scroll) return;
  /* (Not on the scrollbar's strip: a finger there drags the thumb, as the mouse does.) */
  const bool on_bar = in.mx >= r.right() - px(10);
  if (in.touch && in.pressed[0] && !on_bar && r.contains(in.mx, in.my) && canvas.clip().contains(in.mx, in.my) && !covered(in.mx, in.my)) {
    touch_candidate_ = i;
    touch_press_x_ = in.mx, touch_press_y_ = in.my;
    touch_off0_ = touch_last_off_ = off;
    touch_vel_ = 0.0f;
    touch_last_ = now;
  }
  if (touch_candidate_ == i && touch_scroll_id_ == 0 && in.down[0] && in.touch && !finger_widget_drag_) {
    const int dx = std::abs(in.mx - touch_press_x_), dy = std::abs(in.my - touch_press_y_);
    if (dy >= px(10) && dy > 2 * dx) {
      touch_scroll_id_ = i;
      touch_scrolled_ = true;
      active_ = i ^ 0x70C4ull;  // (the widget pressed loses the press: it won't click)
    }
  }
  if (touch_scroll_id_ != i) {
    if (touch_candidate_ == i && !in.down[0]) touch_candidate_ = 0;
    return;
  }
  if (in.down[0]) {
    off = touch_off0_ - (in.my - touch_press_y_);
    const float dt = (float)std::max(now - touch_last_, 1.0 / 240.0);
    touch_vel_ = touch_vel_ * 0.5f + (off - touch_last_off_) / dt * 0.5f;
    touch_last_off_ = off;
    touch_last_ = now;
    redraw = true;
    return;
  }
  if (!in.cancelled && now - touch_last_ < 0.06 && std::fabs(touch_vel_) > 200.0f) {
    touch_glide_id_ = i;
    touch_glide_vel_ = std::max(-6000.0f, std::min(touch_vel_, 6000.0f));
    touch_glide_last_ = now;
  }
  touch_scroll_id_ = touch_candidate_ = 0;
  if (active_ == (i ^ 0x70C4ull)) active_ = 0;
}

/* A shorter document or taller viewport can clamp the offset without a wheel, touch or drag. */
static int clamp_scroll(int &offset, int previous, int maximum) {
  const bool unchanged_by_input = offset == previous;
  offset = std::clamp(offset, 0, maximum);
  return unchanged_by_input ? previous - offset : 0;
}

int Context::begin_scroll(Id i, const Recti &r, int content_h) {
  int &off = scroll_[i];
  const int previous = off;
  int maxoff = std::max(0, content_h - r.h);
  touch_scroll_update(i, r, off);
  bool scrolled_by_input = off != previous;
  if (hovered(r) && in.wheel_y != 0 && !in.ctrl()) {
    scrolled_by_input = true;
    off -= (int)(in.wheel_y * row_h() * 3);
    in.wheel_y = 0;  // consumed
  }
  bool bar = r.h > 0 && content_h > r.h;  // (round 433: an area dragged to a negative height draws no bar)
  int bw = px(10);
  if (bar) {
    Recti track{r.right() - bw, r.y, bw, r.h};
    int th = std::max(px(24), (int)((int64_t)r.h * r.h / std::max(1, content_h)));
    int ty = r.y + (int)((int64_t)(r.h - th) * off / std::max(1, maxoff));
    Recti thumb{track.x + px(2), ty, bw - px(4), th};
    Id sid = i ^ 0x5C011ull;
    if (hovered(track) && in.pressed[0]) {
      active_ = sid;
      scroll_drag_offset_ = thumb.contains(in.mx, in.my) ? in.my - ty : th / 2;
    }
    if (active_ == sid) {
      scrolled_by_input = true;
      int nty = in.my - scroll_drag_offset_;
      off = (int)((int64_t)(nty - r.y) * maxoff / std::max(1, r.h - th));
      if (in.released[0]) active_ = 0;
    }
  }
  const int layout_clamp = clamp_scroll(off, previous, maxoff);
  scroll_stack_.push_back({i, r, content_h, off, layout_clamp, scrolled_by_input});
  canvas.push_clip({r.x, r.y, r.w - (bar ? bw : 0), r.h});
  return off;
}

void Context::end_scroll() {
  canvas.pop_clip();
  if (scroll_stack_.empty()) return;
  ScrollState s = scroll_stack_.back();
  scroll_stack_.pop_back();
  if (s.r.h <= 0 || s.content_h <= s.r.h) return;  // (round 433's soak: an area dragged to a negative height with nothing in it had divided by 0)
  int bw = px(10);
  int maxoff = s.content_h - s.r.h;
  int th = std::max(px(24), (int)((int64_t)s.r.h * s.r.h / std::max(1, s.content_h)));
  int ty = s.r.y + (int)((int64_t)(s.r.h - th) * s.offset / std::max(1, maxoff));
  canvas.fill_rect({s.r.right() - bw, s.r.y, bw, s.r.h}, theme.scroll_track);
  canvas.fill_round_rect({s.r.right() - bw + px(2), ty, bw - px(4), th}, px(3), active_ == (s.id ^ 0x5C011ull) ? theme.button_hover : theme.scroll_thumb);
}

/* ===================================================================== */
/* Popups & menus                                                         */
/* ===================================================================== */

void Context::open_dropdown(Id i, const Recti &anchor) {
  const bool nested = current_layer_ > 0;
  open_popup(i, anchor, nested);
  if (!nested) return;
  popups_.back().submenu = false;
  popups_.back().dropdown = true;
}

void Context::open_popup(Id i, const Recti &anchor, bool submenu_of_top) {
  // A control may have already supplied a hover tip earlier in this frame.
  if (!keyboard_tip_) tooltip_text_.clear();
  hover_id_ = 0;
  if (!submenu_of_top) popups_.clear();
  else if ((int)popups_.size() > current_layer_) popups_.resize(current_layer_);
  Popup p;
  p.id = i;
  p.anchor = anchor;
  p.submenu = submenu_of_top;
  /* Survives this frame even when its owner already declared its menus
   * (opened after the popup() call, e.g. a right-click on empty space). */
  p.declared = true;
  popups_.push_back(p);
  // A regular button can use a different ID for its popup. Combos keep focus
  // on their field, and the menu bar and colour picker enter explicitly.
  // A menu choice can replace the menu with a dialog on the next frame.
  // Transfer its return target instead of leaving focus behind that dialog.
  if (returning_focus_ && !submenu_of_top && (focus_request_ == returning_focus_ || focus_id_ == returning_focus_)) {
    popups_.back().opener = returning_focus_;
    returning_focus_ = 0;
    focus_release();
    focus_enter_popup();
  }
  else if (activated_button_ && activated_button_ == focus_id_) {
    activated_button_ = 0;
    focus_enter_popup();
  }
  redraw = true;
}

bool Context::popup_open(Id i) const {
  for (auto &p : popups_)
    if (p.id == i) return true;
  return false;
}

void Context::restore_opener(size_t layer) {
  if (layer >= popups_.size() || !popups_[layer].opener || popups_[layer].list) return;
  focus_release();
  returning_focus_ = popups_[layer].opener;
  focus_request(returning_focus_, (int)layer);
}

void Context::close_popups() {
  restore_opener(0);
  popups_.clear();
  popup_rects_prev_.clear();
  redraw = true;
}

void Context::close_popup(Id i) {
  for (size_t k = 0; k < popups_.size(); k++)
    if (popups_[k].id == i) {
      restore_opener(k);
      popups_.resize(k);
      redraw = true;
      return;
    }
}

void Context::close_popups_above(Id i) {
  for (size_t k = 0; k < popups_.size(); k++)
    if (popups_[k].id == i) {
      popups_.resize(k + 1);
      return;
    }
}

void Context::popup(Id i, int width, std::function<void()> body) {
  for (auto &p : popups_)
    if (p.id == i) {
      p.body = std::move(body);
      p.width = width;
      p.declared = true;
    }
}

Recti Context::floating_panel(Id i, Recti &r, const Recti &bounds, const std::string &title, bool *close) {
  const int th = row_h();
  r.w = std::min(r.w, bounds.w), r.h = std::min(r.h, bounds.h);
  const Recti x_btn{r.right() - th, r.y, th, th};
  const bool on_close = close && x_btn.contains(in.mx, in.my);
  if (hovered({r.x, r.y, r.w, th}) && in.pressed[0] && !on_close) active_ = i, float_grab_x_ = in.mx - r.x, float_grab_y_ = in.my - r.y;
  if (active_ == i && in.down[0]) r.x = in.mx - float_grab_x_, r.y = in.my - float_grab_y_, redraw = true;
  else if (active_ == i) active_ = 0;
  r.x = std::max(bounds.x, std::min(bounds.right() - r.w, r.x));
  r.y = std::max(bounds.y, std::min(bounds.bottom() - r.h, r.y));
  canvas.fill_round_rect(r, px(6), theme.panel);
  canvas.round_rect_outline(r, px(6), theme.border);
  const Recti bar{r.x, r.y, r.w, th};
  canvas.fill_round_rect(bar, px(6), theme.bar);
  label({bar.x + px(8), bar.y, bar.w - th - px(8), th}, title, theme.text_bright);
  mark_widget(bar);
  tooltip("Drag the title to move this panel.");
  if (close && icon_button({r.right() - th, r.y, th, th}, Icon::Close, false, "Hide this panel.")) *close = true;
  return {r.x, r.y + th, r.w, r.h - th};
}

/* Round 560 (task 0542): a popup taller than its room - Preferences on a small window - scrolled by the wheel alone and showed
 * no sign there was more. Its scrollbar is the scroll areas' (begin_scroll's): a thumb as tall as the share shown, dragged,
 * and a press on the track takes the thumb's middle there. A popup under another takes the press where the other does not
 * cover it, as its rows do. While the bar is dragged nothing else hovers (hovered), and the release that ends the drag is
 * the bar's: dropped over a list's row it picked the row and closed the list. */
Recti Context::popup_scrollbar_thumb(const Recti &r, int content_h, int scroll_max, int scroll) const {
  const int bw = px(10);
  const int th = std::max(px(24), (int)((int64_t)r.h * r.h / std::max(1, content_h)));
  const int ty = r.y + (int)((int64_t)(r.h - th) * scroll / std::max(1, scroll_max));
  return {r.right() - bw + px(2), ty, bw - px(4), th};
}

void Context::popup_scrollbar_drag(size_t k, const Recti &r, int content_h, int scroll_max) {
  const Recti track{r.right() - px(10), r.y, px(10), r.h};
  const Recti thumb = popup_scrollbar_thumb(r, content_h, scroll_max, popups_[k].scroll);
  const Id sid = popups_[k].id ^ 0x5C0B0ull;
  bool above = false;  // (a higher popup over the bar, as last drawn)
  for (size_t j = k + 1; j < popup_rects_prev_.size(); j++) above = above || popup_rects_prev_[j].contains(in.mx, in.my);
  if (!above && track.contains(in.mx, in.my) && in.pressed[0]) {
    active_ = sid;
    scroll_drag_offset_ = thumb.contains(in.mx, in.my) ? in.my - thumb.y : thumb.h / 2;
    /* (The press is not taken: the rows leave the bar its strip, so nothing under it is pressed, and a field being
     * edited still sees a press away from it and lets go - not left editing while the drag scrolls it away.) */
  }
  popup_bar_drag_ = active_ == sid;
  if (!popup_bar_drag_) return;
  popups_[k].scroll = (int)((int64_t)(in.my - scroll_drag_offset_ - r.y) * scroll_max / std::max(1, r.h - thumb.h));
  redraw = true;
  if (!in.released[0] && in.down[0]) return;
  active_ = 0;
  in.released[0] = false;  // (the release ends the drag: no row under it takes it)
  popup_bar_drag_ = false;
}

void Context::popup_scrollbar_draw(Id popup, const Recti &r, int content_h, int scroll_max, int scroll) {
  const Recti thumb = popup_scrollbar_thumb(r, content_h, scroll_max, scroll);
  canvas.fill_rect({r.right() - px(10), r.y + 1, px(10) - 1, r.h - 2}, theme.scroll_track);
  canvas.fill_round_rect(thumb, px(3), active_ == (popup ^ 0x5C0B0ull) ? theme.button_hover : theme.scroll_thumb);
  if (record_buttons) button_rects["popup:scrollbar"] = thumb;  // (tests drag the thumb)
}

Recti Context::popup_row(int h) {
  if (h < 0) h = row_h();
  Recti r{popup_area_.x, popup_cursor_y_, popup_area_.w, h};
  popup_cursor_y_ += h;
  return r;
}

int Context::popup_width() const { return popup_area_.w; }

void Context::draw_popups() {
  std::vector<Recti> rects;
  for (size_t k = 0; k < popups_.size(); k++) {
    if (!popups_[k].declared) {  // owner stopped declaring it: close
      popups_.resize(k);
      break;
    }
    Popup p = popups_[k];
    int h = std::max(p.content_h, row_h());
    Recti r = p.submenu ? Recti{p.anchor.right(), p.anchor.y - px(4), p.width, h} : Recti{p.anchor.x, p.anchor.bottom(), p.width, h};
    if (r.right() > canvas.width()) r.x = p.submenu ? p.anchor.x - p.width : canvas.width() - r.w;
    // A tall menubar menu must not put the first action under the pointer
    // that opened it. The release would select that action immediately.
    const bool menubar = !p.submenu && p.anchor.y == 0 && p.anchor.h == row_h() + px(2);
    if ((p.list || menubar) && r.bottom() > canvas.height()) {
      /* Task 0264: a list longer than the room below goes to the larger side and fits it - never over its own field,
       * where the release of the click that opened it would pick a row - and the wheel scrolls the rest. */
      const int below = canvas.height() - p.anchor.bottom(), above = std::max(0, p.anchor.y);
      r.h = std::min(h, std::max(row_h(), std::max(below, above)));
      r.y = below >= above || h <= below ? p.anchor.bottom() : p.anchor.y - r.h;
    }
    else if (h > canvas.height()) r.y = 0, r.h = canvas.height();  // (tasks 0287, 0290: a long submenu or a dialog taller than the window - Preferences on a small screen - fits it and scrolls)
    else if (r.bottom() > canvas.height()) r.y = p.submenu ? canvas.height() - r.h : std::max(0, p.anchor.y - r.h);
    r.x = std::max(0, r.x);
    r.y = std::max(0, r.y);
    const int scroll_max = std::max(0, h - r.h);
    const bool wheel = scroll_max > 0 && r.contains(in.mx, in.my) && in.wheel_y != 0.0f;
    if (wheel) {
      popups_[k].scroll -= (int)(in.wheel_y * (float)(row_h() * 3));
      in.wheel_y = 0.0f;
      redraw = true;
    }
    const int bar_w = scroll_max > 0 ? px(10) : 0;
    if (bar_w) popup_scrollbar_drag(k, r, h, scroll_max);
    popups_[k].scrolled_by_input = wheel || popups_[k].scroll != p.scroll;
    popups_[k].layout_clamp = clamp_scroll(popups_[k].scroll, p.scroll, scroll_max);
    p.scroll = popups_[k].scroll;
    canvas.push_clip({0, 0, canvas.width(), canvas.height()});
    canvas.fill_rect({r.x + px(3), r.y + px(3), r.w, r.h}, Color::hex(0x000000, 80));
    canvas.fill_rect(r, theme.popup);
    canvas.rect_outline(r, theme.border);
    current_layer_ = (int)k + 1;
    popup_area_ = {r.x + 1, r.y + px(4), r.w - 2 - bar_w, r.h - px(8)};  // (round 560: the rows leave the scrollbar its strip)
    popup_cursor_y_ = r.y + px(4) - p.scroll;
    canvas.push_clip(r.shrink(1));
    if (p.body) p.body();
    canvas.pop_clip();
    if (bar_w) popup_scrollbar_draw(p.id, r, h, scroll_max, p.scroll);  // (after the rows: nothing they draw covers it)
    canvas.pop_clip();
    if (k >= popups_.size() || popups_[k].id != p.id) break;  // closed by a click inside
    int content = popup_cursor_y_ - r.y + px(4) + p.scroll;  // (the whole list's height, scrolled or not)
    if (content != popups_[k].content_h) {
      popups_[k].content_h = content;
      redraw = true;
    }
    popups_[k].rect = r;
    rects.push_back(r);
  }
  for (auto &p : popups_) p.declared = false;
  current_layer_ = 0;
  popup_rects_prev_ = rects;
  if (popups_.empty()) popup_rects_prev_.clear();
}

bool Context::menu_item(const std::string &text, const char *shortcut, bool checked, bool enabled, Icon icon, const char *why) {
  Recti r = popup_row();
  if (record_buttons) button_rects["menu:" + text] = r;  // (tests click a menu row by its text)
  // An explicit reason is keyboard-readable. Plain unavailable rows still
  // skip the walk, and combo lists keep the highlight in their field.
  const bool explains = !enabled && why && *why;
  const bool stop = (enabled || explains) && !in_list_popup();
  record_control("menu", r, text, stop);
  if (record_buttons) menu_shortcuts[text] = shortcut ? shortcut : "";
  bool hot = hovered(r);
  const Id fid = stop ? stop_id(id(text) ^ ((uint64_t)current_layer_ * 0x1000193ull) ^ 0x3E) : 0;
  const int focus = stop ? focus_stop(fid, r, StopMenuRow) : 0;
  if (focus && focus_start_id_ == fid) menu_arrows(false);
  if ((hot || focus) && enabled) {
    canvas.fill_rect(r, theme.selection);
    if (current_layer_ > 0 && current_layer_ - 1 < (int)popups_.size()) close_popups_above(popups_[current_layer_ - 1].id);
  }
  int a = font.line_height() - px(4);
  uint32_t col = enabled ? theme.text_bright : theme.text_dim;
  if (checked) draw_icon(Icon::Check, {r.x + px(6), r.y + (r.h - a) / 2, a, a}, col);
  else if (icon != Icon::None) draw_icon(icon, {r.x + px(6), r.y + (r.h - a) / 2, a, a}, col);
  canvas.text(font, r.x + px(10) + a, r.y + (r.h - font.line_height()) / 2, text, col);
  if (shortcut) {
    int sw = font.text_width(shortcut);
    canvas.text(font, r.right() - sw - px(10), r.y + (r.h - font.line_height()) / 2, shortcut, theme.text_dim);
  }
  last_widget_ = r;
  last_hovered_ = hot;
  if (!enabled && hot && (in.pressed[0] || in.down[0])) menu_press_refused_ = true;
  if (explains) {
    reason_key_ = rect_key(r);
    reason_text_ = why;
    if (focus) keyboard_help(r, why);
    else if (hot && in.pressed[0]) tooltip_text_ = why, tooltip_anchor_ = r;
    tooltip(reason_text_);
  }
  if (hot && enabled && in.pressed[1]) favorite_request = text;  // (right-click: "add to Quick Favorites", task 0189)
  if (enabled && ((hot && in.released[0] && !menu_press_refused_) || focus == kActivated)) {
    /* A dropdown inside a dialog closes alone; anything else closes every popup. */
    if (current_layer_ > 0 && current_layer_ - 1 < (int)popups_.size() && popups_[current_layer_ - 1].dropdown) {
      restore_opener((size_t)current_layer_ - 1);
      popups_.resize(current_layer_ - 1);
      redraw = true;
    }
    else close_popups();
    return true;
  }
  return false;
}

bool Context::submenu(const std::string &text, int width, std::function<void()> body) {
  Recti r = popup_row();
  if (record_buttons) button_rects["submenu:" + text] = r;  // (tests find a submenu by its text: task 0267)
  record_control("submenu", r, text, true);
  Id sid = id(text) ^ (current_layer_ * 0x1000193ull);
  bool open = popup_open(sid);
  bool hot = hovered(r);
  const int focus = focus_stop(sid, r, StopMenuRow);  // (its popup's id: Esc or Left in its rows give the focus back to it by that)
  if (focus && focus_start_id_ == sid) menu_arrows(true);
  const bool keyed_open = focus && !open && focus_id_ == sid && (focus == kActivated || (focus_start_id_ == sid && fk_.right));
  if (hot || open || focus) canvas.fill_rect(r, hot || focus ? theme.selection : theme.selection_dim);
  int a = font.line_height() - px(4);
  canvas.text(font, r.x + px(10) + a, r.y + (r.h - font.line_height()) / 2, text, theme.text_bright);
  draw_icon(Icon::ArrowRight, {r.right() - a - px(6), r.y + (r.h - a) / 2, a, a}, theme.text);
  if ((hot || keyed_open) && !open) {
    open_popup(sid, r, true);
    open = true;
    if (keyed_open) fk_.right = false, focus_id_ = 0, focus_enter_popup();  // (opened by key: its first row has the focus)
  }
  if (open) popup(sid, width, std::move(body));
  last_widget_ = r;  // (a tooltip written after a submenu is the submenu's: it used to land on the row before - round 482)
  last_hovered_ = hot;
  return false;
}

void Context::menu_separator() {
  Recti r = popup_row(px(7));
  canvas.hline(r.x + px(6), r.right() - px(6), r.y + r.h / 2, theme.tooltip_border);
}

void Context::menu_label(const std::string &text) {
  Recti r = popup_row();
  canvas.text(font, r.x + px(8), r.y + (r.h - font.line_height()) / 2, text, theme.text_dim);
}

/* ===================================================================== */
/* Icons (procedural, 16x16 design grid)                                  */
/* ===================================================================== */

/* The icon's shapes: anti-aliased lines, triangles and circles at 16 design units scaled to the rect. */
void Context::rasterize_icon(Canvas &canvas, Icon icon, const Recti &r, uint32_t c) {
  float s = std::min(r.w, r.h) / 16.0f;
  float ox = r.x + (r.w - 16 * s) / 2, oy = r.y + (r.h - 16 * s) / 2;
  auto P = [&](float x, float y) { return Vec2(ox + x * s, oy + y * s); };
  auto L = [&](float x0, float y0, float x1, float y1, float t = 1.5f) {
    Vec2 a = P(x0, y0), b = P(x1, y1);
    canvas.line(a.x, a.y, b.x, b.y, c, std::max(1.0f, t * s * 0.75f));
  };
  auto R = [&](float x, float y, float w, float h) {
    canvas.fill_rect({(int)(ox + x * s), (int)(oy + y * s), std::max(1, (int)(w * s)), std::max(1, (int)(h * s))}, c);
  };
  auto T = [&](float x0, float y0, float x1, float y1, float x2, float y2) { canvas.fill_triangle(P(x0, y0), P(x1, y1), P(x2, y2), c); };
  auto C = [&](float x, float y, float rad, bool fill, float t = 1.4f) {
    Vec2 p = P(x, y);
    if (fill) canvas.fill_circle(p.x, p.y, rad * s, c);
    else canvas.circle(p.x, p.y, rad * s, c, std::max(1.0f, t * s * 0.75f));
  };
  switch (icon) {
    case Icon::None: break;
    case Icon::Hand:
      L(5, 14, 4, 8); L(4, 8, 4.5f, 6.5f); L(6, 8, 6, 3); L(8.5f, 8, 8.5f, 2.5f); L(11, 8, 11, 3.5f); L(13, 9, 13, 5.5f);
      L(5, 14, 12, 14); L(13, 9, 12, 14);
      break;
    case Icon::Move:
      L(8, 2, 8, 14); L(2, 8, 14, 8);
      T(8, 0.5f, 5.5f, 3.5f, 10.5f, 3.5f); T(8, 15.5f, 5.5f, 12.5f, 10.5f, 12.5f);
      T(0.5f, 8, 3.5f, 5.5f, 3.5f, 10.5f); T(15.5f, 8, 12.5f, 5.5f, 12.5f, 10.5f);
      break;
    case Icon::Rotate:
      C(8, 8, 5.5f, false);
      T(13.5f, 4, 10.5f, 4.5f, 13, 7.5f);
      break;
    case Icon::Scale:
      canvas.rect_outline({(int)P(2, 6).x, (int)P(2, 6).y, (int)(8 * s), (int)(8 * s)}, c, std::max(1, (int)s));
      L(8, 8, 14, 2); T(14.5f, 1.5f, 10, 2, 14, 6);
      break;
    case Icon::Transform:
      C(8, 8, 6, false); L(8, 3, 8, 13); L(3, 8, 13, 8); R(6.5f, 6.5f, 3, 3);
      break;
    case Icon::Play: T(4, 2, 4, 14, 14, 8); break;
    case Icon::Pause: R(3.5f, 2.5f, 3, 11); R(9.5f, 2.5f, 3, 11); break;
    case Icon::Step: T(2, 2, 2, 14, 11, 8); R(11.5f, 2.5f, 2.5f, 11); break;
    case Icon::Cube:
    case Icon::Mesh:
      L(8, 1.5f, 14, 4.5f); L(8, 1.5f, 2, 4.5f); L(2, 4.5f, 8, 7.5f); L(14, 4.5f, 8, 7.5f);
      L(2, 4.5f, 2, 11.5f); L(14, 4.5f, 14, 11.5f); L(8, 7.5f, 8, 14.5f); L(2, 11.5f, 8, 14.5f); L(14, 11.5f, 8, 14.5f);
      break;
    case Icon::Empty:
      L(8, 2, 8, 14, 1.2f); L(2, 8, 14, 8, 1.2f); C(8, 8, 2.5f, false, 1.2f);
      break;
    case Icon::Camera:
      canvas.rect_outline({(int)P(1, 5).x, (int)P(1, 5).y, (int)(10 * s), (int)(7 * s)}, c, std::max(1, (int)(s * 1.2f)));
      T(11, 8.5f, 15, 5.5f, 15, 11.5f);
      C(4, 3, 1.8f, false, 1.1f); C(8, 3, 1.8f, false, 1.1f);
      break;
    case Icon::Light:
    case Icon::Lightbulb:
      C(8, 6.5f, 4.5f, false); L(6, 11, 6, 13.5f); L(10, 11, 10, 13.5f); L(6, 14.5f, 10, 14.5f);
      break;
    case Icon::Folder:
      R(1, 4, 14, 10); R(1, 2.5f, 6, 2.5f);
      break;
    case Icon::File:
    case Icon::Paper:
      L(3, 1.5f, 10, 1.5f); L(3, 1.5f, 3, 14.5f); L(3, 14.5f, 13, 14.5f); L(13, 14.5f, 13, 4.5f); L(10, 1.5f, 13, 4.5f);
      if (icon == Icon::Paper) { L(5.5f, 6, 10.5f, 6, 1.1f); L(5.5f, 8.5f, 10.5f, 8.5f, 1.1f); L(5.5f, 11, 9, 11, 1.1f); }
      break;
    case Icon::Scene:
      L(2, 3, 14, 3); L(2, 3, 2, 13); L(14, 3, 14, 13); L(2, 13, 14, 13); T(4, 11, 7.5f, 6, 11, 11); C(11, 6, 1.3f, true);
      break;
    case Icon::Eye:
      L(1, 8, 5, 4); L(5, 4, 11, 4); L(11, 4, 15, 8); L(1, 8, 5, 12); L(5, 12, 11, 12); L(11, 12, 15, 8); C(8, 8, 2.2f, true);
      break;
    case Icon::Plus: L(8, 3, 8, 13, 2); L(3, 8, 13, 8, 2); break;
    case Icon::Gear:
      C(8, 8, 4.5f, false, 2.2f);
      for (int k = 0; k < 8; k++) {
        float a = k * kPi / 4;
        L(8 + std::cos(a) * 5, 8 + std::sin(a) * 5, 8 + std::cos(a) * 7, 8 + std::sin(a) * 7, 2.2f);
      }
      break;
    case Icon::Book:
      L(8, 3, 8, 14); L(8, 3, 2, 2); L(2, 2, 2, 13); L(2, 13, 8, 14); L(8, 3, 14, 2); L(14, 2, 14, 13); L(14, 13, 8, 14);
      break;
    case Icon::Chart:
      R(2, 9, 3, 5); R(6.5f, 5, 3, 9); R(11, 2, 3, 12);
      break;
    case Icon::Info: C(8, 8, 6.5f, false); R(7.2f, 7, 1.8f, 5); R(7.2f, 4, 1.8f, 1.8f); break;
    case Icon::Warning: T(8, 1.5f, 15, 14.5f, 1, 14.5f); break;
    case Icon::Error: C(8, 8, 6.5f, true); break;
    case Icon::ArrowRight: T(5, 3, 5, 13, 12, 8); break;
    case Icon::ArrowDown: T(3, 5, 13, 5, 8, 12); break;
    case Icon::Check: L(3, 8.5f, 6.5f, 12, 2); L(6.5f, 12, 13, 4, 2); break;
    case Icon::Close: L(4, 4, 12, 12, 1.8f); L(12, 4, 4, 12, 1.8f); break;
    case Icon::Grid:
      for (float k = 2; k <= 14; k += 4) { L(k, 2, k, 14, 1.1f); L(2, k, 14, k, 1.1f); }
      break;
    case Icon::Vertex: L(3, 13, 8, 3, 1.1f); L(8, 3, 13, 13, 1.1f); L(3, 13, 13, 13, 1.1f); C(8, 3, 2.2f, true); C(3, 13, 2.2f, true); C(13, 13, 2.2f, true); break;
    case Icon::Face: T(3, 13, 8, 3, 13, 13); break;
    case Icon::Magnet: L(4, 3, 4, 9); L(12, 3, 12, 9); C(8, 9, 4, false); R(2.5f, 2, 3, 2.5f); R(10.5f, 2, 3, 2.5f); break;
    case Icon::Globe: C(8, 8, 6, false); L(2, 8, 14, 8, 1.1f); L(8, 2, 8, 14, 1.1f); C(8, 8, 3, false, 1.1f); break;
    case Icon::Local: L(4, 12, 4, 3); L(4, 12, 13, 12); T(4, 1, 2, 4, 6, 4); T(15, 12, 12, 10, 12, 14); break;
    case Icon::Pivot: C(8, 8, 2.5f, true); C(8, 8, 6, false, 1.1f); break;
    case Icon::Center: R(3, 3, 10, 10); break;
    case Icon::Terminal: L(2, 3, 14, 3); L(2, 3, 2, 13); L(14, 3, 14, 13); L(2, 13, 14, 13); L(4, 6, 7, 8); L(7, 8, 4, 10); L(8, 11, 12, 11); break;
    case Icon::Flask: L(6, 2, 10, 2); L(6.5f, 2, 6.5f, 7); L(9.5f, 2, 9.5f, 7); L(6.5f, 7, 2, 14); L(9.5f, 7, 14, 14); L(2, 14, 14, 14); T(4, 11, 12, 11, 13.5f, 13.5f); T(4, 11, 13.5f, 13.5f, 2.5f, 13.5f); break;
    case Icon::Search: C(6.5f, 6.5f, 4.5f, false); L(10, 10, 14, 14, 2); break;
    case Icon::Menu: R(2, 3, 12, 2); R(2, 7, 12, 2); R(2, 11, 12, 2); break;
    case Icon::Wind:  /* three gusts, the middle one longest (task 0158) */
      L(2, 5, 10, 5); L(10, 5, 12, 3.5f); L(2, 8.5f, 13, 8.5f); L(13, 8.5f, 15, 7); L(2, 12, 9, 12); L(9, 12, 11, 13.5f);
      break;
    case Icon::Spin:  /* a ring with an arrowhead: a Rotator */
      C(8, 8, 5, false); L(13, 8, 13, 4.5f); L(13, 4.5f, 9.8f, 5.5f);
      break;
    case Icon::Wave:  /* a wave: an Oscillator */
      L(1.5f, 8, 4, 4); L(4, 4, 6.5f, 8); L(6.5f, 8, 9, 12); L(9, 12, 11.5f, 8); L(11.5f, 8, 14.5f, 4);
      break;
    case Icon::Lock:  /* a padlock: its body and a squared shackle (task 0234) */
      R(3.5f, 8, 9, 6); L(5.5f, 8, 5.5f, 5); L(10.5f, 8, 10.5f, 5); L(5.5f, 5, 10.5f, 5);
      break;
    case Icon::PushPull:  /* a slab with a face lifted off it (SketchUp's Push/Pull) */
      L(2, 11, 9, 14); L(9, 14, 14, 11); L(2, 11, 2, 13); L(14, 11, 14, 13); L(2, 13, 9, 15.5f); L(9, 15.5f, 14, 13);
      L(2, 7, 9, 10); L(9, 10, 14, 7); L(14, 7, 7, 4); L(7, 4, 2, 7);
      L(8, 1, 8, 5, 1.4f); T(8, 0, 5.5f, 2.5f, 10.5f, 2.5f);
      break;
  }
}

/* Icons are drawn through a coverage mask kept per icon and size: rasterizing one from its primitives
 * costs tens of microseconds (each anti-aliased line walks its whole bounding box) and a frame draws
 * dozens (tab bars, the toolbar, Hierarchy and Project rows). The mask is the icon drawn white on black
 * once; blending the colour through it gives the same picture. */
void Context::draw_icon(Icon icon, const Recti &r, uint32_t c) {
  if (icon == Icon::None || r.w <= 0 || r.h <= 0) return;
  if (r.w > 256 || r.h > 256) {  // (never in the UI; not worth a mask)
    rasterize_icon(canvas, icon, r, c);
    return;
  }
  struct Mask {
    int w = 0, h = 0;
    std::vector<uint8_t> cov;
  };
  static std::unordered_map<uint64_t, Mask> masks;
  const uint64_t key = (uint64_t)icon << 32 | (uint64_t)r.w << 16 | (uint64_t)r.h;
  const int pad = 3;  // a stroke's anti-aliased edge reaches past the rect (an apex at 0, a spoke at 15.5)
  auto it = masks.find(key);
  if (it == masks.end()) {
    Image img;
    img.resize(r.w + 2 * pad, r.h + 2 * pad);
    Canvas cv;
    cv.begin(&img);
    rasterize_icon(cv, icon, {pad, pad, r.w, r.h}, 0xFFFFFFFF);
    Mask m;
    m.w = img.width;
    m.h = img.height;
    m.cov.resize(img.pixels.size());
    /* White over black leaves (255 * a) >> 8 = a - 1 in each channel (a = 255 stays 255). */
    for (size_t i = 0; i < m.cov.size(); i++) {
      const uint32_t ch = img.pixels[i] & 0xFF;
      m.cov[i] = (uint8_t)(ch ? std::min<uint32_t>(255, ch + 1) : 0);
    }
    it = masks.emplace(key, std::move(m)).first;
  }
  const Mask &m = it->second;
  const Recti full{r.x - pad, r.y - pad, m.w, m.h};
  const Recti clip = canvas.clip().intersect(full);
  if (clip.w <= 0 || clip.h <= 0) return;
  for (int y = clip.y; y < clip.bottom(); y++) {
    const uint8_t *row = m.cov.data() + (size_t)(y - full.y) * m.w;
    for (int x = clip.x; x < clip.right(); x++)
      if (const uint8_t a = row[x - full.x]) canvas.blend_px_a(x, y, c, a * (1.0f / 255.0f));
  }
}

}  // namespace bl::ui
