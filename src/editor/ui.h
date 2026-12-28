// SPDX-License-Identifier: GPL-2.0-or-later
// Immediate-mode GUI toolkit.
// Unity's editor is itself built on an immediate-mode GUI (IMGUI: GUILayout /
// EditorGUILayout), so the editor windows here are written the same way.
// Blender's retained-mode equivalent lives in blender/source/blender/editors/interface.
// Theory: Game Engine Architecture Vol. II ch. 12.8 "Overlays and User Interfaces".
#pragma once

#include "../platform/platform.h"
#include "../render/canvas.h"
#include "../core/ramp.h"
#include "panel_rows.h"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace bl::ui {

using Id = uint64_t;

struct Theme {
  uint32_t window = Color::hex(0x383838);
  uint32_t panel = Color::hex(0x383838);
  uint32_t panel_alt = Color::hex(0x3B3B3B);
  uint32_t toolbar = Color::hex(0x191919);
  uint32_t menubar = Color::hex(0x202020);
  uint32_t tabbar = Color::hex(0x282828);
  uint32_t tab_active = Color::hex(0x3C3C3C);
  uint32_t tab_hover = Color::hex(0x323232);
  uint32_t border = Color::hex(0x191919);
  uint32_t separator = Color::hex(0x232323);
  uint32_t text = Color::hex(0xD2D2D2);
  uint32_t text_dim = Color::hex(0xA3A3A3);  // (task 0293: 4.6:1 on the panel; 0x8C8C8C was 3.5)
  uint32_t text_bright = Color::hex(0xF0F0F0);
  uint32_t field = Color::hex(0x2A2A2A);
  uint32_t field_border = Color::hex(0x212121);
  uint32_t field_hover = Color::hex(0x656565);
  uint32_t focus = Color::hex(0x3A79BB);
  uint32_t button = Color::hex(0x585858);
  uint32_t button_hover = Color::hex(0x676767);
  uint32_t button_active = Color::hex(0x46607C);
  uint32_t selection = Color::hex(0x2C5D87);
  uint32_t selection_dim = Color::hex(0x4D4D4D);
  uint32_t header = Color::hex(0x3E3E3E);
  uint32_t popup = Color::hex(0x2B2B2B);
  uint32_t accent = Color::hex(0xE87D0D);  // Blender orange, used for Learn / research highlights
  uint32_t warning = Color::hex(0xF4BC02);
  uint32_t error = Color::hex(0xE0453A);
  uint32_t ok = Color::hex(0x6CC24A);
  uint32_t axis_x = Color::hex(0xDB3E1D);
  uint32_t axis_y = Color::hex(0x9AF348);
  uint32_t axis_z = Color::hex(0x3A7AF8);
  uint32_t axis_hot = Color::hex(0xF6F232);
  /* Task 0073: colours the windows used to write by hand. */
  uint32_t row_alt = Color::hex(0x262626);       // every other row of a list (dopesheet, sequencer, UV)
  uint32_t strip = Color::hex(0x2A2A2A);         // a ruler's or a toolbar group's strip, a disabled button
  uint32_t row_hover = Color::hex(0x444444);     // a row or thumbnail under the mouse
  uint32_t key = Color::hex(0xB8B8B8);           // a keyframe diamond
  uint32_t key_group = Color::hex(0xE0E0E0);     // a group row's diamond
  uint32_t key_selected = Color::hex(0x5AA9FF);  // a selected key
  uint32_t canvas_bg = Color::hex(0x202020);     // a drawing's background (the auto-rig's figure, a graph)
  uint32_t tooltip = Color::hex(0x1E1E1E), tooltip_border = Color::hex(0x5A5A5A);
  uint32_t scroll_track = Color::hex(0x2E2E2E), scroll_thumb = Color::hex(0x5E5E5E);
  uint32_t bar = Color::hex(0x2F2F2F);           // a window's own toolbar (Project, Materials, the views' headers)
  uint32_t pane = Color::hex(0x333333);          // a side pane (the Project folder tree, the Lighting and Render settings)
  uint32_t stripe = Color::hex(0x3C3C3C);        // every other Console line
  uint32_t well = Color::hex(0x252525);          // a progress bar's empty part
  uint32_t playhead = Color::hex(0xFFFFFF);      // the timeline's current frame, the dragged bar's outline
  uint32_t note = Color::hex(0x3A322A), note_text = Color::hex(0xE9D8C4);  // a Learn note box (a cited book)
  uint32_t link = Color::hex(0xA9C9EA), link_icon = Color::hex(0x7FB2E6);   // a Learn source-file link
  uint32_t question = Color::hex(0x30353A), question_hover = Color::hex(0x34393F), question_border = Color::hex(0x47505A);
  /* Task 0261: text drawn on the accent (the Learn button), and the job tray's fill under its text. */
  uint32_t text_on_accent = Color::hex(0xFFFFFF);
  uint32_t progress = Color::hex(0xE87D0D);
};

/* The theme's index in kThemeNames by name (case aside), or -1. */
int theme_index(const std::string &name);

/* WCAG 2's contrast ratio between two opaque colours (1 to 21): (L1 + 0.05) / (L2 + 0.05) with L the relative luminance
 * of the sRGB colour. 4.5 is AA for text, 3 for large text and for a control's edge (1.4.3, 1.4.11). Task 0261. */
double contrast_ratio(uint32_t a, uint32_t b);

/* The editor's colour themes (task 0073): Dark (Blendity's own), Light, and the two of the user's site (its Figma
 * Variables "Branding Guide", Light and Dark modes). */
constexpr int kThemeCount = 5;  // (task 0261: High Contrast, measured by contrast_ratio)
extern const char *const kThemeNames[kThemeCount];
Theme theme_named(const std::string &name);

enum class Icon {
  None, Hand, Move, Rotate, Scale, Transform, Play, Pause, Step, Cube, Camera, Light, Folder, File, Scene, Eye,
  Plus, Gear, Book, Paper, Chart, Info, Warning, Error, ArrowRight, ArrowDown, Check, Close, Grid, Vertex, Face,
  Magnet, Globe, Local, Pivot, Center, Empty, Mesh, Terminal, Flask, Lightbulb, Search, Menu, PushPull,
  Wind, Spin, Wave,  // task 0158: the effectors' icons in the Scene view (a Wind, a Rotator, an Oscillator)
  Lock  // task 0234: a locked sketch layer
};

struct Input {
  int mx = 0, my = 0, pmx = 0, pmy = 0;
  bool down[3] = {}, pressed[3] = {}, released[3] = {}, double_clicked[3] = {};
  double last_click[3] = {-1, -1, -1};  // (the double-click's first click, per window: task 0187)
  bool pen = false, eraser = false;  // (task 0188: the pointer is a pen; its eraser end)
  /* Task 0213: the pointer is a finger; a pen's side button is held; this frame's release took its press back (a
   * finger joined by a second) - nothing is hovered, so nothing clicks, and drags end without acting. */
  bool touch = false, barrel = false, cancelled = false;
  float tilt_x = 0.0f, tilt_y = 0.0f;  // (a pen's tilt in degrees)
  int last_click_x[3] = {}, last_click_y[3] = {};
  float wheel_x = 0, wheel_y = 0;
  /* Two fingers this frame (task 0075): spread factor, the middle's move in pixels, the turn in degrees. */
  float touch_zoom = 1.0f, touch_pan_x = 0.0f, touch_pan_y = 0.0f, touch_rotate = 0.0f;
  float pressure = 1.0f;  // a pen's, else 1
  bool key_down[platform::KEY_COUNT] = {};
  bool key_pressed[platform::KEY_COUNT] = {};  // includes auto-repeat
  /* Round 548: the modifiers held when each key last went down. `mods` is the frame's last event's: when Shift and R are
   * let go within one frame, the last event is Shift's release and `mods` has no Shift - a chord is read from these. */
  int key_mods[platform::KEY_COUNT] = {};
  int mods = 0;
  int chord_mods(int key) const {  // (Ctrl, Shift and Alt as the key went down)
    const int m = key > 0 && key < platform::KEY_COUNT ? key_mods[key] : mods;
    return m & (platform::MOD_CTRL | platform::MOD_SHIFT | platform::MOD_ALT);
  }
  std::string text;
  std::vector<std::string> dropped;
  int drop_x = 0, drop_y = 0;
  /* Round 548: `key` went down this frame with exactly `mods` (a MOD_ mask) held. */
  bool chord(int key, int mods_) const {
    /* (Super counts here too: a check for a bare key - `chord(K, 0)` - must not take Super+K, as `mods == 0` didn't.) */
    return key > 0 && key < platform::KEY_COUNT && key_pressed[key] && (key_mods[key] & (platform::MOD_CTRL | platform::MOD_SHIFT | platform::MOD_ALT | platform::MOD_SUPER)) == mods_;
  }
  bool shift() const { return mods & platform::MOD_SHIFT; }
  bool ctrl() const { return mods & platform::MOD_CTRL; }
  bool alt() const { return mods & platform::MOD_ALT; }
  int dx() const { return mx - pmx; }
  int dy() const { return my - pmy; }
};

/* Round 513: markers in a combo's options (octal, so a heading is written "\001Openings" with no hex digit swallowed). */
inline constexpr const char *kComboHeading = "\001";
inline constexpr const char *kComboSeparator = "\002";

enum class Align { Left, Center, Right };
enum class NumberUnit { Scalar, Metres, Degrees };

/* Simple vertical layout used by Inspector-like panels. */
struct Layout {
  Recti area;
  int y = 0;
  int indent = 0;
  int row_h = 20;
  int spacing = 2;
  Recti row(int h = -1) {
    if (h < 0) h = row_h;
    Recti r{area.x + indent, y, area.w - indent, h};
    y += h + spacing;
    return r;
  }
  void space(int px) { y += px; }
};

class Context {
 public:
  Theme theme;
  Font font;
  Canvas canvas;
  Input in;
  float scale = 1.0f;
  bool brief_tips = false, roomy_rows = false;  // Personal presentation only (0849).
  double time = 0.0;
  platform::Cursor cursor = platform::Cursor::Arrow;
  /* Set by widgets that need another frame right away (popup results, layout). */
  bool redraw = false;
  /* Tests: each button's rectangle by its label, as last drawn (filled only while record_buttons is set). */
  bool record_buttons = false;
  /* A menu row right-clicked this frame (task 0189: Quick Favorites takes its command by the row's text). */
  std::string favorite_request;
  // Transient property filter. Each editor window owns its UI context.
  bool inspector_find = false;
  std::string inspector_query;
  InspectorFilter inspector_filter;
  PanelVisits panel_visits;
  std::unordered_map<std::string, Recti> button_rects;
  /* Tests (round 505, the HCI survey): every button, field, checkbox, dropdown, slider, colour, foldout and menu row
   * drawn this frame (and, since round 510, the hand-drawn text_area, drag_label, curve_field, color_ramp and mark_widget: kinds textarea, draglabel, curve, ramp and mark, with no Tab stop), in drawing order - its kind, rectangle, layer
   * (0 the window, k inside popup k-1), label, and whether Tab can stop on it. Filled only while record_buttons is set. */
  struct ControlRec {
    const char *kind = "";
    Recti r;
    int layer = 0;
    bool tab_stop = false;
    std::string label;
    Recti clip;  // (the canvas clip it was drawn under: a control scrolled out of its panel is not on the screen)
    Recti mark;  // (round 560: a tick box's box as drawn - r is what a click reaches)
  };
  std::vector<ControlRec> controls;
  Recti edit_rect_for_test() const { return edit_id_ ? edit_rect_ : Recti{}; }  // (the field being edited, as last drawn: a frame behind in the frame a click starts the edit)
  std::unordered_map<std::string, std::string> tooltip_texts;  // (tests, task 0293: a widget's tooltip by its rect, "x,y,w,h")
  /* Absolute time at which the UI wants to be woken (tooltips, caret blink); 0 = never. */
  double next_wakeup = 0;
  std::function<std::string()> clipboard_get;
  std::function<void(const std::string &)> clipboard_set;

  void begin_frame(Image *target, double now);
  void end_frame();

  int px(float v) const { return (int)std::lround(v * scale); }
  int row_h() const { return font.line_height() + px(roomy_rows ? 8 : 6); }

  /* --- IDs --- */
  Id id(const char *label) const;
  Id id(const std::string &label) const { return id(label.c_str()); }
  Id id(uint64_t n) const;
  void push_id(Id v) { id_stack_.push_back(v); }
  void push_id(const char *s) { id_stack_.push_back(id(s)); }
  void pop_id() { id_stack_.pop_back(); }

  /* --- interaction state --- */
  bool hovered(const Recti &r) const;  // inside rect, inside clip, not covered by a popup
  bool mouse_in(const Recti &r) const { return r.contains(in.mx, in.my); }
  bool is_active(Id i) const { return active_ == i; }
  bool any_active() const { return active_ != 0; }
  void set_active(Id i) { active_ = i; }
  void clear_active() { active_ = 0; }
  bool wants_keyboard() const { return edit_id_ != 0; }
  bool editing(Id i) const { return edit_id_ == i; }
  bool any_editing() const { return edit_id_ != 0; }
  void stop_editing() { edit_id_ = 0; }
  /* Programmatically start editing a text/number field (e.g. F2 rename). */
  void begin_edit(Id i, const std::string &text, bool select_all);

  /* --- keyboard focus (round 509, ADR 0145) ---
   * At most one control has it (a field being edited, or any control drawn through focus_stop); it draws a ring in the
   * theme's focus colour. It is entered on purpose (focus_first_in, focus_request, Tab inside a popup) - never by a bare
   * Tab over a window - and a mouse press lets it go. While something has it, Tab, Shift+Tab, Space, Enter, Esc and the
   * arrows are the toolkit's: they are taken out of `in` when the frame begins, so nothing else acts on them. */
  static constexpr int kFocused = 1, kActivated = 3;  // (focus_stop: has the focus; has it and Space or Enter was pressed)
  enum StopKind { StopControl = 0, StopMenuRow = 1, StopMenuBar = 2, StopStable = 3 };
  /* Every focusable widget calls this where it is drawn: registers it in the Tab walk (drawing order, one layer), tells it
   * whether it has the focus, and draws the ring. A text or number field uses walk_stop instead (it edits, no ring). */
  int focus_stop(Id i, const Recti &r, StopKind kind = StopControl);
  /* The first stop drawn inside `area` on the window layer takes the focus (F6, with a dock leaf's content rect). */
  void focus_first_in(const Recti &area);
  /* That stop takes the focus when it is drawn (the menu bar's File on F10); `layer` is the popup layer it is on. */
  void focus_request(Id i, int layer = 0);
  /* The first stop of the popup opened this frame takes the focus (a menu opened by its key). */
  void focus_enter_popup();
  /* A menu bar entry: a stop with the bar's keys - Left / Right move to the neighbours, Down, Enter or Space open it (and
   * the focus goes to its first row). True when it has the focus. */
  bool menubar_stop(Id i, const Recti &r);
  /* Left / Right pressed on a row of a top menu: -1 or +1, once (the menu bar opens the neighbour). */
  int take_menu_step() {
    const int s = menu_step_;
    menu_step_ = 0;
    return s;
  }
  bool has_focus() const { return focus_id_ != 0; }
  void note_lesson(const std::string &topic);  // after the control that owns this topic
  const char *focused_lesson() const;
  void keyboard_help(const Recti &anchor, const std::string &text);
  /* The focus let go, and any on its way (a modal tool began: Enter, Esc and Space are the tool's). */
  void focus_release() {
    focus_id_ = focus_request_ = 0;
    focus_next_ = focus_wrap_back_ = focus_area_pending_ = false;
  }
  Recti focus_rect() const { return focus_id_ ? focus_rect_ : edit_id_ ? edit_rect_ : Recti{}; }  // (the focused control, or the field being edited, as last drawn)
  Recti focus_rect_for_test() const { return focus_rect(); }
  bool mouse_captured() const { return active_ != 0; }
  /* Consumes the click so no other widget reacts this frame. */
  void consume_click() { for (bool &p : in.pressed) p = false; }

  /* --- widgets --- */
  void label(const Recti &r, const std::string &text, uint32_t color = 0, Align align = Align::Left);
  bool button(const Recti &r, const std::string &label, bool selected = false, Icon icon = Icon::None);
  /* A button that may be disabled with a reason (task 0252, ADR 0085 F1): drawn with the strip colour and dim text, the
   * reason as its tooltip, the click swallowed; `disabled_reasons` keeps the reason by label for the tests. */
  bool button_enabled(const Recti &r, const std::string &label, bool enabled, const char *why, bool selected = false, Icon icon = Icon::None);
  std::unordered_map<std::string, std::string> disabled_reasons;
  std::unordered_map<std::string, std::string> menu_shortcuts;  // (tests: the shortcut drawn beside a menu row, by its label; task 0254)
  bool icon_button(const Recti &r, Icon icon, bool selected = false, const char *tip = nullptr);
  bool checkbox(const Recti &r, bool &v);
  int checkbox_side(const Recti &r) const;  // (round 560: the box a tick box draws in r)
  bool toggle_row(const Recti &r, const std::string &label, bool &v);
  /* Text field; returns true when the value changed. committed set on Enter/blur. */
  bool text_field(Id i, const Recti &r, std::string &s, bool *committed = nullptr, const char *placeholder = nullptr);
  /* Unity-style number field: drag to scrub, click to type. */
  bool float_field(Id i, const Recti &r, float &v, float speed = 0.05f, float mn = -1e30f, float mx = 1e30f,
                   const char *fmt = "%.3g", NumberUnit unit = NumberUnit::Scalar);
  bool int_field(Id i, const Recti &r, int &v, int mn = INT32_MIN, int mx = INT32_MAX);
  /* A label that scrubs a value when dragged (Unity's prefix labels). */
  bool drag_label(Id i, const Recti &r, const std::string &text, float &v, float speed, uint32_t color = 0);
  bool vec3_field(Id i, const Recti &r, Vec3 &v, float speed = 0.05f, NumberUnit unit = NumberUnit::Scalar,
                  Recti first_axis = {});  // optional X cell above the Y/Z row
  int vec3_compact_width(int axes);
  // Inspector scrubs preview the value in the field and apply only on release.
  bool defer_scrubs = false;
  int vec3_min_width();  // (round 509: the narrowest vec3_field that gives each of X, Y, Z room for four digits)
  /* True when number field i (or vec3 field i, component set) was committed
   * by typing this frame; expr is the text, so multi-object editing can
   * evaluate "+=1" or L(0,10) against each object's own value. */
  bool number_committed(Id i, std::string *expr = nullptr, int *component = nullptr) const;
  bool slider(Id i, const Recti &r, float &v, float mn, float mx);
  /* A dropdown. `v` indexes `options`. Round 513: an option can be a row of the list that is not a choice - one starting
   * with kComboHeading is a heading (dim text, a thin line above it unless it is the first row), exactly kComboSeparator
   * a line alone. Neither is hovered, clicked or reached by Up / Down, and `v` never lands on one. */
  bool combo(Id i, const Recti &r, int &v, const char *const *options, int count);
  static bool combo_is_heading(const char *o) { return o && o[0] == kComboHeading[0]; }
  static bool combo_is_separator(const char *o) { return o && o[0] == kComboSeparator[0] && o[1] == 0; }
  static bool combo_choosable(const char *o) { return !combo_is_heading(o) && !combo_is_separator(o); }
  bool color_field(Id i, const Recti &r, Vec3 &c, float *alpha = nullptr);  // Unity's colour field + Color window
  /* Round 329: Blender's ColorRamp - the gradient bar with a handle a stop below it: click the bar to add a stop, drag a
   * handle to move it, drag it well below to remove it (two always stay). `sel` the stop picked. Linear colours. */
  bool color_ramp(Id i, const Recti &r, std::vector<RampStop> &stops, int interp, int &sel);
  /* Round 329: Blender's curve - points in a square box, a monotone cubic through them: drag a point, click to add one,
   * drag one out of the box to remove it (two always stay). */
  bool curve_field(Id i, const Recti &r, std::vector<Vec2> &pts, int &sel);
  bool ramp_add_stop(std::vector<RampStop> &st, float t, int interp, int &sel);
  bool curve_add_point(std::vector<Vec2> &pts, Vec2 p, int &sel);
  Vec2 widget_grab_;      // (round 329: where a ramp's stop or a curve's point was taken, from the pointer)
  Id widget_tap_ = 0;     // (a finger's press on a ramp or curve: a tap adds there on release, unless it scrolled)
  bool foldout(const Recti &r, const std::string &label, bool &open, Icon icon = Icon::None);
  void tooltip(const std::string &text);  // for the most recent hovered widget
  void separator(const Recti &r);

  /* --- scrolling --- */
  /* Returns the scroll offset. Content is clipped to r (minus scrollbar). */
  int begin_scroll(Id i, const Recti &r, int content_h);
  void end_scroll();
  void scroll_to(Id i, int offset) { scroll_[i] = offset; }
  int scroll_offset(Id i) { return scroll_[i]; }
  /* Task 0215: in Tablet Mode (set by the editor each frame) a finger dragging up or down in a scrolled area scrolls it
   * - once it has gone 10 px and mostly up or down, so a slider or a number dragged sideways still edits - and a flick
   * glides on. The press is taken from the widget under it: nothing clicks. */
  bool touch_scroll = false;
  bool touch_scrolling() const { return touch_scroll_id_ != 0; }
  bool touch_scrolled() const { return touch_scrolled_; }  // (this press scrolled: its release selects nothing)
  bool touch_gliding() const { return touch_glide_id_ != 0; }

  /* --- popups & menus (drawn on top at end_frame) --- */
  void open_popup(Id i, const Recti &anchor, bool submenu_of_top = false);
  /* A popup opened from a control as a combo's list is (task 0291): inside a dialog it stacks on it, below the
   * control, and a row picked closes it alone - not the dialog. */
  void open_dropdown(Id i, const Recti &anchor);
  std::string elide(const std::string &text, int room);  // (task 0293: cut to fit with "...")
  bool popup_open(Id i) const;
  void close_popups();
  void close_popups_above(Id i);
  void close_popup(Id i);  // (that popup and those above it; the ones below stay - task 0291)
  /* Declares the popup body for this frame; only runs if open. */
  void popup(Id i, int width, std::function<void()> body);
  bool any_popup_open() const { return !popups_.empty(); }
  size_t popup_count() const { return popups_.size(); }
  Recti top_popup_rect() const { return popups_.empty() ? Recti{} : popups_.back().rect; }  // (where the last one drew)
  int top_popup_scroll() const { return popups_.empty() ? 0 : popups_.back().scroll; }  // (round 560: tests read a stop where the dialog scrolled it)
  Recti combo_rect(Id i) const {  // where a combo was last drawn (for tests)
    auto it = combo_rects_.find(i);
    return it == combo_rects_.end() ? Recti{0, 0, 0, 0} : it->second;
  }
  /* Rows inside popups/menus. */
  bool menu_item(const std::string &label, const char *shortcut = nullptr, bool checked = false, bool enabled = true,
                 Icon icon = Icon::None, const char *why = nullptr);
  bool submenu(const std::string &label, int width, std::function<void()> body);
  void menu_separator();
  void menu_label(const std::string &text);
  Recti popup_row(int h = -1);  // reserve a row in the current popup
  Recti last_widget() const { return last_widget_; }  // where the last widget (or menu row) was drawn
  /* A panel floating over a window (the Draw tab's brush palette, round 320): its frame and title bar, dragged by the
   * title and kept inside `bounds`; `r` is its place, kept by the caller. With `close`, a Close button in the title sets
   * it. Returns the rect under the title for the panel's body. */
  Recti floating_panel(Id i, Recti &r, const Recti &bounds, const std::string &title, bool *close = nullptr);
  /* Words over several lines (a board's note, task 0300): wrapped to the rect's width on `paper` in `ink`. A
   * double-click edits it - the keys type, Enter starts a line, the arrows move the caret (up and down by lines), Home
   * and End go to the line's ends; a click away or Ctrl+Enter keeps the text, Esc gives it back. True when kept. */
  bool text_area(Id i, const Recti &r, std::string &s, uint32_t paper, uint32_t ink);
  /* The lines `s` wraps to in `width` pixels: each line's first byte and one past its last (a line break ends one). */
  std::vector<std::pair<size_t, size_t>> wrap_lines(const std::string &s, int width);
  std::string tooltip_text_for_test() const { return tooltip_text_; }  // (the tooltip the last frame showed)
  /* A widget drawn by hand (frames and labels): the next tooltip() belongs to it. */
  void mark_widget(const Recti &r) {
    note_widget(r);
    record_control("mark", r);  // (round 510: a hand-drawn widget is in the sweep's record; not a Tab stop unless its caller makes it one)
  }
  /* The same without the record, for a widget that has recorded itself (a button the toolkit draws). */
  void note_widget(const Recti &r) {
    last_widget_ = r;
    last_hovered_ = hovered(r);
  }
  int popup_width() const;
  /* A row of buttons that wraps when its labels do not fit (round 509, task 0493): takes rows of `lay` for the labels given,
   * as many to a row as hold the widest label whole (at most `max_per_row`, 0 = all of them; one a row at the least), the rows
   * filled evenly (four labels that do not go four across go two by two, not three and one). Returns each button's rectangle
   * in label order, `extra` pixels wider than the text for an icon. The caller draws the buttons. */
  std::vector<Recti> button_cells(Layout &lay, const std::vector<std::string> &labels, int row_height = -1, int max_per_row = 0, int extra = 0);

  /* --- drawing helpers --- */
  void draw_icon(Icon icon, const Recti &r, uint32_t color);
  void rasterize_icon(Canvas &canvas, Icon icon, const Recti &r, uint32_t color);  // (draw_icon's mask comes from this)
  void panel_bg(const Recti &r, uint32_t color) { canvas.fill_rect(r, color); }
  void frame(const Recti &r, uint32_t fill, uint32_t border, int radius = 3);

  /* Deferred draw on top of everything (drag previews, overlays). */
  void overlay(std::function<void()> fn) { overlays_.push_back(std::move(fn)); }

 private:
  struct Popup {
    Id id = 0;
    Id opener = 0;  // keyboard stop to restore on close, independent of popup identity
    Recti anchor;
    Recti rect;
    bool submenu = false;
    bool dropdown = false;  // a combo's list opened inside a dialog: below its field, closes on its own
    int width = 200;
    int content_h = 0;
    int scroll = 0;  // (task 0264: a list taller than the room it has scrolls by the wheel)
    int layout_clamp = 0;  // offset removed by layout alone this frame
    bool scrolled_by_input = false;
    bool list = false;  // (a combo's list: fitted and scrolled; a dialog or a menu keeps its own placement)
    bool declared = false;
    std::function<void()> body;
  };
  struct ScrollState {
    Id id;
    Recti r;
    int content_h;
    int offset;
    int layout_clamp;
    bool scrolled_by_input;
  };
  void touch_scroll_update(Id i, const Recti &r, int &off);
  Id touch_candidate_ = 0, touch_scroll_id_ = 0, touch_glide_id_ = 0;
  bool touch_scrolled_ = false;
  /* A finger's slider or number drag: it waits until the finger has gone sideways (a scroll goes up or down), and once
   * it changes a value the scroll can't take the press. */
  bool finger_widget_drag_ = false;
  int finger_press_y_ = 0;
  bool finger_sideways(int press_x) const;
  int slider_press_x_ = 0;
  int touch_press_x_ = 0, touch_press_y_ = 0, touch_off0_ = 0, touch_last_off_ = 0;
  float touch_vel_ = 0.0f, touch_glide_vel_ = 0.0f;  // (pixels a second, the offset's)
  double touch_last_ = 0.0, touch_glide_last_ = 0.0;
  bool covered(int x, int y) const;
  void draw_popups();
  void draw_tooltip();
  /* 0 none, 1 changed, 2 committed, 3 cancelled */
  int edit_text(Id i, const Recti &r, std::string &buf);
  bool scrub(Id i, const Recti &r, float &v, float speed, float mn, float mx, bool *clicked);

  std::vector<Id> id_stack_;
  Id active_ = 0;
  int float_grab_x_ = 0, float_grab_y_ = 0;  // (floating_panel: where its title was taken)
  Id edit_id_ = 0;
  std::string edit_buf_, edit_original_;
  size_t edit_cursor_ = 0;
  int edit_scroll_ = 0;
  bool edit_select_all_ = false;
  bool edit_seen_ = false;
  bool dragging_value_ = false;
  Id scrub_id_ = 0;
  bool cancel_scrub_ = false;
  float scrub_preview_ = 0;
  uint64_t frame_ = 0;
  Id order_last_ = 0;      // last stop drawn this frame in the walk's layer (Tab order)
  bool focus_next_ = false;  // Tab: the next stop drawn takes the focus (a field starts editing)
  Id focus_request_ = 0;   // Shift+Tab, a wrap, F10: this stop takes the focus (a field starts editing)
  void tab_to(Id previous, Id self);
  /* Round 509 (ADR 0145). The walk: the layer it runs on this frame, its first and last stop, the one before the stop
   * being drawn, and what is waiting to take the focus. */
  struct FocusKeys {  // (this frame's keys while a control has the focus - taken out of `in`)
    bool tab = false, shift = false, activate = false, esc = false, up = false, down = false, left = false, right = false;
  } fk_;
  Id focus_id_ = 0, focus_start_id_ = 0, focus_from_ = 0, reveal_id_ = 0, walk_first_ = 0, walk_last_ = 0, stop_before_ = 0;
  Id stable_focus_ = 0;
  Recti focus_rect_, focus_area_;
  int focus_layer_ = 0, walk_layer_ = 0, pending_layer_ = 0, menu_step_ = 0, reveal_left_ = 0;
  bool focus_seen_ = false, focus_wrap_back_ = false, focus_area_pending_ = false, pending_at_start_ = false, focus_from_field_ = false;
  bool focus_idle_now() const;
  bool focus_idle_ = true;  // (this frame began with no focus, no edit and none asked for: the stops cost nothing)
  std::unordered_map<Id, int> stop_seen_;  // (this frame: how many stops had this name, so equal names get distinct, steady ids)
  std::unordered_map<Id, int> combo_hi_;   // (a combo's list opened by key: the highlighted row)
  bool walk_stop(Id i, const Recti &r, Id *before = nullptr);
  void focus_capture_keys();
  void focus_walk(bool back);
  void focus_resolve_walk();
  void focus_reveal(const Recti &r);
  void focus_watch(Id i, const Recti &r);  // (round 573: the focused control pushed out of its scroll area with no scroll is revealed again)
  Id watch_id_ = 0;  // (the focused control as focus_watch last saw it: whole in its clip, and its area's scroll offset then)
  bool watch_seen_ = false;
  int watch_offset_ = 0;
  void focus_ring(const Recti &r);
  bool paint_button(const Recti &r, const std::string &label, Icon icon, uint32_t fill, uint32_t ink);
  Recti popup_scrollbar_thumb(const Recti &r, int content_h, int scroll_max, int scroll) const;  // (round 560)
  void popup_scrollbar_drag(size_t k, const Recti &r, int content_h, int scroll_max);
  void popup_scrollbar_draw(Id popup, const Recti &r, int content_h, int scroll_max, int scroll);
  bool popup_bar_drag_ = false;  // (round 560: a popup's scrollbar is being dragged)
  bool in_list_popup() const { return current_layer_ > 0 && current_layer_ <= (int)popups_.size() && popups_[(size_t)current_layer_ - 1].list; }
  Id stop_id(Id base);
  Id activated_button_ = 0, returning_focus_ = 0;
  bool menu_press_refused_ = false;
  void restore_opener(size_t layer);
  void menu_escape();
  void menu_arrows(bool submenu_row);
  void combo_keys(Id i, const char *const *options, int count);
  void combo_open(Id i, const Recti &r);
  bool checkbox_impl(const Recti &r, const Recti *row, const std::string *text, bool &v);
  Recti edit_rect_;  // (where edit_text last drew the field being edited)
  void record_control(const char *kind, const Recti &r, const std::string &label = {}, bool tab_stop = false) {
    if (record_buttons) controls.push_back({kind, r, current_layer_, tab_stop, label, canvas.clip()});
  }
  struct NumberCommit {
    Id id = 0;
    std::string expr;
    int component = -1;
    uint64_t frame = ~0ull;
  } commit_;
  float drag_start_value_ = 0;
  int drag_press_x_ = 0;
  std::unordered_map<Id, int> scroll_;
  std::vector<ScrollState> scroll_stack_;
  Id scroll_drag_ = 0;
  int scroll_drag_offset_ = 0;
  std::vector<Popup> popups_;
  std::vector<Recti> popup_rects_prev_;

 public:
  /* The popups drawn last frame, outermost first (tests click their items). */
  const std::vector<Recti> &popup_rects() const { return popup_rects_prev_; }
  uint64_t frame_number() const { return frame_; }

 private:
  int current_layer_ = 0;  // 0 = base UI, k = inside popup k-1
  int popup_cursor_y_ = 0;
  Recti popup_area_;
  Id hover_id_ = 0;
  uint64_t elided_key_ = 0;  // (task 0293: the button whose label was cut this frame, and its whole label)
  std::string elided_label_;
  double hover_start_ = 0;
  std::string tooltip_text_;
  Recti tooltip_anchor_;
  bool keyboard_tip_ = false;
  Id lesson_stop_ = 0;
  uint64_t lesson_frame_ = 0;
  std::string lesson_topic_;
  Recti last_widget_;
  bool last_hovered_ = false;
  uint64_t reason_key_ = 0;  // (task 0252: the disabled button whose reason is its tooltip; the general tooltip after it waits)
  std::string reason_text_;
  std::vector<std::function<void()>> overlays_;
  std::unordered_map<Id, int> int_results_;
  std::unordered_map<Id, Recti> combo_rects_;
  std::unordered_map<Id, Vec4> color_results_;
  std::unordered_map<Id, Vec4> color_edit_, color_before_;
  std::unordered_map<Id, bool> color_has_alpha_;
  std::unordered_map<Id, float> color_hue_;  // keeps the hue while saturation is 0
  Image color_square_;                       // the picker's saturation / value square
  float color_square_hue_ = -1.0f;
  int color_mode_ = 0;                       // RGB 0-255, RGB 0-1, HSV
  std::vector<Vec4> color_recent_;
};

/* Evaluates number-field input: "2*3+1", "sqrt(2)", "+=1" / "*=2" (relative to
 * current), Unity's L(a,b) / R(a,b) across `count` selected objects (this one is `index`). */
bool eval_number(const std::string &s, double &out, double current = 0, int index = 0, int count = 1,
                 NumberUnit unit = NumberUnit::Scalar);

}  // namespace bl::ui
