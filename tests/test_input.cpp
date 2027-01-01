// SPDX-License-Identifier: GPL-2.0-or-later
// Fingers and pens (tasks 0213-0222): the touch recognizer, and what the editor does with each kind of pointer.
#include "test_common.h"

#include "../src/core/pen_axes.h"
#include "../src/core/touch_gestures.h"

#include <algorithm>


using namespace bl;

namespace {

platform::Event pointer_ev(platform::EventType t, int x, int y, platform::Pointer p = platform::Pointer::Mouse) {
  platform::Event e;
  e.type = t, e.x = x, e.y = y, e.pointer = p;
  e.pen = p == platform::Pointer::Pen;
  return e;
}

/* The steps' kinds as letters: D(own) M(ove) U(p) C(ancel) G(esture). */
std::string kinds(const std::vector<TouchStep> &steps) {
  std::string s;
  for (const TouchStep &t : steps) s += "DMUCG"[t.kind];
  return s;
}

}  // namespace

/* ---------------------------------------------------------------- round 233: pointer kinds and the recognizer (task 0213) */
static void tests_round233() {
  test("touch: a tap presses and lets go where the finger touched; a held finger presses after 0.12 s; a finger that moves 10 px presses at once, from where it touched", [] {
    TouchRecognizer r;
    std::vector<TouchStep> out;
    r.down(1, 100, 100, 0.0, out);
    CHECK(out.empty() && r.holding());
    r.up(1, 101, 100, 0.05, out);
    CHECK(kinds(out) == "DU" && out[0].x == 100 && out[1].x == 101 && r.fingers() == 0);
    out.clear();
    r.down(2, 50, 50, 1.0, out);
    r.poll(1.10, out);
    CHECK(out.empty());
    r.poll(1.13, out);
    CHECK(kinds(out) == "D");
    r.move(2, 52, 50, 1.2, out);
    r.up(2, 52, 50, 1.3, out);
    CHECK(kinds(out) == "DMU");
    out.clear();
    r.down(3, 10, 10, 2.0, out);
    r.move(3, 15, 10, 2.01, out);  // (5 px: still held)
    CHECK(out.empty());
    r.move(3, 22, 10, 2.02, out);
    CHECK(kinds(out) == "DM" && out[0].x == 10 && out[1].x == 22);
  });

  test("touch: two fingers within the hold never press; their pinch, pan and twist add up to how the fingers moved; one lifting and landing again goes on without a jump", [] {
    TouchRecognizer r;
    std::vector<TouchStep> out;
    r.down(1, 100, 100, 0.0, out);
    r.down(2, 200, 100, 0.04, out);
    CHECK(out.empty() && r.gesturing());
    /* In ten steps the second finger goes 100 px right and the first 30: 100 px apart becomes 170, the middle moves 65. */
    for (int i = 1; i <= 10; i++) r.move(2, 200.0f + 10.0f * i, 100, 0.05 + i * 0.01, out), r.move(1, 100.0f + 3.0f * i, 100, 0.05 + i * 0.01, out);
    float zoom = 1.0f, pan = 0.0f;
    bool only_gestures = true;
    for (const TouchStep &s : out) zoom *= s.zoom, pan += s.pan_x, only_gestures = only_gestures && s.kind == TouchStep::Gesture;
    std::printf("    spread x%.3f (want x%.3f), the middle %.1f px (want 65.0)\n", zoom, 170.0f / 100.0f, pan);
    CHECK(only_gestures && std::fabs(zoom - 1.7f) < 1e-3f && std::fabs(pan - 65.0f) < 1e-3f);
    /* A quarter turn counter-clockwise: the second finger round the first, from its right to above it. */
    out.clear();
    TouchRecognizer t;
    t.down(1, 0, 0, 0.0, out);
    t.down(2, 100, 0, 0.01, out);
    for (int i = 1; i <= 9; i++) {
      const float a = 10.0f * i * 3.14159265f / 180.0f;
      t.move(2, 100.0f * std::cos(a), -100.0f * std::sin(a), 0.02 + i * 0.01, out);
    }
    float turn = 0.0f;
    for (const TouchStep &s : out) turn += s.rotate;
    std::printf("    turned %.2f degrees (want 90)\n", turn);
    CHECK(std::fabs(turn - 90.0f) < 0.01f);
    /* One lifts: the other moving does nothing; it lands again and the gesture goes on from there (no jump). */
    out.clear();
    t.up(2, 0, -100, 0.2, out);
    t.move(1, 40, 0, 0.21, out);
    CHECK(out.empty() && t.gesturing() && t.fingers() == 1);
    t.down(3, 40, -100, 0.22, out);
    t.move(3, 41, -100, 0.23, out);
    CHECK(kinds(out) == "G" && std::fabs(out[0].pan_x - 0.5f) < 1e-4f && std::fabs(out[0].zoom - 1.0f) < 1e-2f);
    t.up(1, 40, 0, 0.3, out);
    t.up(3, 41, -100, 0.3, out);
    CHECK(t.fingers() == 0 && !t.gesturing());
  });

  test("touch: a second finger after the press takes the press back (nothing clicks), then pinches; a palm (clear) takes back a press too", [] {
    TouchRecognizer r;
    std::vector<TouchStep> out;
    r.down(1, 100, 100, 0.0, out);
    r.move(1, 130, 100, 0.1, out);
    r.down(2, 300, 100, 0.5, out);
    CHECK(kinds(out) == "DMC" && out[2].x == 130);
    out.clear();
    r.move(2, 310, 100, 0.6, out);
    CHECK(kinds(out) == "G");
    out.clear();
    r.up(1, 130, 100, 0.7, out);
    r.up(2, 310, 100, 0.7, out);
    CHECK(out.empty());  // (no Up for a press already taken back)
    r.down(4, 10, 10, 1.0, out);
    r.poll(1.2, out);
    r.clear(out);
    CHECK(kinds(out) == "DC" && r.fingers() == 0);
  });

  test("touch: a finger's tap in the Scene view selects as a click; a finger's drag taken back by a second finger selects nothing, clicks nothing, and the next frame is clear", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    const platform::Pointer finger = platform::Pointer::Touch;
    /* A mouse click in the middle, for what it selects. */
    ed.clear_selection_for_test();
    ed.step_frame_headless({pointer_ev(platform::EventType::MouseMove, cx, cy)});
    ed.step_frame_headless({pointer_ev(platform::EventType::MouseDown, cx, cy)});
    ed.step_frame_headless({pointer_ev(platform::EventType::MouseUp, cx, cy)});
    ed.step_frame_headless();
    const size_t by_mouse = ed.selected_objects_for_test().size();
    ed.clear_selection_for_test();
    ed.step_frame_headless({pointer_ev(platform::EventType::MouseDown, cx, cy, finger)});
    CHECK(ed.ui_for_test().in.touch);
    ed.step_frame_headless({pointer_ev(platform::EventType::MouseUp, cx, cy, finger)});
    ed.step_frame_headless();
    std::printf("    a click selected %zu, a tap %zu\n", by_mouse, ed.selected_objects_for_test().size());
    CHECK(by_mouse > 0 && ed.selected_objects_for_test().size() == by_mouse);
    /* A box across the whole view: let go, it selects; taken back, it doesn't. */
    auto box = [&](bool cancel) {
      ed.clear_selection_for_test();
      ed.step_frame_headless({pointer_ev(platform::EventType::MouseDown, r.x + 4, r.y + 30, finger)});
      ed.step_frame_headless({pointer_ev(platform::EventType::MouseMove, r.right() - 4, r.bottom() - 4, finger)});
      platform::Event up = pointer_ev(platform::EventType::MouseUp, r.right() - 4, r.bottom() - 4, finger);
      up.cancel = cancel;
      ed.step_frame_headless({up});
      const bool cancelled = ed.ui_for_test().in.cancelled;
      ed.step_frame_headless();
      CHECK(cancelled == cancel && !ed.ui_for_test().in.cancelled);
      return ed.selected_objects_for_test().size();
    };
    const size_t boxed = box(false), taken_back = box(true);
    std::printf("    a box selected %zu, the same box taken back %zu\n", boxed, taken_back);
    CHECK(boxed > 0 && taken_back == 0);
  });

  test("touch: a tab a finger drags out of the editor stays docked when a second finger takes the press back; let go, it gets a window", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    const platform::Pointer finger = platform::Pointer::Touch;
    auto drag_out = [&](bool cancel) {
      const Recti leaf = ed.dock_leaf_rect_for_test(WindowKind::Inspector);
      const int tx = leaf.x + 12, ty = leaf.y + 6;
      ed.step_frame_headless({pointer_ev(platform::EventType::MouseDown, tx, ty, finger)});
      ed.step_frame_headless({pointer_ev(platform::EventType::MouseMove, tx + 300, ty + 40, finger)});
      ed.step_frame_headless({pointer_ev(platform::EventType::MouseMove, 1300, ty + 40, finger)});
      platform::Event up = pointer_ev(platform::EventType::MouseUp, 1300, ty + 40, finger);
      up.cancel = cancel;
      ed.step_frame_headless({up});
      ed.step_frame_headless();
    };
    drag_out(true);
    CHECK(ed.window_count_for_test() == 1 && ed.in_main_dock_for_test(WindowKind::Inspector));
    drag_out(false);
    CHECK(ed.window_count_for_test() == 2 && !ed.in_main_dock_for_test(WindowKind::Inspector));
  });

  test("pen: its side button reaches the editor with the pen; a mouse after it has none", [] {
    Editor ed;
    ed.init_headless(1000, 700);
    platform::Event pen = pointer_ev(platform::EventType::MouseMove, 300, 300, platform::Pointer::Pen);
    pen.barrel = true;
    ed.step_frame_headless({pen});
    CHECK(ed.ui_for_test().in.pen && ed.ui_for_test().in.barrel && !ed.ui_for_test().in.touch);
    ed.step_frame_headless({pointer_ev(platform::EventType::MouseMove, 310, 300)});
    CHECK(!ed.ui_for_test().in.pen && !ed.ui_for_test().in.barrel);
  });
}

/* ---------------------------------------------------------------- round 234: fingers navigate the Scene view (task 0214) */
static void tests_round234() {
  using platform::EventType;
  const platform::Pointer finger = platform::Pointer::Touch;
  /* A finger's drag in the Scene view, from its middle, `steps` moves of (sx, sy) pixels a frame. */
  /* Time on the editor's clock (task 0214): frames 8 ms apart however fast the build runs. */
  auto later = [&](Editor &ed, double seconds) { ed.set_clock_for_test(ed.clock_for_test() + seconds); };
  auto finger_drag = [&](Editor &ed, int sx, int sy, int steps, bool pause) {
    const Recti r = ed.scene_rect_for_test();
    int x = r.x + r.w / 2, y = r.y + r.h / 2;
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, x, y, finger)});
    for (int i = 0; i < steps; i++) {
      x += sx, y += sy;
      if (pause) later(ed, 0.008);
      ed.step_frame_headless({pointer_ev(EventType::MouseMove, x, y, finger)});
    }
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, x, y, finger)});
  };

  test("tablet: one finger dragging in the Scene view orbits round the pivot and selects nothing; outside Tablet Mode the same drag box-selects and the view stays", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.step_frame_headless();
    ed.clear_selection_for_test();
    const SceneCamera a = ed.scene_camera_for_test();
    finger_drag(ed, 20, 6, 10, false);
    ed.step_frame_headless();
    const SceneCamera b = ed.scene_camera_for_test();
    const size_t boxed = ed.selected_objects_for_test().size();
    std::printf("    outside Tablet Mode: yaw %.1f -> %.1f, %zu selected\n", a.yaw, b.yaw, boxed);
    CHECK(b.yaw == a.yaw && b.pitch == a.pitch && boxed > 0);
    ed.command("window tablet on");
    ed.step_frame_headless();
    ed.clear_selection_for_test();
    finger_drag(ed, 20, 6, 10, false);
    const SceneCamera c = ed.scene_camera_for_test();  // (as the finger lifts: the scripted drag is quick, so it glides on after)
    std::printf("    in Tablet Mode: yaw %.1f -> %.1f, pitch %.1f -> %.1f, %zu selected\n", b.yaw, c.yaw, b.pitch, c.pitch, ed.selected_objects_for_test().size());
    /* (The first move only takes the finger past a tap's 8 px: the other nine turn the view, 0.3 degrees a pixel.) */
    CHECK(std::fabs(c.yaw - (b.yaw + 180 * 0.3f)) < 0.01f && std::fabs(c.pitch - (b.pitch + 54 * 0.3f)) < 0.01f);
    CHECK(ed.selected_objects_for_test().empty() && length(c.pivot - b.pivot) < 1e-6f);
    /* The mouse in Tablet Mode is still the mouse: its press stops the glide, and its drag box-selects. */
    const Recti r = ed.scene_rect_for_test();
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, r.x + r.w / 8, r.y + r.h / 8)});
    const float pressed_yaw = ed.scene_camera_for_test().yaw;
    ed.step_frame_headless({pointer_ev(EventType::MouseMove, r.right() - r.w / 8, r.bottom() - r.h / 8)});
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, r.right() - r.w / 8, r.bottom() - r.h / 8)});
    ed.step_frame_headless();
    std::printf("    the mouse's box in Tablet Mode: %zu selected\n", ed.selected_objects_for_test().size());
    CHECK(!ed.selected_objects_for_test().empty() && ed.scene_camera_for_test().yaw == pressed_yaw && ed.glide_yaw_for_test() == 0.0f);
  });

  test("tablet: a finger's tap selects what a click selects; a double tap frames the selection; a press taken back by a second finger does neither", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.command("window tablet on");
    ed.step_frame_headless();
    ed.clear_selection_for_test();
    const Recti r = ed.scene_rect_for_test();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, cx, cy, finger)});
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, cx, cy, finger)});
    ed.step_frame_headless();
    const size_t tapped = ed.selected_objects_for_test().size();
    CHECK(tapped > 0 && !ed.scene_camera_for_test().animating);
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, cx, cy, finger)});
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, cx, cy, finger)});
    std::printf("    a tap selected %zu; the second tap framed it: %s\n", tapped, ed.scene_camera_for_test().animating ? "yes" : "no");
    CHECK(ed.scene_camera_for_test().animating);
    later(ed, 0.4);  // (the double tap's window gone)
    ed.step_frame_headless();
    ed.clear_selection_for_test();
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, cx, cy, finger)});
    platform::Event back = pointer_ev(EventType::MouseUp, cx, cy, finger);
    back.cancel = true;
    ed.step_frame_headless({back});
    ed.step_frame_headless();
    CHECK(ed.selected_objects_for_test().empty());
  });

  test("tablet: a flick glides on and slows to a stop; a finger's next touch stops it at once; a drag that stopped before lifting doesn't glide", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.command("window tablet on");
    ed.step_frame_headless();
    const float yaw0 = ed.scene_camera_for_test().yaw;
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, 500, 400, finger), pointer_ev(EventType::MouseMove, 503, 401, finger)});
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, 503, 401, finger)});
    std::printf("    a tap with 4 px of jitter turned the view %.2f degrees\n", ed.scene_camera_for_test().yaw - yaw0);
    CHECK(ed.scene_camera_for_test().yaw == yaw0);
    ed.clear_selection_for_test();  // (the tap selected something: a flick on its gizmo would move it, not the view)
    finger_drag(ed, 30, 0, 6, true);
    const float speed = ed.glide_yaw_for_test();
    const float at_release = ed.scene_camera_for_test().yaw;
    later(ed, 0.05);
    ed.step_frame_headless();
    const float on = ed.scene_camera_for_test().yaw;
    std::printf("    a flick: gliding at %.0f degrees a second, %.2f degrees on 50 ms later\n", speed, on - at_release);
    CHECK(speed > 60.0f && on > at_release && ed.wants_continuous_redraw_for_test());
    const Recti r = ed.scene_rect_for_test();
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, r.x + r.w / 2, r.y + r.h / 2, finger)});
    CHECK(ed.glide_yaw_for_test() == 0.0f);
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, r.x + r.w / 2, r.y + r.h / 2, finger)});
    /* Moved, then held still 150 ms, then lifted: no glide. */
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, r.x + 100, r.y + 100, finger)});
    for (int i = 1; i <= 5; i++) ed.step_frame_headless({pointer_ev(EventType::MouseMove, r.x + 100 + 30 * i, r.y + 100, finger)});
    later(ed, 0.15);
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, r.x + 250, r.y + 100, finger)});
    CHECK(ed.glide_yaw_for_test() == 0.0f);
    /* A glide whose view goes undrawn for a while (another tab over it) ends rather than jumping on when it's back. */
    finger_drag(ed, 30, 0, 6, true);
    CHECK(ed.glide_yaw_for_test() != 0.0f);
    const float left_at = ed.scene_camera_for_test().yaw;
    later(ed, 0.3);
    ed.step_frame_headless();
    CHECK(ed.glide_yaw_for_test() == 0.0f && ed.scene_camera_for_test().yaw == left_at);
  });

  test("tablet: a finger on the move gizmo's handle drags it, not the view", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.command("window tablet on");
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, cx, cy, finger)});
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, cx, cy, finger)});
    ed.step_frame_headless();
    std::vector<GameObject *> sel = ed.selected_objects_for_test();
    CHECK(sel.size() == 1);
    if (sel.size() != 1) return;
    /* A pixel on a handle, found with the mouse's hover. */
    int hx = -1, hy = cy;
    for (int dx = 0; dx < r.w / 2 && hx < 0; dx += 3) {
      ed.step_frame_headless({pointer_ev(EventType::MouseMove, cx + dx, cy)});
      if (ed.gizmo_hot_for_test() >= 0) hx = cx + dx;
    }
    for (int dy = 0; dy < r.h / 2 && hx < 0; dy += 3) {
      ed.step_frame_headless({pointer_ev(EventType::MouseMove, cx, cy - dy)});
      if (ed.gizmo_hot_for_test() >= 0) hx = cx, hy = cy - dy;
    }
    CHECK(hx >= 0);
    if (hx < 0) return;
    const Vec3 before = sel[0]->world_position();
    const float yaw = ed.scene_camera_for_test().yaw;
    ed.step_frame_headless({pointer_ev(EventType::MouseMove, r.x + 5, r.y + 40)});  // (the mouse away: the finger lands cold)
    ed.step_frame_headless({pointer_ev(EventType::MouseDown, hx, hy, finger)});
    for (int i = 1; i <= 6; i++) ed.step_frame_headless({pointer_ev(EventType::MouseMove, hx + 8 * i, hy - 8 * i, finger)});
    ed.step_frame_headless({pointer_ev(EventType::MouseUp, hx + 48, hy - 48, finger)});
    ed.step_frame_headless();
    const Vec3 after = sel[0]->world_position();
    std::printf("    handle %d at (%d, %d): moved %.3f, the view turned %.2f degrees\n", ed.gizmo_hot_for_test(), hx, hy, length(after - before), ed.scene_camera_for_test().yaw - yaw);
    CHECK(length(after - before) > 1e-3f && ed.scene_camera_for_test().yaw == yaw);
  });
}

/* ---------------------------------------------------------------- round 235: panels follow the finger (task 0215) */
static void tests_round235() {
  using platform::EventType;
  const platform::Pointer finger = platform::Pointer::Touch;
  /* A frame 20 ms after the last on the editor's clock (a clock that stood still would leave frames undrawn by the frame
   * cap: the press's frame among them). */
  auto step = [&](Editor &ed, std::vector<platform::Event> events) {
    ed.set_clock_for_test(ed.clock_for_test() + 0.02);
    ed.step_frame_headless(events);
  };
  /* A Hierarchy long enough to scroll, and a finger drag in it of `steps` moves of (sx, sy). */
  auto setup = [&](Editor &ed, bool tablet) {
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);  // (time stepped below, not slept: the same however fast the build runs)
    ed.command("create Cube 80");  // (each a row of its own at the top)
    if (tablet) ed.command("window tablet on");
    step(ed, {});
    step(ed, {});
    ed.clear_selection_for_test();
    step(ed, {});
  };
  auto drag = [&](Editor &ed, int sx, int sy, int steps, bool pause) {
    const Recti h = ed.dock_leaf_rect_for_test(WindowKind::Hierarchy);
    int x = h.x + h.w / 2, y = h.y + h.h / 3;
    step(ed, {pointer_ev(EventType::MouseDown, x, y, finger)});
    for (int i = 0; i < steps; i++) {
      x += sx, y += sy;
      step(ed, {pointer_ev(EventType::MouseMove, x, y, finger)});
    }
    step(ed, {pointer_ev(EventType::MouseUp, x, y, finger)});
  };

  test("tablet: a finger dragging down the Hierarchy scrolls it by as far as it went, selecting and reparenting nothing; sideways it doesn't scroll; outside Tablet Mode it doesn't either", [&] {
    Editor ed;
    setup(ed, true);
    const int off0 = ed.hierarchy_scroll_for_test();
    drag(ed, 0, 20, 10, false);  // (down: the list starts scrolled to its end, the last cube made)
    const int off1 = ed.hierarchy_scroll_for_test();
    std::printf("    down 200 px: the Hierarchy scrolled %d -> %d, %zu selected\n", off0, off1, ed.selected_objects_for_test().size());
    CHECK(off0 - off1 == 200 && ed.selected_objects_for_test().empty());
    drag(ed, 20, 2, 10, false);
    CHECK(ed.hierarchy_scroll_for_test() == off1);
    Editor plain;
    setup(plain, false);
    const int p0 = plain.hierarchy_scroll_for_test();
    drag(plain, 0, 20, 10, false);
    CHECK(plain.hierarchy_scroll_for_test() == p0);
  });

  test("tablet: a finger's tap on a Hierarchy row still selects it; a flick scrolls on after the finger lifts, and the next touch stops it", [&] {
    Editor ed;
    setup(ed, true);
    drag(ed, 0, 0, 0, false);  // (a tap)
    step(ed, {});
    CHECK(ed.selected_objects_for_test().size() == 1);
    ed.clear_selection_for_test();
    drag(ed, 0, 30, 5, true);
    const int at_release = ed.hierarchy_scroll_for_test();
    ed.set_clock_for_test(ed.clock_for_test() + 0.04);
    step(ed, {});
    const int later = ed.hierarchy_scroll_for_test();
    std::printf("    a flick: %d at the lift, %d 40 ms later\n", at_release, later);
    CHECK(later < at_release);
    const Recti h = ed.dock_leaf_rect_for_test(WindowKind::Hierarchy);
    step(ed, {pointer_ev(EventType::MouseDown, h.x + h.w / 2, h.y + h.h / 2, finger)});
    const int stopped = ed.hierarchy_scroll_for_test();
    ed.set_clock_for_test(ed.clock_for_test() + 0.04);
    step(ed, {});
    CHECK(ed.hierarchy_scroll_for_test() == stopped);
    step(ed, {pointer_ev(EventType::MouseUp, h.x + h.w / 2, h.y + h.h / 2, finger)});
  });

  test("tablet: a finger scrolling from a selected row keeps the whole selection; one on the scrollbar drags the thumb the mouse's way; Tablet Mode turned off mid-scroll leaves nothing stuck", [&] {
    Editor ed;
    setup(ed, true);
    ed.run_action_for_test("edit.select_all");
    step(ed, {});
    const size_t all = ed.selected_objects_for_test().size();
    const int off0 = ed.hierarchy_scroll_for_test();
    drag(ed, 0, 20, 10, false);
    step(ed, {});
    std::printf("    %zu selected, scrolled %d px; %zu still selected\n", all, off0 - ed.hierarchy_scroll_for_test(), ed.selected_objects_for_test().size());
    CHECK(all > 3 && ed.selected_objects_for_test().size() == all && off0 - ed.hierarchy_scroll_for_test() > 150);  // (Select All also brings its active row into view)
    /* The scrollbar: a finger dragging the thumb up moves the list up (the offset falls), as the mouse does. */
    const Recti hr = ed.hierarchy_body_for_test();  // (the scrolled list itself: its bar is on its right)
    const int bx = hr.right() - 4;
    const int before = ed.hierarchy_scroll_for_test();
    int y = hr.y + hr.h / 2;
    step(ed, {pointer_ev(EventType::MouseDown, bx, y, finger)});
    const int on_press = ed.hierarchy_scroll_for_test();
    for (int i = 0; i < 5; i++) y -= 20, step(ed, {pointer_ev(EventType::MouseMove, bx, y, finger)});
    step(ed, {pointer_ev(EventType::MouseUp, bx, y, finger)});
    std::printf("    the thumb: %d, %d at the press, %d after dragging it up\n", before, on_press, ed.hierarchy_scroll_for_test());
    CHECK(ed.hierarchy_scroll_for_test() < on_press);
    /* Tablet Mode off with a finger down mid-scroll: after the lift a mouse click on a row selects it. */
    const Recti h2 = ed.dock_leaf_rect_for_test(WindowKind::Hierarchy);
    step(ed, {pointer_ev(EventType::MouseDown, h2.x + h2.w / 2, h2.y + h2.h / 3, finger)});
    step(ed, {pointer_ev(EventType::MouseMove, h2.x + h2.w / 2, h2.y + h2.h / 3 + 30, finger)});
    ed.command("window tablet off");
    step(ed, {pointer_ev(EventType::MouseUp, h2.x + h2.w / 2, h2.y + h2.h / 3 + 30, finger)});
    step(ed, {});
    ed.clear_selection_for_test();
    const Recti h3 = ed.dock_leaf_rect_for_test(WindowKind::Hierarchy);
    step(ed, {pointer_ev(EventType::MouseMove, h3.x + h3.w / 2, h3.y + h3.h / 2)});
    step(ed, {pointer_ev(EventType::MouseDown, h3.x + h3.w / 2, h3.y + h3.h / 2)});
    step(ed, {pointer_ev(EventType::MouseUp, h3.x + h3.w / 2, h3.y + h3.h / 2)});
    step(ed, {});
    CHECK(ed.selected_objects_for_test().size() == 1 && !ed.ui_for_test().touch_scrolling());
  });
}

/* ---------------------------------------------------------------- round 236: navigating with the pen alone (task 0216) */
static void tests_round236() {
  using platform::EventType;
  const platform::Pointer pen = platform::Pointer::Pen;
  /* A pen drag from (x, y) by (ddx, ddy) in six steps, with `button` and `barrel` and modifiers. */
  auto pen_drag = [&](Editor &ed, int x, int y, int ddx, int ddy, int button, bool barrel, int mods) {
    auto ev = [&](EventType t, int px, int py) {
      platform::Event e = pointer_ev(t, px, py, pen);
      e.button = button, e.barrel = barrel, e.mods = mods;
      return e;
    };
    ed.step_frame_headless({ev(EventType::MouseMove, x, y)});
    ed.step_frame_headless({ev(EventType::MouseDown, x, y)});
    for (int i = 1; i <= 6; i++) ed.step_frame_headless({ev(EventType::MouseMove, x + ddx * i / 6, y + ddy * i / 6)});
    ed.step_frame_headless({ev(EventType::MouseUp, x + ddx, y + ddy)});
    ed.step_frame_headless();
  };

  test("pen: dragging the Scene Gizmo orbits the view; a click on it still switches the projection; nothing is selected either way", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.step_frame_headless();
    ed.clear_selection_for_test();
    const Recti g = ed.view_gizmo_rect_for_test();
    const int gx = g.x + g.w / 2 + 4, gy = g.y + g.w / 2 + 4;  // (near the middle, off the axes' tips)
    const SceneCamera a = ed.scene_camera_for_test();
    pen_drag(ed, gx, gy, 60, 0, 0, false, 0);
    const SceneCamera b = ed.scene_camera_for_test();
    std::printf("    the gizmo dragged 60 px: yaw %.1f -> %.1f, isometric %d -> %d\n", a.yaw, b.yaw, a.ortho, b.ortho);
    CHECK(std::fabs(b.yaw - a.yaw - 60 * 0.3f) < 0.01f && b.ortho == a.ortho && length(b.pivot - a.pivot) < 1e-6f);
    pen_drag(ed, gx, gy, 0, 0, 0, false, 0);
    CHECK(ed.scene_camera_for_test().ortho != b.ortho && ed.selected_objects_for_test().empty());
  });

  test("pen: the hand and the magnifier show in Tablet Mode (or always, by `navbuttons always`); the hand pans, the magnifier dragged up zooms in", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.step_frame_headless();
    CHECK(ed.nav_button_rect_for_test(0).w == 0);
    ed.command("navbuttons always");
    ed.step_frame_headless();
    CHECK(ed.nav_button_rect_for_test(0).w > 0);
    ed.command("navbuttons tablet");
    ed.command("window tablet on");
    ed.step_frame_headless();
    const Recti hand = ed.nav_button_rect_for_test(0), mag = ed.nav_button_rect_for_test(1);
    CHECK(hand.w > 0 && mag.w > 0 && hand.right() <= mag.x);
    const SceneCamera a = ed.scene_camera_for_test();
    pen_drag(ed, hand.x + hand.w / 2, hand.y + hand.h / 2, -80, 0, 0, false, 0);
    const SceneCamera b = ed.scene_camera_for_test();
    pen_drag(ed, mag.x + mag.w / 2, mag.y + mag.h / 2, 0, -60, 0, false, 0);
    const SceneCamera c = ed.scene_camera_for_test();
    std::printf("    the hand moved the pivot %.3f (the yaw %.1f -> %.1f); the magnifier: distance %.2f -> %.2f\n", length(b.pivot - a.pivot), a.yaw, b.yaw, b.distance, c.distance);
    CHECK(length(b.pivot - a.pivot) > 0.01f && b.yaw == a.yaw && b.distance == a.distance);
    CHECK(c.distance < b.distance && length(c.pivot - b.pivot) < 1e-6f);
  });

  test("pen: with its side button held a drag in the Scene view orbits round the pivot (Unity's right drag would look round instead); Shift pans, Ctrl zooms", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    const SceneCamera a = ed.scene_camera_for_test();
    pen_drag(ed, cx, cy, 50, 20, 1, true, 0);
    const SceneCamera b = ed.scene_camera_for_test();
    CHECK(std::fabs(b.yaw - a.yaw - 50 * 0.3f) < 0.01f && length(b.pivot - a.pivot) < 1e-6f);
    pen_drag(ed, cx, cy, 50, 0, 1, true, platform::MOD_SHIFT);
    const SceneCamera c = ed.scene_camera_for_test();
    CHECK(length(c.pivot - b.pivot) > 0.01f && c.yaw == b.yaw);
    pen_drag(ed, cx, cy, 0, 40, 1, true, platform::MOD_CTRL);
    const SceneCamera d = ed.scene_camera_for_test();
    std::printf("    orbit %.1f degrees; Shift: the pivot moved %.3f; Ctrl: distance %.2f -> %.2f\n", b.yaw - a.yaw, length(c.pivot - b.pivot), c.distance, d.distance);
    CHECK(d.distance != c.distance && length(d.pivot - c.pivot) < 1e-6f);
    /* A side button that comes as the left button (some drivers): it orbits too, and doesn't box-select on the way. */
    ed.clear_selection_for_test();
    pen_drag(ed, r.x + r.w / 6, r.y + r.h / 6, r.w * 2 / 3, r.h * 2 / 3, 0, true, 0);
    CHECK(ed.selected_objects_for_test().empty() && ed.scene_camera_for_test().yaw != d.yaw);
    /* Beside the hand and the magnifier: the view's, not the gizmo's - no projection switch. */
    ed.command("navbuttons always");
    ed.step_frame_headless();
    const Recti g = ed.view_gizmo_rect_for_test();
    const bool ortho = ed.scene_camera_for_test().ortho;
    pen_drag(ed, g.x + 2, g.bottom() - 4, 0, 0, 0, false, 0);
    CHECK(ed.scene_camera_for_test().ortho == ortho);
  });
}

/* ---------------------------------------------------------------- round 237: the pen quick menu (task 0217) */
static void tests_round237() {
  using platform::EventType;
  const platform::Pointer pen = platform::Pointer::Pen;
  /* A frame 20 ms after the last on the editor's clock. */
  auto step = [&](Editor &ed, std::vector<platform::Event> events) {
    ed.set_clock_for_test(ed.clock_for_test() + 0.02);
    ed.step_frame_headless(events);
  };
  auto pen_ev = [&](EventType t, int x, int y, int button = 0, bool barrel = false) {
    platform::Event e = pointer_ev(t, x, y, pen);
    e.button = button, e.barrel = barrel;
    return e;
  };
  auto setup = [&](Editor &ed) {
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed, {});
  };
  /* A point in the Scene view over nothing (its top-left area, below the overlay bar). */
  auto empty_spot = [&](Editor &ed) {
    const Recti r = ed.scene_rect_for_test();
    return std::make_pair(r.x + r.w / 5, r.y + r.h / 5);
  };

  test("pen: held still half a second in the Scene view, it opens the quick menu (no box select); flicking through Undo and lifting undoes", [&] {
    Editor ed;
    setup(ed);
    ed.command("create Cube");
    const size_t made = ed.scene().object_count();
    ed.clear_selection_for_test();
    auto [x, y] = empty_spot(ed);
    step(ed, {pen_ev(EventType::MouseMove, x, y)});
    step(ed, {pen_ev(EventType::MouseDown, x, y)});
    for (int i = 0; i < 40 && !ed.quick_menu_open_for_test(); i++) step(ed, {});  // (0.5 s at 20 ms a frame: 25)
    CHECK(ed.quick_menu_open_for_test());
    /* Undo is the sixth of the eight slices (task 0230's Wheel), 225 degrees clockwise from straight up. */
    const float a = 225.0f * 3.14159265f / 180.0f;
    const int ux = x + (int)(std::sin(a) * 90.0f), uy = y - (int)(std::cos(a) * 90.0f);
    step(ed, {pen_ev(EventType::MouseMove, ux, uy)});
    std::printf("    the menu opened; the slice under the pen: %d (Undo is 5)\n", ed.quick_menu_hot_for_test());
    CHECK(ed.quick_menu_hot_for_test() == 5);
    step(ed, {pen_ev(EventType::MouseUp, ux, uy)});
    step(ed, {});
    CHECK(!ed.quick_menu_open_for_test() && ed.scene().object_count() == made - 1 && ed.selected_objects_for_test().empty());
  });

  test("pen: the quick menu opened at the Scene view's edge is kept inside it, and a held pen lifted where it opened picks nothing", [&] {
    Editor ed;
    setup(ed);
    const Recti r = ed.scene_rect_for_test();
    const int x = r.x + 6, y = r.y + r.h / 2;
    step(ed, {pen_ev(EventType::MouseMove, x, y)});
    step(ed, {pen_ev(EventType::MouseDown, x, y)});
    for (int i = 0; i < 40 && !ed.quick_menu_open_for_test(); i++) step(ed, {});
    CHECK(ed.quick_menu_open_for_test() && ed.quick_menu_hot_for_test() == -1);
    const size_t objects = ed.scene().object_count();
    step(ed, {pen_ev(EventType::MouseUp, x, y)});
    CHECK(ed.quick_menu_open_for_test() && ed.scene().object_count() == objects);  // (waits for a tap)
    step(ed, {pen_ev(EventType::MouseDown, x, y)});
    step(ed, {pen_ev(EventType::MouseUp, x, y)});
  });

  test("pen: a pen that moves box-selects as before (no menu); the mouse held still opens nothing", [&] {
    Editor ed;
    setup(ed);
    ed.clear_selection_for_test();
    const Recti r = ed.scene_rect_for_test();
    step(ed, {pen_ev(EventType::MouseDown, r.x + 8, r.y + 40)});
    step(ed, {pen_ev(EventType::MouseMove, r.right() - 8, r.bottom() - 8)});
    for (int i = 0; i < 40; i++) step(ed, {});
    step(ed, {pen_ev(EventType::MouseUp, r.right() - 8, r.bottom() - 8)});
    CHECK(!ed.quick_menu_open_for_test() && !ed.selected_objects_for_test().empty());
    auto [x, y] = empty_spot(ed);
    step(ed, {pointer_ev(EventType::MouseDown, x, y)});
    for (int i = 0; i < 40; i++) step(ed, {});
    CHECK(!ed.quick_menu_open_for_test());
    step(ed, {pointer_ev(EventType::MouseUp, x, y)});
  });

  test("pen: its side button clicked opens the quick menu; a tap outside closes it; a tap on Delete deletes the selection; `quickmenu pick` does the same", [&] {
    Editor ed;
    setup(ed);
    auto [x, y] = empty_spot(ed);
    step(ed, {pen_ev(EventType::MouseMove, x, y, 1, true)});
    step(ed, {pen_ev(EventType::MouseDown, x, y, 1, true)});
    step(ed, {pen_ev(EventType::MouseUp, x, y, 1, true)});
    CHECK(ed.quick_menu_open_for_test());
    const Recti r = ed.scene_rect_for_test();
    step(ed, {pen_ev(EventType::MouseDown, r.right() - 20, r.bottom() - 20)});
    step(ed, {pen_ev(EventType::MouseUp, r.right() - 20, r.bottom() - 20)});
    CHECK(!ed.quick_menu_open_for_test());
    ed.command("create Cube");
    const size_t before = ed.scene().object_count();
    CHECK(ed.selected_objects_for_test().size() == 1);
    step(ed, {pen_ev(EventType::MouseDown, x, y, 1, true)});
    step(ed, {pen_ev(EventType::MouseUp, x, y, 1, true)});
    /* Delete is the fifth of eight slices, 180 degrees clockwise from up. */
    const float a = 180.0f * 3.14159265f / 180.0f;
    const int dx = x + (int)(std::sin(a) * 90.0f), dy = y - (int)(std::cos(a) * 90.0f);
    step(ed, {pen_ev(EventType::MouseMove, dx, dy)});
    step(ed, {pen_ev(EventType::MouseDown, dx, dy)});
    step(ed, {pen_ev(EventType::MouseUp, dx, dy)});
    step(ed, {});
    std::printf("    %zu objects, %zu after the quick menu's Delete\n", before, ed.scene().object_count());
    CHECK(ed.scene().object_count() == before - 1 && !ed.quick_menu_open_for_test());
    ed.command("create Cube");
    ed.command("quickmenu pick Delete");
    CHECK(ed.scene().object_count() == before - 1);
  });

  test("pen: the quick menu's Add to Selection makes the next press add (Shift held for it), then presses replace again", [&] {
    Editor ed;
    setup(ed);
    const Recti r = ed.scene_rect_for_test();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    ed.command("quickmenu pick Add to Selection");
    step(ed, {pen_ev(EventType::MouseMove, cx, cy)});
    CHECK(!ed.ui_for_test().in.shift());  // (armed: no press yet)
    step(ed, {pen_ev(EventType::MouseDown, cx, cy)});
    const bool on_press = ed.ui_for_test().in.shift();
    step(ed, {pen_ev(EventType::MouseUp, cx, cy)});
    const bool on_release = ed.ui_for_test().in.shift();
    step(ed, {pen_ev(EventType::MouseDown, cx, cy)});  // (straight after: no frame between, as a finger's next tap)
    const bool next = ed.ui_for_test().in.shift();
    step(ed, {pen_ev(EventType::MouseUp, cx, cy)});
    std::printf("    Shift on the press %d, on its release %d, on the next press %d\n", on_press, on_release, next);
    CHECK(on_press && on_release && !next);
  });
}

/* ---------------------------------------------------------------- round 238: Tablet Mode follows the laptop (task 0218) */
static void tests_round238() {
  test("tablet: on Auto, Tablet Mode turns on when the keyboard folds away and off when it's back; the tab menu's choice holds until the next fold", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    /* Started folded: nothing changes (Auto acts on a fold, not on the state it starts in - a machine that only reads as
     * folded is never touched). */
    ed.set_tablet_posture_for_test(1);
    ed.command("tabletmode auto");
    ed.step_frame_headless();
    ed.step_frame_headless();
    CHECK(!ed.tablet_for_test());
    ed.set_tablet_posture_for_test(0);
    ed.step_frame_headless();
    CHECK(!ed.tablet_for_test());
    ed.set_tablet_posture_for_test(1);  // (folded)
    ed.step_frame_headless();
    const bool folded = ed.tablet_for_test();
    ed.command("window tablet off");  // (the tab menu's choice)
    ed.step_frame_headless();
    ed.step_frame_headless();
    const bool held_off = !ed.tablet_for_test();
    ed.set_tablet_posture_for_test(0);
    ed.step_frame_headless();
    ed.set_tablet_posture_for_test(1);
    ed.step_frame_headless();
    const bool on_again = ed.tablet_for_test();
    ed.set_tablet_posture_for_test(0);
    ed.step_frame_headless();
    std::printf("    folded: %d, the menu's Off held: %d, folded again: %d, open: %d\n", folded, held_off, on_again, ed.tablet_for_test());
    CHECK(folded && held_off && on_again && !ed.tablet_for_test());
  });

  test("tablet: Off keeps Tablet Mode off when the laptop folds; On turns it on with the keyboard there; the choice is saved", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("tabletmode off");
    ed.set_tablet_posture_for_test(1);
    ed.step_frame_headless();
    CHECK(!ed.tablet_for_test());
    ed.command("tabletmode on");
    ed.set_tablet_posture_for_test(0);
    ed.step_frame_headless();
    CHECK(ed.tablet_for_test());
    ed.set_tablet_posture_for_test(1);
    ed.step_frame_headless();
    ed.set_tablet_posture_for_test(0);
    ed.step_frame_headless();
    CHECK(ed.tablet_for_test());  // (On: the posture doesn't turn it off)
    const std::string prefs = ed.prefs_text_for_test();
    CHECK(prefs.find("tablet_mode=on") != std::string::npos);
    ed.command("tabletmode auto");
  });
}

/* ---------------------------------------------------------------- round 239: Linux - fingers and the pen (task 0219) */
static void tests_round239() {
  test("linux pen: a tablet's axes are found by their labels; pressure and tilt come out as 0..1 and degrees; the eraser device is known by its name", [] {
    CHECK(pen::axis_of("Abs Pressure") == pen::Axis::Pressure && pen::axis_of("ABS_PRESSURE") == pen::Axis::Pressure);
    CHECK(pen::axis_of("Abs Tilt X") == pen::Axis::TiltX && pen::axis_of("abs_tilt_y") == pen::Axis::TiltY);
    CHECK(pen::axis_of("Abs X") == pen::Axis::Other && pen::axis_of("") == pen::Axis::Other);
    CHECK(pen::axis_of("Abs MT Pressure") == pen::Axis::Other && pen::axis_of("ABS_MT_PRESSURE") == pen::Axis::Other);  // (a touch screen's)
    CHECK(pen::eraser_device("Wacom Intuos Pro M Pen eraser") && !pen::eraser_device("Wacom Intuos Pro M Pen stylus"));
    CHECK(pen::unit(2048, 0, 4096) == 0.5f && pen::unit(-5, 0, 4096) == 0.0f && pen::unit(9999, 0, 4096) == 1.0f && pen::unit(3, 5, 5) == 0.0f);
    /* Xorg's drivers give degrees already (-64..63): kept; any other range is stretched over -90..90. */
    CHECK(pen::tilt_degrees(-64, -64, 63) == -64.0f && pen::tilt_degrees(45, -64, 63) == 45.0f && pen::tilt_degrees(0, -64, 64) == 0.0f);
    CHECK(pen::tilt_degrees(0, 0, 1000) == -90.0f && pen::tilt_degrees(500, 0, 1000) == 0.0f && pen::tilt_degrees(1000, 0, 1000) == 90.0f);
  });

  test("linux pen: a valuator is read from an event's mask - only the set bits carry values, in order - and a missing one isn't", [] {
    unsigned char mask[2] = {0, 0};
    mask[0] = (1 << 0) | (1 << 1) | (1 << 4);  // (x, y and pressure at 4)
    mask[1] = 1 << 1;                          // (tilt at 9)
    const double values[4] = {120.0, 340.0, 3000.0, -20.0};
    double v = 0.0;
    CHECK(pen::valuator(mask, 2, values, 4, v) && v == 3000.0);
    CHECK(pen::valuator(mask, 2, values, 9, v) && v == -20.0);
    CHECK(pen::valuator(mask, 2, values, 1, v) && v == 340.0);
    CHECK(!pen::valuator(mask, 2, values, 2, v) && !pen::valuator(mask, 2, values, 16, v) && !pen::valuator(mask, 2, values, -1, v));
  });
}

/* ---------------------------------------------------------------- round 240: macOS - the trackpad and pen tablets (task 0220) */
static void tests_round240() {
  test("mac: a trackpad pinch's magnification is the gesture's spread factor (never zero or less); a tablet's tilt is degrees from upright", [] {
    /* (Near, not equal: an optimised build may round 1 + 0.1 to another float.) */
    auto near = [](float x, float y) { return std::fabs(x - y) < 1e-5f; };
    CHECK(near(pen::pinch_zoom(0.1), 1.1f) && near(pen::pinch_zoom(0.0), 1.0f) && near(pen::pinch_zoom(-0.5), 0.5f) && pen::pinch_zoom(-3.0) > 0.0f);
    CHECK(near(pen::tilt_from_unit(0.0), 0.0f) && near(pen::tilt_from_unit(1.0), 90.0f) && near(pen::tilt_from_unit(-0.5), -45.0f) && near(pen::tilt_from_unit(4.0), 90.0f));
  });

  test("mac: a pinch's and a twist's gestures navigate the Scene view as two fingers do: in closer, turned round the pivot", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    const SceneCamera a = ed.scene_camera_for_test();
    platform::Event pinch;
    pinch.type = platform::EventType::Gesture, pinch.x = r.x + r.w / 2, pinch.y = r.y + r.h / 2, pinch.zoom = pen::pinch_zoom(0.25);
    ed.step_frame_headless({pinch});
    platform::Event twist = pinch;
    twist.zoom = 1.0f, twist.rotate = 10.0f;
    ed.step_frame_headless({twist});
    const SceneCamera b = ed.scene_camera_for_test();
    std::printf("    distance %.2f -> %.2f, yaw %.1f -> %.1f\n", a.distance, b.distance, a.yaw, b.yaw);
    CHECK(std::fabs(b.distance - a.distance / 1.25f) < 1e-3f && std::fabs(b.yaw - (a.yaw - 10.0f)) < 1e-3f);
  });
}

/* ---------------------------------------------------------------- round 241: the manual, the lesson, the hints (task 0221) */
static void tests_round241() {
  test("tablet: the status bar gives the fingers' and the pen's hints in Tablet Mode, the mouse's otherwise", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    ed.step_frame_headless({pointer_ev(platform::EventType::MouseMove, r.x + r.w / 2, r.y + r.h / 2)});
    const std::string mouse = ed.statusbar_hint_for_test();
    ed.command("window tablet on");
    ed.step_frame_headless();
    const Recti t = ed.scene_rect_for_test();
    ed.step_frame_headless({pointer_ev(platform::EventType::MouseMove, t.x + t.w / 2, t.y + t.h / 2)});
    const std::string tablet = ed.statusbar_hint_for_test();
    std::printf("    mouse: %s\n    tablet: %s\n", mouse.c_str(), tablet.c_str());
    CHECK(mouse.find("orbit") != std::string::npos && mouse.find("finger") == std::string::npos);
    CHECK(tablet.find("One finger: orbit") != std::string::npos && tablet.find("the Wheel") != std::string::npos);
  });
}

/* ---------------------------------------------------------------- round 250: the Wheel (task 0230) */
static void tests_round250() {
  using platform::EventType;
  auto step = [&](Editor &ed, std::vector<platform::Event> events) {
    ed.set_clock_for_test(ed.clock_for_test() + 0.02);
    ed.step_frame_headless(events);
  };
  auto key = [](int k, int mods = 0) {
    platform::Event e;
    e.type = EventType::KeyDown, e.key = k, e.mods = mods;
    return e;
  };
  auto text = [](char c) {
    platform::Event e;
    e.type = EventType::Text, e.codepoint = (uint32_t)c;
    return e;
  };
  auto setup = [&](Editor &ed) {
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed, {});
  };
  /* A point in a window's middle (the Hierarchy's: below its rows). */
  auto middle_of = [&](Editor &ed, WindowKind k) {
    const Recti r = ed.dock_leaf_rect_for_test(k);
    return std::make_pair(r.x + r.w / 2, r.y + r.h * 3 / 4);
  };
  /* The slice `i` of `n` at 90 px from the wheel's middle (as the hot test places them). */
  auto slice_at = [&](int cx, int cy, int i, int n) {
    const float a = 6.2831853f * i / n;
    return std::make_pair(cx + (int)(std::sin(a) * 90.0f), cy - (int)(std::cos(a) * 90.0f));
  };

  test("wheel: Space opens the Wheel over the Scene view (the object set) and over the Hierarchy (its own set); a tap on Create Empty makes one; Esc closes it; menu.wheel is Space", [&] {
    Editor ed;
    setup(ed);
    CHECK(ed.shortcut_for_test("menu.wheel") == "Space");
    const Recti s = ed.scene_rect_for_test();
    step(ed, {pointer_ev(EventType::MouseMove, s.x + s.w / 2, s.y + s.h / 2)});
    step(ed, {key(platform::KEY_SPACE)});
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_mode_for_test() == "object");
    const std::vector<std::string> labels = ed.wheel_labels_for_test();
    CHECK(labels.size() == 8 && labels[0] == "Move" && labels[5] == "Undo" && labels[7] == "More");
    step(ed, {key(platform::KEY_ESCAPE)});
    CHECK(!ed.quick_menu_open_for_test());
    auto [hx, hy] = middle_of(ed, WindowKind::Hierarchy);
    step(ed, {pointer_ev(EventType::MouseMove, hx, hy)});
    step(ed, {key(platform::KEY_SPACE)});
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_mode_for_test() == "hierarchy");
    CHECK(ed.wheel_labels_for_test()[0] == "Create Empty");
    const size_t before = ed.scene().object_count();
    const Recti h = ed.dock_leaf_rect_for_test(WindowKind::Hierarchy);
    std::printf("    the Hierarchy's wheel at a %d x %d window\n", h.w, h.h);
    /* The wheel is kept inside the Hierarchy: its middle is where it can show whole. */
    int cx = std::max(h.x + 150, std::min(hx, h.right() - 150)), cy = std::max(h.y + 110, std::min(hy, h.bottom() - 110));
    auto [tx, ty] = slice_at(cx, cy, 0, 8);
    step(ed, {pointer_ev(EventType::MouseMove, tx, ty)});
    CHECK(ed.quick_menu_hot_for_test() == 0);
    step(ed, {pointer_ev(EventType::MouseDown, tx, ty)});
    step(ed, {pointer_ev(EventType::MouseUp, tx, ty)});
    step(ed, {});
    CHECK(!ed.quick_menu_open_for_test() && ed.scene().object_count() == before + 1);
  });

  test("wheel: a ring slice opens its ring in place; the keys 1-8 pick; Esc goes back a ring, then closes; typed letters pick a slice by its start", [&] {
    Editor ed;
    setup(ed);
    ed.command("wheel open");
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_mode_for_test() == "object");
    ed.command("wheel pick More");
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_labels_for_test()[0] == "Frame" && ed.wheel_labels_for_test()[2] == "Add to Selection");
    step(ed, {key(platform::KEY_ESCAPE)});
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_labels_for_test()[0] == "Move");
    step(ed, {key(platform::KEY_ESCAPE)});
    CHECK(!ed.quick_menu_open_for_test());
    /* The Hierarchy's set from the console: 1 is Create Empty. */
    auto [hx, hy] = middle_of(ed, WindowKind::Hierarchy);
    const size_t before = ed.scene().object_count();
    ed.command(strprintf("wheel open %d %d", hx, hy));
    CHECK(ed.wheel_mode_for_test() == "hierarchy");
    step(ed, {key(platform::KEY_1)});
    step(ed, {});
    CHECK(!ed.quick_menu_open_for_test() && ed.scene().object_count() == before + 1);
    /* Typed: "d" is Duplicate or Delete - it waits; "de" is Delete alone (the new Empty is selected). */
    ed.command(strprintf("wheel open %d %d", hx, hy));
    step(ed, {text('d')});
    CHECK(ed.quick_menu_open_for_test());
    step(ed, {text('e')});
    step(ed, {});
    CHECK(!ed.quick_menu_open_for_test() && ed.scene().object_count() == before);
  });

  test("wheel: Shift keeps it open to chain; a tap in the middle repeats the slice picked last; a tap outside closes it", [&] {
    Editor ed;
    setup(ed);
    auto [hx, hy] = middle_of(ed, WindowKind::Hierarchy);
    const size_t before = ed.scene().object_count();
    ed.command(strprintf("wheel open %d %d", hx, hy));
    step(ed, {key(platform::KEY_1, platform::MOD_SHIFT)});
    CHECK(ed.quick_menu_open_for_test() && ed.scene().object_count() == before + 1);
    step(ed, {key(platform::KEY_1, platform::MOD_SHIFT)});
    CHECK(ed.quick_menu_open_for_test() && ed.scene().object_count() == before + 2);
    step(ed, {key(platform::KEY_ESCAPE)});
    CHECK(!ed.quick_menu_open_for_test());
    /* The middle repeats Create Empty, picked last in this set. */
    ed.command(strprintf("wheel open %d %d", hx, hy));
    const Recti h = ed.dock_leaf_rect_for_test(WindowKind::Hierarchy);
    const int cx = std::max(h.x + 150, std::min(hx, h.right() - 150)), cy = std::max(h.y + 110, std::min(hy, h.bottom() - 110));
    step(ed, {pointer_ev(EventType::MouseMove, cx, cy)});
    step(ed, {pointer_ev(EventType::MouseDown, cx, cy)});
    step(ed, {pointer_ev(EventType::MouseUp, cx, cy)});
    step(ed, {});
    CHECK(!ed.quick_menu_open_for_test() && ed.scene().object_count() == before + 3);
    ed.command(strprintf("wheel open %d %d", hx, hy));
    step(ed, {pointer_ev(EventType::MouseMove, cx + 400, cy)});
    step(ed, {pointer_ev(EventType::MouseDown, cx + 400, cy)});
    step(ed, {pointer_ev(EventType::MouseUp, cx + 400, cy)});
    CHECK(!ed.quick_menu_open_for_test() && ed.scene().object_count() == before + 3);
  });

  test("wheel: a finger held still half a second opens it (in the Hierarchy and in the Scene view, with no selection made), and lifting over a slice runs it; a finger that moves opens nothing", [&] {
    using platform::Pointer;
    Editor ed;
    setup(ed);
    auto [hx, hy] = middle_of(ed, WindowKind::Hierarchy);
    const size_t before = ed.scene().object_count();
    step(ed, {pointer_ev(EventType::MouseMove, hx, hy, Pointer::Touch)});
    step(ed, {pointer_ev(EventType::MouseDown, hx, hy, Pointer::Touch)});
    for (int i = 0; i < 40 && !ed.quick_menu_open_for_test(); i++) step(ed, {});
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_mode_for_test() == "hierarchy");
    const Recti h = ed.dock_leaf_rect_for_test(WindowKind::Hierarchy);
    const int cx = std::max(h.x + 150, std::min(hx, h.right() - 150)), cy = std::max(h.y + 110, std::min(hy, h.bottom() - 110));
    auto [tx, ty] = slice_at(cx, cy, 0, 8);
    step(ed, {pointer_ev(EventType::MouseMove, tx, ty, Pointer::Touch)});
    step(ed, {pointer_ev(EventType::MouseUp, tx, ty, Pointer::Touch)});
    step(ed, {});
    CHECK(!ed.quick_menu_open_for_test() && ed.scene().object_count() == before + 1);
    /* The Scene view over an object: the hold opens the wheel and the lift selects nothing. */
    ed.command("window tablet on");
    step(ed, {});
    ed.clear_selection_for_test();
    const Recti s = ed.scene_rect_for_test();
    const int sx = s.x + s.w / 2, sy = s.y + s.h / 2;
    step(ed, {pointer_ev(EventType::MouseMove, sx, sy, Pointer::Touch)});
    step(ed, {pointer_ev(EventType::MouseDown, sx, sy, Pointer::Touch)});
    for (int i = 0; i < 40 && !ed.quick_menu_open_for_test(); i++) step(ed, {});
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_mode_for_test() == "object");
    step(ed, {pointer_ev(EventType::MouseUp, sx, sy, Pointer::Touch)});
    step(ed, {});
    CHECK(ed.quick_menu_open_for_test() && ed.selected_objects_for_test().empty());  // (lifted in the middle: it waits)
    ed.command("wheel close");
    /* A finger that moves orbits, and opens nothing. */
    step(ed, {pointer_ev(EventType::MouseDown, sx, sy, Pointer::Touch)});
    for (int i = 1; i <= 30; i++) step(ed, {pointer_ev(EventType::MouseMove, sx + 4 * i, sy, Pointer::Touch)});
    CHECK(!ed.quick_menu_open_for_test());
    step(ed, {pointer_ev(EventType::MouseUp, sx + 120, sy, Pointer::Touch)});
  });

  test("wheel: sets edited from the console (add with a label, into a ring, remove, move, ring, reset) are kept in the preferences and read back the same; a ring holds eight", [&] {
    const std::string dir = fs::join(scratch_project(), "wheel_prefs");
    fs::make_dirs(dir);
    Editor ed;
    setup(ed);
    ed.prefs_for_test(dir + "/prefs.txt");
    CHECK(ed.wheel_prefs_text_for_test().empty());  // (every set its default)
    ed.command("wheel add hierarchy Smart UV Project label UV");  // (refused: the set holds eight already)
    CHECK(ed.wheel_prefs_text_for_test().empty());
    ed.command("wheel remove hierarchy Join");
    ed.command("wheel remove hierarchy Frame");
    ed.command("wheel add hierarchy Smart UV Project label UV");
    ed.command("wheel add hierarchy No Such Command At All");  // (a console line: kept as typed)
    const std::string hier = ed.wheel_prefs_text_for_test();
    CHECK(hier.find("wheel=hierarchy|") != std::string::npos && hier.find("UV=Smart UV Project;No Such Command At All") != std::string::npos);
    ed.command("wheel ring object Tools");
    CHECK(ed.wheel_prefs_text_for_test().find(">Tools:Undo") == std::string::npos);  // (the object set has eight slices: no room)
    ed.command("wheel remove object More");
    ed.command("wheel ring object Tools");
    ed.command("wheel add object Bevel ring Tools");
    ed.command("wheel add object Loop Cut label Cut ring Tools");
    ed.command("wheel move object Tools up");
    const std::string text = ed.wheel_prefs_text_for_test();
    std::printf("    prefs:\n%s", text.c_str());
    CHECK(text.find(">Tools:Undo,Bevel,Cut=Loop Cut") != std::string::npos);
    CHECK(text.find("Edit Mode=Edit Mode On / Off;>Tools") == std::string::npos && text.find(">Tools:Undo,Bevel,Cut=Loop Cut;Edit Mode=Edit Mode On / Off") != std::string::npos);
    ed.save_prefs_for_test();
    Editor ed2;
    setup(ed2);
    ed2.prefs_for_test(dir + "/prefs.txt");
    ed2.load_prefs_for_test();
    CHECK(ed2.wheel_prefs_text_for_test() == text);
    ed2.command("wheel open");
    ed2.command("wheel pick Cut");  // (goes down into Tools and runs Loop Cut's action: nothing to cut, no harm)
    CHECK(!ed2.quick_menu_open_for_test());
    ed2.command("wheel reset object");
    CHECK(ed2.wheel_prefs_text_for_test().find("wheel=object|") == std::string::npos && ed2.wheel_prefs_text_for_test().find("wheel=hierarchy|") != std::string::npos);
    ed2.command("wheel reset");
    CHECK(ed2.wheel_prefs_text_for_test().empty());
  });

  test("wheel: a slice picked by a letter or a digit keeps the key to itself (no shortcut, no typed value after it); Space closes it; SketchUp's chord is Shift+Space", [&] {
    Editor ed;
    setup(ed);
    /* Unity's R is the Scale tool: typing "r" picks Rotate, and the leaked R would then switch to Scale. */
    const Recti s = ed.scene_rect_for_test();
    step(ed, {pointer_ev(EventType::MouseMove, s.x + s.w / 2, s.y + s.h / 2)});
    ed.command("wheel open");
    step(ed, {key(platform::KEY_R), text('r')});
    step(ed, {});
    std::printf("    after typing r: tool %d (Rotate is 2, Scale 3), wheel open %d\n", ed.tool_for_test(), ed.quick_menu_open_for_test());
    CHECK(!ed.quick_menu_open_for_test() && ed.tool_for_test() == 2 && !ed.modal_active_for_test());
    /* The Hierarchy's 1 is Create Empty: the digit's text must not reach anything after it. */
    auto [hx, hy] = middle_of(ed, WindowKind::Hierarchy);
    const size_t before = ed.scene().object_count();
    ed.command(strprintf("wheel open %d %d", hx, hy));
    step(ed, {key(platform::KEY_1), text('1')});
    CHECK(!ed.quick_menu_open_for_test() && ed.scene().object_count() == before + 1 && ed.ui_for_test().in.text.empty());
    ed.command("wheel open");
    step(ed, {key(platform::KEY_SPACE), text(' ')});
    CHECK(!ed.quick_menu_open_for_test());
    ed.command("keymap SketchUp");
    CHECK(ed.shortcut_for_test("menu.wheel") == "Shift+Space");
    ed.command("keymap Unity");
  });

  test("wheel: a pen held on a Hierarchy row opens the wheel and the row is neither dragged nor selected by the lift; the side button clicked over the Hierarchy opens it too", [&] {
    using platform::Pointer;
    Editor ed;
    setup(ed);
    ed.command("create Cube");
    ed.command("create Sphere");
    step(ed, {});
    ed.clear_selection_for_test();
    int rx = 0, ry = 0;
    CHECK(ed.hierarchy_row_for_test("Cube", rx, ry));
    auto pen_at = [&](EventType t, int x, int y, int button = 0, bool barrel = false) {
      platform::Event e = pointer_ev(t, x, y, Pointer::Pen);
      e.button = button, e.barrel = barrel;
      return e;
    };
    step(ed, {pen_at(EventType::MouseMove, rx, ry)});
    step(ed, {pen_at(EventType::MouseDown, rx, ry)});
    for (int i = 0; i < 40 && !ed.quick_menu_open_for_test(); i++) step(ed, {});
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_mode_for_test() == "hierarchy");
    /* Lifted on another row: no reparenting, no selection, the wheel waits (lifted in the middle). */
    int sx = 0, sy = 0;
    CHECK(ed.hierarchy_row_for_test("Sphere", sx, sy));
    step(ed, {pen_at(EventType::MouseMove, rx, ry + 2)});
    step(ed, {pen_at(EventType::MouseUp, rx, ry + 2)});
    step(ed, {});
    const GameObject *cube = ed.scene().find_by_name("Cube");
    CHECK(cube && cube->parent == 0 && ed.selected_objects_for_test().empty());
    ed.command("wheel close");
    /* The side button clicked over the Hierarchy. */
    auto [hx, hy] = middle_of(ed, WindowKind::Hierarchy);
    step(ed, {pen_at(EventType::MouseMove, hx, hy, 1, true)});
    step(ed, {pen_at(EventType::MouseDown, hx, hy, 1, true)});
    step(ed, {pen_at(EventType::MouseUp, hx, hy, 1, true)});
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_mode_for_test() == "hierarchy");
    ed.command("wheel close");
  });

  test("wheel: a second editor window has a wheel of its own (a hold there opens it there, the main window neither drops the hold nor draws it); the Inspector shares the other set and editing it shows there", [&] {
    using platform::Pointer;
    Editor ed;
    setup(ed);
    const int id = ed.open_window_for_test(WindowKind::Hierarchy, 600, 500);
    CHECK(id > 0);
    ed.step_window_headless(id, {pointer_ev(EventType::MouseMove, 300, 400, Pointer::Touch)});
    ed.step_window_headless(id, {pointer_ev(EventType::MouseDown, 300, 400, Pointer::Touch)});
    for (int i = 0; i < 40 && !ed.quick_menu_open_for_test(); i++) {
      ed.set_clock_for_test(ed.clock_for_test() + 0.02);
      ed.step_window_headless(id, {});
      ed.step_frame_headless({});  // (the main window's frames must leave the other window's hold alone)
    }
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_window_for_test() == id && ed.wheel_mode_for_test() == "hierarchy");
    ed.step_window_headless(id, {pointer_ev(EventType::MouseUp, 300, 400, Pointer::Touch)});
    ed.command("wheel close");
    /* The Inspector has no set of its own: its wheel is the "other" set, and a slice added to "other" shows there. */
    auto [ix, iy] = middle_of(ed, WindowKind::Inspector);
    ed.command(strprintf("wheel open %d %d", ix, iy));
    CHECK(ed.wheel_mode_for_test() == "other" && ed.wheel_labels_for_test()[0] == "Undo");
    ed.command("wheel close");
    ed.command("wheel remove other Render");
    ed.command("wheel add other Create Cube label Cube");
    ed.command(strprintf("wheel open %d %d", ix, iy));
    const std::vector<std::string> labels = ed.wheel_labels_for_test();
    CHECK(std::find(labels.begin(), labels.end(), "Cube") != labels.end());
    ed.command("wheel close");
    ed.command("wheel reset");
  });

  test("wheel: a right-click on a menu row offers Quick Favorites and the Wheel (the palette row too); a ring's slice is removed in its ring, not a same-named slice above it; separators in a name survive the preferences", [&] {
    Editor ed;
    setup(ed);
    const Recti s = ed.scene_rect_for_test();
    step(ed, {pointer_ev(EventType::MouseMove, s.x + s.w / 2, s.y + s.h / 2)});
    ed.command("wheel remove object More");  // (room on the set: it holds eight)
    ed.right_click_row_for_test("Bevel");
    step(ed, {});
    CHECK(ed.command_ctx_for_test() == "Bevel");
    ed.command_ctx_pick_for_test(1);  // Add to the Wheel (object)
    step(ed, {});
    CHECK(ed.wheel_prefs_text_for_test().find("wheel=object|") != std::string::npos && ed.wheel_prefs_text_for_test().find("Bevel") != std::string::npos);
    ed.right_click_row_for_test("Bevel");
    step(ed, {});
    ed.command_ctx_pick_for_test(0);  // Add to Quick Favorites
    CHECK(ed.favorites_for_test() == std::vector<std::string>{"Bevel"});
    ed.command("wheel reset");
    /* Two Undo slices: the edit set's own and a new ring's. Removing the ring's leaves the top one. */
    ed.command("wheel remove edit More");
    ed.command("wheel ring edit Tools");
    ed.command("wheel add edit Bevel ring Tools");
    ed.command("wheel remove edit Undo ring Tools");
    const std::string text = ed.wheel_prefs_text_for_test();
    std::printf("    %s", text.c_str());
    CHECK(text.find("Undo;Object Mode") != std::string::npos && text.find(">Tools:Bevel") != std::string::npos);
    ed.command("wheel remove edit Bevel ring Tools");  // (a ring keeps its last slice)
    CHECK(ed.wheel_prefs_text_for_test().find(">Tools:Bevel") != std::string::npos);
    /* A label and a console line with the separators in them. */
    ed.command("wheel remove hierarchy Join");
    ed.command("wheel remove hierarchy Frame");
    ed.command("wheel add hierarchy draw circle 32 label A=B:C");
    ed.command("wheel add hierarchy stats label x:y,z>w");
    const std::string dir = fs::join(scratch_project(), "wheel_prefs2");
    fs::make_dirs(dir);
    ed.prefs_for_test(dir + "/prefs.txt");
    ed.save_prefs_for_test();
    Editor ed2;
    setup(ed2);
    ed2.prefs_for_test(dir + "/prefs.txt");
    ed2.load_prefs_for_test();
    CHECK(ed2.wheel_prefs_text_for_test() == ed.wheel_prefs_text_for_test());
    step(ed2, {});  // (the loaded layout is laid out at the next frame: the Hierarchy's place is known after it)
    auto [hx, hy] = middle_of(ed2, WindowKind::Hierarchy);
    ed2.command(strprintf("wheel open %d %d", hx, hy));
    const std::vector<std::string> labels = ed2.wheel_labels_for_test();
    CHECK(std::find(labels.begin(), labels.end(), "A=B:C") != labels.end() && std::find(labels.begin(), labels.end(), "x:y,z>w") != labels.end());
    ed2.command("wheel close");
  });
}

/* ---------------------------------------------------------------- round 251: My Tools, a shortcut for anything, the UI file (task 0231) */
static void tests_round251() {
  using platform::EventType;
  auto step = [&](Editor &ed, std::vector<platform::Event> events) {
    ed.set_clock_for_test(ed.clock_for_test() + 0.02);
    ed.step_frame_headless(events);
  };
  auto key = [](int k, int mods = 0) {
    platform::Event e;
    e.type = EventType::KeyDown, e.key = k, e.mods = mods;
    return e;
  };
  auto setup = [&](Editor &ed) {
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed, {});
  };

  test("0862: compact My Tools survives restart alongside a custom workspace, Wheel and shortcut", [&] {
    const std::string dir = fs::join(scratch_project(), "custom_restart");
    fs::make_dirs(dir);
    std::string panels, wheel;
    {
      Editor ed;
      setup(ed);
      ed.command("panel new First");
      ed.command("panel add Chosen Create Cube");
      for (int i = 0; i < 24; i++) ed.command(strprintf("panel new Extra Wide Panel Number %d", i));
      ed.command("panel show Chosen");
      ed.command("panel delete First");
      ed.command("shortcut Ctrl+Alt+K create Cube");
      ed.command("wheel remove object More");
      ed.command("wheel add object Create Sphere label Orb");
      ed.command("layout save ToolShelf");
      panels = ed.panels_prefs_text_for_test();
      wheel = ed.wheel_prefs_text_for_test();
      ed.prefs_for_test(dir + "/prefs.txt");
      ed.save_prefs_for_test();
    }
    Editor ed;
    setup(ed);
    ed.prefs_for_test(dir + "/prefs.txt");
    ed.load_prefs_for_test();
    CHECK(ed.ui_file_text_for_test().find("user_layout=ToolShelf;") != std::string::npos);
    CHECK(ed.window_docked_for_test(WindowKind::MyTools));
    CHECK(ed.panels_prefs_text_for_test() == panels && ed.wheel_prefs_text_for_test() == wheel);
    ed.record_buttons_for_test(true);
    step(ed, {});
    step(ed, {});
    auto click = [&](const char *label) {
      Recti r;
      const bool found = ed.button_rect_for_test(label, r);
      CHECK(found);
      if (found) r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
      step(ed, {});
    };
    Recti tab;
    CHECK(ed.button_rect_for_test("Chosen", tab));
    click(">");
    CHECK(ed.button_rect_for_test("Extra Wide Panel Number 0", tab));
    click("<");
    const size_t before = ed.scene().object_count();
    click("Create Cube");
    CHECK(ed.scene().object_count() == before + 1);
    step(ed, {key(platform::KEY_K, platform::MOD_CTRL | platform::MOD_ALT)});
    step(ed, {});
    CHECK(ed.scene().object_count() == before + 2);
    ed.command("wheel open 0 0");
    CHECK(ed.wheel_mode_for_test() == "object");
    ed.command("wheel pick Orb");
    CHECK(ed.scene().object_count() == before + 3);
  });

  test("0862: detached My Tools survives restart and layout-only import keeps the secondary and personal tools", [&] {
    const std::string dir = fs::join(scratch_project(), "custom_secondary");
    fs::make_dirs(dir);
    {
      Editor ed;
      setup(ed);
      ed.command("panel add Mine Create Cube");
      ed.command("shortcut Ctrl+Alt+K create Cube");
      ed.command("wheel remove object More");
      ed.open_window_for_test(WindowKind::MyTools, 500, 500);
      CHECK(ed.window_count_for_test() == 2);
      ed.prefs_for_test(dir + "/prefs.txt");
      ed.save_prefs_for_test();
    }
    Editor ed;
    setup(ed);
    ed.prefs_for_test(dir + "/prefs.txt");
    ed.load_prefs_for_test();
    ed.restore_preferences_windows_for_test();
    CHECK(ed.in_window_dock_for_test(1, WindowKind::MyTools));
    const auto panels = ed.panels_prefs_text_for_test(), wheel = ed.wheel_prefs_text_for_test();
    const std::string file = dir + "/legacy.blendity-ui";
    CHECK(fs::write_file(file, "layout=L(0,7,20,5:0)\npanel=Imported|stats\nwheel=object|Undo\nkeymap=\nwindows=W(1,2,500,500,0,L(3:0))\n"));
    ed.command("ui layout " + file);
    CHECK(ed.window_docked_for_test(WindowKind::Console) && ed.window_docked_for_test(WindowKind::Scene));
    CHECK(!ed.window_docked_for_test(WindowKind::MyTools) && !ed.window_docked_for_test(WindowKind::Research));
    CHECK(ed.window_count_for_test() == 2 && ed.in_window_dock_for_test(1, WindowKind::MyTools));
    CHECK(ed.panels_prefs_text_for_test() == panels && ed.wheel_prefs_text_for_test() == wheel);
    CHECK(ed.shortcut_for_test("user.1") == "Ctrl+Alt+K");
    const auto before = ed.ui_file_text_for_test();
    CHECK(fs::write_file(file, "layout=L(20:0)\n"));
    ed.command("ui layout " + file);
    CHECK(ed.ui_file_text_for_test() == before);
  });

  test("0862: legacy dock slots and module registry retain all 0846 window identities", [&] {
    using K = WindowKind;
    const K legacy[] = {K::Scene, K::Game, K::Hierarchy, K::Inspector, K::Project, K::Console, K::Learn, K::Research, K::Profiler,
                        K::Render, K::UVEditor, K::Materials, K::Tools, K::Lighting, K::Textures, K::Rigging, K::Animation, K::Sequencer,
                        K::LiveLink, K::Editing, K::MyTools, K::Draw, K::Layers, K::History, K::Board, K::Avatar, K::VersionControl, K::Network};
    int count = 0;
    const Module *all = modules(count);
    CHECK(count == (int)(sizeof(legacy) / sizeof(legacy[0])));
    for (int i = 0; i < count && i < (int)(sizeof(legacy) / sizeof(legacy[0])); ++i) {
      CHECK((int)legacy[i] == i && all[i].kind == legacy[i]);
    }
  });

  test("my tools: a panel made from the console shows in the My Tools window, its button runs the command, a console line is a button too, remove takes it off, and the panels survive the preferences", [&] {
    Editor ed;
    setup(ed);
    ed.command("panel new Favs");
    ed.command("panel add Favs Create Cube");
    ed.command("panel add Favs stats");  // (a console line)
    ed.command("panel add Favs create cube");  // (refused: on it already, any case)
    CHECK(ed.panels_prefs_text_for_test() == "panel=Favs|Create Cube;stats\n");
    ed.command("window My Tools");
    ed.record_buttons_for_test(true);
    step(ed, {});
    step(ed, {});
    Recti r;
    CHECK(ed.button_rect_for_test("Create Cube", r) && ed.button_rect_for_test("stats", r));
    const size_t before = ed.scene().object_count();
    CHECK(ed.button_rect_for_test("Create Cube", r));
    r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
    step(ed, {});
    CHECK(ed.scene().object_count() == before + 1);
    ed.command("panel remove Favs stats");
    step(ed, {});
    CHECK(!ed.button_rect_for_test("stats", r) && ed.panels_prefs_text_for_test() == "panel=Favs|Create Cube\n");
    ed.command("panel rename Favs to Mine");
    ed.command("panel new Second");
    CHECK(ed.panels_prefs_text_for_test() == "panel=Mine|Create Cube\npanel=Second|\n");
    const std::string dir = fs::join(scratch_project(), "panel_prefs");
    fs::make_dirs(dir);
    ed.prefs_for_test(dir + "/prefs.txt");
    ed.save_prefs_for_test();
    Editor ed2;
    setup(ed2);
    ed2.prefs_for_test(dir + "/prefs.txt");
    ed2.load_prefs_for_test();
    CHECK(ed2.panels_prefs_text_for_test() == ed.panels_prefs_text_for_test());
    ed2.command("panel delete Second");
    ed2.command("panel delete Mine");
    CHECK(ed2.panels_prefs_text_for_test().empty());
    ed.record_buttons_for_test(false);
  });

  test("shortcut: a console line bound to a chord runs on the key (a user action of its own), the binding survives the preferences, clear removes it; a key captured from a row's Assign Shortcut binds it and doesn't run its old action", [&] {
    Editor ed;
    setup(ed);
    const size_t before = ed.scene().object_count();
    ed.command("shortcut Ctrl+Alt+K create Cube");
    CHECK(ed.user_actions_count_for_test() == 1);
    step(ed, {key(platform::KEY_K, platform::MOD_CTRL | platform::MOD_ALT)});
    step(ed, {});
    CHECK(ed.scene().object_count() == before + 1);
    /* A palette entry with an action of its own gets the chord on that action, no user action. */
    ed.command("shortcut Ctrl+Alt+U Undo");
    CHECK(ed.user_actions_count_for_test() == 1 && ed.shortcut_for_test("edit.undo") == "Ctrl+Alt+U");
    step(ed, {key(platform::KEY_U, platform::MOD_CTRL | platform::MOD_ALT)});
    step(ed, {});
    CHECK(ed.scene().object_count() == before);
    const std::string dir = fs::join(scratch_project(), "shortcut_prefs");
    fs::make_dirs(dir);
    ed.prefs_for_test(dir + "/prefs.txt");
    ed.save_prefs_for_test();
    Editor ed2;
    setup(ed2);
    ed2.prefs_for_test(dir + "/prefs.txt");
    ed2.load_prefs_for_test();
    CHECK(ed2.user_actions_count_for_test() == 1 && ed2.shortcut_for_test("user.1") == "Ctrl+Alt+K");
    const size_t n2 = ed2.scene().object_count();
    step(ed2, {key(platform::KEY_K, platform::MOD_CTRL | platform::MOD_ALT)});
    step(ed2, {});
    CHECK(ed2.scene().object_count() == n2 + 1);
    ed2.command("shortcut clear create Cube");
    step(ed2, {key(platform::KEY_K, platform::MOD_CTRL | platform::MOD_ALT)});
    step(ed2, {});
    CHECK(ed2.scene().object_count() == n2 + 1 && ed2.shortcut_for_test("user.1").empty());
    /* The capture: Assign Shortcut on Create Sphere, then Ctrl+Alt+J - which runs nothing of its own. */
    ed2.right_click_row_for_test("Create Sphere");
    step(ed2, {});
    ed2.command_ctx_pick_for_test(3);
    CHECK(ed2.capturing_for_test());
    step(ed2, {key(platform::KEY_J, platform::MOD_CTRL | platform::MOD_ALT)});
    CHECK(!ed2.capturing_for_test() && ed2.scene().object_count() == n2 + 1);
    step(ed2, {key(platform::KEY_J, platform::MOD_CTRL | platform::MOD_ALT)});
    step(ed2, {});
    CHECK(ed2.scene().object_count() == n2 + 2);
    /* A captured key that had an action (Ctrl+Z, Undo) neither runs it nor leaves it there: the chord moves. */
    ed2.right_click_row_for_test("Separate Loose Parts");  // (a long name, a console entry: the capture copies it)
    step(ed2, {});
    ed2.command_ctx_pick_for_test(3);
    const size_t n3 = ed2.scene().object_count();
    step(ed2, {key(platform::KEY_Z, platform::MOD_CTRL)});
    step(ed2, {});
    CHECK(!ed2.capturing_for_test() && ed2.scene().object_count() == n3 && ed2.shortcut_for_test("edit.undo") != "Ctrl+Z");
    ed2.command("keymap Unity");  // (the preset back: Undo is Ctrl+Z again; the user actions keep theirs)
    CHECK(ed2.shortcut_for_test("edit.undo") == "Ctrl+Z" && !ed2.shortcut_for_test("user.2").empty());
    /* Esc cancels a capture. */
    ed2.right_click_row_for_test("Create Sphere");
    step(ed2, {});
    ed2.command_ctx_pick_for_test(3);
    step(ed2, {key(platform::KEY_ESCAPE)});
    CHECK(!ed2.capturing_for_test());
    /* Add to My Tools from the same menu. */
    ed2.right_click_row_for_test("Create Sphere");
    step(ed2, {});
    ed2.command_ctx_pick_for_test(2, "Shapes");
    CHECK(ed2.panels_prefs_text_for_test() == "panel=Shapes|Create Sphere\n");
  });

  test("ui file: saved, the arrangement changed (theme, scale, keymap, feel, a panel, a wheel slice, a shortcut), loaded, every line it carries is back; the built-ins apply; a line this build doesn't know is skipped", [&] {
    Editor ed;
    setup(ed);
    ed.command("panel add Mine Create Cube");
    ed.command("wheel remove object More");
    ed.command("wheel add object Bevel");
    ed.command("shortcut Ctrl+Alt+K create Cube");
    ed.command("favorite Smart UV Project");
    const std::string saved = ed.ui_file_text_for_test();
    const std::string dir = fs::join(scratch_project(), "ui_file");
    fs::make_dirs(dir);
    ed.command("ui save " + dir + "/mine");
    std::string on_disk;
    CHECK(fs::read_file(dir + "/mine.blendity-ui", on_disk) && on_disk == saved);
    ed.command("theme Light");
    ed.command("ui scale 1.5");
    ed.command("keymap Maya");
    ed.command("feel Blender");
    ed.command("panel delete Mine");
    ed.command("wheel reset");
    ed.command("shortcut clear create Cube");
    CHECK(ed.ui_file_text_for_test() != saved);
    ed.command("ui load " + dir + "/mine");
    step(ed, {});
    CHECK(ed.ui_file_text_for_test() == saved);
    /* A newer build's line is skipped; the rest applies; the lists the file doesn't carry stay. */
    fs::write_file(dir + "/odd.blendity-ui", "future_thing=42\ntheme=Light\n");
    ed.command("ui load " + dir + "/odd");
    CHECK(ed.ui_file_text_for_test().find("theme=Light") != std::string::npos);
    CHECK(ed.panels_prefs_text_for_test() == "panel=Mine|Create Cube\n" && ed.user_actions_count_for_test() == 1 && ed.favorites_for_test().size() == 1);
    /* A file saved with a user layout active loads (the layouts' pointers are fixed before the workspace is looked up). */
    ed.command("layout save Mine Too");
    ed.command("ui save " + dir + "/withlayout");
    ed.command("ui load " + dir + "/withlayout");
    step(ed, {});
    CHECK(ed.ui_file_text_for_test().find("user_layout=Mine Too;") != std::string::npos);
    ed.command("ui save ");  // (a blank path: refused, no crash)
    ed.command("ui load ");
    ed.command("ui load blender");
    step(ed, {});
    CHECK(ed.shortcut_for_test("transform.grab") == "G" && ed.ui_file_text_for_test().find("workspace=2 by 3") != std::string::npos);
    /* The preset changed with the feel: the user action keeps its chord; a cleared action's chord never reaches the
     * next user action (its id may come round again: its old chord is gone with it). */
    CHECK(ed.shortcut_for_test("user.1") == "Ctrl+Alt+K");
    ed.command("shortcut clear create Cube");
    ed.command("shortcut Ctrl+Alt+L stats");
    CHECK(ed.user_actions_count_for_test() == 1 && ed.shortcut_for_test("user.1") == "Ctrl+Alt+L");
    const size_t n_stats = ed.scene().object_count();
    step(ed, {key(platform::KEY_K, platform::MOD_CTRL | platform::MOD_ALT)});
    step(ed, {});
    CHECK(ed.scene().object_count() == n_stats);  // (Ctrl+Alt+K makes nothing now)
    ed.command("shortcut clear stats");
    ed.command("ui load zbrush");
    step(ed, {});
    CHECK(ed.panels_prefs_text_for_test().find("panel=Sculpt %26 Model|") != std::string::npos || ed.panels_prefs_text_for_test().find("Sculpt & Model") != std::string::npos);
    CHECK(ed.dock_leaf_rect_for_test(WindowKind::MyTools).w > 0);
    ed.command("ui load " + dir + "/mine");
    ed.command("wheel reset");
    ed.command("panel delete Mine");
    ed.command("shortcut clear create Cube");
  });
}

/* Round 548 (task 0528): a chord is read with the modifiers held as its key went down. The owner's "Shift R doesn't work":
 * Shift and R let go within one frame - a quick tap, or any tap in a slow frame - left the frame's last event Shift's
 * release, and the chord read as a bare R (the Scale tool). Each test sends the keys as a keyboard does, Shift down, the
 * key down and up, Shift up, all in one frame; and the same one event a frame, which always worked. */
static std::string rect_str_for_round548(const Recti &r) { return std::to_string(r.x) + "," + std::to_string(r.y) + "," + std::to_string(r.w) + "," + std::to_string(r.h); }

static void tests_round548() {
  using ET = platform::EventType;
  auto ev = [](ET t, int x, int y, int key, int mods) {
    platform::Event e;
    e.type = t, e.x = x, e.y = y, e.key = key, e.mods = mods;
    return e;
  };
  /* A modifier chord as a keyboard sends it: the modifier down, the key down and up with it held, the modifier up. */
  auto chord = [&](Editor &ed, int x, int y, int modkey, int mod, int key, bool one_frame) {
    const std::vector<platform::Event> seq = {ev(ET::KeyDown, x, y, modkey, mod), ev(ET::KeyDown, x, y, key, mod), ev(ET::KeyUp, x, y, key, mod),
                                              ev(ET::KeyUp, x, y, modkey, 0)};
    if (one_frame) ed.step_frame_headless(seq);
    else
      for (const platform::Event &e : seq) ed.step_frame_headless({e});
    ed.step_frame_headless();
  };
  auto editor = [](Editor &ed, const char *preset) {
    ed.init_headless(1366, 768);
    ed.command(std::string("keymap ") + preset);
    ed.command("layout Default");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
  };
  auto point = [](Editor &ed, const char *over) {
    Recti r = ed.scene_view_rect();
    if (std::string(over) == "hierarchy") r = ed.window_rect_for_test(WindowKind::Hierarchy);
    if (std::string(over) == "inspector") r = ed.window_rect_for_test(WindowKind::Inspector);
    return std::make_pair(r.x + r.w / 2, r.y + r.h / 2);
  };

  test("Shift+R let go within one frame turns Draw Piece on, as one event a frame does - the pointer over the Scene view, a cube or a Blockout selected, in Edit Mode, over the Hierarchy or the Inspector, the Modeling Tools tab showing (round 548, the owner's \"Shift R doesn't work\")", [&] {
    struct State {
      const char *name, *over;
      std::function<void(Editor &)> setup;
    };
    const std::vector<State> states = {
        {"nothing selected", "scene", [](Editor &) {}},
        {"a cube selected", "scene", [](Editor &ed) { ed.command("select Cube"); }},
        {"a Blockout selected", "scene", [](Editor &ed) { ed.command("blockout new"); }},
        {"Edit Mode", "scene", [](Editor &ed) { ed.command("select Cube"); ed.command("edit on"); }},
        {"over the Hierarchy", "hierarchy", [](Editor &) {}},
        {"over the Inspector", "inspector", [](Editor &) {}},
        {"the Modeling Tools tab showing", "scene", [](Editor &ed) { ed.command("window Modeling Tools"); }},
    };
    for (const State &st : states)
      for (bool one_frame : {true, false}) {
        Editor ed;
        editor(ed, "Unity");
        st.setup(ed);
        ed.step_frame_headless();
        const auto [x, y] = point(ed, st.over);
        ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, 0)});
        ed.step_frame_headless();
        chord(ed, x, y, platform::KEY_SHIFT, platform::MOD_SHIFT, platform::KEY_R, one_frame);
        const bool on = ed.room_tool_active_for_test();
        if (!on) std::printf("    %s, %s: Draw Piece is off\n", st.name, one_frame ? "one frame" : "one event a frame");
        CHECK(on);
      }
  });

  test("a chord let go within one frame does what it does one event a frame: the Game view takes no Scene key either way; Ctrl+D (Unity) and Shift+D (Blender) duplicate; Shift+Space (Adobe) opens the Wheel and Shift+1 in it keeps it open (round 548)", [&] {
    /* The Game tab over the Scene view: the pointer is over the Game view, which is not the Scene's (by design) - one
     * frame or several, Shift+R does the same thing there, nothing. */
    bool game[2] = {true, true};
    for (int one = 0; one < 2; one++) {
      Editor ed;
      editor(ed, "Unity");
      ed.command("window Game");
      ed.step_frame_headless();
      const auto [x, y] = point(ed, "scene");
      ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, 0)});
      chord(ed, x, y, platform::KEY_SHIFT, platform::MOD_SHIFT, platform::KEY_R, one == 1);
      game[one] = ed.room_tool_active_for_test();
    }
    CHECK(game[0] == game[1]);
    /* Duplicate, a global action, in two presets and with two modifiers. */
    const struct {
      const char *preset;
      int modkey, mod, key;
    } dups[] = {{"Unity", platform::KEY_CTRL, platform::MOD_CTRL, platform::KEY_D}, {"Blender", platform::KEY_SHIFT, platform::MOD_SHIFT, platform::KEY_D}};
    for (const auto &d : dups)
      for (bool one_frame : {true, false}) {
        Editor ed;
        editor(ed, d.preset);
        ed.command("select Cube");
        ed.step_frame_headless();
        const auto [x, y] = point(ed, "scene");
        ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, 0)});
        const size_t n = ed.scene().object_count();
        chord(ed, x, y, d.modkey, d.mod, d.key, one_frame);
        const bool made = ed.scene().object_count() == n + 1;
        if (!made) std::printf("    %s duplicate, %s: %zu objects, was %zu\n", d.preset, one_frame ? "one frame" : "one event a frame", ed.scene().object_count(), n);
        CHECK(made);
      }
    /* The Wheel (Unity's is a bare Space; Adobe's and SketchUp's Shift+Space) opened in one frame, and Shift+1 in one frame
     * runs its first slice and keeps it open. */
    {
      Editor ed;
      editor(ed, "Adobe");
      ed.command("select Cube");
      ed.step_frame_headless();
      const auto [x, y] = point(ed, "scene");
      ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, 0)});
      chord(ed, x, y, platform::KEY_SHIFT, platform::MOD_SHIFT, platform::KEY_SPACE, true);
      CHECK(ed.quick_menu_open_for_test());
      chord(ed, x, y, platform::KEY_SHIFT, platform::MOD_SHIFT, platform::KEY_1, true);
      CHECK(ed.quick_menu_open_for_test());  // (Shift on the number: the Wheel stays open for the next)
    }
  });

  /* A chord of any modifiers as a keyboard sends it: each modifier down (the mods so far held), the key down and up, the
   * modifiers up in reverse. All in one frame, or one event a frame. */
  auto quick = [&](Editor &ed, int x, int y, int mods, int key, bool one_frame) {
    const int mkeys[3] = {platform::KEY_CTRL, platform::KEY_SHIFT, platform::KEY_ALT};
    const int mbits[3] = {platform::MOD_CTRL, platform::MOD_SHIFT, platform::MOD_ALT};
    std::vector<platform::Event> seq;
    int held = 0;
    for (int i = 0; i < 3; i++)
      if (mods & mbits[i]) held |= mbits[i], seq.push_back(ev(ET::KeyDown, x, y, mkeys[i], held));
    seq.push_back(ev(ET::KeyDown, x, y, key, held));
    seq.push_back(ev(ET::KeyUp, x, y, key, held));
    for (int i = 2; i >= 0; i--)
      if (mods & mbits[i]) held &= ~mbits[i], seq.push_back(ev(ET::KeyUp, x, y, mkeys[i], held));
    if (one_frame) ed.step_frame_headless(seq);
    else
      for (const platform::Event &e : seq) ed.step_frame_headless({e});
    ed.step_frame_headless();
  };

  test("Draw Piece with a drag started: a quick Shift+R does not turn the piece - only a bare R does (round 548; a tool in progress takes the keys, so Shift+R's own switch waits for the drag to end)", [&] {
    for (bool one_frame : {true, false}) {
      Editor ed;
      editor(ed, "Unity");
      ed.command("camera 10 70 14 0 0 0");
      ed.command("tool room");
      ed.command("blockout roomopt piece stairs");  // (a piece that faces a way: R turns it)
      ed.step_frame_headless();
      ed.set_scene_hovered_for_test(true);
      int ax = 0, ay = 0, bx = 0, by = 0;
      CHECK(ed.project_to_window({-2.0f, 0.0f, -1.0f}, ax, ay) && ed.project_to_window({2.0f, 0.0f, 1.0f}, bx, by));
      ed.step_frame_headless({ev(ET::MouseMove, ax, ay, 0, 0)});
      ed.step_frame_headless({[&] {
        platform::Event e = ev(ET::MouseDown, ax, ay, 0, 0);
        e.button = 0;
        return e;
      }()});
      ed.set_scene_hovered_for_test(true);
      const int stage = ed.room_tool_stage_for_test();
      CHECK(ed.room_tool_active_for_test() && stage >= 1 && ed.room_tool_turn_for_test(4) == 0);
      quick(ed, ax, ay, platform::MOD_SHIFT, platform::KEY_R, one_frame);
      if (ed.room_tool_turn_for_test(4) != 0) std::printf("    Shift+R turned the piece (%s)\n", one_frame ? "one frame" : "one event a frame");
      CHECK(ed.room_tool_turn_for_test(4) == 0);
      quick(ed, ax, ay, 0, platform::KEY_R, one_frame);  // (a bare R does turn it)
      CHECK(ed.room_tool_turn_for_test(4) == 1);
    }
  });

  test("the Draw tool on: a quick Ctrl+Z undoes and lays no Z guide, as one event a frame does (round 548)", [&] {
    size_t guides[2] = {}, depth[2] = {};
    for (int one = 0; one < 2; one++) {
      Editor ed;
      ed.init_headless(1000, 700);
      ed.step_frame_headless();
      ed.command("create Cube");
      ed.command("camera 30 35 5 0 0.5 0");
      ed.mark_changed_for_test("a step to undo");
      ed.command("edit face");
      ed.command("draw polyline");
      ed.step_frame_headless();
      const Recti r = ed.scene_view_rect();
      const int x = r.x + r.w / 2, y = r.y + r.h / 2;
      ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, 0)});
      ed.step_frame_headless();
      const size_t g0 = ed.guide_count_for_test(), d0 = ed.undo_depth_for_test();
      quick(ed, x, y, platform::MOD_CTRL, platform::KEY_Z, one == 1);
      guides[one] = ed.guide_count_for_test() - g0;
      depth[one] = d0 - ed.undo_depth_for_test();
      std::printf("    %s: guides laid %zu, undo steps taken %zu\n", one ? "one frame" : "one event a frame", guides[one], depth[one]);
    }
    CHECK(guides[0] == 0 && guides[1] == 0 && depth[0] == depth[1] && depth[0] > 0 && depth[1] > 0);  // (Undo ran: a step is gone)
  });

  /* The first text field of the Inspector (the object's name), clicked into. */
  auto name_field = [&](Editor &ed) {
    ed.set_guides_for_test(false);
    ed.record_buttons_for_test(true);
    ed.command("select Cube");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    const Recti ins = ed.dock_leaf_rect_for_test(WindowKind::Inspector);
    Recti f{};
    for (const auto &c : ed.ui_for_test().controls)
      if (std::string(c.kind) == "text" && c.r.w > 0 && c.r.x >= ins.x && c.r.x + c.r.w <= ins.x + ins.w && c.r.y >= ins.y && c.r.y + c.r.h <= ins.y + ins.h) {
        f = c.r;
        break;
      }
    if (f.w <= 0)
      for (const auto &c : ed.ui_for_test().controls)
        if (c.r.w > 0 && c.r.x >= ins.x && c.r.x + c.r.w <= ins.x + ins.w) std::printf("    control %s at %d,%d\n", c.kind, c.r.x, c.r.y);
    for (ET t : {ET::MouseMove, ET::MouseDown, ET::MouseUp}) ed.step_frame_headless({ev(t, f.x + f.w / 2, f.y + f.h / 2, 0, 0)});
    ed.step_frame_headless();
    return f;
  };

  test("a quick Ctrl+V in a text field pastes, as one event a frame does (round 548)", [&] {
    for (bool one_frame : {true, false}) {
      Editor ed;
      editor(ed, "Unity");
      const_cast<ui::Context &>(ed.ui_for_test()).clipboard_get = [] { return std::string("Pasted"); };
      const Recti f = name_field(ed);
      CHECK(f.w > 0);
      const int x = f.x + f.w / 2, y = f.y + f.h / 2;
      quick(ed, x, y, platform::MOD_CTRL, platform::KEY_V, one_frame);
      ed.step_frame_headless({ev(ET::KeyDown, x, y, platform::KEY_ENTER, 0)});
      ed.step_frame_headless();
      const std::string name = ed.selected_object() ? ed.selected_object()->name : "";
      if (name.find("Pasted") == std::string::npos) std::printf("    name is \"%s\" (%s)\n", name.c_str(), one_frame ? "one frame" : "one event a frame");
      CHECK(name.find("Pasted") != std::string::npos);
    }
  });

  test("a quick Shift+Tab in a field walks back to the stop before it, as one event a frame does (round 548)", [&] {
    for (bool one_frame : {true, false}) {
      Editor ed;
      editor(ed, "Unity");
      const Recti f = name_field(ed);
      CHECK(f.w > 0);
      const int x = f.x + f.w / 2, y = f.y + f.h / 2;
      const std::string first = rect_str_for_round548(ed.ui_for_test().focus_rect_for_test());
      ed.step_frame_headless({ev(ET::KeyDown, x, y, platform::KEY_TAB, 0)});
      ed.step_frame_headless();
      const std::string second = rect_str_for_round548(ed.ui_for_test().focus_rect_for_test());
      CHECK(second != first);
      quick(ed, x, y, platform::MOD_SHIFT, platform::KEY_TAB, one_frame);
      const std::string back = rect_str_for_round548(ed.ui_for_test().focus_rect_for_test());
      if (back != first) std::printf("    Shift+Tab: focus %s, wanted %s (%s)\n", back.c_str(), first.c_str(), one_frame ? "one frame" : "one event a frame");
      CHECK(back == first);
    }
  });

  test("Preferences' key capture of a quick Shift+R binds Shift+R, not a bare R (round 548)", [&] {
    for (bool one_frame : {true, false}) {
      Editor ed;
      editor(ed, "Unity");
      ed.right_click_row_for_test("Create Sphere");
      ed.step_frame_headless();
      ed.command_ctx_pick_for_test(3);
      CHECK(ed.capturing_for_test());
      quick(ed, 5, 5, platform::MOD_SHIFT, platform::KEY_R, one_frame);
      CHECK(!ed.capturing_for_test());
      bool bound = false, bare = false;
      for (int k = 1; k <= (int)ed.user_actions_count_for_test() + 4; k++) {
        const std::string c = ed.shortcut_for_test("user." + std::to_string(k));
        bound = bound || c == "Shift+R";
        bare = bare || c == "R";
      }
      CHECK(bound && !bare);
    }
  });

  test("R down, then Shift down, in one frame is a bare R: the Scale tool, not Draw Piece (round 548)", [&] {
    Editor ed;
    editor(ed, "Unity");
    ed.command("select Cube");
    ed.step_frame_headless();
    const auto [x, y] = point(ed, "scene");
    ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, 0)});
    ed.step_frame_headless({ev(ET::KeyDown, x, y, platform::KEY_R, 0), ev(ET::KeyDown, x, y, platform::KEY_SHIFT, platform::MOD_SHIFT),
                            ev(ET::KeyUp, x, y, platform::KEY_R, platform::MOD_SHIFT), ev(ET::KeyUp, x, y, platform::KEY_SHIFT, 0)});
    ed.step_frame_headless();
    CHECK(!ed.room_tool_active_for_test() && ed.tool_for_test() == (int)Tool::Scale);
  });

  test("a sample of modifier chords per preset (duplicate, undo, select all, the Wheel - those that change something) let go within one frame do what one event a frame does (round 548)", [&] {
    /* A chord's text ("Ctrl+Shift+D", "Space") to a modifier mask and key. */
    auto parse = [](const std::string &text, int &mods, int &key) {
      mods = 0, key = 0;
      size_t at = 0;
      while (at <= text.size()) {
        size_t next = text.find('+', at);
        if (next == std::string::npos) next = text.size();
        const std::string tok = text.substr(at, next - at);
        if (tok == "Ctrl") mods |= platform::MOD_CTRL;
        else if (tok == "Shift") mods |= platform::MOD_SHIFT;
        else if (tok == "Alt") mods |= platform::MOD_ALT;
        else if (tok == "Space") key = platform::KEY_SPACE;
        else if (tok.size() == 1 && std::isalnum((unsigned char)tok[0])) key = std::toupper((unsigned char)tok[0]);
        at = next + 1;
      }
      return key != 0;
    };
    const char *presets[] = {"Blender", "Maya", "3ds Max", "SketchUp", "Unity", "Adobe"};
    const char *actions[] = {"edit.duplicate", "edit.undo", "edit.select_all", "menu.wheel"};
    int effective = 0, cases = 0;
    auto state = [](Editor &e) {
      return std::to_string(e.scene().object_count()) + "/" + std::to_string(e.selection_size_for_test()) + "/" + std::to_string(e.undo_depth_for_test()) + "/" +
             std::to_string((int)e.quick_menu_open_for_test());
    };
    for (const char *preset : presets)
      for (const char *action : actions) {
        std::string result[2], before;
        std::string chord_text;
        bool modifier = false;
        for (int one = 0; one < 2; one++) {
          Editor ed;
          editor(ed, preset);
          ed.command("create Cube");
          ed.command("create Sphere");
          ed.command("select Cube");
          ed.step_frame_headless();
          const auto [x, y] = point(ed, "scene");
          ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, 0)});
          ed.step_frame_headless();
          chord_text = ed.shortcut_for_test(action);
          int mods = 0, key = 0;
          if (!parse(chord_text, mods, key)) {
            result[one] = "unparsed";
            continue;
          }
          modifier = mods != 0;
          before = state(ed);
          quick(ed, x, y, mods, key, one == 1);
          result[one] = state(ed);
        }
        cases++;
        if (modifier && result[0] != "unparsed" && result[0] != before) effective++;  // (a chord that changed something: the fault would show)
        if (result[0] != result[1]) std::printf("    %s %s (%s): one event a frame %s, one frame %s\n", preset, action, chord_text.c_str(), result[0].c_str(), result[1].c_str());
        CHECK(result[0] == result[1]);
      }
    std::printf("    %d of %d chords changed something\n", effective, cases);
    CHECK(cases == 24 && effective >= 12);
  });

  test("the pointer resting over the Project window's file pane, the Materials window or the Textures window selects nothing; Ctrl+A over the Scene view leaves the Project selection alone, over the Project pane it selects all - one frame or one event a frame (round 548)", [&] {
    for (bool one_frame : {true, false}) {
      Editor ed;
      editor(ed, "Unity");
      /* Two files in a folder of the scratch project, shown by the Project window. */
      const std::string dir = fs::join(scratch_project(), "r548_files");
      fs::make_dirs(dir);
      fs::write_file(dir + "/a.txt", "a");
      fs::write_file(dir + "/b.txt", "b");
      const auto centre = [&](WindowKind k) {
        const Recti r = ed.window_rect_for_test(k);
        return std::make_pair(r.x + r.w * 3 / 4, r.y + r.h / 2);
      };
      for (const char *name : {"Materials", "Textures", "Project"}) {
        ed.command(std::string("window ") + name);
        if (std::string(name) == "Project") ed.project_open_folder_for_test(dir, "");
        for (int i = 0; i < 3; i++) ed.step_frame_headless();
        const WindowKind k = std::string(name) == "Materials" ? WindowKind::Materials : std::string(name) == "Textures" ? WindowKind::Textures : WindowKind::Project;
        CHECK(ed.window_rect_for_test(k).w > 0);
        const auto [x, y] = centre(k);
        ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, 0)});
        for (int i = 0; i < 4; i++) ed.step_frame_headless();
      }
      CHECK(ed.project_selected_count_for_test() == 0 && ed.materials_selected_for_test() == 0 && ed.textures_selected_for_test() == 0);
      const auto [sx, sy] = point(ed, "scene");
      ed.step_frame_headless({ev(ET::MouseMove, sx, sy, 0, 0)});
      quick(ed, sx, sy, platform::MOD_CTRL, platform::KEY_A, one_frame);
      CHECK(ed.project_selected_count_for_test() == 0);
      const auto [px, py] = centre(WindowKind::Project);
      ed.step_frame_headless({ev(ET::MouseMove, px, py, 0, 0)});
      ed.step_frame_headless();
      quick(ed, px, py, platform::MOD_CTRL, platform::KEY_A, one_frame);
      std::printf("    Ctrl+A over the Project pane: %zu selected (%s)\n", ed.project_selected_count_for_test(), one_frame ? "one frame" : "one event a frame");
      CHECK(ed.project_selected_count_for_test() > 0);
    }
  });
}

static void tests_round1692() {
  test("1692: old sketch bindings and wheel slices retire beside working modeling shortcuts", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    const std::string dir = fs::join(scratch_project(), "retired_sketch");
    fs::make_dirs(dir);
    const std::string file = fs::join(dir, "prefs.txt");
    CHECK(fs::write_file(file, "keymap=draw.sketch=F8;draw.hide_ui=Tab;draw.circle=Ctrl+Shift+C\n"
                               "wheel=draw|Pencil=sketch brush Pencil\n"
                               "wheel=object|Ink=sketch on;>Tools:Canvas=draw view fit,Circle=draw circle 32;Undo\n"));
    ed.prefs_for_test(file);
    ed.load_prefs_for_test();
    CHECK(ed.shortcut_text_for_test("draw.sketch").empty() && ed.shortcut_text_for_test("draw.hide_ui").empty());
    CHECK(ed.shortcut_text_for_test("draw.circle") == "Ctrl+Shift+C");
    ed.command("keymap bind draw.sketch F8");
    CHECK(ed.shortcut_text_for_test("draw.sketch").empty());
    const auto hints = ed.hint_row_names_for_test();
    CHECK(std::find(hints.begin(), hints.end(), "sketch") == hints.end());
    for (const char *mode : {"sketch", "draw", "layers"}) CHECK(ed.wheel_set_labels_for_test(mode).empty());
    const auto wheel = ed.wheel_set_for_test("object");
    CHECK(wheel.size() == 2 && wheel[0].ring.size() == 1 && wheel[0].ring[0].entry == "draw circle 32" && wheel[1].entry == "Undo");
    ed.command("wheel add object paper new Test");
    ed.command("wheel add object Open Draw Tab");
    ed.command("wheel add object Draw Tab: Brush Smaller");
    ed.command("wheel add draw stats");
    CHECK(ed.wheel_set_for_test("object").size() == 2 && ed.wheel_prefs_text_for_test().find("wheel=draw|") == std::string::npos);
    for (const char *id : {"draw.sketch", "draw.fit", "draw.hide_ui", "draw.brush", "draw.eraser", "draw.zoom_in", "draw.turn_left"}) {
      CHECK(!ed.run_action_for_test(id));
      for (const auto &action : shortcut_actions()) CHECK(std::string(action.id) != id);
      for (const char *preset : kKeymapPresets) CHECK(keymap_preset(preset).count(id) == 0);
    }
    CHECK(ed.run_action_for_test("draw.circle") && ed.draw_point_count() == 0);
  });

  test("1692: removing the last Object wheel slice survives a restart", [] {
    Editor ed;
    ed.init_headless(1100, 750);
    const auto file = fs::join(scratch_project(), "empty-wheel.txt");
    CHECK(fs::write_file(file, "wheel=object|Undo\n"));
    ed.prefs_for_test(file);
    ed.load_prefs_for_test();
    CHECK(ed.wheel_set_for_test("object").size() == 1);
    ed.command("wheel remove object Undo");
    CHECK(ed.wheel_set_for_test("object").empty());
    CHECK(fs::write_file(file, ed.wheel_prefs_text_for_test()));
    Editor reopened;
    reopened.init_headless(1100, 750);
    reopened.prefs_for_test(file);
    reopened.load_prefs_for_test();
    CHECK(reopened.wheel_set_for_test("object").empty());
  });
  test("1692: a selected object still shows its Move arrows in the Scene", [] {
    Editor ed;
    ed.init_headless(1250, 850);
    ed.command("layout Default");
    auto *cube = ed.scene().find_by_name("Cube");
    CHECK(cube);
    if (!cube) return;
    ed.select_for_test(cube->id, false);
    ed.command("tool move");
    ed.step_frame_headless();
    ed.step_frame_headless();
    int x = 0, y = 0;
    CHECK(ed.project_to_window(cube->world_position(), x, y));
    const auto &fb = ed.framebuffer();
    int red = 0, green = 0;
    for (int j = std::max(0, y - 85); j < std::min(fb.height, y + 85); ++j)
      for (int i = std::max(0, x - 85); i < std::min(fb.width, x + 85); ++i) {
        auto pixel = fb.pixels[j * fb.width + i];
        red += pixel == ed.ui_for_test().theme.axis_x;
        green += pixel == ed.ui_for_test().theme.axis_y;
      }
    CHECK(red > 5 && green > 5);
  });
  test("1692: a pen over Scene or Game leaves legacy ink untouched", [] {
    Editor ed;
    ed.init_headless(1600, 1000);
    ed.command("layout 2 by 3");
    ed.step_frame_headless();
    SketchStroke stroke;
    stroke.pts = {{0.1f, 0.5f, 1}, {0.9f, 0.5f, 1}};
    ed.add_sketch_stroke_for_test(stroke);
    ed.command("sketch on");
    for (Recti view : {ed.scene_rect_for_test(), ed.game_rect_for_test()}) {
      CHECK(view.w > 100 && view.h > 100);
      const int x = view.x + view.w / 3, y = view.y + view.h / 2;
      auto pen = [&](platform::EventType type, int px) {
        platform::Event e = pointer_ev(type, px, y, platform::Pointer::Pen);
        e.pressure = 0.7f;
        ed.step_frame_headless({e});
      };
      pen(platform::EventType::MouseMove, x);
      pen(platform::EventType::MouseDown, x);
      pen(platform::EventType::MouseMove, x + 60);
      pen(platform::EventType::MouseUp, x + 60);
      CHECK(!ed.sketch_world_input_for_test() && ed.sketch_for_test().strokes.size() == 1);
      CHECK(ed.sketch_for_test().strokes[0].pts.size() == 2 && ed.sketch_for_test().strokes[0].pts[0].x == 0.1f);
    }
  });
}

void run_input_tests() {
  tests_round233();
  tests_round234();
  tests_round235();
  tests_round236();
  tests_round237();
  tests_round238();
  tests_round239();
  tests_round240();
  tests_round241();
  tests_round250();
  tests_round251();
  tests_round548();
  tests_round1692();
}
