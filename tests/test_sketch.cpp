// SPDX-License-Identifier: GPL-2.0-or-later
// Sketching in perspective (tasks 0223-0229): the stroke corrections, the guides, and the Sketch tool in the editor.
#include "test_common.h"

#include "../src/editor/learn.h"
#include "../src/scene/sketch.h"

#include <sstream>



using namespace bl;

namespace {

platform::Event pen_ev(platform::EventType t, int x, int y, float pressure = 1.0f, bool eraser = false, int mods = 0) {
  platform::Event e;
  e.type = t, e.x = x, e.y = y, e.pointer = platform::Pointer::Pen, e.pen = true, e.pressure = pressure, e.eraser = eraser, e.mods = mods;
  return e;
}

/* A wobbly hand: each point pushed off its line by up to `wobble` pixels (its own generator: the same on every
 * platform). */
std::vector<Vec2> wobbled(const std::vector<Vec2> &pts, float wobble, unsigned seed) {
  uint32_t s = seed * 2654435761u + 12345u;
  auto next = [&] {
    s = s * 1664525u + 1013904223u;
    return ((float)(s >> 8) / 16777216.0f * 2.0f - 1.0f) * wobble;
  };
  std::vector<Vec2> out;
  for (const Vec2 &p : pts) {
    const float dx = next(), dy = next();
    out.push_back({p.x + dx, p.y + dy});
  }
  return out;
}

std::vector<Vec2> line_pts(Vec2 a, Vec2 b, int n) {
  std::vector<Vec2> out;
  for (int i = 0; i <= n; i++) out.push_back(a + (b - a) * ((float)i / (float)n));
  return out;
}

std::vector<Vec2> arc_pts(Vec2 c, float r, float a0, float a1, int n) {
  std::vector<Vec2> out;
  for (int i = 0; i <= n; i++) {
    const float a = a0 + (a1 - a0) * (float)i / (float)n;
    out.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
  }
  return out;
}

/* A pen stroke in the Scene view through the editor's events, `pts` in the view's pixels. */
void pen_stroke(Editor &ed, const std::vector<Vec2> &pts, float pressure = 1.0f, bool eraser = false, int mods = 0) {
  const Recti r = ed.scene_rect_for_test();
  ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, r.x + (int)pts[0].x, r.y + (int)pts[0].y, pressure, eraser, mods)});
  ed.step_frame_headless({pen_ev(platform::EventType::MouseDown, r.x + (int)pts[0].x, r.y + (int)pts[0].y, pressure, eraser, mods)});
  for (size_t i = 1; i < pts.size(); i++) ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, r.x + (int)pts[i].x, r.y + (int)pts[i].y, pressure, eraser, mods)});
  ed.step_frame_headless({pen_ev(platform::EventType::MouseUp, r.x + (int)pts.back().x, r.y + (int)pts.back().y, pressure, eraser, mods)});
  ed.step_frame_headless();
}

}  // namespace

/* ---------------------------------------------------------------- round 243: rulers, guides and corrections (task 0223) */
static void tests_round243() {
  test("corrections: a wobbly line becomes a straight one, a wobbly arch two lines and an arc meeting at its corners, a wobbly circle an ellipse, and a scribble stays as drawn", [] {
    /* A line 300 px long, 3 px of wobble. */
    std::vector<sketch::Fit> f = sketch::correct(wobbled(line_pts({100, 100}, {400, 130}, 60), 3.0f, 1), 2);
    CHECK(f.size() == 1 && f[0].kind == StrokeKind::Line && f[0].pts.size() == 2);
    CHECK(length(f[0].pts[0] - Vec2{100, 100}) < 6.0f && length(f[0].pts[1] - Vec2{400, 130}) < 6.0f);
    /* An arch: up 150 px, a half circle of radius 80 over the top, down 150 px. */
    std::vector<Vec2> arch = line_pts({100, 400}, {100, 250}, 30);
    const std::vector<Vec2> top = arc_pts({180, 250}, 80.0f, 3.14159265f, 0.0f, 40);
    arch.insert(arch.end(), top.begin() + 1, top.end());
    const std::vector<Vec2> down = line_pts({260, 250}, {260, 400}, 30);
    arch.insert(arch.end(), down.begin() + 1, down.end());
    f = sketch::correct(wobbled(arch, 2.5f, 2), 2);
    std::string kinds;
    for (const sketch::Fit &p : f) kinds += p.kind == StrokeKind::Line ? "L" : p.kind == StrokeKind::Arc ? "A" : p.kind == StrokeKind::Curve ? "C" : "F";
    std::printf("    the arch: %s (want LAL)\n", kinds.c_str());
    CHECK(kinds == "LAL");
    if (kinds == "LAL") {
      CHECK(length(f[0].pts.back() - f[1].pts.front()) < 1e-3f && length(f[1].pts.back() - f[2].pts.front()) < 1e-3f);  // (meeting at the corners)
      CHECK(std::fabs(f[1].rx - 80.0f) < 6.0f && length(f[1].center - Vec2{180, 250}) < 6.0f);
      CHECK(std::fabs(f[0].pts[0].x - f[0].pts[1].x) < 8.0f);  // (near vertical: the tool's snapping makes it exactly so)
    }
    /* An ellipse 100 by 50, no wobble: its radii within 2 % (the radii are fitted, not read off the spread). */
    f = sketch::correct(sketch::sample_arc({300, 300}, 100.0f, 50.0f, 0.4f, 0.0f, 6.2831853f, 90), 2);
    CHECK(f.size() == 1 && f[0].kind == StrokeKind::Ellipse);
    if (!f.empty() && f[0].kind == StrokeKind::Ellipse) {
      std::printf("    the 100 x 50 ellipse: %.1f x %.1f\n", f[0].rx, f[0].ry);
      CHECK(std::fabs(f[0].rx - 100.0f) < 2.0f && std::fabs(f[0].ry - 50.0f) < 1.0f);
    }
    /* A closed square with 3 px of wobble, begun mid-side: four lines that meet, its start and end joined. */
    std::vector<Vec2> square = line_pts({250, 100}, {400, 100}, 30);
    for (const auto &seg : {std::make_pair(Vec2{400, 100}, Vec2{400, 250}), std::make_pair(Vec2{400, 250}, Vec2{100, 250}),
                            std::make_pair(Vec2{100, 250}, Vec2{100, 100}), std::make_pair(Vec2{100, 100}, Vec2{250, 100})}) {
      const std::vector<Vec2> sp = line_pts(seg.first, seg.second, 30);
      square.insert(square.end(), sp.begin() + 1, sp.end());
    }
    f = sketch::correct(wobbled(square, 3.0f, 5), 2);
    kinds.clear();
    for (const sketch::Fit &p : f) kinds += p.kind == StrokeKind::Line ? "L" : "?";
    std::printf("    the square: %s (want LLLL), the loop's gap %.2f px\n", kinds.c_str(), f.empty() ? 0.0f : length(f.front().pts.front() - f.back().pts.back()));
    CHECK(kinds == "LLLL" && length(f.front().pts.front() - f.back().pts.back()) < 1e-3f);
    /* A circle of radius 100, 3 px of wobble: an ellipse (near a circle). */
    f = sketch::correct(wobbled(arc_pts({300, 300}, 100.0f, 0.0f, 6.2831853f, 80), 3.0f, 3), 2);
    CHECK(f.size() == 1 && (f[0].kind == StrokeKind::Ellipse || f[0].kind == StrokeKind::Arc) && f[0].closed);
    if (!f.empty()) CHECK(std::fabs(f[0].rx - 100.0f) < 8.0f && std::fabs(f[0].ry - 100.0f) < 8.0f && length(f[0].center - Vec2{300, 300}) < 5.0f);
    /* A scribble: a zigzag of 5 px teeth - too many corners, too short: it stays freehand. */
    std::vector<Vec2> zig;
    for (int i = 0; i < 40; i++) zig.push_back({100.0f + i * 4.0f, 200.0f + (i % 2 ? 5.0f : -5.0f)});
    f = sketch::correct(zig, 2);
    CHECK(f.size() == 1 && f[0].kind == StrokeKind::Freehand);
    /* Level 0: as drawn. */
    f = sketch::correct(wobbled(line_pts({100, 100}, {400, 130}, 60), 3.0f, 1), 0);
    CHECK(f.size() == 1 && f[0].kind == StrokeKind::Freehand);
  });

  test("guides: the nearest point of a line, of an ellipse and of a polyline; a mirror; the vanishing point a stroke heads for", [] {
    CHECK(length(sketch::snap_to_line({5, 10}, {0, 0}, {10, 0}) - Vec2{5, 0}) < 1e-5f);
    const Vec2 e = sketch::snap_to_ellipse({300, 0}, {0, 0}, 100.0f, 50.0f, 0.0f);
    CHECK(length(e - Vec2{100, 0}) < 1e-3f);
    const Vec2 e2 = sketch::snap_to_ellipse({0, -90}, {0, 0}, 100.0f, 50.0f, 0.0f);
    CHECK(length(e2 - Vec2{0, -50}) < 1e-2f);
    const Vec2 e3 = sketch::snap_to_ellipse({60, 60}, {0, 0}, 100.0f, 50.0f, 0.0f);  // (on the ellipse: x^2/100^2 + y^2/50^2 = 1)
    CHECK(std::fabs(e3.x * e3.x / 1e4f + e3.y * e3.y / 2500.0f - 1.0f) < 1e-3f);
    const Vec2 e4 = sketch::snap_to_ellipse({5, 1}, {0, 0}, 100.0f, 50.0f, 0.0f);  // (near the centre: the nearest point is on the short axis, not the far end)
    CHECK(length(e4 - Vec2{5, 1}) < 51.0f);
    CHECK(length(sketch::mirror({3, 7}, {0, 0}, {0, 1}) - Vec2{-3, 7}) < 1e-5f);
    const Vec2 vps[2] = {{-500, 300}, {1500, 300}};
    CHECK(sketch::nearest_vanishing({200, 500}, {100, 470}, vps, 2, 20.0f) == 0);  // (heading left and up: toward the left point)
    CHECK(sketch::nearest_vanishing({200, 500}, {300, 480}, vps, 2, 20.0f) == 1);
    CHECK(sketch::nearest_vanishing({200, 500}, {200, 300}, vps, 2, 20.0f) == -1);  // (straight up: neither)
    CHECK(sketch::snap_to_polyline({5, 5}, {{0, 0}, {10, 0}, {10, 10}}).y == 0.0f || sketch::snap_to_polyline({5, 5}, {{0, 0}, {10, 0}, {10, 10}}).x == 10.0f);
    CHECK(sketch::french_curve(0).size() > 10 && sketch::french_curve(1).size() > 10 && sketch::french_curve(2).size() > 10);
  });

  test("sketch tool: a pen stroke lands in the scene's sketch with the pen's pressure as its width; the eraser end removes the stroke it crosses; undo takes a stroke back; a finger in Tablet Mode orbits instead", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    ed.command("sketch on");
    CHECK(ed.sketch_active_for_test());
    ed.command("sketch correct none");
    pen_stroke(ed, line_pts({200, 200}, {500, 260}, 20), 0.4f);
    const Sketch &s = ed.sketch_for_test();
    CHECK(s.strokes.size() == 1 && s.strokes[0].kind == StrokeKind::Freehand && s.strokes[0].pts.size() >= 10);
    if (!s.strokes.empty()) {
      bool pressed = true;
      for (const SketchPoint &p : s.strokes[0].pts) pressed = pressed && std::fabs(p.w - 0.4f) < 1e-5f;
      CHECK(pressed);
      const Recti r = ed.scene_rect_for_test();
      CHECK(std::fabs(s.strokes[0].pts[0].x * r.h - 200.0f) < 1.5f && std::fabs(s.strokes[0].pts[0].y * r.h - 200.0f) < 1.5f);
    }
    /* A second stroke, then the eraser across the first. */
    const Recti sr = ed.scene_rect_for_test();
    std::printf("    the Scene view: %d x %d\n", sr.w, sr.h);
    CHECK(sr.w > 600 && sr.h > 400);
    pen_stroke(ed, line_pts({200, 350}, {500, 370}, 20));
    CHECK(s.strokes.size() == 2);
    pen_stroke(ed, line_pts({350, 150}, {350, 300}, 10), 1.0f, true);
    CHECK(s.strokes.size() == 1 && std::fabs(s.strokes[0].pts[0].y * ed.scene_rect_for_test().h - 350.0f) < 1.5f);
    /* (An undo swaps the scene for its snapshot: the sketch is read again from the editor each time.) */
    ed.command("undo");
    CHECK(ed.sketch_for_test().strokes.size() == 2);
    ed.command("undo");
    ed.command("undo");
    CHECK(ed.sketch_for_test().strokes.empty());
    /* Tablet Mode: a finger orbits, the sketch takes nothing. */
    ed.command("window tablet on");
    ed.command("sketch on");
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    const float yaw = ed.scene_camera_for_test().yaw;
    platform::Event d = pen_ev(platform::EventType::MouseDown, r.x + 300, r.y + 300);
    d.pointer = platform::Pointer::Touch, d.pen = false;
    ed.step_frame_headless({d});
    for (int i = 1; i <= 8; i++) {
      platform::Event m = pen_ev(platform::EventType::MouseMove, r.x + 300 + 10 * i, r.y + 300);
      m.pointer = platform::Pointer::Touch, m.pen = false;
      ed.step_frame_headless({m});
    }
    platform::Event u = pen_ev(platform::EventType::MouseUp, r.x + 380, r.y + 300);
    u.pointer = platform::Pointer::Touch, u.pen = false;
    ed.step_frame_headless({u});
    CHECK(ed.scene_camera_for_test().yaw != yaw && ed.sketch_for_test().strokes.empty());
    ed.command("window tablet off");
    ed.command("sketch off");
    CHECK(!ed.sketch_active_for_test());
  });

  test("sketch tool: the ruler makes a stroke straight along it, the ellipse guide puts it on the ellipse, symmetry mirrors it, and a perspective guide snaps it to the nearest vanishing point's line", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    ed.command("sketch on");
    ed.command("sketch correct none");
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    const float h = (float)r.h;
    /* The ruler from (100, 300) to (500, 300) px: a wavy stroke beside it lands on y = 300. */
    ed.command("sketchguide ruler");
    ed.step_frame_headless();
    ed.sketch_set_ruler_for_test({100.0f / h, 300.0f / h}, {500.0f / h, 300.0f / h});
    std::vector<Vec2> wavy;
    for (int i = 0; i <= 20; i++) wavy.push_back({150.0f + i * 15.0f, 300.0f + 30.0f * std::sin(i * 0.7f)});
    pen_stroke(ed, wavy);
    const Sketch &s = ed.sketch_for_test();
    CHECK(s.strokes.size() == 1);
    bool on_ruler = !s.strokes.empty();
    for (const SketchPoint &p : s.strokes.empty() ? std::vector<SketchPoint>{} : s.strokes[0].pts) on_ruler = on_ruler && std::fabs(p.y * h - 300.0f) < 1.0f;
    CHECK(on_ruler);
    /* The ellipse: centre (400, 400), radii 120 and 60: a stroke near it lands on it. */
    ed.command("sketchguide ellipse");
    ed.sketch_set_ellipse_for_test({400.0f / h, 300.0f / h}, 120.0f / h, 60.0f / h, 0.0f);
    pen_stroke(ed, arc_pts({400, 300}, 100.0f, 0.2f, 2.5f, 20));
    CHECK(s.strokes.size() == 2);
    bool on_ellipse = s.strokes.size() == 2;
    for (const SketchPoint &p : s.strokes.size() == 2 ? s.strokes[1].pts : std::vector<SketchPoint>{}) {
      const float x = (p.x * h - 400.0f) / 120.0f, y = (p.y * h - 300.0f) / 60.0f;
      on_ellipse = on_ellipse && std::fabs(x * x + y * y - 1.0f) < 0.02f;
    }
    CHECK(on_ellipse);
    /* Symmetry X about x = 600: a stroke on the left has a mirrored twin on the right. */
    ed.command("sketchguide off");
    ed.command("sketchguide symmetry x");
    ed.sketch_set_symmetry_center_for_test({600.0f / h, 300.0f / h});
    pen_stroke(ed, line_pts({300, 380}, {500, 395}, 10));
    CHECK(s.strokes.size() == 4);
    if (s.strokes.size() == 4) {
      const SketchPoint &a = s.strokes[2].pts.front(), &b = s.strokes[3].pts.front();
      CHECK(std::fabs((a.x + b.x) * 0.5f * h - 600.0f) < 1.0f && std::fabs(a.y - b.y) < 1e-5f);
    }
    ed.command("sketchguide symmetry off");
    /* Two-point perspective, the points at (-400, 300) and (1600, 300) px: a stroke heading right and slightly up
     * from (300, 500) lies on the line to the right point. */
    ed.command("sketchguide perspective 2");
    ed.command("sketchguide follow off");  // (a flat guide: task 0224 ties it to the camera)
    ed.command(strprintf("sketchguide vp 0 %g %g", -400.0f / h, 300.0f / h));
    ed.command(strprintf("sketchguide vp 1 %g %g", 1600.0f / h, 100.0f / h));
    ed.command("sketch correct light");  // (a freehand layer isn't pulled to the vanishing lines: round 318)
    pen_stroke(ed, wobbled(line_pts({300, 400}, {600, 331}, 20), 4.0f, 7));  // (13 degrees: the correction levels lines within 4)
    ed.command("sketch correct none");
    CHECK(s.strokes.size() == 5);
    if (s.strokes.size() == 5) {
      const Vec2 vp{1600, 100}, a{s.strokes[4].pts[0].x * h, s.strokes[4].pts[0].y * h};  // (the line through the stroke's own start)
      bool on_line = true;
      for (const SketchPoint &p : s.strokes[4].pts) {
        const Vec2 q{p.x * h, p.y * h};
        on_line = on_line && length(q - sketch::snap_to_line(q, a, vp)) < 1.5f;
      }
      std::printf("    the perspective stroke on the vanishing line: %s\n", on_line ? "yes" : "no");
      CHECK(on_line);
    }
    /* Layers: a second layer, hidden, then shown; the strokes and guides save and load. */
    ed.command("sketch layer add Inks and washes");
    CHECK(s.layers.size() == 2 && s.active_layer == 1 && s.layers[1].name == "Inks and washes");
    ed.command("sketch hide");
    CHECK(!s.layers[1].visible);
    ed.command("sketch show");
    const std::string text = save_scene_text(ed.scene());
    Scene back;
    std::string err;
    CHECK(load_scene_text(text, back, err));
    CHECK(back.sketch.strokes.size() == 5 && back.sketch.layers.size() == 2 && back.sketch.perspective == 2 && back.sketch.layers[1].name == "Inks and washes");
    if (back.sketch.strokes.size() == 5) {
      CHECK(back.sketch.strokes[4].pts.size() == s.strokes[4].pts.size() && std::fabs(back.sketch.strokes[4].pts[0].x - s.strokes[4].pts[0].x) < 1e-5f);
      CHECK(std::fabs(back.sketch.vp[1].x - 1600.0f / h) < 1e-4f);
    }
    /* sketchstroke: a stroke from the console. */
    ed.command("sketchstroke pressure 0.5 100 100 200 120 300 140");
    CHECK(s.strokes.size() == 6 && std::fabs(s.strokes[5].pts[0].w - 0.5f) < 1e-5f);
    ed.command("sketchstroke 100 160 200 160 300 160");  // (three x, y pairs: a line, not two points with pressures)
    CHECK(s.strokes.size() == 7 && s.strokes[6].pts.size() >= 2 && std::fabs(s.strokes[6].pts[0].w - 1.0f) < 1e-5f);
    ed.command("sketch count");
    ed.command("sketch clear");
    CHECK(s.strokes.empty());
  });

  test("sketch tool: with corrections on, a wobbly pen line comes out as a straight stroke that keeps the pen's own points underneath; Alt keeps it freehand; a line near vertical is made vertical", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    ed.command("sketch on");
    ed.command("sketch correct full");
    pen_stroke(ed, wobbled(line_pts({200, 100}, {205, 400}, 40), 3.0f, 11));
    const Sketch &s = ed.sketch_for_test();
    CHECK(s.strokes.size() == 1);
    if (!s.strokes.empty()) {
      const SketchStroke &st = s.strokes[0];
      std::printf("    kind %d, %zu points, %zu raw; x %.2f -> %.2f px\n", (int)st.kind, st.pts.size(), st.raw.size(), st.pts.front().x * ed.scene_rect_for_test().h,
                  st.pts.back().x * ed.scene_rect_for_test().h);
      CHECK(st.kind == StrokeKind::Line && st.pts.size() == 2 && st.raw.size() >= 30);
      CHECK(std::fabs(st.pts.front().x - st.pts.back().x) < 1e-6f);  // (vertical)
    }
    pen_stroke(ed, wobbled(line_pts({400, 150}, {700, 200}, 40), 3.0f, 12), 1.0f, false, platform::MOD_CTRL);
    CHECK(s.strokes.size() == 2 && s.strokes[1].kind == StrokeKind::Freehand && s.strokes[1].pts.size() >= 30);
    /* Alt+drag is the feel's orbit (Unity): the view turns and no stroke is drawn. */
    const float yaw = ed.scene_camera_for_test().yaw;
    pen_stroke(ed, line_pts({300, 250}, {500, 260}, 20), 1.0f, false, platform::MOD_ALT);
    CHECK(s.strokes.size() == 2 && ed.scene_camera_for_test().yaw != yaw);
    /* An L drawn through the tool: its upright made vertical, its foot horizontal, and the two still meeting at the corner. */
    std::vector<Vec2> ell = line_pts({500, 120}, {506, 320}, 40);
    const std::vector<Vec2> foot = line_pts({506, 320}, {700, 314}, 40);
    ell.insert(ell.end(), foot.begin() + 1, foot.end());
    pen_stroke(ed, wobbled(ell, 2.5f, 13));
    CHECK(s.strokes.size() == 4);
    if (s.strokes.size() == 4) {
      const SketchStroke &up = s.strokes[2], &ft = s.strokes[3];
      const float h = (float)ed.scene_rect_for_test().h;
      const Vec2 corner_a{up.pts.back().x * h, up.pts.back().y * h}, corner_b{ft.pts.front().x * h, ft.pts.front().y * h};
      std::printf("    the L: upright dx %.3f, foot dy %.3f, the corner's gap %.3f px\n", (up.pts.back().x - up.pts.front().x) * h, (ft.pts.back().y - ft.pts.front().y) * h, length(corner_a - corner_b));
      CHECK(up.kind == StrokeKind::Line && ft.kind == StrokeKind::Line);
      CHECK(std::fabs(up.pts.back().x - up.pts.front().x) < 1e-6f && std::fabs(ft.pts.back().y - ft.pts.front().y) < 1e-6f && length(corner_a - corner_b) < 1e-3f);
    }
    /* A layer setting is an undo step of its own. */
    ed.command("sketch opacity 0.5");
    CHECK(std::fabs(ed.sketch_for_test().layers[0].opacity - 0.5f) < 1e-6f);
    ed.command("undo");
    CHECK(std::fabs(ed.sketch_for_test().layers[0].opacity - 1.0f) < 1e-6f && ed.sketch_for_test().strokes.size() == 4);
    CHECK(ed.run_action_for_test("draw.sketch") && !ed.sketch_active_for_test());  // (the action toggles it)
  });
}

/* ------------------------------------------- round 244: the guide as the camera, canvases in the scene (task 0224) */
static void tests_round244() {
  test("the perspective guide is the camera: its points are the axes' vanishing points, orbiting moves them, and placing them places the camera (the round trip within a pixel); follow off keeps a flat guide", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("camera 35 -25 6");
    ed.command("sketch on");
    ed.command("sketchguide perspective 3");
    ed.step_frame_headless();
    const float h = (float)ed.scene_rect_for_test().h;  // (laid out at the first frame)
    const Sketch &s = ed.sketch_for_test();
    Vec2 vp[3] = {s.vp[0], s.vp[1], s.vp[2]};
    std::printf("    the camera's points: (%.3f, %.3f) (%.3f, %.3f) (%.3f, %.3f) view heights\n", vp[0].x, vp[0].y, vp[1].x, vp[1].y, vp[2].x, vp[2].y);
    /* X and Z vanish on one horizon, apart; Y (the camera tilted 25 degrees) well outside the view. */
    CHECK(std::fabs(vp[0].x - vp[1].x) > 0.5f && std::fabs(vp[0].y - vp[1].y) < 1e-4f && std::fabs(vp[2].y - 0.5f) > 1.0f);
    /* Orbiting moves them. */
    ed.command("camera 10 -10 6");
    ed.step_frame_headless();
    CHECK(length(s.vp[0] - vp[0]) > 0.05f && length(s.vp[2] - vp[2]) > 0.05f);
    /* The points placed back where they were place the camera. */
    for (int i = 0; i < 3; i++) ed.command(strprintf("sketchguide vp %d %.6f %.6f", i, vp[i].x, vp[i].y));
    ed.step_frame_headless();
    const SceneCamera &cam = ed.scene_camera_for_test();
    std::printf("    the camera from the points: yaw %.3f pitch %.3f fov %.3f (want 35 -25 60)\n", cam.yaw, cam.pitch, cam.fov);
    CHECK(std::fabs(cam.yaw - 35.0f) < 0.05f && std::fabs(cam.pitch + 25.0f) < 0.05f && std::fabs(cam.fov - 60.0f) < 0.1f);
    float worst = 0.0f;
    for (int i = 0; i < 3; i++) worst = std::max(worst, length(s.vp[i] - vp[i]) * h);
    std::printf("    the points after the round trip: %.3f px off at worst\n", worst);
    CHECK(worst < 1.0f);
    /* Three points no camera can match (the third dragged far off) leave the camera where it is, and the points
     * where they were put until the camera moves. */
    ed.command("sketchguide vp 2 -3 -3");
    ed.step_frame_headless();
    CHECK(std::fabs(cam.yaw - 35.0f) < 0.05f && std::fabs(s.vp[2].x + 3.0f) < 1e-5f);
    ed.command("camera 36 -25 6");
    ed.step_frame_headless();
    CHECK(std::fabs(s.vp[2].x + 3.0f) > 0.1f);
    /* A front view: X and Y lie in the picture plane and vanish at infinity - their points are put far out, not left
     * stale (the review's case); and from there the Z point dragged left turns the camera. */
    ed.command("camera 0 0 6");
    ed.step_frame_headless();
    std::printf("    the front view's points: (%.1f, %.1f) (%.4f, %.4f) (%.1f, %.1f); the middle %.4f\n", s.vp[0].x, s.vp[0].y, s.vp[1].x, s.vp[1].y, s.vp[2].x, s.vp[2].y, 0.5f * 733.0f / h);
    CHECK(std::fabs(s.vp[0].x) > 40.0f && std::fabs(s.vp[2].y) > 40.0f && std::fabs(s.vp[1].x - 0.5f * 733.0f / h) < 1e-3f);
    ed.command(strprintf("sketchguide vp 1 %.4f %.4f", 0.5f * 733.0f / h - 0.4f, 0.5f));
    ed.step_frame_headless();
    std::printf("    the camera from the Z point moved left: yaw %.2f pitch %.2f fov %.2f\n", cam.yaw, cam.pitch, cam.fov);
    CHECK(std::fabs(cam.yaw) > 10.0f && std::fabs(cam.pitch) < 1.0f);
    /* The Y point dragged across the view, through infinity (the review's case): the camera tilts the other way. */
    ed.command("camera 30 -20 6");
    ed.step_frame_headless();
    const Vec2 y_up = s.vp[2];
    ed.command("camera 30 20 6");
    ed.step_frame_headless();
    const Vec2 down[3] = {s.vp[0], s.vp[1], s.vp[2]};
    ed.command("camera 30 -20 6");
    ed.step_frame_headless();
    std::printf("    the Y point: (%.2f, %.2f) at pitch -20, (%.2f, %.2f) at 20\n", y_up.x, y_up.y, down[2].x, down[2].y);
    for (int i = 0; i < 3; i++) ed.command(strprintf("sketchguide vp %d %.5f %.5f", i, down[i].x, down[i].y));
    ed.step_frame_headless();
    std::printf("    the camera from it: yaw %.2f pitch %.2f fov %.2f (want 30 20 60)\n", cam.yaw, cam.pitch, cam.fov);
    CHECK(std::fabs(cam.pitch - 20.0f) < 0.1f && std::fabs(cam.yaw - 30.0f) < 0.1f);
    /* Undo of a stroke keeps the guide the camera's (the points come from the camera, not the snapshot). */
    ed.command("camera 35 -25 6");
    ed.step_frame_headless();
    pen_stroke(ed, line_pts({100, 100}, {300, 100}, 10));
    ed.command("camera 50 -25 6");
    ed.step_frame_headless();
    const Vec2 at50 = s.vp[0];
    ed.command("undo");
    ed.step_frame_headless();
    const Sketch &s2 = ed.sketch_for_test();  // (undo swaps the scene: the sketch is another)
    CHECK(length(s2.vp[0] - at50) < 1e-5f && s2.strokes.empty());
    /* Fewer points: the first is still X's. */
    ed.command("sketchguide perspective 2");
    ed.step_frame_headless();
    CHECK(length(s2.vp[0] - at50) < 1e-5f);
    ed.command("sketchguide perspective 3");
    ed.command("camera 35 -25 6");
    ed.step_frame_headless();
    /* Follow off: a flat guide, where the points are put and the camera's turn leaves them. */
    ed.command("sketchguide follow off");
    ed.command("sketchguide vp 0 -0.5 0.4");
    ed.command("camera 60 -30 6");
    ed.step_frame_headless();
    CHECK(!s2.follow_camera && std::fabs(s2.vp[0].x + 0.5f) < 1e-5f && std::fabs(ed.scene_camera_for_test().yaw - 60.0f) < 1e-4f);
    const std::string text = save_scene_text(ed.scene());
    Scene back;
    std::string err;
    CHECK(load_scene_text(text, back, err) && !back.sketch.follow_camera && back.sketch.perspective == 3);
  });

  test("canvases in the scene: a stroke on the ground canvas along the red axis is a world-X line and a construction line; a later stroke snaps onto it; a face and a plane canvas; canvases save and load", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("camera 35 -30 5");
    ed.command("sketch on");
    ed.command("sketchcanvas ground");
    ed.step_frame_headless();
    const Sketch &s = ed.sketch_for_test();
    CHECK(s.canvases.size() == 1 && s.active_canvas == 1 && s.canvases[0].name == "Ground");
    /* A line on the ground from (0.5, 0, 0.3) to (2.5, 0, 0.3) metres, wobbled 2 px. */
    std::vector<Vec2> px;
    for (int i = 0; i <= 30; i++) {
      Vec2 p;
      CHECK(ed.project_for_test({0.5f + 2.0f * (float)i / 30.0f, 0.0f, 0.3f}, p));
      px.push_back(p);
    }
    std::printf("    the ground line on the view: (%.0f, %.0f) -> (%.0f, %.0f) px\n", px.front().x, px.front().y, px.back().x, px.back().y);
    pen_stroke(ed, wobbled(px, 2.0f, 21));
    CHECK(s.strokes.size() == 1);
    if (s.strokes.size() == 1) {
      const SketchStroke &st = s.strokes[0];
      std::printf("    the stroke: canvas %d kind %d, (%.3f, %.3f) -> (%.3f, %.3f) m\n", st.canvas, (int)st.kind, st.pts.front().x, st.pts.front().y, st.pts.back().x, st.pts.back().y);
      CHECK(st.canvas == 1 && st.kind == StrokeKind::Line && st.pts.size() == 2);
      CHECK(std::fabs(st.pts.front().y - st.pts.back().y) < 1e-6f && std::fabs(st.pts.front().y - 0.3f) < 0.05f);
      CHECK(std::fabs(st.pts.front().x - 0.5f) < 0.08f && std::fabs(st.pts.back().x - 2.5f) < 0.08f);
    }
    const std::vector<GuideLine> &guides = ed.scene().guides;
    CHECK(guides.size() == 1);
    if (guides.size() == 1) {
      std::printf("    the construction line: through (%.3f, %.3f, %.3f) along (%.3f, %.3f, %.3f)\n", guides[0].p.x, guides[0].p.y, guides[0].p.z, guides[0].d.x, guides[0].d.y, guides[0].d.z);
      CHECK(std::fabs(guides[0].d.x) > 0.9999f && std::fabs(guides[0].p.y) < 1e-5f && std::fabs(guides[0].p.z - 0.3f) < 0.05f);
    }
    /* A second stroke drawn 5 px above the first on the view, from 1 to 3 metres: it lands on the construction line
     * (the same ground v), and no second guide is made. */
    px.clear();
    for (int i = 0; i <= 30; i++) {
      Vec2 p;
      ed.project_for_test({1.0f + 2.0f * (float)i / 30.0f, 0.0f, 0.3f}, p);
      px.push_back(p + Vec2{0.0f, -5.0f});
    }
    pen_stroke(ed, wobbled(px, 1.5f, 22));
    CHECK(s.strokes.size() == 2 && guides.size() == 1);
    if (s.strokes.size() == 2) {
      std::printf("    the second stroke's v: %.4f and %.4f (the first's %.4f)\n", s.strokes[1].pts.front().y, s.strokes[1].pts.back().y, s.strokes[0].pts.front().y);
      CHECK(std::fabs(s.strokes[1].pts.front().y - s.strokes[0].pts.front().y) < 1e-3f);
    }
    /* An L on the ground - along X then along Z - keeps its corner when both lines are made exact (the review's
     * case), and makes two construction lines. */
    px.clear();
    for (int i = 0; i <= 20; i++) {
      Vec2 p;
      ed.project_for_test({-2.0f + 1.5f * (float)i / 20.0f, 0.0f, -1.5f}, p);
      px.push_back(p);
    }
    for (int i = 1; i <= 20; i++) {
      Vec2 p;
      ed.project_for_test({-0.5f, 0.0f, -1.5f + 1.5f * (float)i / 20.0f}, p);
      px.push_back(p);
    }
    pen_stroke(ed, wobbled(px, 1.5f, 24));
    CHECK(s.strokes.size() == 4 && guides.size() == 3);
    if (s.strokes.size() == 4) {
      const SketchStroke &p1 = s.strokes[2], &p2 = s.strokes[3];
      const float gap = std::sqrt((p1.pts.back().x - p2.pts.front().x) * (p1.pts.back().x - p2.pts.front().x) + (p1.pts.back().y - p2.pts.front().y) * (p1.pts.back().y - p2.pts.front().y));
      std::printf("    the L on the ground: %d + %d points, the corner's gap %.5f m; u %.3f -> %.3f, v %.3f -> %.3f\n", (int)p1.pts.size(), (int)p2.pts.size(), gap, p1.pts.front().x, p1.pts.back().x, p2.pts.front().y, p2.pts.back().y);
      CHECK(p1.kind == StrokeKind::Line && p2.kind == StrokeKind::Line && gap < 1e-6f);
      CHECK(std::fabs(p1.pts.front().y - p1.pts.back().y) < 1e-6f && std::fabs(p2.pts.front().x - p2.pts.back().x) < 1e-6f);
    }
    /* The picture plane again: a stroke there has no canvas. */
    ed.command("sketchcanvas view");
    pen_stroke(ed, wobbled(line_pts({100, 100}, {300, 120}, 20), 2.0f, 23));
    CHECK(s.strokes.size() == 5 && s.strokes[4].canvas == 0);
    /* The same ground canvas asked for again is the one there. */
    ed.command("sketchcanvas ground");
    CHECK(s.canvases.size() == 1 && s.active_canvas == 1);
    /* A face canvas on the cube under the view's middle; a plane canvas through a point. */
    ed.command("create Cube");
    ed.step_frame_headless();
    ed.step_frame_headless();
    ed.command("sketchcanvas face");
    CHECK(s.canvases.size() == 2);
    if (s.canvases.size() == 2) {
      const SketchCanvas &c = s.canvases[1];
      std::printf("    the face canvas: %s, origin (%.2f, %.2f, %.2f), u (%.2f, %.2f, %.2f), v (%.2f, %.2f, %.2f)\n", c.name.c_str(), c.origin.x, c.origin.y, c.origin.z, c.u.x, c.u.y, c.u.z, c.v.x, c.v.y, c.v.z);
      CHECK(c.name.find("face") != std::string::npos && std::fabs(length(c.u) - 1.0f) < 1e-4f && std::fabs(length(c.v) - 1.0f) < 1e-4f && std::fabs(dot(c.u, c.v)) < 1e-4f);
    }
    ed.step_frame_headless();  // (the face canvas's undo step is taken at the frame)
    ed.command("sketchcanvas plane x 1 2 3");
    CHECK(s.canvases.size() == 3 && s.active_canvas == 3 && s.canvases[2].origin.y == 2.0f && std::fabs(s.canvases[2].u.y) < 1e-6f);
    ed.command("sketchcanvas 1");
    CHECK(s.active_canvas == 1);
    ed.command("sketchcanvas 9");
    CHECK(s.active_canvas == 1);
    /* Undo takes the plane canvas back; save and load keep the rest. */
    ed.command("undo");
    CHECK(ed.sketch_for_test().canvases.size() == 2);
    const std::string text = save_scene_text(ed.scene());
    Scene back;
    std::string err;
    CHECK(load_scene_text(text, back, err));
    CHECK(back.sketch.canvases.size() == 2 && back.sketch.strokes.size() == 5 && back.sketch.strokes[0].canvas == 1 && back.sketch.strokes[4].canvas == 0);
    /* A sketch with a canvas and nothing else still saves (the review's case). */
    Editor ed2;
    ed2.init_headless(1200, 800);
    ed2.command("sketchcanvas ground");
    Scene back2;
    CHECK(load_scene_text(save_scene_text(ed2.scene()), back2, err) && back2.sketch.canvases.size() == 1);
    if (back.sketch.canvases.size() == 2) CHECK(back.sketch.canvases[1].name == ed.sketch_for_test().canvases[1].name && length(back.sketch.canvases[1].u - ed.sketch_for_test().canvases[1].u) < 1e-5f);
  });
}

/* ------------------------------------------------- round 245: solids from the construction lines (task 0225) */
namespace {
/* A world segment drawn with the pen on the active scene canvas, through the view. */
void world_line(Editor &ed, Vec3 a, Vec3 b, unsigned seed) {
  std::vector<Vec2> px;
  for (int i = 0; i <= 24; i++) {
    Vec2 p;
    ed.project_for_test(a + (b - a) * ((float)i / 24.0f), p);
    px.push_back(p);
  }
  pen_stroke(ed, wobbled(px, 1.5f, seed));
}
/* A world circle (in the plane spanned by u and v round c) drawn as a closed pen stroke. */
void world_circle(Editor &ed, Vec3 c, Vec3 u, Vec3 v, float r, unsigned seed) {
  std::vector<Vec2> px;
  for (int i = 0; i <= 64; i++) {
    const float a = 2.0f * 3.14159265f * (float)i / 64.0f;
    Vec2 p;
    ed.project_for_test(c + u * (r * std::cos(a)) + v * (r * std::sin(a)), p);
    px.push_back(p);
  }
  pen_stroke(ed, wobbled(px, 1.0f, seed));
}
const Mesh *active_mesh(Editor &ed) {
  GameObject *g = ed.active_object_for_test();
  const MeshFilter *mf = g ? g->get<MeshFilter>() : nullptr;
  return mf && mf->mesh ? mf->mesh.get() : nullptr;
}
}  // namespace

static void tests_round245() {
  test("a box from three construction lines at a corner, with its lengths in F9; a cylinder from two circles; a cone from a circle and a line; undo takes the solid back", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("camera 35 -30 6");
    ed.command("sketch on");
    ed.step_frame_headless();
    /* The box: X and Z lines on the ground from the origin, the upright on a wall through it. */
    ed.command("sketchcanvas ground");
    world_line(ed, {0, 0, 0}, {1.5f, 0, 0}, 31);
    world_line(ed, {0, 0, 0}, {0, 0, 1.0f}, 32);
    ed.command("sketchcanvas plane z 0 0 0");
    world_line(ed, {0, 0, 0}, {0, 0.8f, 0}, 33);
    CHECK(ed.sketch_for_test().strokes.size() == 3 && ed.scene().guides.size() == 3);
    ed.command("sketchbuild box");
    ed.step_frame_headless();
    GameObject *box = ed.active_object_for_test();
    const Mesh *m = active_mesh(ed);
    CHECK(box && m && box->name == "Box" && m->vert_count() == 8 && m->face_count() == 6);
    if (box && m) {
      const AABB b = box->world_bounds();
      std::printf("    the box: (%.3f, %.3f, %.3f) to (%.3f, %.3f, %.3f) (want 0,0,0 to 1.5, 0.8, 1)\n", b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
      CHECK(length(b.min) < 0.05f && length(b.max - Vec3{1.5f, 0.8f, 1.0f}) < 0.08f);
      CHECK(ed.last_op_name_for_test() == "sketch_box");
      /* F9: the lengths changed re-make it. */
      ed.set_last_op_size_for_test({2.0f, 1.0f, 0.5f});
      const AABB b2 = box->world_bounds();
      std::printf("    after F9: to (%.3f, %.3f, %.3f)\n", b2.max.x, b2.max.y, b2.max.z);
      CHECK(length(b2.max - Vec3{2.0f, 1.0f, 0.5f}) < 0.03f && active_mesh(ed)->face_count() == 6);
    }
    /* Undo: the box is gone, the strokes stay. */
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(!ed.scene().find_by_name("Box") && ed.sketch_for_test().strokes.size() == 3);
    /* The cylinder: a circle on the ground and one a metre up. */
    ed.command("sketchcanvas ground");
    world_circle(ed, {2.5f, 0, 0}, {1, 0, 0}, {0, 0, 1}, 0.5f, 34);
    ed.command("sketchcanvas plane y 0 1 0");
    world_circle(ed, {2.5f, 1.0f, 0}, {1, 0, 0}, {0, 0, 1}, 0.4f, 35);
    const Sketch &s = ed.sketch_for_test();
    std::printf("    the circles: %d strokes", (int)s.strokes.size());
    for (const SketchStroke &st : s.strokes) std::printf(" [kind %d, %d pts%s]", (int)st.kind, (int)st.pts.size(), st.closed ? ", closed" : "");
    std::printf("\n");
    CHECK(s.strokes.size() == 5 && s.strokes[3].closed && s.strokes[4].closed);
    ed.command("sketchbuild cylinder");
    ed.step_frame_headless();
    GameObject *cyl = ed.active_object_for_test();
    m = active_mesh(ed);
    CHECK(cyl && m && cyl->name == "Cylinder" && m->vert_count() == 48 && m->face_count() == 26);
    if (cyl && m) {
      const AABB b = cyl->world_bounds();
      std::printf("    the cylinder: x %.3f..%.3f, y %.3f..%.3f (want 2.0..3.0, 0..1); F9 %.3f / %.3f / %.3f\n", b.min.x, b.max.x, b.min.y, b.max.y, ed.last_op_size_for_test().x, ed.last_op_size_for_test().y, ed.last_op_size_for_test().z);
      CHECK(std::fabs(b.min.x - 2.0f) < 0.03f && std::fabs(b.max.x - 3.0f) < 0.03f && std::fabs(b.min.y) < 0.03f && std::fabs(b.max.y - 1.0f) < 0.03f);
      CHECK(ed.last_op_name_for_test() == "sketch_cylinder" && std::fabs(ed.last_op_size_for_test().z - 0.4f) < 0.02f);
    }
    /* The cone: a circle and a line from its centre up a wall. */
    ed.command("sketchcanvas ground");
    world_circle(ed, {-2.0f, 0, 0}, {1, 0, 0}, {0, 0, 1}, 0.5f, 36);
    ed.command("sketchcanvas plane z -2 0 0");
    world_line(ed, {-2.0f, 0, 0}, {-2.0f, 1.2f, 0}, 37);
    ed.command("sketchbuild cone");
    ed.step_frame_headless();
    GameObject *cone = ed.active_object_for_test();
    m = active_mesh(ed);
    CHECK(cone && m && cone->name == "Cone" && m->vert_count() == 25 && m->face_count() == 25);
    if (cone && m) {
      const AABB b = cone->world_bounds();
      std::printf("    the cone: y %.3f..%.3f (want 0..1.2), x %.3f..%.3f\n", b.min.y, b.max.y, b.min.x, b.max.x);
      CHECK(std::fabs(b.max.y - 1.2f) < 0.03f && std::fabs(b.min.x + 2.5f) < 0.03f);
    }
  });

  test("a face from a closed outline on a canvas, pulled by a line along its normal (the Push/Pull operator); a sweep from two circles and a path between their centres", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("camera 35 -55 3 1.5 0 2.5");  // (close and from well above: the square's corners stay sharp on the view)
    ed.command("sketch on");
    ed.step_frame_headless();
    ed.command("sketchcanvas ground");
    /* A square on the ground drawn in one stroke: four lines meeting at their corners. */
    std::vector<Vec2> px;
    const Vec3 corner[5] = {{1, 0, 2}, {2, 0, 2}, {2, 0, 3}, {1, 0, 3}, {1, 0, 2}};
    for (int e = 0; e < 4; e++)
      for (int i = (e ? 1 : 0); i <= 16; i++) {
        Vec2 p;
        ed.project_for_test(corner[e] + (corner[e + 1] - corner[e]) * ((float)i / 16.0f), p);
        px.push_back(p);
      }
    pen_stroke(ed, wobbled(px, 1.5f, 41));
    const Sketch &s = ed.sketch_for_test();
    std::printf("    the square: %d strokes:", (int)s.strokes.size());
    for (const SketchStroke &st : s.strokes) std::printf(" [kind %d, %d pts]", (int)st.kind, (int)st.pts.size());
    std::printf("\n");
    CHECK(s.strokes.size() == 4);
    ed.command("sketchbuild face");
    ed.step_frame_headless();
    GameObject *face = ed.active_object_for_test();
    const Mesh *m = active_mesh(ed);
    CHECK(face && m && face->name == "Face" && m->vert_count() == 4 && m->face_count() == 1);
    if (face && m) {
      const AABB b = face->world_bounds();
      std::printf("    the face: (%.3f, %.3f, %.3f) to (%.3f, %.3f, %.3f) (want 1,0,2 to 2,0,3)\n", b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
      CHECK(length(b.min - Vec3{1, 0, 2}) < 0.08f && length(b.max - Vec3{2, 0, 3}) < 0.08f);
    }
    /* The pull: a line up a wall through the face, 0.7 m. */
    ed.command("sketchcanvas plane z 0 0 2");
    world_line(ed, {1.5f, 0, 2}, {1.5f, 0.7f, 2}, 42);
    ed.command("sketchbuild pull");
    ed.step_frame_headless();
    m = active_mesh(ed);
    CHECK(m && m->face_count() == 6 && ed.last_op_name_for_test() == "push_pull");
    if (m) {
      const AABB b = face->world_bounds();
      std::printf("    pulled: y %.3f..%.3f (want 0..0.7)\n", b.min.y, b.max.y);
      CHECK(std::fabs(std::fabs(b.max.y - b.min.y) - 0.7f) < 0.05f);
    }
    /* A face on a wall (the review's case: its frame was left-handed and the face landed 0.7 m off): a square on
     * the wall z = 1 from (1, 0) to (2, 1), the camera turned to see it. */
    ed.command("camera 20 -25 4 1.5 0.5 1");
    ed.step_frame_headless();
    ed.command("sketchcanvas plane z 0 0 1");
    px.clear();
    const Vec3 wall[5] = {{1, 0, 1}, {2, 0, 1}, {2, 1, 1}, {1, 1, 1}, {1, 0, 1}};
    for (int e = 0; e < 4; e++)
      for (int i = (e ? 1 : 0); i <= 16; i++) {
        Vec2 p;
        ed.project_for_test(wall[e] + (wall[e + 1] - wall[e]) * ((float)i / 16.0f), p);
        px.push_back(p);
      }
    pen_stroke(ed, wobbled(px, 1.5f, 46));
    ed.command("sketchbuild face");
    ed.step_frame_headless();
    GameObject *wf = ed.active_object_for_test();
    m = active_mesh(ed);
    CHECK(wf && m && wf->name == "Face" && m->face_count() == 1);
    if (wf && m) {
      const AABB b = wf->world_bounds();
      std::printf("    the face on the wall: (%.3f, %.3f, %.3f) to (%.3f, %.3f, %.3f) (want 1,0,1 to 2,1,1)\n", b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
      CHECK(length(b.min - Vec3{1, 0, 1}) < 0.08f && length(b.max - Vec3{2, 1, 1}) < 0.08f);
    }
    /* The sweep: a circle on the ground, a smaller one up and across, and a quarter-circle path between the
     * centres on a wall through both; the camera moved to see each well (the strokes are in the scene). */
    ed.command("camera 35 -60 4 0.75 0 -3");
    ed.step_frame_headless();
    ed.command("sketchcanvas ground");
    world_circle(ed, {0, 0, -3}, {1, 0, 0}, {0, 0, 1}, 0.5f, 43);
    ed.command("sketchcanvas plane y 0 1.5 0");
    world_circle(ed, {1.5f, 1.5f, -3}, {1, 0, 0}, {0, 0, 1}, 0.3f, 44);
    ed.command("camera 0 -25 4 0.75 0.75 -3");  // (facing the wall)
    ed.step_frame_headless();
    ed.command("sketchcanvas plane z 0 0 -3");
    px.clear();
    for (int i = 0; i <= 32; i++) {  // (a quarter circle from (0,0) up to (1.5, 1.5), centred at (1.5, 0))
      const float a = 3.14159265f * (1.0f - 0.5f * (float)i / 32.0f);
      Vec2 p;
      ed.project_for_test({1.5f + 1.5f * std::cos(a), 1.5f * std::sin(a), -3.0f}, p);
      px.push_back(p);
    }
    pen_stroke(ed, wobbled(px, 1.0f, 45));
    const size_t before = ed.scene().guides.size();
    std::printf("    before the sweep: %d strokes:", (int)s.strokes.size());
    for (const SketchStroke &st : s.strokes) std::printf(" [kind %d, %d pts, canvas %d%s]", (int)st.kind, (int)st.pts.size(), st.canvas, st.closed ? ", closed" : "");
    std::printf("\n");
    ed.command("sketchbuild sweep");
    ed.step_frame_headless();
    GameObject *sw = ed.active_object_for_test();
    m = active_mesh(ed);
    CHECK(sw && m && sw->name == "Sweep");
    if (sw && m) {
      const int rings = (int)m->vert_count() / 24;
      const AABB b = sw->world_bounds();
      std::printf("    the sweep: %d rings, %d faces; (%.2f, %.2f, %.2f) to (%.2f, %.2f, %.2f)\n", rings, (int)m->face_count(), b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
      CHECK(rings >= 5 && (int)m->face_count() == 24 * (rings - 1) + 2);
      /* The first ring lies near the ground (the path leaves it upward, as the hand drew the arc's start), the last
       * stands on end near (1.5, 1.5); the rings reach the circles' radii in z. */
      CHECK(b.min.y > -0.25f && std::fabs(b.max.y - 1.8f) < 0.15f && std::fabs(b.max.x - 1.5f) < 0.15f && std::fabs(b.max.z + 2.5f) < 0.1f && std::fabs(b.min.z + 3.5f) < 0.1f);
    }
    (void)before;
  });
}

/* ------------------------------------------------------------ round 246: the drawing over the model (task 0226) */
static void tests_round246() {
  test("a picture-plane layer remembers the camera it was drawn in and fades as the view turns away; sketch view goes back; it saves; corrections on a scene canvas are true arcs and circles in metres", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("camera 35 -25 6");
    ed.command("sketch on");
    ed.step_frame_headless();
    pen_stroke(ed, wobbled(line_pts({100, 100}, {300, 110}, 20), 2.0f, 51));
    const Sketch &s = ed.sketch_for_test();
    CHECK(s.layers.size() == 1 && s.layers[0].has_view && std::fabs(s.layers[0].view_yaw - 35.0f) < 1e-4f && std::fabs(s.layers[0].view_pitch + 25.0f) < 1e-4f);
    CHECK(std::fabs(ed.sketch_layer_fade_for_test(0) - 1.0f) < 1e-5f);
    ed.command("camera 50 -25 6");
    ed.step_frame_headless();
    const float at15 = ed.sketch_layer_fade_for_test(0);
    ed.command("camera 75 -25 6");
    ed.step_frame_headless();
    const float at40 = ed.sketch_layer_fade_for_test(0);
    std::printf("    the layer's fade: 15 degrees away %.2f, 40 degrees away %.2f\n", at15, at40);
    CHECK(at15 > 0.3f && at15 < 0.8f && at40 == 0.0f);
    /* Back to the layer's view: the camera animates there. */
    ed.command("sketch view");
    for (int i = 0; i < 300 && ed.scene_camera_for_test().animating; i++) ed.step_frame_headless();
    CHECK(!ed.scene_camera_for_test().animating);
    std::printf("    after sketch view: yaw %.2f pitch %.2f\n", ed.scene_camera_for_test().yaw, ed.scene_camera_for_test().pitch);
    CHECK(std::fabs(ed.scene_camera_for_test().yaw - 35.0f) < 0.5f && std::fabs(ed.scene_camera_for_test().pitch + 25.0f) < 0.5f);
    const std::string text = save_scene_text(ed.scene());
    Scene back;
    std::string err;
    CHECK(load_scene_text(text, back, err) && back.sketch.layers.size() == 1 && back.sketch.layers[0].has_view && std::fabs(back.sketch.layers[0].view_yaw - 35.0f) < 1e-4f);
    /* Corrections in the plane: a half circle of radius 1 m on the ground round (1, 0, 1) is an Arc of radius 1 in
     * metres, a full circle of radius 0.5 an Ellipse with both radii 0.5. */
    ed.command("camera 35 -50 5 1 0 1");
    ed.step_frame_headless();
    ed.command("sketchcanvas ground");
    std::vector<Vec2> px;
    for (int i = 0; i <= 40; i++) {
      const float a = 3.14159265f * (float)i / 40.0f;
      Vec2 p;
      ed.project_for_test({1.0f + std::cos(a), 0.0f, 1.0f + std::sin(a)}, p);
      px.push_back(p);
    }
    pen_stroke(ed, wobbled(px, 1.5f, 52));
    std::printf("    after the half circle: %d strokes:", (int)s.strokes.size());
    for (const SketchStroke &st : s.strokes) std::printf(" [kind %d, %d pts, canvas %d]", (int)st.kind, (int)st.pts.size(), st.canvas);
    std::printf("; drawn from (%.0f, %.0f) to (%.0f, %.0f), camera yaw %.1f%s\n", px.front().x, px.front().y, px.back().x, px.back().y, ed.scene_camera_for_test().yaw, ed.scene_camera_for_test().animating ? " (animating)" : "");
    CHECK(s.strokes.size() == 2);
    if (s.strokes.size() == 2) {
      const SketchStroke &st = s.strokes[1];
      std::printf("    the half circle on the ground: kind %d, %d points, centre (%.3f, %.3f) m, radius %.3f m\n", (int)st.kind, (int)st.pts.size(), st.center.x, st.center.y, st.rx);
      CHECK(st.canvas == 1 && st.kind == StrokeKind::Arc && std::fabs(st.rx - 1.0f) < 0.03f && std::fabs(st.center.x - 1.0f) < 0.03f && std::fabs(st.center.y - 1.0f) < 0.03f);
    }
    px.clear();
    for (int i = 0; i <= 64; i++) {
      const float a = 2.0f * 3.14159265f * (float)i / 64.0f;
      Vec2 p;
      ed.project_for_test({1.0f + 0.5f * std::cos(a), 0.0f, 2.5f + 0.5f * std::sin(a)}, p);
      px.push_back(p);
    }
    pen_stroke(ed, wobbled(px, 1.0f, 53));
    CHECK(s.strokes.size() == 3);
    if (s.strokes.size() == 3) {
      const SketchStroke &st = s.strokes[2];
      std::printf("    the circle on the ground: kind %d, %d points, radii %.3f x %.3f m at (%.3f, %.3f)\n", (int)st.kind, (int)st.pts.size(), st.rx, st.ry, st.center.x, st.center.y);
      CHECK(st.kind == StrokeKind::Ellipse && st.closed && std::fabs(st.rx - 0.5f) < 0.02f && std::fabs(st.ry - 0.5f) < 0.02f && std::fabs(st.center.y - 2.5f) < 0.03f);
    }
  });

  test("a stroke over the model projected onto the face under it, traced into a cut across the face and into a curve; the model's edges overlay; the ruler from an edge and the ellipse guide from a circular face", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("create Cube");
    ed.command("camera 30 -35 4");
    ed.command("sketch on");
    ed.step_frame_headless();
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    /* The cube's face under the view's middle: a stroke across it on the picture plane, then projected. */
    pen_stroke(ed, wobbled(line_pts({r.w * 0.5f - 40.0f, r.h * 0.5f + 6.0f}, {r.w * 0.5f + 40.0f, r.h * 0.5f - 6.0f}, 20), 1.0f, 61));
    const Sketch &s = ed.sketch_for_test();
    CHECK(s.strokes.size() == 1 && s.strokes[0].canvas == 0);
    ed.command("sketchproject");
    ed.step_frame_headless();
    CHECK(s.strokes.size() == 1 && s.strokes[0].canvas != 0 && s.canvases.size() == 1);
    GameObject *cube = ed.scene().find_by_name("Cube");
    if (s.canvases.size() == 1 && cube) {
      const SketchCanvas &c = s.canvases[0];
      std::printf("    projected onto %s (object %llu, face %d)\n", c.name.c_str(), (unsigned long long)c.object, c.face);
      CHECK(c.object == cube->id && c.face >= 0 && c.name.find("Cube face") == 0);
      /* The stroke's points lie on the face's plane, within the face's reach of its centre. */
      const Vec3 w = c.origin + c.u * s.strokes[0].pts[0].x + c.v * s.strokes[0].pts[0].y;
      std::printf("    the first point at (%.2f, %.2f, %.2f), the face's centre (%.2f, %.2f, %.2f)\n", w.x, w.y, w.z, c.origin.x, c.origin.y, c.origin.z);
      CHECK(length(w - c.origin) < 1.0f);  // (the stroke runs past the face's edge: the plane goes on)
    }
    /* Traced into a cut: the face is split in two. */
    const MeshFilter *mf = cube ? cube->get<MeshFilter>() : nullptr;
    const size_t faces_before = mf && mf->mesh ? mf->mesh->face_count() : 0;
    ed.command("sketchtrace edge");
    ed.step_frame_headless();
    mf = cube ? cube->get<MeshFilter>() : nullptr;
    std::printf("    the cut: %zu faces -> %zu\n", faces_before, mf && mf->mesh ? mf->mesh->face_count() : 0);
    CHECK(faces_before == 6 && mf && mf->mesh && mf->mesh->face_count() == 7);
    ed.command("undo");
    ed.step_frame_headless();
    /* A square drawn on the face's canvas (four lines meeting end to end, the review's case) is imprinted as a face
     * inside the cube's face: 6 faces to 7, the inner one selected. */
    cube = ed.scene().find_by_name("Cube");
    const Sketch &s2 = ed.sketch_for_test();  // (the undo swapped the scene)
    CHECK(cube && s2.canvases.size() == 1);
    if (cube && s2.canvases.size() == 1) {
      const SketchCanvas c = s2.canvases[0];
      const MeshFilter *bmf = cube->get<MeshFilter>();
      std::printf("    before the square: %zu faces, %d strokes\n", bmf && bmf->mesh ? bmf->mesh->face_count() : 0, (int)s2.strokes.size());
      ed.command("sketchcanvas 1");
      std::vector<Vec2> sq;
      const Vec2 corner[5] = {{-0.35f, -0.35f}, {0.35f, -0.35f}, {0.35f, 0.35f}, {-0.35f, 0.35f}, {-0.35f, -0.35f}};
      for (int e = 0; e < 4; e++)
        for (int i = (e ? 1 : 0); i <= 12; i++) {
          const Vec2 uv = corner[e] + (corner[e + 1] - corner[e]) * ((float)i / 12.0f);
          Vec2 p;
          ed.project_for_test(c.origin + c.u * uv.x + c.v * uv.y, p);
          sq.push_back(p);
        }
      pen_stroke(ed, wobbled(sq, 1.0f, 62));
      std::printf("    the square on the face: %d strokes:", (int)s2.strokes.size() - 1);
      for (size_t k = 1; k < s2.strokes.size(); k++) std::printf(" [kind %d, %d pts, canvas %d%s]", (int)s2.strokes[k].kind, (int)s2.strokes[k].pts.size(), s2.strokes[k].canvas, s2.strokes[k].closed ? ", closed" : "");
      std::printf("\n");
      ed.command("sketchtrace edge");
      ed.step_frame_headless();
      cube = ed.scene().find_by_name("Cube");
      const MeshFilter *cmf = cube ? cube->get<MeshFilter>() : nullptr;
      int selected = 0, corners = 0;
      for (size_t f = 0; f < ed.face_sel_for_test().size(); f++)
        if (ed.face_sel_for_test()[f]) selected++, corners = cmf && cmf->mesh && f < cmf->mesh->face_count() ? (int)cmf->mesh->face_size(f) : 0;
      std::printf("    imprinted: %zu faces, %d selected with %d corners\n", cmf && cmf->mesh ? cmf->mesh->face_count() : 0, selected, corners);
      CHECK(cmf && cmf->mesh && cmf->mesh->face_count() >= 7 && selected == 1 && corners == 4);
      ed.command("undo");  // (the imprint)
      ed.step_frame_headless();
      ed.command("undo");  // (the square's strokes)
      ed.step_frame_headless();
      ed.command("sketchcanvas view");
    }
    /* Traced into a curve: a Poly curve through the projected stroke's points. */
    CHECK(ed.sketch_for_test().strokes.size() == 1);
    ed.command("sketchtrace curve");
    ed.step_frame_headless();
    GameObject *traced = ed.scene().find_by_name("Traced Curve");
    const Curve *cv = traced ? traced->get<Curve>() : nullptr;
    CHECK(cv && cv->type == 2 && cv->points.size() == ed.sketch_for_test().strokes[0].pts.size());
    /* The overlay draws when the tool is on and a mesh is selected (no crash, a frame); the ruler from the cube's
     * edge under a point near the top edge; the ellipse guide from a cylinder's cap. */
    ed.command("select Cube");
    ed.step_frame_headless();
    cube = ed.scene().find_by_name("Cube");  // (the undo swapped the scene: the old pointer is another scene's)
    CHECK(cube);
    if (!cube) return;
    /* The cube's edge nearest the view's middle, as the mesh has it. */
    Vec2 e0, e1;
    {
      const Mesh &cm = *cube->get<MeshFilter>()->mesh;
      const Mat4 &cw = cube->world_matrix();
      float best = 1e30f;
      for (const auto &e : cm.edge_cache()) {  // (a long one near the middle, not one seen end-on)
        Vec2 a, b;
        ed.project_for_test(cw.point(cm.positions[e.first]), a);
        ed.project_for_test(cw.point(cm.positions[e.second]), b);
        const float d = length((a + b) * 0.5f - Vec2{r.w * 0.5f, r.h * 0.5f}) - length(b - a);
        if (d < best) best = d, e0 = a, e1 = b;
      }
    }
    const Vec2 third = e0 + (e1 - e0) * (1.0f / 3.0f);
    ed.command(strprintf("sketchguide ruler edge %d %d", (int)third.x + 2, (int)third.y + 2));
    CHECK(ed.sketch_guide_kind_for_test() == 1);
    {
      const float h = (float)r.h;
      const Vec2 a = ed.sketch_ruler_for_test(0) * h, b = ed.sketch_ruler_for_test(1) * h;
      std::printf("    the ruler: (%.0f, %.0f) - (%.0f, %.0f) px; the edge (%.0f, %.0f) - (%.0f, %.0f)\n", a.x, a.y, b.x, b.y, e0.x, e0.y, e1.x, e1.y);
      const bool same = (length(a - e0) < 2.0f && length(b - e1) < 2.0f) || (length(a - e1) < 2.0f && length(b - e0) < 2.0f);
      CHECK(same);
    }
    ed.command("create Cylinder");
    ed.command("camera 0 -89 4 0 0 0");
    ed.step_frame_headless();
    ed.step_frame_headless();
    ed.command("sketchguide ellipse face");
    std::printf("    the ellipse guide from the cylinder's cap: kind %d, rx %.3f view heights\n", ed.sketch_guide_kind_for_test(), ed.sketch_ellipse_rx_for_test());
    CHECK(ed.sketch_guide_kind_for_test() == 2 && ed.sketch_ellipse_rx_for_test() > 0.1f);
  });
}

/* ------------------------------------------------------------ round 247: lifting a scaffold - the spike (task 0227) */
#include "../src/research/sketch_lift.h"
static void tests_round247() {
  test("the lift: a box-and-cylinder scaffold drawn in 3-point perspective, its ends wobbled a pixel, lifts to within 10 % of the true depths (the gate), through the solver and through the editor", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("camera 35 -25 6 0.5 0.4 0.5");
    ed.command("sketch on");
    ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    /* The scaffold: a box 1 x 0.8 x 1.2 at the origin (12 edges), a line along X from its corner to a cylinder's
     * base centre at (2, 0, 0), the cylinder's axis up 1 m, its two silhouette lines along Y at x = 1.6 and 2.4,
     * and the base's and top's lines along X between them. Every line along a world axis. */
    struct L {
      Vec3 a, b;
      int axis;
    };
    std::vector<L> truth;
    const float X = 1.0f, Y = 0.8f, Z = 1.2f;
    for (int y = 0; y < 2; y++)
      for (int z = 0; z < 2; z++) truth.push_back({{0, y * Y, z * Z}, {X, y * Y, z * Z}, 0});
    for (int x = 0; x < 2; x++)
      for (int z = 0; z < 2; z++) truth.push_back({{x * X, 0, z * Z}, {x * X, Y, z * Z}, 1});
    for (int x = 0; x < 2; x++)
      for (int y = 0; y < 2; y++) truth.push_back({{x * X, y * Y, 0}, {x * X, y * Y, Z}, 2});
    truth.push_back({{X, 0, 0}, {1.6f, 0, 0}, 0});  // (the ground line ties the cylinder to the box)
    truth.push_back({{1.6f, 0, 0}, {2, 0, 0}, 0});
    truth.push_back({{2, 0, 0}, {2.4f, 0, 0}, 0});
    truth.push_back({{2, 0, 0}, {2, 1, 0}, 1});
    truth.push_back({{1.6f, 0, 0}, {1.6f, 1, 0}, 1});
    truth.push_back({{2.4f, 0, 0}, {2.4f, 1, 0}, 1});
    truth.push_back({{1.6f, 1, 0}, {2.4f, 1, 0}, 0});
    /* On the view, the ends wobbled a pixel. */
    std::vector<research::LiftLine> lines;
    uint32_t seed = 77u;
    auto wob = [&] {
      seed = seed * 1664525u + 1013904223u;
      return ((float)(seed >> 8) / 16777216.0f * 2.0f - 1.0f);
    };
    const Vec3 cam_pos = ed.scene_camera_for_test().position();
    for (const L &l : truth) {
      research::LiftLine ll;
      CHECK(ed.project_for_test(l.a, ll.a) && ed.project_for_test(l.b, ll.b));
      ll.a += Vec2{wob(), wob()}, ll.b += Vec2{wob(), wob()};
      ll.axis = l.axis;
      lines.push_back(ll);
    }
    /* The solver: the gauge is the junction nearest the view's middle at its true depth. */
    research::LiftResult res;
    auto ray = [&](Vec2 px) { return ed.screen_ray_for_test(px); };
    const Vec2 middle{r.w * 0.5f, r.h * 0.5f};
    int nearest = -1;
    float best = 1e30f;
    std::vector<Vec3> truth_points;
    for (const L &l : truth) truth_points.push_back(l.a), truth_points.push_back(l.b);
    for (size_t i = 0; i < truth_points.size(); i++) {
      Vec2 p;
      ed.project_for_test(truth_points[i], p);
      if (length(p - middle) < best) best = length(p - middle), nearest = (int)i;
    }
    Vec2 anchor_px;
    ed.project_for_test(truth_points[(size_t)nearest], anchor_px);
    const float anchor_depth = length(truth_points[(size_t)nearest] - ray(anchor_px).origin);  // (the ray starts on the near plane)
    CHECK(research::lift_scaffold(lines, ray, 6.0f, anchor_px, anchor_depth, res));
    CHECK(res.junctions.size() == 8 + 6 && res.determined == (int)res.junctions.size() && res.behind == 0);
    /* The review's case: two parts tied only by a free line (no axis) are each gauged, not left to collapse. */
    {
      std::vector<research::LiftLine> two = lines;
      research::LiftLine brace;
      ed.project_for_test({0, Y, 0}, brace.a);
      ed.project_for_test({3.5f, 0.3f, 2.0f}, brace.b);
      brace.axis = -1;
      two.push_back(brace);
      for (int k = 0; k < 3; k++) {  // (a second box's corner lines, 3.5 m over)
        research::LiftLine l;
        const Vec3 o{3.5f, 0.3f, 2.0f};
        const Vec3 e = k == 0 ? Vec3{1, 0, 0} : k == 1 ? Vec3{0, 1, 0} : Vec3{0, 0, 1};
        ed.project_for_test(o, l.a), ed.project_for_test(o + e * 0.7f, l.b);
        l.axis = k;
        two.push_back(l);
      }
      research::LiftResult r2;
      CHECK(research::lift_scaffold(two, ray, 6.0f, anchor_px, anchor_depth, r2) && r2.behind == 0);
      const float depth = length(r2.b[two.size() - 1] - ray(brace.b).origin);
      std::printf("    a second part over a free brace: its corner at depth %.2f (the gauge %.2f; the near plane would be 0)\n", depth, anchor_depth);
      CHECK(depth > 0.5f * anchor_depth);
    }
    float worst = 0.0f;
    for (size_t i = 0; i < lines.size(); i++) {
      const float da = length(res.a[i] - cam_pos), ta = length(truth[i].a - cam_pos), db = length(res.b[i] - cam_pos), tb = length(truth[i].b - cam_pos);
      worst = std::max(worst, std::max(std::fabs(da - ta) / ta, std::fabs(db - tb) / tb));
      if (i < 4 || std::fabs(da - ta) / ta > 0.1f || std::fabs(db - tb) / tb > 0.1f)
        std::printf("    line %d: a (%.2f, %.2f, %.2f) want (%.2f, %.2f, %.2f), depth %.2f want %.2f; b depth %.2f want %.2f\n", (int)i, res.a[i].x, res.a[i].y, res.a[i].z, truth[i].a.x, truth[i].a.y, truth[i].a.z, da, ta, db, tb);
    }
    std::printf("    the camera at (%.2f, %.2f, %.2f); the anchor junction's ray origin (%.2f, %.2f, %.2f), the anchor depth %.2f\n", cam_pos.x, cam_pos.y, cam_pos.z, ray(anchor_px).origin.x, ray(anchor_px).origin.y, ray(anchor_px).origin.z, anchor_depth);
    std::printf("    the solver: %d junctions, residual %.4f m, the worst depth %.1f %% off (the gate: 10 %%)\n", (int)res.junctions.size(), res.rms, worst * 100.0f);
    CHECK(worst < 0.10f);
    /* Through the editor: the lines as picture-plane strokes (sketchstroke, the perspective guide labelling them by
     * the vanishing points), lifted to a Scaffold wire object. */
    ed.command("sketchguide perspective 3");
    ed.step_frame_headless();
    for (const research::LiftLine &l : lines) ed.command(strprintf("sketchstroke %g %g %g %g", l.a.x, l.a.y, l.b.x, l.b.y));
    CHECK(ed.sketch_for_test().strokes.size() == lines.size());
    ed.command("sketchlift");
    ed.step_frame_headless();
    GameObject *sc = ed.active_object_for_test();
    const MeshFilter *mf = sc ? sc->get<MeshFilter>() : nullptr;
    CHECK(sc && mf && mf->mesh && sc->name == "Scaffold" && mf->mesh->vert_count() == 14 && mf->mesh->loose_edges.size() == lines.size());
    if (sc && mf && mf->mesh) {
      /* The gauge in the editor is the camera's pivot distance, so the scaffold's scale is its own: the box's edge
       * ratios and right angles tell whether the shape lifted. */
      /* The editor's own result: lines 0 (X at the origin), 4 (Y at the origin) and 8 (Z at the origin). */
      const research::LiftResult &er = ed.last_lift_for_test();
      CHECK(er.a.size() == lines.size() && er.behind == 0 && er.determined == (int)er.junctions.size());
      Vec3 ex, ey, ez;
      float lx = 0, ly = 0, lz = 0;
      for (int li : {0, 4, 8}) {
        const Vec3 a = er.a[(size_t)li], b = er.b[(size_t)li];
        const Vec3 d = b - a;
        if (li == 0) ex = normalize(d), lx = length(d);
        if (li == 4) ey = normalize(d), ly = length(d);
        if (li == 8) ez = normalize(d), lz = length(d);
      }
      std::printf("    the editor's scaffold: edges %.3f / %.3f / %.3f (ratios want 1 : 0.8 : 1.2), angles %.1f %.1f %.1f degrees\n", lx, ly, lz,
                  std::acos(std::fabs(dot(ex, ey))) * 180.0f / 3.14159265f, std::acos(std::fabs(dot(ey, ez))) * 180.0f / 3.14159265f, std::acos(std::fabs(dot(ex, ez))) * 180.0f / 3.14159265f);
      CHECK(std::fabs(ly / lx - 0.8f) < 0.08f && std::fabs(lz / lx - 1.2f) < 0.12f);
      CHECK(std::fabs(dot(ex, ey)) < 0.1f && std::fabs(dot(ey, ez)) < 0.1f && std::fabs(dot(ex, ez)) < 0.1f);
    }
  });
}

/* ----------------------------------------------- round 248: the manual, the Learn lesson, the check list (task 0228) */
static void tests_round248() {
  test("the Drawing in Perspective lesson's try-its run: the box, the cylinder and the cone come out of their commands; sketchline and sketchcircle", [] {
    std::vector<std::string> tryits;
    for (int i = 0; i < lesson_count(); i++) {
      if (std::string(lesson(i).title) != "Drawing in Perspective") continue;
      std::istringstream is(lesson(i).body);
      std::string line;
      while (std::getline(is, line))
        if (line.rfind("! cmd:", 0) == 0) tryits.push_back(line.substr(6, line.find(" | ") - 6));
    }
    std::printf("    %d try-its\n", (int)tryits.size());
    CHECK(tryits.size() >= 10);
    Editor ed;
    ed.init_headless(1200, 800);
    auto run = [&](const std::string &cmds) {
      size_t a = 0;
      while (a <= cmds.size()) {
        const size_t e = cmds.find(';', a);
        std::string c = cmds.substr(a, e == std::string::npos ? std::string::npos : e - a);
        while (!c.empty() && c.front() == ' ') c.erase(c.begin());
        while (!c.empty() && c.back() == ' ') c.pop_back();
        if (!c.empty()) ed.command(c);
        if (e == std::string::npos) break;
        a = e + 1;
      }
      ed.step_frame_headless();
    };
    for (const std::string &t : tryits) run(t);
    ed.step_frame_headless();
    /* (The sample scene has a Cylinder of its own: the built one is the last so named.) */
    const GameObject *box = ed.scene().find_by_name("Box"), *cyl = nullptr, *cone = ed.scene().find_by_name("Cone");
    ed.scene().for_each([&](GameObject &g) {
      if (g.name == "Cylinder") cyl = &g;
    });
    CHECK(box && cyl && cone);
    if (box) {
      const AABB b = box->world_bounds();
      std::printf("    the try-it box: (%.2f, %.2f, %.2f) to (%.2f, %.2f, %.2f)\n", b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
      CHECK(length(b.min) < 1e-3f && length(b.max - Vec3{1.5f, 0.8f, 1.0f}) < 1e-3f);
    }
    if (cyl) {
      const AABB b = cyl->world_bounds();
      std::printf("    the try-it cylinder: (%.3f, %.3f, %.3f) to (%.3f, %.3f, %.3f)\n", b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z);
      CHECK(std::fabs(b.min.x - 2.0f) < 1e-3f && std::fabs(b.max.x - 3.0f) < 1e-3f && std::fabs(b.max.y - 1.0f) < 1e-3f);
    }
    if (cone) CHECK(std::fabs(cone->world_bounds().max.y - 1.2f) < 1e-3f);
    /* sketchline needs a scene canvas; its line along an axis is a construction line. */
    ed.command("sketchcanvas view");
    const size_t guides = ed.scene().guides.size();
    ed.command("sketchline 0 0 0 1 0 0");
    CHECK(ed.scene().guides.size() == guides);
    ed.command("sketchcanvas ground");
    ed.command("sketchline 0 0 5 2 0 5");
    CHECK(ed.scene().guides.size() == guides + 1);
  });
}

/* Task 0233 (ADR 0071): the sketch tool in a view - the Game view, the Draw tab, keyboard navigation, the guide per
 * view, Place in 3D. */
static void tests_round253() {
  using platform::EventType;
  auto step = [](Editor &ed, std::vector<platform::Event> events = {}) {
    ed.set_clock_for_test(ed.clock_for_test() + 0.02);
    ed.step_frame_headless(events);
  };
  auto key = [](EventType t, int k, int mods = 0) {
    platform::Event e;
    e.type = t, e.key = k, e.mods = mods;
    return e;
  };

  test("game view: a pen stroke over the Game view is the game camera's (its layer remembers that camera, not the Scene view's), a stroke begun there goes on while the Scene view draws, and the guide's points there are the game camera's", [&] {
    Editor ed;
    ed.init_headless(1600, 1000);
    ed.set_clock_for_test(100.0);
    ed.command("layout 2 by 3");  // (the Scene view and the Game view both show)
    step(ed);
    ed.command("sketch on");
    ed.command("sketch clear");
    const Recti g = ed.game_rect_for_test(), s = ed.scene_rect_for_test();
    CHECK(g.w > 100 && s.w > 100);
    const int x0 = g.x + g.w / 3, y0 = g.y + g.h / 2;
    step(ed, {pen_ev(EventType::MouseMove, x0, y0)});
    step(ed, {pen_ev(EventType::MouseDown, x0, y0)});
    for (int i = 1; i <= 10; i++) {
      step(ed, {pen_ev(EventType::MouseMove, x0 + 20 * i, y0 + 3 * i)});
      CHECK(ed.sketch_for_test().strokes.empty());  // (the Scene view's sketch_update, run first each frame, leaves it)
    }
    step(ed, {pen_ev(EventType::MouseUp, x0 + 200, y0 + 30)});
    step(ed);
    const Sketch &sk = ed.sketch_for_test();
    std::printf("    strokes %zu; the layer's view yaw %.1f (the Scene camera's %.1f)\n", sk.strokes.size(), sk.layers.empty() ? 0.0f : sk.layers[0].view_yaw,
                ed.scene_camera_for_test().yaw);
    CHECK(sk.strokes.size() == 1 && !sk.layers.empty() && sk.layers[0].has_view && std::fabs(sk.layers[0].view_yaw - ed.scene_camera_for_test().yaw) > 1.0f);
    /* While Play runs (or is paused) the Game view takes no stroke: its edits would go on Stop. */
    ed.command("play");
    step(ed);
    step(ed, {pen_ev(EventType::MouseMove, x0, y0 + 100)});
    step(ed, {pen_ev(EventType::MouseDown, x0, y0 + 100)});
    step(ed, {pen_ev(EventType::MouseMove, x0 + 100, y0 + 100)});
    step(ed, {pen_ev(EventType::MouseUp, x0 + 100, y0 + 100)});
    step(ed);
    CHECK(ed.sketch_for_test().strokes.size() == 1);
    ed.command("stop");
    step(ed);
    ed.command("sketch on");
    /* The 3-point guide over the Game view follows the game camera: its points move with the camera. */
    ed.command("sketchguide perspective 3");
    ed.command("sketchguide follow on");
    const Vec2 vp_console = ed.sketch_for_test().vp[1];
    step(ed, {pen_ev(EventType::MouseMove, g.x + g.w / 2, g.y + g.h / 2)});
    step(ed);
    auto bound = [&](const char *where) {
      const SceneCamera vc = ed.sketch_view_cam_for_test();
      std::printf("    %s: bound kind %d, guide view %d, flat %d; camera yaw %.1f pitch %.1f fov %.1f dist %.2f ortho %d; vp1 (%.2f, %.2f)\n", where,
                  ed.sketch_view_kind_for_test(), ed.sketch_guide_view_for_test(), ed.sketch_flat_for_test(), vc.yaw, vc.pitch, vc.fov, vc.distance, vc.ortho,
                  ed.sketch_for_test().vp[1].x, ed.sketch_for_test().vp[1].y);
    };
    std::printf("    after the console: vp1 (%.2f, %.2f)\n", vp_console.x, vp_console.y);
    bound("over the Game view");
    const Vec2 vp_game = ed.sketch_for_test().vp[1];  // (the Z axis: a level game camera has the X and Y axes parallel to its picture plane, no point)
    step(ed, {pen_ev(EventType::MouseMove, s.x + s.w / 2, s.y + s.h / 2)});
    step(ed);
    bound("over the Scene view");
    const Vec2 vp_scene = ed.sketch_for_test().vp[1];
    std::printf("    vanishing point 1 (the Z axis) over the Game view (%.2f, %.2f), over the Scene view (%.2f, %.2f)\n", vp_game.x, vp_game.y, vp_scene.x, vp_scene.y);
    CHECK(length(vp_game - vp_scene) > 0.01f);
    ed.command("sketch off");
  });

  test("keyboard navigation: with the sketch tool on, Right held over the Scene view turns the camera with no button down and switches no tool; Shift+Up pans; W dollies in; the keys are the tools' again when the tool is off", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed);
    const Recti s = ed.scene_rect_for_test();
    step(ed, {pen_ev(EventType::MouseMove, s.x + s.w / 2, s.y + s.h / 2)});
    const int tool0 = ed.tool_for_test();
    const float yaw0 = ed.scene_camera_for_test().yaw, dist0 = ed.scene_camera_for_test().distance;
    const Vec3 pivot0 = ed.scene_camera_for_test().pivot;
    ed.command("sketch on");
    step(ed, {key(EventType::KeyDown, platform::KEY_RIGHT)});
    for (int i = 0; i < 25; i++) step(ed);
    step(ed, {key(EventType::KeyUp, platform::KEY_RIGHT)});
    const float yaw1 = ed.scene_camera_for_test().yaw;
    std::printf("    yaw %.1f -> %.1f after half a second of Right\n", yaw0, yaw1);
    CHECK(yaw1 > yaw0 + 20.0f && ed.tool_for_test() == tool0);
    step(ed, {key(EventType::KeyDown, platform::KEY_UP, platform::MOD_SHIFT)});
    for (int i = 0; i < 10; i++) step(ed);
    step(ed, {key(EventType::KeyUp, platform::KEY_UP, platform::MOD_SHIFT)});
    CHECK(length(ed.scene_camera_for_test().pivot - pivot0) > 0.05f);
    step(ed, {key(EventType::KeyDown, platform::KEY_W)});
    for (int i = 0; i < 10; i++) step(ed);
    step(ed, {key(EventType::KeyUp, platform::KEY_W)});
    CHECK(ed.scene_camera_for_test().distance < dist0 * 0.9f && ed.tool_for_test() == tool0);  // (W didn't switch to the Move tool)
    /* Ctrl+D is the shortcuts' (Duplicate), not a dolly; a key held while a stroke is under way moves nothing. */
    ed.command("create Cube");
    step(ed);
    const size_t objects = ed.scene().object_count();
    const float dist1 = ed.scene_camera_for_test().distance;
    step(ed, {key(EventType::KeyDown, platform::KEY_D, platform::MOD_CTRL)});
    step(ed, {key(EventType::KeyUp, platform::KEY_D, platform::MOD_CTRL)});
    CHECK(ed.scene().object_count() == objects + 1 && std::fabs(ed.scene_camera_for_test().distance - dist1) < 1e-5f);
    const float yaw_s = ed.scene_camera_for_test().yaw;
    step(ed, {pen_ev(EventType::MouseDown, s.x + s.w / 2, s.y + s.h / 2)});
    step(ed, {key(EventType::KeyDown, platform::KEY_RIGHT)});
    for (int i = 1; i <= 10; i++) step(ed, {pen_ev(EventType::MouseMove, s.x + s.w / 2 + 8 * i, s.y + s.h / 2)});
    step(ed, {key(EventType::KeyUp, platform::KEY_RIGHT)});
    step(ed, {pen_ev(EventType::MouseUp, s.x + s.w / 2 + 80, s.y + s.h / 2)});
    CHECK(std::fabs(ed.scene_camera_for_test().yaw - yaw_s) < 1e-5f);
    ed.command("sketch off");
    const float yaw2 = ed.scene_camera_for_test().yaw;
    step(ed, {key(EventType::KeyDown, platform::KEY_RIGHT)});
    for (int i = 0; i < 10; i++) step(ed);
    step(ed, {key(EventType::KeyUp, platform::KEY_RIGHT)});
    CHECK(std::fabs(ed.scene_camera_for_test().yaw - yaw2) < 1e-4f);
  });

  test("place in 3D: a stroke over a cube lands on a depth canvas at the cube's depth and projects back onto its pixels after the camera turns; over nothing, at the pivot's depth; flat strokes stay on the picture plane", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed);
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch place 3d");
    CHECK(ed.sketch_place3d_for_test());
    const Recti s = ed.scene_rect_for_test();
    /* The sample scene's Cube sits near the origin: the view's middle looks at it (the depth there is the cube's). */
    const int cx = s.x + s.w / 2, cy = s.y + s.h / 2;
    const float depth_px = ed.scene_depth_for_test(cx, cy);
    std::vector<Vec2> pts;
    for (int i = 0; i <= 10; i++) pts.push_back({(float)(s.w / 2 - 30 + 6 * i), (float)(s.h / 2 + 2 * i)});
    pen_stroke(ed, pts);
    const Sketch &sk = ed.sketch_for_test();
    CHECK(sk.strokes.size() >= 1 && sk.strokes[0].canvas != 0);
    const SketchCanvas *dc = sk.strokes.empty() ? nullptr : sk.canvas_at(sk.strokes[0].canvas);
    CHECK(dc && dc->kind == 2);
    if (!dc) return;
    const SceneCamera &cam = ed.scene_camera_for_test();
    const float d = dot(dc->origin - cam.position(), cam.forward());
    std::printf("    the depth canvas %.3f m away (the pivot %.3f, the depth plane under the pen %s)\n", d, cam.distance, depth_px < 1.0f ? "a surface" : "nothing");
    CHECK(d > 0.1f && (depth_px >= 1.0f ? std::fabs(d - cam.distance) < 1e-3f : d < cam.distance));
    /* The stroke's first point projects back onto the pen's first pixel (within two pixels: the correction straightens). */
    {
      const SketchStroke &first = sk.strokes[0];
      Vec2 px;
      CHECK(ed.sketch_stroke_px_for_test(first, first.pts.front(), px) && std::fabs(px.x - (s.x + pts.front().x)) < 3.0f && std::fabs(px.y - (s.y + pts.front().y)) < 3.0f);
    }
    /* Over nothing (the view's top left corner looks at the sky): the pivot's depth; the depth canvas can be built from. */
    const size_t strokes_before = ed.sketch_for_test().strokes.size();
    pen_stroke(ed, {{20, 20}, {60, 22}, {100, 24}, {140, 26}});
    const Sketch &sk2 = ed.sketch_for_test();
    CHECK(sk2.strokes.size() == strokes_before + 1);
    const SketchCanvas *dc2 = sk2.canvas_at(sk2.strokes.back().canvas);
    const SceneCamera &cam2 = ed.scene_camera_for_test();
    CHECK(dc2 && dc2->kind == 2 && std::fabs(dot(dc2->origin - cam2.position(), cam2.forward()) - cam2.distance) < 1e-3f);
    /* The camera turned 40 degrees: the strokes keep their places (their canvases don't move) and still project. */
    ed.command(strprintf("camera %g %g %g", cam2.yaw + 40.0f, cam2.pitch, cam2.distance));
    step(ed);
    Vec2 px_after;
    CHECK(ed.sketch_stroke_px_for_test(ed.sketch_for_test().strokes[0], ed.sketch_for_test().strokes[0].pts.front(), px_after));
    /* The stroke's first point projects (it is a 3D point on its canvas, not a picture-plane one). */
    Vec2 px0;
    const SketchStroke &st = ed.sketch_for_test().strokes[0];
    CHECK(ed.sketch_stroke_px_for_test(st, st.pts.front(), px0));
    /* Flat: a stroke stays on the picture plane (canvas 0). */
    ed.command("sketch place flat");
    pen_stroke(ed, {{100, 100}, {200, 110}, {300, 120}});
    CHECK(!ed.sketch_place3d_for_test() && ed.sketch_for_test().strokes.back().canvas == 0);
    ed.command("sketchcanvas list");  // (the depth canvas isn't listed: no crash, nothing to check but the log)
    /* Erasing the strokes takes their depth canvases with them. */
    ed.command("sketch clear");
    size_t depth_left = 0;
    for (const SketchCanvas &c : ed.sketch_for_test().canvases) depth_left += c.kind == 2 ? 1 : 0;
    CHECK(depth_left == 0);
    ed.command("sketch off");
  });

  test("the Draw tab: it shows in the Reference & Planning and Blocking Out layouts and in a Drawing layout, draws the scene from the Scene camera (or the Game camera with draw source game), starts the sketch tool with Place in 3D, and takes a pen stroke in its own view", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed);
    ed.command("layout Reference & Planning");
    step(ed);
    CHECK(ed.dock_leaf_rect_for_test(WindowKind::Draw).w > 0);
    ed.command("layout Blocking Out");
    step(ed);
    CHECK(ed.dock_leaf_rect_for_test(WindowKind::Draw).w > 0);
    ed.command("layout Drawing");
    step(ed);
    ed.command("window Draw");
    step(ed);
    step(ed);
    const Recti d = ed.window_rect_for_test(WindowKind::Draw);
    CHECK(d.w > 200 && d.h > 200 && ed.sketch_active_for_test() && ed.sketch_place3d_for_test());
    ed.command("sketch clear");
    const int x0 = d.x + d.w / 3, y0 = d.y + d.h / 2;
    step(ed, {pen_ev(EventType::MouseMove, x0, y0)});
    step(ed, {pen_ev(EventType::MouseDown, x0, y0)});
    for (int i = 1; i <= 8; i++) step(ed, {pen_ev(EventType::MouseMove, x0 + 15 * i, y0 + 2 * i)});
    CHECK(ed.sketch_view_kind_for_test() == 2 && ed.sketch_for_test().strokes.empty());
    step(ed, {pen_ev(EventType::MouseUp, x0 + 120, y0 + 16)});
    step(ed);
    CHECK(ed.sketch_for_test().strokes.size() == 1);
    ed.command("draw source game");
    step(ed);
    step(ed);
    CHECK(std::fabs(ed.sketch_view_cam_yaw_for_test() - ed.scene_camera_for_test().yaw) > 1.0f);  // (the sample scene has a Main Camera; the pad shows its view)
    ed.command("draw source scene");
    ed.command("sketch off");
  });
}

/* Task 0234 (ADR 0072): the Layers panel - compositing by opacity and blend, the stack's operations, locks, the
 * window and the Wheel's set, save and load. */
static void tests_round254() {
  using platform::EventType;
  auto step = [](Editor &ed, std::vector<platform::Event> events = {}) {
    ed.set_clock_for_test(ed.clock_for_test() + 0.02);
    ed.step_frame_headless(events);
  };
  auto px_at = [](const Editor &ed, int x, int y) {
    const Image &fb = ed.main_fb_for_test();
    return fb.pixels[(size_t)y * fb.width + x];
  };
  auto chan_diff = [](uint32_t a, uint32_t b) {
    int d = 0;
    for (int s = 0; s <= 16; s += 8) d = std::max(d, std::abs((int)((a >> s) & 255) - (int)((b >> s) & 255)));
    return d;
  };
  auto red = [](uint32_t c) { return (int)((c >> 16) & 255); };
  auto blue = [](uint32_t c) { return (int)(c & 255); };
  auto click = [&](Editor &ed, const Recti &r) {
    step(ed, {pen_ev(EventType::MouseMove, r.x + r.w / 2, r.y + r.h / 2)});
    step(ed, {pen_ev(EventType::MouseDown, r.x + r.w / 2, r.y + r.h / 2)});
    step(ed, {pen_ev(EventType::MouseUp, r.x + r.w / 2, r.y + r.h / 2)});
    step(ed);
  };

  test("layer compositing: two overlapping strokes on a half-opaque layer are one tone (not darker), Multiply darkens blue over red, a hidden layer shows what is under it, a solo leaves the others' pixels alone, and a group's opacity reads as its child's", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed);
    const Recti s = ed.scene_rect_for_test();
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch width 30");
    ed.command("sketch color 000000");
    step(ed);
    const int yl = s.h * 3 / 10, xs = s.w / 5, xe = s.w * 4 / 5, sx = s.x + s.w / 2, sy = s.y + yl, sy2 = s.y + yl * 2;
    const uint32_t bg = px_at(ed, sx, sy), bg2 = px_at(ed, sx, sy2);
    auto line = [&](int y) { ed.command(strprintf("sketchstroke %d %d %d %d", xs, y, xe, y)); };
    line(yl);
    step(ed);
    const uint32_t one_full = px_at(ed, sx, sy);
    ed.command("sketch opacity 0.5");
    step(ed);
    const uint32_t one_half = px_at(ed, sx, sy);
    line(yl);
    step(ed);
    const uint32_t two_half = px_at(ed, sx, sy);
    std::printf("    background %06X; one black stroke %06X, at opacity 0.5 %06X, two strokes at 0.5 %06X\n", bg & 0xFFFFFF, one_full & 0xFFFFFF, one_half & 0xFFFFFF, two_half & 0xFFFFFF);
    CHECK(chan_diff(one_full, bg) > 60 && chan_diff(one_half, bg) > 20 && chan_diff(one_half, one_full) > 20);
    CHECK(chan_diff(two_half, one_half) <= 3 && ed.sketch_for_test().strokes.size() == 2);  // (the layer's opacity, not each stroke's)
    /* Multiply: blue over red is dark where they cross; Normal shows the blue. */
    ed.command("sketch clear");
    ed.command("sketch opacity 1");
    ed.command("sketch color FF0000");
    line(yl);
    ed.command("sketch layer add Blue");
    ed.command("sketch color 0000FF");
    line(yl);
    step(ed);
    const uint32_t normal = px_at(ed, sx, sy);
    ed.command("sketch layer blend multiply");
    step(ed);
    const uint32_t multiply = px_at(ed, sx, sy);
    std::printf("    blue over red: Normal %06X, Multiply %06X\n", normal & 0xFFFFFF, multiply & 0xFFFFFF);
    CHECK(blue(normal) > 200 && red(normal) < 40);
    CHECK(red(multiply) < 30 && blue(multiply) < 30);
    /* Hidden: the red shows again. Solo on the blue layer: a pixel only the red covers is the background. */
    ed.command("sketch hide");
    step(ed);
    CHECK(red(px_at(ed, sx, sy)) > 200);
    ed.command("sketch show");
    ed.command("sketch layer blend normal");
    ed.command("sketch layer 0");
    ed.command("sketch color FF0000");  // (the tool keeps its colour: the blue from the layer above)
    line(yl * 2);
    step(ed);
    CHECK(red(px_at(ed, sx, sy2)) > 200);
    ed.command("sketch layer 1");
    ed.command("sketch layer solo");
    step(ed);
    CHECK(ed.sketch_solo_for_test() == 1 && chan_diff(px_at(ed, sx, sy2), bg2) <= 3 && blue(px_at(ed, sx, sy)) > 200);
    ed.command("sketch layer unsolo");
    /* A group: the blue layer alone at 0.5 reads as the blue layer at 1 inside a group at 0.5. */
    ed.command("sketch layer 0");
    ed.command("sketch hide");
    ed.command("sketch layer 1");
    ed.command("sketch opacity 0.5");
    step(ed);
    const uint32_t blue_half = px_at(ed, sx, sy);
    ed.command("sketch opacity 1");
    ed.command("sketch layer group Inks");
    ed.command("sketch opacity 0.5");
    step(ed);
    const uint32_t group_half = px_at(ed, sx, sy);
    const Sketch &sk = ed.sketch_for_test();
    std::printf("    blue at 0.5 %06X, blue in a group at 0.5 %06X\n", blue_half & 0xFFFFFF, group_half & 0xFFFFFF);
    CHECK(sk.layers.size() == 3 && sk.layers[2].is_group && sk.layers[1].group == 2 && sk.active_layer == 2 && chan_diff(group_half, blue_half) <= 3);
    /* A group is made in place: grouping the bottom layer puts the group right above it, under the blue. */
    ed.command("sketch layer 0");
    ed.command("sketch layer group Base");
    CHECK(sk.layers.size() == 4 && sk.layers[1].is_group && sk.layers[0].group == 1 && sk.layers[2].name == "Blue" && sk.layers[2].group == 3 && sk.layers[3].is_group);
    ed.command("sketch off");
  });

  test("the layer stack: move swaps the draw order and every stroke keeps its layer, merge down joins the strokes onto the lower layer (its opacity kept), duplicate copies the strokes, delete remaps, flatten leaves one layer", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed);
    const Recti s = ed.scene_rect_for_test();
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch width 30");
    const int yl = s.h * 3 / 10, xs = s.w / 5, xe = s.w * 4 / 5, sx = s.x + s.w / 2, sy = s.y + yl;
    auto line = [&] { ed.command(strprintf("sketchstroke %d %d %d %d", xs, yl, xe, yl)); };
    ed.command("sketch color FF0000");
    line();
    ed.command("sketch layer add Blue");
    ed.command("sketch color 0000FF");
    line();
    step(ed);
    CHECK(blue(px_at(ed, sx, sy)) > 200);
    ed.command("sketch layer move 1 0");
    step(ed);
    const Sketch &sk = ed.sketch_for_test();
    CHECK(sk.layers.size() == 2 && sk.layers[0].name == "Blue" && red(px_at(ed, sx, sy)) > 200);
    CHECK(sk.strokes.size() == 2 && sk.strokes[0].layer == 1 && sk.strokes[1].layer == 0);  // (the red stroke went up with its layer)
    ed.command("sketch layer 0");
    ed.command("sketch opacity 0.4");
    ed.command("sketch layer 1");
    ed.command("sketch layer merge");
    CHECK(sk.layers.size() == 1 && sk.strokes.size() == 2 && sk.strokes[0].layer == 0 && sk.strokes[1].layer == 0 && std::fabs(sk.layers[0].opacity - 0.4f) < 1e-5f);
    ed.command("sketch layer duplicate");
    CHECK(sk.layers.size() == 2 && sk.strokes.size() == 4 && sk.active_layer == 1 && sk.layers[1].name == "Blue copy");
    size_t on_copy = 0;
    for (const SketchStroke &st : sk.strokes) on_copy += st.layer == 1 ? 1 : 0;
    CHECK(on_copy == 2);
    ed.command("sketch layer delete");
    CHECK(sk.layers.size() == 1 && sk.strokes.size() == 2 && sk.active_layer == 0);
    ed.command("sketch layer add Top");
    line();
    ed.command("sketch layer add Hidden");
    line();
    ed.command("sketch hide");
    ed.command("sketch layer add Fourth");
    ed.command("sketch layer 2");
    ed.command("sketch layer delete");  // (the layer above takes its place: the neighbour is picked, not the bottom)
    CHECK(sk.layers.size() == 3 && sk.active_layer == 2 && sk.layers[2].name == "Fourth");
    ed.command("sketch layer flatten");  // (the hidden layer's stroke goes, as Photoshop flattens)
    CHECK(sk.layers.size() == 1 && sk.strokes.size() == 3 && sk.strokes[2].layer == 0 && sk.layers[0].opacity == 1.0f);
    ed.command("sketch off");
  });

  test("a locked layer takes no pen stroke and keeps its strokes from the eraser; unlocked, both work again", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed);
    const Recti s = ed.scene_rect_for_test();
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch width 10");
    std::vector<Vec2> pts, lower;
    for (int i = 0; i <= 10; i++) pts.push_back({(float)(s.w / 2 - 50 + 10 * i), (float)(s.h / 2)}), lower.push_back({(float)(s.w / 2 - 50 + 10 * i), (float)(s.h / 2 + 60)});
    pen_stroke(ed, pts);
    CHECK(ed.sketch_for_test().strokes.size() == 1);
    ed.command("sketch layer lock");
    pen_stroke(ed, lower);
    CHECK(ed.sketch_for_test().strokes.size() == 1 && ed.sketch_for_test().layers[0].locked);
    pen_stroke(ed, pts, 1.0f, true);  // (the eraser end over the stroke)
    CHECK(ed.sketch_for_test().strokes.size() == 1);
    ed.command("sketch layer unlock");
    pen_stroke(ed, pts, 1.0f, true);
    CHECK(ed.sketch_for_test().strokes.empty());
    pen_stroke(ed, lower);
    CHECK(ed.sketch_for_test().strokes.size() == 1);
    ed.command("sketch off");
  });

  test("the Layers window: in the Drawing and Reference & Planning layouts; a row per layer, a press on a name picks the layer, New Layer adds one, the eye hides, and a pen held on a row opens the Wheel's layers set", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    step(ed);
    ed.command("layout Reference & Planning");
    step(ed);
    CHECK(ed.dock_leaf_rect_for_test(WindowKind::Layers).w > 0);
    ed.command("layout Drawing");
    step(ed);
    CHECK(ed.dock_leaf_rect_for_test(WindowKind::Layers).w > 0);
    ed.record_buttons_for_test(true);
    ed.command("sketch on");
    ed.command("sketch layer add Second");
    step(ed);
    step(ed);
    const Recti w = ed.window_rect_for_test(WindowKind::Layers);
    CHECK(w.w > 100 && ed.sketch_for_test().layers.size() == 2 && ed.sketch_for_test().active_layer == 1);
    auto rect = [&](const std::string &n) {
      const auto &br = ed.ui_for_test().button_rects;
      return br.count(n) ? br.at(n) : Recti{};
    };
    const Recti row0 = rect("layer_row0"), row1 = rect("layer_row1");
    std::printf("    the window %d x %d; row 0 at y %d, row 1 at y %d\n", w.w, w.h, row0.y, row1.y);
    CHECK(row0.w > 0 && row1.w > 0 && row1.y < row0.y);  // (the top layer first)
    click(ed, row0);
    CHECK(ed.sketch_for_test().active_layer == 0);
    const Recti nb = rect("New Layer");
    CHECK(nb.w > 0);
    click(ed, nb);
    CHECK(ed.sketch_for_test().layers.size() == 3);
    const Recti eye = rect("layer_eye1");
    CHECK(eye.w > 0);
    click(ed, eye);
    CHECK(!ed.sketch_for_test().layers[1].visible);
    /* The pen held on a row: the Wheel with the layers set, the row's layer picked. */
    const Recti r1 = rect("layer_row1");
    step(ed, {pen_ev(EventType::MouseMove, r1.x + r1.w / 2, r1.y + r1.h / 2)});
    step(ed, {pen_ev(EventType::MouseDown, r1.x + r1.w / 2, r1.y + r1.h / 2)});
    for (int i = 0; i < 40 && !ed.quick_menu_open_for_test(); i++) step(ed);
    std::printf("    the wheel %s, mode %s\n", ed.quick_menu_open_for_test() ? "open" : "closed", ed.wheel_mode_for_test().c_str());
    CHECK(ed.quick_menu_open_for_test() && ed.wheel_mode_for_test() == "layers" && ed.sketch_for_test().active_layer == 1);
    step(ed, {pen_ev(EventType::MouseUp, r1.x + r1.w / 2, r1.y + r1.h / 2)});
    ed.command("wheel close");
    /* A drag: the top row (layer 2) dragged below the bottom row lands at the bottom (index 0); every layer keeps
     * its name. */
    step(ed);
    const Recti top_row = rect("layer_row2"), bottom_row = rect("layer_row0");
    CHECK(top_row.w > 0 && top_row.y < bottom_row.y);
    const std::string top_name = ed.sketch_for_test().layers[2].name;
    step(ed, {pen_ev(EventType::MouseMove, top_row.x + 10, top_row.y + top_row.h / 2)});
    step(ed, {pen_ev(EventType::MouseDown, top_row.x + 10, top_row.y + top_row.h / 2)});
    for (int k = 1; k <= 12; k++) step(ed, {pen_ev(EventType::MouseMove, top_row.x + 10, top_row.y + top_row.h / 2 + k * 8)});
    step(ed, {pen_ev(EventType::MouseMove, top_row.x + 10, bottom_row.bottom() + 4)});
    step(ed, {pen_ev(EventType::MouseUp, top_row.x + 10, bottom_row.bottom() + 4)});
    step(ed);
    std::printf("    after the drag: %s, %s, %s\n", ed.sketch_for_test().layers[0].name.c_str(), ed.sketch_for_test().layers[1].name.c_str(), ed.sketch_for_test().layers[2].name.c_str());
    CHECK(ed.sketch_for_test().layers[0].name == top_name);
    ed.record_buttons_for_test(false);
    ed.command("sketch off");
  });

  test("save and load keep a layer's lock, blend and group; a file without the line loads with the defaults", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    step(ed);
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch layer lock");
    ed.command("sketch layer blend screen");
    ed.command("sketch layer add Inks");
    ed.command("sketch layer group Group");
    const std::string text = save_scene_text(ed.scene());
    CHECK(text.find("sketch_layer_ext 1 2 -1 0") != std::string::npos && text.find("sketch_layer_ext 0 0 2 0") != std::string::npos &&
          text.find("sketch_layer_ext 0 0 -1 1") != std::string::npos);
    Scene back;
    std::string err;
    CHECK(load_scene_text(text, back, err));
    CHECK(back.sketch.layers.size() == 3 && back.sketch.layers[0].locked && back.sketch.layers[0].blend == 2 && back.sketch.layers[1].group == 2 && back.sketch.layers[2].is_group);
    std::string stripped;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);)
      if (l.rfind("sketch_layer_ext", 0) != 0) stripped += l + "\n";
    Scene old;
    CHECK(load_scene_text(stripped, old, err) && old.sketch.layers.size() == 3 && !old.sketch.layers[0].locked && old.sketch.layers[0].blend == 0 && old.sketch.layers[1].group == -1 && !old.sketch.layers[2].is_group);
    ed.command("sketch off");
  });
}

/* ---------------------------------------------------------------- round 318: freehand isn't snapped to perspective */
static void tests_round318() {
  test("freehand drawing goes where the pen goes with a perspective guide on: a layer set to Freehand, and Ctrl held on a corrected layer; a corrected stroke still lies on the vanishing line, and the ruler still holds a freehand stroke", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    ed.command("sketch on");
    ed.step_frame_headless();
    const float h = (float)ed.scene_rect_for_test().h;
    ed.command("sketchguide perspective 2");
    ed.command("sketchguide follow off");
    ed.command(strprintf("sketchguide vp 0 %g %g", -400.0f / h, 300.0f / h));
    ed.command(strprintf("sketchguide vp 1 %g %g", 1600.0f / h, 100.0f / h));
    const Sketch &s = ed.sketch_for_test();
    const Vec2 vp{1600, 100};
    /* How far the stroke's points stray from the line through its start to the right point, at most. */
    auto off_line = [&](const SketchStroke &st) {
      const Vec2 a{st.pts[0].x * h, st.pts[0].y * h};
      float worst = 0.0f;
      for (const SketchPoint &p : st.pts) {
        const Vec2 q{p.x * h, p.y * h};
        worst = std::max(worst, length(q - sketch::snap_to_line(q, a, vp)));
      }
      return worst;
    };
    /* A stroke heading right and a little up, bowed 25 px in the middle: near the vanishing line, not on it. */
    std::vector<Vec2> bowed;
    for (int i = 0; i <= 20; i++) bowed.push_back({300.0f + i * 15.0f, 400.0f - i * 3.46f - 25.0f * std::sin(i * 3.14159265f / 20.0f)});
    ed.command("sketch correct none");  // (the Draw bar's Freehand)
    pen_stroke(ed, bowed);
    CHECK(s.strokes.size() == 1);
    const float free_layer = s.strokes.size() == 1 ? off_line(s.strokes[0]) : 0.0f;
    ed.command("sketch correct full");
    pen_stroke(ed, bowed, 1.0f, false, platform::MOD_CTRL);
    CHECK(s.strokes.size() == 2);
    const float ctrl_held = s.strokes.size() == 2 ? off_line(s.strokes[1]) : 0.0f;
    pen_stroke(ed, wobbled(line_pts({300, 400}, {600, 331}, 20), 4.0f, 7));  // (13 degrees: the correction levels lines within 4)
    CHECK(s.strokes.size() == 3);
    const float corrected = s.strokes.size() == 3 ? off_line(s.strokes[2]) : 99.0f;
    std::printf("    off the vanishing line: a Freehand layer %.1f px, Ctrl held %.1f px, corrected %.2f px\n", free_layer, ctrl_held, corrected);
    CHECK(free_layer > 15.0f && ctrl_held > 15.0f);  // (the bow kept: 25 px drawn)
    CHECK(corrected < 1.5f);
    /* The ruler is chosen for the stroke: it still holds a freehand one. */
    ed.command("sketch correct none");
    ed.command("sketchguide ruler");
    ed.step_frame_headless();
    ed.sketch_set_ruler_for_test({100.0f / h, 200.0f / h}, {900.0f / h, 200.0f / h});
    std::vector<Vec2> wavy;
    for (int i = 0; i <= 20; i++) wavy.push_back({150.0f + i * 15.0f, 200.0f + 30.0f * std::sin(i * 0.7f)});
    pen_stroke(ed, wavy);
    bool on_ruler = s.strokes.size() == 4;
    for (const SketchPoint &p : s.strokes.size() == 4 ? s.strokes[3].pts : std::vector<SketchPoint>{}) on_ruler = on_ruler && std::fabs(p.y * h - 200.0f) < 1.0f;
    std::printf("    the ruler: %zu strokes, the last on it %d\n", s.strokes.size(), (int)on_ruler);
    CHECK(on_ruler);
    ed.command("sketch off");
  });
  test("the Draw tab's toolbar has the pen and the guides by clicks: a color field, More > Pen > Pen Color / Steadiness / Canvas, More > Guides > Perspective Follows the Camera, More > Build > Build from Sketch; narrow, its groups fold into More and every control stays inside the tab", [] {
    using platform::EventType;
    auto mouse_ev = [](EventType t, int x, int y, int key = 0) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y, e.key = key;
      return e;
    };
    Editor ed;
    ed.init_headless(1600, 900);
    ed.record_buttons_for_test(true);
    auto step = [&](std::vector<platform::Event> events = {}) {
      ed.set_clock_for_test(ed.clock_for_test() + 0.02);
      ed.step_frame_headless(events);
    };
    auto rect = [&](const std::string &key) {
      Recti r;
      return ed.button_rect_for_test(key, r) ? r : Recti{};
    };
    auto click = [&](const std::string &key) {
      const Recti r = rect(key);
      if (r.w <= 0) return false;
      const int x = r.x + r.w / 2, y = r.y + r.h / 2;
      step({mouse_ev(EventType::MouseMove, x, y)});
      step({mouse_ev(EventType::MouseDown, x, y)});
      step({mouse_ev(EventType::MouseUp, x, y)});
      step();
      return true;
    };
    auto hover = [&](const std::string &key) {
      const Recti r = rect(key);
      if (r.w <= 0) return false;
      for (int i = 0; i < 4; i++) step({mouse_ev(EventType::MouseMove, r.x + r.w / 2, r.y + r.h / 2)});
      return true;
    };
    ed.command("layout Drawing");
    step();
    ed.command("window Draw");
    step();
    step();
    /* Pen > Pen Color > Red. */
    const bool pen = click("draw:More") && hover("submenu:Pen");  // (round 320: More > Pen; the Brush button is the palette)
    const bool red = hover("submenu:Pen Color") && click("menu:Red");
    std::printf("    Pen opened %d; Red picked %d: the pen %08X\n", (int)pen, (int)red, (unsigned)ed.sketch_color_for_test());
    CHECK(pen && red && (ed.sketch_color_for_test() & 0xFFFFFF) == 0xD03030u);
    /* Pen > Steadiness > Medium (25 px). */
    CHECK(click("draw:More") && hover("submenu:Pen") && hover("submenu:Steadiness") && click("menu:Medium"));
    CHECK(std::fabs(ed.sketch_tether_for_test() - 25.0f) < 1e-3f);
    /* Pen > Canvas > The Ground: the next strokes land on a ground canvas. */
    CHECK(click("draw:More") && hover("submenu:Pen") && hover("submenu:Canvas") && click("menu:The Ground"));
    CHECK(ed.sketch_for_test().active_canvas != 0);
    /* Guides > Perspective Follows the Camera toggles; Build shows Build from Sketch's shapes. */
    const bool follow = ed.sketch_for_test().follow_camera;
    CHECK(click("draw:More") && hover("submenu:Guides") && click("menu:Perspective Follows the Camera") && ed.sketch_for_test().follow_camera != follow);
    CHECK(click("draw:More") && hover("submenu:Build") && hover("submenu:Build from Sketch") && rect("menu:Box (three lines at a corner)").w > 0);
    step({mouse_ev(EventType::KeyDown, 0, 0, platform::KEY_ESCAPE)});
    step();
    /* A guide from the model is taken in the pad, with its camera - not the Scene view the tab hides (the review of
     * round 318): the ruler along the cube's edge under the pad's middle. */
    ed.command("sketchguide off");
    const bool picked = click("draw:More") && hover("submenu:Build") && hover("submenu:Sketch over the Model") && click("menu:Ruler along the Edge under the Middle");
    std::printf("    the ruler from the model: picked %d, in view kind %d, guide %d\n", (int)picked, ed.sketch_view_kind_for_test(), ed.sketch_guide_kind_for_test());
    CHECK(picked && ed.sketch_view_kind_for_test() == 2 && ed.sketch_guide_kind_for_test() == 1);
    /* The color field opens the Color window. */
    CHECK(click("draw:color") && ed.popup_count_for_test() >= 1);
    step({mouse_ev(EventType::KeyDown, 0, 0, platform::KEY_ESCAPE)});
    step();
    ed.command("sketch off");
    /* A narrow window: the toolbar's groups fold into More (round 319), and every control left stays inside the tab. */
    Editor nw;
    nw.init_headless(900, 700);
    nw.record_buttons_for_test(true);
    nw.command("layout Drawing");
    nw.step_frame_headless();
    nw.command("window Draw");
    for (int i = 0; i < 4; i++) nw.step_frame_headless();
    const Recti d = nw.window_rect_for_test(WindowKind::Draw);
    bool inside = d.w > 0;
    int last_right = d.x;
    for (const char *key : {"draw:Brush", "draw:color", "draw:size", "draw:zoom", "draw:More"}) {  // (left to right, none overlapping)
      Recti r;
      inside = inside && nw.button_rect_for_test(key, r) && r.x >= last_right && r.right() <= d.right() && r.y >= d.y;
      last_right = r.right();
    }
    std::printf("    a %dx%d tab: %d groups folded into More, every control inside %d\n", d.w, d.h, nw.pad_bar_folded_for_test(), (int)inside);
    CHECK(nw.pad_bar_folded_for_test() >= 1 && inside);
    nw.command("sketch off");
  });
}

/* Round 319 (task 0296): the Draw tab as SketchBook Pro's canvas - one toolbar, the pad zoomed, panned, turned and
 * flipped in 2D, Tab hiding the tools, a Paper source. */
struct PadRig {
  Editor ed;
  explicit PadRig(int w = 1600, int h = 900) {
    ed.init_headless(w, h);
    ed.record_buttons_for_test(true);
    ed.command("layout Drawing");
    step();
    ed.command("window Draw");
    for (int i = 0; i < 3; i++) step();
  }
  void step(std::vector<platform::Event> events = {}) {
    ed.set_clock_for_test(ed.clock_for_test() + 0.02);
    ed.step_frame_headless(events);
  }
  static platform::Event ev(platform::EventType t, int x, int y, int key = 0, int button = 0) {
    platform::Event e;
    e.type = t, e.x = x, e.y = y, e.key = key, e.button = button;
    return e;
  }
  Vec2 mid() const {
    const Recti p = ed.pad_rect_for_test();
    return {p.x + p.w * 0.5f, p.y + p.h * 0.5f};
  }
  bool click(const std::string &key) {
    Recti r;
    if (!ed.button_rect_for_test(key, r)) return false;
    const int x = r.x + r.w / 2, y = r.y + r.h / 2;
    step({ev(platform::EventType::MouseMove, x, y)});
    step({ev(platform::EventType::MouseDown, x, y)});
    step({ev(platform::EventType::MouseUp, x, y)});
    step();
    return true;
  }
  bool hover(const std::string &key) {
    Recti r;
    if (!ed.button_rect_for_test(key, r)) return false;
    for (int i = 0; i < 4; i++) step({ev(platform::EventType::MouseMove, r.x + r.w / 2, r.y + r.h / 2)});
    return true;
  }
  /* A pen stroke through screen points. */
  void stroke(const std::vector<Vec2> &pts) {
    using platform::EventType;
    step({pen_ev(EventType::MouseMove, (int)pts[0].x, (int)pts[0].y)});
    step({pen_ev(EventType::MouseDown, (int)pts[0].x, (int)pts[0].y)});
    for (size_t i = 1; i < pts.size(); i++) step({pen_ev(EventType::MouseMove, (int)std::lround(pts[i].x), (int)std::lround(pts[i].y))});
    step({pen_ev(EventType::MouseUp, (int)pts.back().x, (int)pts.back().y)});
    step();
  }
};

void tests_round319() {
  test("the Draw tab's pad zooms about the pointer with the wheel: the picture under the pointer stays under it; Home and the zoom button fit", [] {
    PadRig r;
    using platform::EventType;
    const Vec2 c = r.mid(), at{c.x + 200.0f, c.y - 120.0f};
    const Vec2 q0 = r.ed.pad_from_screen_for_test(at);
    r.step({PadRig::ev(EventType::MouseMove, (int)at.x, (int)at.y)});
    platform::Event w = PadRig::ev(EventType::Wheel, (int)at.x, (int)at.y);
    w.wheel_y = 3.0f;
    r.step({w});
    r.step();
    const float z = r.ed.pad_view_for_test().zoom;
    /* The same spot of the picture: the tool's point scaled by the zoom about the fit rect's centre (the pad's middle). */
    const Vec2 q1 = c + (q0 - c) * z;
    const Vec2 s1 = r.ed.pad_to_screen_for_test(q1);
    std::printf("    3 wheel notches: zoom %.3f; the spot under the pointer now at (%.1f, %.1f), was (%.1f, %.1f)\n", z, s1.x, s1.y, at.x, at.y);
    CHECK(z > 1.4f && length(s1 - at) < 1.0f);
    r.step({PadRig::ev(EventType::KeyDown, (int)at.x, (int)at.y, platform::KEY_HOME)});
    r.step({PadRig::ev(EventType::KeyUp, (int)at.x, (int)at.y, platform::KEY_HOME)});
    CHECK(r.ed.pad_view_for_test().zoom == 1.0f && r.ed.pad_view_for_test().pan_x == 0.0f);
    r.ed.command("draw view zoom 2");
    r.step();
    CHECK(r.ed.pad_view_for_test().zoom == 2.0f);
    CHECK(r.click("draw:zoom") && r.ed.pad_view_for_test().zoom == 1.0f);
    r.ed.command("sketch off");
  });
  test("a stroke drawn on the pad zoomed 1.6x, turned and flipped lands on the same spot of the picture as one drawn at Fit", [] {
    PadRig r;
    r.ed.command("sketch place flat");
    r.ed.command("sketch correct none");
    const Vec2 c = r.mid();
    std::vector<Vec2> pts;
    for (int i = 0; i <= 10; i++) pts.push_back({c.x - 100.0f + i * 20.0f, c.y + 30.0f + 20.0f * std::sin(i * 0.6f)});
    r.stroke(pts);
    std::printf("    at Fit: %zu strokes, the pen on %d, the pad %d %d %d %d\n", r.ed.sketch_for_test().strokes.size(), (int)r.ed.sketch_active_for_test(), r.ed.pad_rect_for_test().x, r.ed.pad_rect_for_test().y, r.ed.pad_rect_for_test().w, r.ed.pad_rect_for_test().h);
    const Sketch &s = r.ed.sketch_for_test();
    CHECK(s.strokes.size() == 1);
    if (s.strokes.size() != 1) return;
    const SketchPoint a = s.strokes[0].pts.front(), b = s.strokes[0].pts.back();
    /* The same screen points' picture spots, now through the pad zoomed 1.6x, turned 30 degrees and flipped. */
    const Vec2 q0 = r.ed.pad_from_screen_for_test(pts.front());  // (at Fit: the screen point itself)
    r.ed.command("draw view zoom 1.6");
    r.ed.command("draw view turn 30");
    r.ed.command("draw view flip");
    r.step();
    const float z = r.ed.pad_view_for_test().zoom;
    std::vector<Vec2> moved;
    for (const Vec2 &p : pts) moved.push_back(r.ed.pad_to_screen_for_test(c + (p - c) * z));
    r.stroke(moved);
    CHECK(s.strokes.size() == 2);
    if (s.strokes.size() != 2) return;
    const SketchPoint a2 = s.strokes[1].pts.front(), b2 = s.strokes[1].pts.back();
    const float da = std::hypot(a2.x - a.x, a2.y - a.y), db = std::hypot(b2.x - b.x, b2.y - b.y);
    std::printf("    first point (%.4f, %.4f) vs (%.4f, %.4f), last off by %.4f view heights (q0 %.0f %.0f)\n", a.x, a.y, a2.x, a2.y, db, q0.x, q0.y);
    CHECK(da < 0.004f && db < 0.004f);  // (about a screen pixel at Fit on a 900-high window, after rounding to whole pixels)
    r.ed.command("sketch off");
  });
  test("the pad pans with a middle-drag and with Space+drag (no Wheel then), turns with Shift+middle-drag in 15 degree steps with Ctrl; a tap of Space over it opens the Wheel; two fingers pinch it", [] {
    PadRig r;
    using platform::EventType;
    const Vec2 c = r.mid();
    const int x = (int)c.x, y = (int)c.y;
    r.step({PadRig::ev(EventType::MouseMove, x, y)});
    r.step({PadRig::ev(EventType::MouseDown, x, y, 0, 2)});
    for (int i = 1; i <= 5; i++) r.step({PadRig::ev(EventType::MouseMove, x + i * 20, y + i * 10)});
    r.step({PadRig::ev(EventType::MouseUp, x + 100, y + 50, 0, 2)});
    const auto &v = r.ed.pad_view_for_test();
    std::printf("    middle-drag: pan (%.0f, %.0f)\n", v.pan_x, v.pan_y);
    CHECK(std::fabs(v.pan_x - 100.0f) < 1.0f && std::fabs(v.pan_y - 50.0f) < 1.0f);
    CHECK(r.ed.sketch_for_test().strokes.empty());  // (navigation draws nothing)
    r.ed.command("draw view fit");
    r.step({PadRig::ev(EventType::MouseMove, x, y)});
    r.step({PadRig::ev(EventType::KeyDown, x, y, ' ')});
    r.step({PadRig::ev(EventType::MouseDown, x, y)});
    for (int i = 1; i <= 4; i++) r.step({PadRig::ev(EventType::MouseMove, x - i * 15, y)});
    r.step({PadRig::ev(EventType::MouseUp, x - 60, y)});
    r.step({PadRig::ev(EventType::KeyUp, x - 60, y, ' ')});
    r.step();
    std::printf("    Space+drag: pan (%.0f, %.0f), the Wheel open %d, strokes %zu\n", v.pan_x, v.pan_y, (int)r.ed.quick_menu_open_for_test(), r.ed.sketch_for_test().strokes.size());
    CHECK(std::fabs(v.pan_x + 60.0f) < 1.0f && !r.ed.quick_menu_open_for_test() && r.ed.sketch_for_test().strokes.empty());
    r.step({PadRig::ev(EventType::KeyDown, x, y, ' ')});
    r.step({PadRig::ev(EventType::KeyUp, x, y, ' ')});
    r.step();
    std::printf("    Space tapped: the Wheel open %d\n", (int)r.ed.quick_menu_open_for_test());
    CHECK(r.ed.quick_menu_open_for_test());
    r.step({PadRig::ev(EventType::KeyDown, x, y, platform::KEY_ESCAPE)});
    r.step();
    r.ed.command("draw view fit");
    /* Shift+middle-drag a quarter turn round the pad's middle, Ctrl held: whole 15 degree steps. */
    const int sx = x + 200, sy = y;
    platform::Event d = PadRig::ev(EventType::MouseDown, sx, sy, 0, 2);
    d.mods = platform::MOD_SHIFT;
    r.step({PadRig::ev(EventType::MouseMove, sx, sy)});
    r.step({d});
    for (int i = 1; i <= 6; i++) {
      const float a = (float)i / 6.0f * 0.7f;  // (to 40 degrees)
      platform::Event m = PadRig::ev(EventType::MouseMove, x + (int)std::lround(200 * std::cos(a)), y + (int)std::lround(200 * std::sin(a)));
      m.mods = platform::MOD_SHIFT | platform::MOD_CTRL;
      r.step({m});
    }
    r.step({PadRig::ev(EventType::MouseUp, x, y + 200, 0, 2)});
    std::printf("    Shift+Ctrl+middle-drag about 40 degrees: turned %.2f\n", v.angle);
    CHECK(std::fabs(v.angle - 45.0f) < 0.01f || std::fabs(v.angle - 30.0f) < 0.01f);
    /* A double middle-click fits. */
    platform::Event dc = PadRig::ev(EventType::MouseDown, x, y, 0, 2);
    r.step({dc});
    r.step({PadRig::ev(EventType::MouseUp, x, y, 0, 2)});
    r.step({dc});
    r.step({PadRig::ev(EventType::MouseUp, x, y, 0, 2)});
    std::printf("    a double middle-click: turned %.2f, zoom %.2f\n", v.angle, v.zoom);
    CHECK(v.angle == 0.0f && v.zoom == 1.0f);
    /* The wheel or Home in the middle of a stroke leaves the view (the stroke's points are its picture's: review 319). */
    r.step({pen_ev(EventType::MouseMove, x - 50, y)});
    r.step({pen_ev(EventType::MouseDown, x - 50, y)});
    r.step({pen_ev(EventType::MouseMove, x - 30, y + 5)});
    platform::Event mid_wheel = PadRig::ev(EventType::Wheel, x - 30, y + 5);
    mid_wheel.wheel_y = 2.0f;
    r.step({mid_wheel});
    const bool kept = v.zoom == 1.0f && r.ed.run_action_for_test("draw.flip") && !v.flip;  // (taken and held: the view kept)
    r.step({pen_ev(EventType::MouseMove, x, y + 10)});
    r.step({pen_ev(EventType::MouseUp, x, y + 10)});
    std::printf("    the wheel and Flip mid-stroke: the view kept %d\n", (int)kept);
    CHECK(kept);
    r.ed.command("sketch clear");
    r.ed.command("draw view fit");
    platform::Event g = PadRig::ev(EventType::Gesture, x, y);
    g.zoom = 1.5f;
    r.step({PadRig::ev(EventType::MouseMove, x, y), g});
    std::printf("    a pinch of 1.5: zoom %.3f\n", v.zoom);
    CHECK(std::fabs(v.zoom - 1.5f) < 1e-3f);
    r.ed.command("sketch off");
  });
  test("Tab over the pad hides the toolbar and shows it again (Esc too), without entering Edit Mode; the keymap's Draw Tab actions run", [] {
    PadRig r;
    using platform::EventType;
    r.ed.command("keymap Blender");  // (Tab is Edit Mode there: over the pad, the pad's)
    r.step();
    const Vec2 c = r.mid();
    const int x = (int)c.x, y = (int)c.y;
    const int h0 = r.ed.pad_rect_for_test().h;
    r.step({PadRig::ev(EventType::MouseMove, x, y)});
    r.step({PadRig::ev(EventType::KeyDown, x, y, platform::KEY_TAB)});
    r.step({PadRig::ev(EventType::KeyUp, x, y, platform::KEY_TAB)});
    const int h1 = r.ed.pad_rect_for_test().h;
    std::printf("    Tab: hidden %d, the pad %d -> %d high, Edit Mode %d\n", (int)r.ed.pad_ui_hidden_for_test(), h0, h1, (int)r.ed.in_edit_mode());
    CHECK(r.ed.pad_ui_hidden_for_test() && h1 > h0 && !r.ed.in_edit_mode());
    r.step({PadRig::ev(EventType::KeyDown, x, y, platform::KEY_ESCAPE)});
    r.step();
    std::printf("    Esc: hidden %d, the pen on %d\n", (int)r.ed.pad_ui_hidden_for_test(), (int)r.ed.sketch_active_for_test());
    CHECK(!r.ed.pad_ui_hidden_for_test() && r.ed.sketch_active_for_test());  // (Esc brought the tools back, the pen still on)
    CHECK(r.ed.run_action_for_test("draw.hide_ui") && r.ed.pad_ui_hidden_for_test());
    CHECK(r.ed.run_action_for_test("draw.hide_ui") && !r.ed.pad_ui_hidden_for_test());
    CHECK(r.ed.run_action_for_test("draw.flip") && r.ed.pad_view_for_test().flip);
    CHECK(r.ed.run_action_for_test("draw.fit") && !r.ed.pad_view_for_test().flip);
    r.ed.command("sketch off");
  });
  test("the Draw tab's toolbar by clicks: Ruler, Ellipse and Curve toggle their guide, Steady and Predictive Stroke set the pen and the layer, More > Source > Paper draws on paper, More > Flip Canvas and Hide the Tools", [] {
    PadRig r;
    /* SketchBook's order, left to right (the brush group's rects were once placed in argument order: reversed by MSVC). */
    Recti brush, color, size, ruler, more;
    const bool all = r.ed.button_rect_for_test("draw:Brush", brush) && r.ed.button_rect_for_test("draw:color", color) &&
                     r.ed.button_rect_for_test("draw:size", size) && r.ed.button_rect_for_test("draw:Ruler", ruler) &&
                     r.ed.button_rect_for_test("draw:More", more);
    std::printf("    the toolbar: Brush %d, color %d, Size %d, Ruler %d, More %d\n", brush.x, color.x, size.x, ruler.x, more.x);
    CHECK(all && brush.x < color.x && color.x < size.x && size.x < ruler.x && ruler.x < more.x);
    CHECK(r.click("draw:Ruler") && r.ed.sketch_guide_kind_for_test() == 1);
    CHECK(r.click("draw:Ellipse") && r.ed.sketch_guide_kind_for_test() == 2);
    CHECK(r.click("draw:Ellipse") && r.ed.sketch_guide_kind_for_test() == 0);
    CHECK(r.click("draw:Curve") && r.ed.sketch_guide_kind_for_test() == 3);
    r.ed.command("sketchguide off");
    CHECK(r.click("draw:steady") && r.ed.popup_count_for_test() == 1);
    CHECK(r.click("menu:Steady: Strong") && std::fabs(r.ed.sketch_tether_for_test() - 50.0f) < 1e-3f);
    CHECK(r.click("draw:predictive") && r.click("menu:Freehand"));
    const Sketch &s = r.ed.sketch_for_test();
    CHECK(!s.layers.empty() && s.layers[(size_t)std::max(0, s.active_layer)].correct == 0);
    CHECK(r.click("draw:More") && r.hover("submenu:Source") && r.click("menu:Paper"));
    r.step();
    const Vec2 c = r.mid();
    const uint32_t px = r.ed.main_fb_for_test().pixels[(size_t)c.y * r.ed.main_fb_for_test().width + (size_t)c.x];
    std::printf("    Paper: the source %d, the pad's middle %08X\n", r.ed.draw_source_for_test(), (unsigned)px);
    CHECK(r.ed.draw_source_for_test() == 2 && (px & 0xFFFFFF) == 0xFFFFFF);
    CHECK(r.click("draw:More") && r.hover("submenu:Paper Color") && r.click("menu:Cream") && r.ed.draw_paper_for_test() == 0xFFF7F1E3u);
    /* Paper turned: still paper at the pad's middle (the polygon through the Xform: review 319). */
    r.ed.command("draw view turn 30");
    r.step();
    const uint32_t turned = r.ed.main_fb_for_test().pixels[(size_t)c.y * r.ed.main_fb_for_test().width + (size_t)c.x];
    std::printf("    Paper turned 30: the pad's middle %08X\n", (unsigned)turned);
    CHECK((turned & 0xFFFFFF) == 0xF7F1E3u);
    r.ed.command("draw view fit");
    /* More has what a narrow tab folds away: Undo, Redo, Predictive Stroke. */
    CHECK(r.click("draw:More") && r.hover("submenu:Predictive Stroke") && r.click("menu:Predictive: Light"));
    const Sketch &ps = r.ed.paper_for_test();  // (round 324: on Paper, the paper's layer)
    CHECK(ps.layers[(size_t)std::max(0, ps.active_layer)].correct == 1);
    CHECK(r.click("draw:More") && r.click("menu:Flip Canvas") && r.ed.pad_view_for_test().flip);
    CHECK(r.click("draw:More") && r.click("menu:Hide the Tools") && r.ed.pad_ui_hidden_for_test());
    r.ed.command("draw tools show");
    r.ed.command("draw source scene");
    r.ed.command("sketch off");
  });
  test("the pad zoomed in and turned draws the camera's picture off screen once, then only samples it while the view moves (times printed)", [] {
    PadRig r;
    r.ed.command("draw view zoom 1.2");
    r.ed.command("draw view turn 20");
    r.step();
    const double render_ms = r.ed.pad_render_ms_for_test();
    const int renders = r.ed.pad_pic_renders_for_test();
    /* A pan, a turn and zooms from 120% to 1600% and back to 110%: the same picture, resampled (review 319). */
    for (const char *cmd : {"draw view pan 40 0", "draw view turn 5", "draw view zoom 1.5", "draw view zoom 9", "draw view zoom 0.08"}) {
      r.ed.command(cmd);
      r.step();
    }
    std::printf("    the picture drawn off screen in %.2f ms (%d render); pans, turns and zooms after it: %d more renders, a resample %.2f ms\n",
                render_ms, renders, r.ed.pad_pic_renders_for_test() - renders, r.ed.pad_blit_ms_for_test());
    CHECK(renders == 1 && r.ed.pad_pic_renders_for_test() == renders && r.ed.pad_blit_ms_for_test() > 0.0);
    /* A NaN from the console is refused: the view stays as it was. */
    const float before = r.ed.pad_view_for_test().angle;
    r.ed.command("draw view turn nan");
    r.ed.command("draw view pan nan 0");
    CHECK(r.ed.pad_view_for_test().angle == before && std::isfinite(r.ed.pad_view_for_test().pan_x));
    /* The resampled picture lines up with the screen-space mapping: at Fit and after a flip about the middle the pad's
     * middle pixel shows the same spot of the picture. */
    r.ed.command("draw view fit");
    r.step();
    const Vec2 c = r.mid();
    const Image &fb = r.ed.main_fb_for_test();
    auto px = [&](Vec2 p) { return fb.pixels[(size_t)p.y * fb.width + (size_t)p.x]; };
    const uint32_t at_fit = px(c);
    r.ed.command("draw view flip");
    r.step();
    const uint32_t flipped = px(c);
    auto near = [](uint32_t a, uint32_t b) {
      for (int sh = 0; sh < 24; sh += 8)
        if (std::abs((int)((a >> sh) & 255) - (int)((b >> sh) & 255)) > 24) return false;
      return true;
    };
    std::printf("    the pad's middle at Fit %08X, flipped %08X\n", (unsigned)at_fit, (unsigned)flipped);
    CHECK(near(at_fit, flipped));
    r.ed.command("sketch off");
  });
}

/* Round 320 (task 0297, ADR 0088): SketchBook's brushes on the Draw tab - the palette and its puck, the brushes' keys,
 * the Eraser that cuts. */
void tests_round320() {
  test("the brush palette: a tile's click picks the brush and the next stroke carries its opacity, edge and pressure; the puck dragged sideways sets the size, up the opacity; Brush hides the palette", [] {
    PadRig r;
    r.ed.command("sketch place flat");
    CHECK(r.ed.draw_palette_shown_for_test());
    CHECK(r.click("brush:Pencil") && r.ed.sketch_brush_for_test() == 0);
    /* The toolbar's color shows the picked brush's color. */
    Recti sw;
    CHECK(r.ed.button_rect_for_test("draw:color", sw));
    const Image &fb0 = r.ed.main_fb_for_test();
    const uint32_t shown = fb0.pixels[(size_t)(sw.y + sw.h / 3) * fb0.width + (size_t)(sw.x + sw.w / 2)];
    std::printf("    the Pencil picked: the pen %08X, the toolbar's swatch %08X\n", (unsigned)r.ed.sketch_color_for_test(), (unsigned)shown);
    CHECK(r.ed.sketch_color_for_test() == 0xFF3A3A3Au && (shown & 0xFFFFFF) == 0x3A3A3Au);
    CHECK(r.click("brush:Marker") && r.ed.sketch_brush_for_test() == 4);
    const Vec2 c = r.mid();
    r.stroke({{c.x + 100, c.y}, {c.x + 160, c.y + 10}, {c.x + 220, c.y}});
    const Sketch &s = r.ed.sketch_for_test();
    CHECK(!s.strokes.empty());
    if (s.strokes.empty()) return;
    const SketchStroke &st = s.strokes.back();
    std::printf("    a Marker stroke: brush %d, opacity %.2f, edge %.2f, pressure %d, width %.1f\n", st.brush, st.opacity, st.soft, st.pressure_to, st.width);
    CHECK(st.brush == 4 && std::fabs(st.opacity - 0.5f) < 1e-4f && std::fabs(st.soft - 0.1f) < 1e-4f && st.pressure_to == 2 && std::fabs(st.width - 18.0f) < 1e-3f);
    /* The puck: 40 px right and 30 px up. */
    Recti puck;
    CHECK(r.ed.button_rect_for_test("draw:puck", puck));
    const float w0 = r.ed.sketch_width_for_test(), o0 = r.ed.sketch_brush_opacity_for_test();
    using platform::EventType;
    const int px = puck.x + puck.w / 2, py = puck.y + puck.h / 3;
    r.step({PadRig::ev(EventType::MouseMove, px, py)});
    r.step({PadRig::ev(EventType::MouseDown, px, py)});
    for (int i = 1; i <= 4; i++) r.step({PadRig::ev(EventType::MouseMove, px + i * 10, py - i * 7)});
    r.step({PadRig::ev(EventType::MouseMove, px + 40, py - 30)});
    r.step({PadRig::ev(EventType::MouseUp, px + 40, py - 30)});
    const float w1 = r.ed.sketch_width_for_test(), o1 = r.ed.sketch_brush_opacity_for_test();
    std::printf("    the puck: size %.1f -> %.1f, opacity %.2f -> %.2f; strokes %zu\n", w0, w1, o0, o1, s.strokes.size());
    CHECK(std::fabs(w1 - w0 * std::pow(1.02f, 40.0f)) < 0.05f && std::fabs(o1 - (o0 + 0.2f)) < 0.01f && s.strokes.size() == 1);
    CHECK(r.click("draw:Brush") && !r.ed.draw_palette_shown_for_test());
    CHECK(r.click("draw:Brush") && r.ed.draw_palette_shown_for_test());
    r.ed.command("sketch off");
  });
  test("the Draw tab's brush keys over the pad: [ and ] size, Shift+[ and Shift+] opacity, E the Eraser, B back to the last drawing brush", [] {
    PadRig r;
    using platform::EventType;
    const Vec2 c = r.mid();
    const int x = (int)c.x + 150, y = (int)c.y;
    r.step({PadRig::ev(EventType::MouseMove, x, y)});
    auto key = [&](int k, int mods = 0) {
      platform::Event d = PadRig::ev(EventType::KeyDown, x, y, k), u = PadRig::ev(EventType::KeyUp, x, y, k);
      d.mods = u.mods = mods;
      r.step({d});
      r.step({u});
    };
    CHECK(r.click("brush:Pencil"));
    r.step({PadRig::ev(EventType::MouseMove, x, y)});
    const float w0 = r.ed.sketch_width_for_test(), o0 = r.ed.sketch_brush_opacity_for_test();
    key(platform::KEY_RBRACKET);
    const float w1 = r.ed.sketch_width_for_test();
    key(platform::KEY_LBRACKET);
    key(platform::KEY_LBRACKET);
    const float w2 = r.ed.sketch_width_for_test();
    key(platform::KEY_RBRACKET, platform::MOD_SHIFT);
    const float o1 = r.ed.sketch_brush_opacity_for_test();
    std::printf("    ] %.2f -> %.2f, [ [ -> %.2f; Shift+] opacity %.2f -> %.2f\n", w0, w1, w2, o0, o1);
    CHECK(std::fabs(w1 - w0 * 1.25f) < 1e-3f && std::fabs(w2 - w0 * 1.25f * 0.64f) < 1e-3f && std::fabs(o1 - std::min(1.0f, o0 + 0.1f)) < 1e-4f);
    key('E');
    CHECK(r.ed.sketch_brush_for_test() == 6);
    key('B');
    CHECK(r.ed.sketch_brush_for_test() == 0);  // (the Pencil: the last brush that draws)
    for (const char *id : {"draw.brush", "draw.eraser", "draw.smaller", "draw.larger", "draw.fainter", "draw.stronger"}) CHECK(r.ed.run_action_for_test(id));
    r.ed.command("sketch off");
  });
  test("the Eraser through a line's middle leaves its two ends as two strokes; the Stroke Eraser takes a stroke whole; the pen's eraser end cuts too", [] {
    PadRig r;
    r.ed.command("sketch place flat");
    r.ed.command("sketch correct none");
    const Vec2 c = r.mid();
    auto line = [&](float y) {
      std::vector<Vec2> pts;
      for (int i = 0; i <= 20; i++) pts.push_back({c.x - 50.0f + i * 15.0f, y});
      r.stroke(pts);
    };
    auto across = [&](float x, bool eraser_end) {
      using platform::EventType;
      std::vector<platform::Event> evs;
      r.step({pen_ev(EventType::MouseMove, (int)x, (int)c.y - 120, 1.0f, eraser_end)});
      r.step({pen_ev(EventType::MouseDown, (int)x, (int)c.y - 120, 1.0f, eraser_end)});
      for (int i = 1; i <= 12; i++) r.step({pen_ev(EventType::MouseMove, (int)x, (int)c.y - 120 + i * 20, 1.0f, eraser_end)});
      r.step({pen_ev(EventType::MouseUp, (int)x, (int)c.y + 120, 1.0f, eraser_end)});
      r.step();
    };
    const Sketch &s = r.ed.sketch_for_test();
    line(c.y);
    CHECK(s.strokes.size() == 1);
    CHECK(r.click("brush:Eraser"));
    across(c.x + 100.0f, false);
    std::printf("    the Eraser across a line: %zu strokes", s.strokes.size());
    bool apart = s.strokes.size() == 2;
    if (apart) {  // (the two pieces end either side of the cut, about the Eraser's radius from it)
      const float h = (float)r.ed.pad_rect_for_test().h;
      const float gap = (s.strokes[1].pts.front().x - s.strokes[0].pts.back().x) * h;
      std::printf(", the gap between them %.1f px", gap);
      apart = gap > 10.0f && gap < 40.0f;
    }
    std::printf("\n");
    CHECK(apart);
    CHECK(r.click("brush:Stroke Eraser"));
    across(c.x + 30.0f, false);
    across(c.x + 180.0f, false);
    std::printf("    the Stroke Eraser across both: %zu strokes\n", s.strokes.size());
    CHECK(s.strokes.empty());
    CHECK(r.click("brush:Pen"));
    line(c.y);
    across(c.x + 100.0f, true);
    std::printf("    the pen's eraser end across a line: %zu strokes\n", s.strokes.size());
    CHECK(s.strokes.size() == 2);
    r.ed.command("undo");
    const size_t after_undo = r.ed.sketch_for_test().strokes.size();  // (undo puts back another scene: read it afresh)
    std::printf("    after an undo: %zu strokes\n", after_undo);
    CHECK(after_undo == 1);  // (one undo step: the cut)
    r.ed.command("sketch off");
  });
  test("a stroke's brush is saved with the scene and read back; a stroke line from before brushes loads as the Pen", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    const SketchBrush &air = sketch_brush_presets()[5];
    SketchStroke made;  // (an Airbrush stroke as the Draw tab makes it: the brush is the pad's)
    made.color = air.color, made.width = air.width, made.brush = 5, made.opacity = air.opacity, made.soft = air.soft, made.pressure_to = air.pressure_to;
    made.pts = {{0.2f, 0.3f, 0.7f}, {0.3f, 0.32f, 0.7f}, {0.4f, 0.3f, 0.7f}};
    ed.add_sketch_stroke_for_test(made);
    CHECK(ed.sketch_for_test().strokes.size() == 1);
    const std::string text = save_scene_text(ed.scene());
    Scene back;
    std::string err;
    CHECK(load_scene_text(text, back, err) && back.sketch.strokes.size() == 1);
    if (back.sketch.strokes.size() == 1) {
      const SketchStroke &st = back.sketch.strokes[0];
      std::printf("    read back: brush %d, opacity %.2f, edge %.2f, pressure %d\n", st.brush, st.opacity, st.soft, st.pressure_to);
      CHECK(st.brush == 5 && std::fabs(st.opacity - 0.15f) < 1e-4f && std::fabs(st.soft - 1.0f) < 1e-4f && st.pressure_to == 2);
    }
    /* The line as round 319 wrote it: no brush fields after the raw points. */
    const std::string old_line = "sketch_stroke 0 0 0 4280295456 2 0 0 0 0 0 0 0 0 2 0.1 0.1 1 0.2 0.1 1 0\n";
    const size_t at = text.find("sketch_stroke ");
    const size_t end = at == std::string::npos ? at : text.find('\n', at);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    Scene old;
    CHECK(load_scene_text(text.substr(0, at) + old_line + text.substr(end + 1), old, err) && old.sketch.strokes.size() == 1);
    if (old.sketch.strokes.size() == 1) {
      const SketchStroke &st = old.sketch.strokes[0];
      CHECK(st.brush == 1 && st.opacity == 1.0f && st.soft == 0.0f && st.pressure_to == 1 && st.min_size == 0.0f);
    }
  });
  test("a see-through stroke crossing itself has one tone where it overlaps (composited once); 500 Airbrush strokes drawn (time printed)", [] {
    PadRig r;
    r.ed.command("sketch place flat");
    r.ed.command("sketch correct none");
    r.ed.command("draw source paper");
    r.ed.command("paper new");  // (round 324: a fresh page - another test's paper may be the last one)
    r.step();
    r.step({PadRig::ev(platform::EventType::MouseMove, (int)r.mid().x, (int)r.mid().y)});
    r.ed.command("sketch correct none");  // (the paper's layer: the pointer over the pad)
    r.ed.command("sketch brush Felt Pen");
    r.ed.command("sketch brush opacity 0.5");
    r.ed.command("sketch brush pressure none");
    const Vec2 c = r.mid();
    /* There and back along the same row (overlapping itself all along), and a single pass below it. */
    std::vector<Vec2> back_and_forth, once;
    for (int i = 0; i <= 10; i++) back_and_forth.push_back({c.x + 60.0f + i * 15.0f, c.y - 40.0f});
    for (int i = 10; i >= 0; i--) back_and_forth.push_back({c.x + 60.0f + i * 15.0f, c.y - 40.0f});
    for (int i = 0; i <= 10; i++) once.push_back({c.x + 60.0f + i * 15.0f, c.y + 40.0f});
    r.stroke(back_and_forth);
    r.stroke(once);
    r.step();
    const Image &fb = r.ed.main_fb_for_test();
    auto px = [&](float x, float y) { return fb.pixels[(size_t)y * fb.width + (size_t)x]; };
    const uint32_t a = px(c.x + 135.0f, c.y - 40.0f), b = px(c.x + 135.0f, c.y + 40.0f), paper = px(c.x + 135.0f, c.y);
    std::printf("    there and back %08X, once %08X, the paper %08X\n", (unsigned)a, (unsigned)b, (unsigned)paper);
    CHECK(a == b && a != paper);
    /* 500 Airbrush strokes on the picture plane, and 300 long diagonal Pencil lines, each timed over one pad frame
     * (always drawn: review 320's measurement drew nothing). */
    r.ed.command("sketch clear");
    r.ed.command("redraw always");
    const Recti pad = r.ed.sketch_view_rect_for_test();  // (round 324: the paper's page in the tab)
    const float aspect = pad.w / (float)pad.h;
    auto frame_ms = [&] {
      const double t0 = now_seconds();
      r.step();
      return (now_seconds() - t0) * 1000.0;
    };
    const double empty_ms = frame_ms();
    for (int pass = 0; pass < 2; pass++) {
      const bool airbrush = pass == 0;
      const SketchBrush &b = sketch_brush_presets()[airbrush ? 5 : 0];
      r.ed.command("sketch clear");
      const int n = airbrush ? 500 : 300;
      for (int k = 0; k < n; k++) {
        SketchStroke st;
        st.color = b.color, st.width = b.width, st.brush = airbrush ? 5 : 0;
        st.opacity = b.opacity, st.soft = b.soft, st.pressure_to = b.pressure_to, st.min_size = b.min_size;
        const float x = 0.08f + (k / 50) * 0.11f * aspect / 1.2f, y = 0.1f + (k % 50) * 0.016f;
        if (airbrush) st.pts = {{x, y, 0.8f}, {x + 0.05f, y + 0.015f, 1.0f}, {x + 0.1f, y, 0.8f}};
        else st.pts = {{0.05f + k * 0.002f, 0.05f, 0.7f}, {0.05f + k * 0.002f + 0.8f, 0.95f, 0.9f}};
        r.ed.add_sketch_stroke_for_test(st);
      }
      const double ms = frame_ms();
      const Image &fb = r.ed.main_fb_for_test();
      const Vec2 under = airbrush ? Vec2{pad.x + (0.08f + 0.05f) * pad.h, pad.y + (0.1f + 0.0075f) * pad.h}
                                  : Vec2{pad.x + (0.05f + 0.4f) * pad.h, pad.y + 0.5f * pad.h};
      const uint32_t px = fb.pixels[(size_t)under.y * fb.width + (size_t)under.x];
      std::printf("    %d %s strokes: one pad frame %.1f ms (empty %.1f ms); a pixel under one %08X\n", n, airbrush ? "Airbrush" : "diagonal Pencil", ms,
                  empty_ms, (unsigned)px);
      CHECK(r.ed.paper_for_test().strokes.size() == (size_t)n && (px & 0xFFFFFF) != 0xFFFFFFu);
    }
    r.ed.command("redraw changes");
    r.ed.command("draw source scene");
    r.ed.command("sketch off");
  });
}

/* Round 321 (task 0298): the Wheel on the Draw tab - its own set, and the pen held still opening it (SketchBook's
 * marking menu). */
void tests_round321() {
  test("the Wheel over the Draw tab opens its own set (brushes, the Ruler, Fit, Hide Tools); a slice picks the Inker", [] {
    PadRig r;
    using platform::EventType;
    const Vec2 c = r.mid();
    const int x = (int)c.x + 150, y = (int)c.y;
    r.step({PadRig::ev(EventType::MouseMove, x, y)});
    r.step({PadRig::ev(EventType::KeyDown, x, y, ' ')});
    r.step({PadRig::ev(EventType::KeyUp, x, y, ' ')});
    r.step();
    std::printf("    Space over the pad: the Wheel open %d, its set \"%s\"\n", (int)r.ed.quick_menu_open_for_test(), r.ed.wheel_mode_for_test().c_str());
    CHECK(r.ed.quick_menu_open_for_test() && r.ed.wheel_mode_for_test() == "draw");
    /* The Inker is the second slice: its number key picks it (the Wheel's keys 1-8, task 0230). */
    r.step({PadRig::ev(EventType::KeyDown, x, y, '2')});
    r.step({PadRig::ev(EventType::KeyUp, x, y, '2')});
    r.step();
    std::printf("    2 on the Wheel: the brush %d, the Wheel open %d\n", r.ed.sketch_brush_for_test(), (int)r.ed.quick_menu_open_for_test());
    CHECK(r.ed.sketch_brush_for_test() == 2 && !r.ed.quick_menu_open_for_test());
    r.ed.command("sketch off");
  });
  test("the pen held still half a second on the pad opens the Wheel and draws nothing; a pen that moves draws its stroke and opens nothing", [] {
    PadRig r;
    using platform::EventType;
    r.ed.command("sketch place flat");
    const Vec2 c = r.mid();
    const int x = (int)c.x + 150, y = (int)c.y;
    r.step({pen_ev(EventType::MouseMove, x, y)});
    r.step({pen_ev(EventType::MouseDown, x, y)});
    for (int i = 0; i < 40; i++) r.step({pen_ev(EventType::MouseMove, x + (i & 1), y)});  // (0.8 s, a hand's tremble)
    const bool open = r.ed.quick_menu_open_for_test();
    r.step({pen_ev(EventType::MouseUp, x, y)});
    r.step();
    std::printf("    held still: the Wheel open %d (\"%s\"), strokes %zu\n", (int)open, r.ed.wheel_mode_for_test().c_str(), r.ed.sketch_for_test().strokes.size());
    CHECK(open && r.ed.wheel_mode_for_test() == "draw" && r.ed.sketch_for_test().strokes.empty());
    r.step({PadRig::ev(EventType::KeyDown, x, y, platform::KEY_ESCAPE)});
    r.step();
    std::vector<Vec2> pts;
    for (int i = 0; i <= 40; i++) pts.push_back({(float)x + i * 3.0f, (float)y + 20.0f});
    r.stroke(pts);
    std::printf("    moving: the Wheel open %d, strokes %zu\n", (int)r.ed.quick_menu_open_for_test(), r.ed.sketch_for_test().strokes.size());
    CHECK(!r.ed.quick_menu_open_for_test() && r.ed.sketch_for_test().strokes.size() == 1);
    r.ed.command("sketch off");
  });
}

/* Round 320's review: the brushes' preferences, the console's brush verbs, the brush kept to the Draw tab, the Eraser on
 * a scene canvas and a locked layer. */
void tests_round320_review() {
  test("the brushes are kept in the preferences: each brush's size, color and opacity, the one picked, the palette's place, the user's own brushes (at most eight) - read back as they were", [] {
    PadRig r;
    r.ed.command("sketch brush Pen");
    r.ed.command("sketch brush size 8");
    r.ed.command("sketch color ff0000");
    r.ed.command("sketch brush Marker");
    r.ed.command("sketch brush opacity 0.3");
    r.ed.command("sketch brush duplicate");
    const std::string text = r.ed.brush_prefs_text_for_test();
    std::printf("    the preferences' brush lines:\n%s", text.c_str());
    Editor back;
    back.init_headless(1600, 900);
    std::istringstream is(text);
    for (std::string line; std::getline(is, line);) {
      const size_t eq = line.find('=');
      if (eq != std::string::npos) back.brush_pref_for_test(line.substr(0, eq), line.substr(eq + 1));
    }
    back.command("sketch brush Pen");
    const float pen_w = back.sketch_width_for_test();
    const uint32_t pen_c = back.sketch_color_for_test();
    back.command("sketch brush Marker 2");
    std::printf("    read back: the Pen %.1f px %08X; %d brushes, the picked one's opacity %.2f\n", pen_w, (unsigned)pen_c, back.sketch_brush_count_for_test(),
                back.sketch_brush_opacity_for_test());
    CHECK(std::fabs(pen_w - 8.0f) < 1e-4f && (pen_c & 0xFFFFFF) == 0xFF0000u && back.sketch_brush_count_for_test() == 9);
    CHECK(back.sketch_brush_for_test() == 8 && std::fabs(back.sketch_brush_opacity_for_test() - 0.3f) < 1e-4f);
    /* The palette's place is kept. */
    CHECK(back.brush_pref_for_test("draw_palette", "300 200 1"));
    back.command("layout Drawing");
    back.step_frame_headless();
    back.command("window Draw");
    for (int i = 0; i < 3; i++) back.step_frame_headless();
    const Recti pr = back.draw_palette_rect_for_test();
    std::printf("    the palette at (%d, %d)\n", pr.x, pr.y);
    CHECK(pr.x == 300 && pr.y == 200);
    /* Eight of the user's own at most; Delete takes one (a preset can't go). */
    for (int i = 0; i < 9; i++) r.ed.command("sketch brush duplicate");
    std::printf("    after nine more duplicates: %d brushes\n", r.ed.sketch_brush_count_for_test());
    CHECK(r.ed.sketch_brush_count_for_test() == 16);
    r.ed.command("sketch brush delete");
    CHECK(r.ed.sketch_brush_count_for_test() == 15 && r.ed.sketch_brush_for_test() == 1);
    r.ed.command("sketch brush delete");  // (the Pen: a preset stays)
    CHECK(r.ed.sketch_brush_count_for_test() == 15);
    /* A NaN in a brush line is skipped. */
    CHECK(back.brush_pref_for_test("sketch_brush", "Pen|0|nan|1|0|1|0|nan|4278190080|-1"));
    back.command("sketch brush Pen");
    CHECK(std::isfinite(back.sketch_width_for_test()));
    r.ed.command("sketch off");
  });
  test("the console's brush verbs: list, size, edge, min, pressure, smaller / larger, fainter / stronger, reset", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("sketch brush list");
    ed.command("sketch brush Inker");
    ed.command("sketch brush size 12");
    CHECK(std::fabs(ed.sketch_width_for_test() - 12.0f) < 1e-4f);
    ed.command("sketch brush edge 0.4");
    ed.command("sketch brush min 0.25");
    ed.command("sketch brush pressure both");
    ed.command("sketch on");
    ed.command("sketchstroke 300 300 400 320");
    ed.command("sketch off");
    const Sketch &s = ed.sketch_for_test();
    CHECK(!s.strokes.empty());
    /* A stroke made in the Scene view is a plain pen's (the brush is the Draw tab's: review 320), at the pen's width. */
    if (!s.strokes.empty()) CHECK(s.strokes.back().soft == 0.0f && s.strokes.back().pressure_to == 1 && std::fabs(s.strokes.back().width - 12.0f) < 1e-4f);
    ed.command("sketch brush reset");
    CHECK(std::fabs(ed.sketch_width_for_test() - 4.0f) < 1e-4f);
    ed.command("sketch brush larger");
    ed.command("sketch brush smaller");
    CHECK(std::fabs(ed.sketch_width_for_test() - 4.0f) < 1e-3f);
    const float o = ed.sketch_brush_opacity_for_test();
    ed.command("sketch brush fainter");
    CHECK(std::fabs(ed.sketch_brush_opacity_for_test() - (o - 0.1f)) < 1e-4f);
    ed.command("sketch brush stronger");
    CHECK(std::fabs(ed.sketch_brush_opacity_for_test() - o) < 1e-4f);
    ed.command("sketch brush nothing-by-that-name");
    CHECK(ed.sketch_brush_for_test() == 2);
  });
  test("the Draw tab's Eraser picked: the Scene view's pen still draws there; on a ground canvas the Eraser cuts where it crosses in perspective; a locked layer's strokes stay", [] {
    PadRig r;
    r.ed.command("sketch brush Eraser");
    r.ed.command("sketch on");
    r.ed.command("sketchstroke 300 300 400 320");  // (the Scene view's pixels: a stroke, not an erase)
    CHECK(r.ed.sketch_for_test().strokes.size() == 1);
    r.ed.command("sketch clear");
    /* A ground line from near to far, cut at its middle on screen. */
    r.ed.command("sketch place flat");
    r.ed.command("sketch correct none");
    r.ed.command("sketchcanvas ground");
    const Vec2 c = r.mid();
    r.ed.command("sketch brush Pen");
    std::vector<Vec2> pts;
    for (int i = 0; i <= 20; i++) pts.push_back({c.x - 150.0f + i * 15.0f, c.y + 120.0f - i * 9.0f});
    r.stroke(pts);
    const size_t before = r.ed.sketch_for_test().strokes.size();
    CHECK(before == 1);
    CHECK(r.click("brush:Eraser"));
    const Vec2 mid = pts[10];
    using platform::EventType;
    r.step({pen_ev(EventType::MouseMove, (int)mid.x - 40, (int)mid.y)});
    r.step({pen_ev(EventType::MouseDown, (int)mid.x - 40, (int)mid.y)});
    for (int i = 1; i <= 8; i++) r.step({pen_ev(EventType::MouseMove, (int)mid.x - 40 + i * 10, (int)mid.y)});
    r.step({pen_ev(EventType::MouseUp, (int)mid.x + 40, (int)mid.y)});
    r.step();
    const Sketch &s = r.ed.sketch_for_test();
    std::printf("    the ground line cut at its middle on screen: %zu pieces\n", s.strokes.size());
    bool where = s.strokes.size() == 2;
    for (const SketchStroke &st : s.strokes) {  // (no piece ends within the Eraser's reach of the cut's middle, both run out to their ends)
      Vec2 a, b;
      where = where && r.ed.sketch_stroke_px_for_pad_test(st, st.pts.front(), a) && r.ed.sketch_stroke_px_for_pad_test(st, st.pts.back(), b);
      where = where && std::min(length(a - mid), length(b - mid)) > 6.0f && std::min(length(a - mid), length(b - mid)) < 40.0f;
    }
    CHECK(where);
    /* A locked layer's strokes stay. */
    r.ed.command("sketch layer lock");
    const size_t locked = s.strokes.size();
    r.step({pen_ev(EventType::MouseMove, (int)pts[3].x, (int)pts[3].y - 30)});
    r.step({pen_ev(EventType::MouseDown, (int)pts[3].x, (int)pts[3].y - 30)});
    for (int i = 1; i <= 6; i++) r.step({pen_ev(EventType::MouseMove, (int)pts[3].x, (int)pts[3].y - 30 + i * 10)});
    r.step({pen_ev(EventType::MouseUp, (int)pts[3].x, (int)pts[3].y + 30)});
    CHECK(r.ed.sketch_for_test().strokes.size() == locked);
    r.ed.command("sketch off");
  });
}

/* Round 323 (task 0303): a pen display's dial and express keys (XPPen's Artist 13.3 Pro V2: its keys send Photoshop's
 * shortcuts, its dial a key pair or the scroll wheel). */
/* Round 324: Paper is a page of its own - the Scene view shows no sketch and takes no pen while it is the source. */
void tests_round324_papers();

void tests_round324() {
  tests_round324_papers();
  test("with the Draw tab's source Paper, the Scene view neither shows the sketch nor draws with the pen; a camera source shows the same strokes again", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    ed.command("sketch on");
    ed.command("sketch correct none");
    pen_stroke(ed, line_pts({250, 260}, {450, 260}, 20));
    const Sketch &s = ed.sketch_for_test();
    CHECK(s.strokes.size() == 1 && ed.mode_name_for_test() == "Sketch");
    /* The pixels of a band round the stroke. */
    auto band = [&] {
      ed.step_frame_headless();
      const Image *img = ed.ui_for_test().canvas.target();
      const Recti r = ed.scene_rect_for_test();
      std::vector<uint32_t> out;
      for (int y = r.y + 250; y < r.y + 270; y++)
        for (int x = r.x + 270; x < r.x + 430; x++) out.push_back(img->pixels[(size_t)y * img->width + x]);
      return out;
    };
    const std::vector<uint32_t> shown = band();
    ed.command("draw source paper");
    const std::vector<uint32_t> paper = band();
    size_t differ = 0;
    for (size_t i = 0; i < shown.size(); i++) differ += shown[i] != paper[i];
    std::printf("    %zu of %zu pixels round the stroke change when the source is Paper\n", differ, shown.size());
    CHECK(differ > 100);
    CHECK(ed.mode_name_for_test() != "Sketch");
    ed.command("draw source scene");
    const std::vector<uint32_t> back = band();
    size_t back_differ = 0;
    for (size_t i = 0; i < shown.size(); i++) back_differ += shown[i] != back[i];
    std::printf("    back on the Scene camera: %zu pixels differ, mode %s\n", back_differ, ed.mode_name_for_test().c_str());
    CHECK(back_differ < 20 && ed.mode_name_for_test() == "Sketch");
    /* On Paper, a pen stroke over the Scene view draws nothing (the view takes it as a click of its own). */
    ed.command("draw source paper");
    pen_stroke(ed, line_pts({250, 400}, {450, 420}, 20));
    CHECK(s.strokes.size() == 1);
    ed.command("draw source scene");
    pen_stroke(ed, line_pts({250, 400}, {450, 420}, 20));
    CHECK(s.strokes.size() == 2);
    ed.command("sketch off");
  });
}

/* The scratch project's papers removed: earlier tests' papers would fill the Open Paper list (review 324). */
static void clear_papers(Editor &ed) {
  const std::string dir = fs::join(ed.assets_dir_for_test(), "Papers");
  for (const DirEntry &e : fs::list(dir))
    if (!e.is_dir) fs::remove_file(fs::join(dir, e.name));
}

/* Papers of their own (round 324): strokes on the pad's Paper go to the open paper, not the scene. */
void tests_round324_papers() {
  {
    Editor ed;
    ed.init_headless(400, 300);
    clear_papers(ed);
  }
  test("papers: a stroke on Paper lands in the open paper, not the scene's sketch; a second paper keeps its own strokes; each is saved and opens again; More > Paper lists them", [] {
    PadRig r;
    r.ed.command("sketch place flat");
    r.ed.command("sketch correct none");
    CHECK(r.click("draw:More") && r.hover("submenu:Source") && r.click("menu:Paper"));
    r.ed.command("paper new Round324 A");
    r.step();
    const std::string a = r.ed.paper_name_for_test();
    const Vec2 c = r.mid();
    const size_t scene_before = r.ed.sketch_for_test().strokes.size();
    r.stroke(line_pts({c.x - 100, c.y}, {c.x + 100, c.y + 10}, 20));
    CHECK(r.ed.paper_for_test().strokes.size() == 1 && r.ed.sketch_for_test().strokes.size() == scene_before);
    CHECK(r.click("draw:More") && r.hover("submenu:Paper") && r.click("menu:New Paper"));
    const std::string b = r.ed.paper_name_for_test();
    std::printf("    papers %s and %s\n", a.c_str(), b.c_str());
    CHECK(b != a && r.ed.paper_for_test().strokes.empty());
    r.stroke(line_pts({c.x - 100, c.y - 60}, {c.x + 100, c.y - 50}, 20));
    r.stroke(line_pts({c.x - 100, c.y + 60}, {c.x + 100, c.y + 70}, 20));
    CHECK(r.ed.paper_for_test().strokes.size() == 2);
    /* Open the first again from the menu: its one stroke, from its file. */
    CHECK(r.click("draw:More") && r.hover("submenu:Paper") && r.hover("submenu:Open Paper") && r.click("menu:" + a));
    CHECK(r.ed.paper_name_for_test() == a && r.ed.paper_for_test().strokes.size() == 1);
    /* The second, in a new editor (its file only). */
    r.ed.command("paper save");
    {
      PadRig r2;
      r2.ed.command("draw source paper");
      r2.ed.command("paper open " + b);
      CHECK(r2.ed.paper_name_for_test() == b && r2.ed.paper_for_test().strokes.size() == 2);
      if (r2.ed.paper_for_test().strokes.size() == 2) CHECK(r2.ed.paper_for_test().strokes[0].brush == r.ed.paper_for_test().strokes[0].brush);
      r2.ed.command("paper delete");  // (the test's papers go to the scratch trash)
      r2.ed.command("paper open " + a);
      r2.ed.command("paper delete");
      r2.ed.command("sketch off");
    }
    r.ed.command("draw source scene");
    r.ed.command("sketch off");
  });
  test("papers: Ctrl+Z over the pad takes the paper's stroke back, not a scene edit; the paper saves itself a second after a change", [] {
    PadRig r;
    using platform::EventType;
    r.ed.command("sketch place flat");
    r.ed.command("sketch correct none");
    r.ed.command("draw source paper");
    r.ed.command("paper new Round324 Undo");
    r.step();
    r.ed.command("create Cube");  // (a scene edit before the stroke)
    const size_t objects = r.ed.scene().object_count();
    const Vec2 c = r.mid();
    r.stroke(line_pts({c.x - 80, c.y}, {c.x + 80, c.y}, 16));
    CHECK(r.ed.paper_for_test().strokes.size() == 1 && r.ed.paper_undo_depth_for_test() >= 1 && r.ed.paper_dirty_for_test());
    platform::Event d = PadRig::ev(EventType::KeyDown, (int)c.x, (int)c.y, platform::KEY_Z), u = PadRig::ev(EventType::KeyUp, (int)c.x, (int)c.y, platform::KEY_Z);
    d.mods = u.mods = platform::MOD_CTRL;
    r.step({PadRig::ev(EventType::MouseMove, (int)c.x, (int)c.y)});
    r.step({d});
    r.step({u});
    CHECK(r.ed.paper_for_test().strokes.empty() && r.ed.scene().object_count() == objects);
    CHECK(r.click("draw:More") && r.click("menu:Redo") && r.ed.paper_for_test().strokes.size() == 1);
    r.ed.set_clock_for_test(r.ed.clock_for_test() + 1.5);
    r.step();
    CHECK(!r.ed.paper_dirty_for_test());
    r.ed.command("paper delete");
    r.ed.command("draw source scene");
    r.ed.command("sketch off");
  });
  test("papers: a perspective guide on Paper is the paper's - its vanishing point dragged moves neither the scene's guide nor the Scene camera; Build and Lift are refused", [] {
    PadRig r;
    using platform::EventType;
    r.ed.command("sketch correct none");
    r.ed.command("sketchguide perspective 2");  // (the scene's guide first, in the Scene view)
    r.step();
    const Sketch &scene = r.ed.sketch_for_test();
    const Vec2 scene_vp = scene.vp[0];
    const SceneCamera cam0 = r.ed.scene_camera_for_test();
    r.ed.command("draw source paper");
    r.ed.command("paper new Round324 Guide");
    r.step();
    r.step({PadRig::ev(EventType::MouseMove, (int)r.mid().x, (int)r.mid().y)});  // (the commands act in the view under the pointer)
    r.ed.command("sketchguide perspective 2");
    r.ed.command("sketchguide vp 0 0.3 0.4");
    r.step();
    const Sketch &paper = r.ed.paper_for_test();
    std::printf("    paper's point (%.2f, %.2f), the scene's (%.2f, %.2f) as before (%.2f, %.2f)\n", paper.vp[0].x, paper.vp[0].y, scene.vp[0].x, scene.vp[0].y, scene_vp.x, scene_vp.y);
    CHECK(paper.perspective == 2 && std::fabs(paper.vp[0].x - 0.3f) < 1e-4f && !paper.follow_camera);
    CHECK(scene.vp[0].x == scene_vp.x && scene.vp[0].y == scene_vp.y);
    const SceneCamera cam1 = r.ed.scene_camera_for_test();
    CHECK(cam1.yaw == cam0.yaw && cam1.pitch == cam0.pitch && cam1.pivot.x == cam0.pivot.x && cam1.distance == cam0.distance);
    r.ed.command("sketchguide follow on");
    CHECK(!paper.follow_camera);
    const size_t objects = r.ed.scene().object_count();
    r.ed.command("sketchbuild box");
    r.ed.command("sketchlift");
    CHECK(r.ed.scene().object_count() == objects);
    r.ed.command("paper delete");
    r.ed.command("draw source scene");
    r.ed.command("sketchguide perspective off");
    r.ed.command("sketch off");
  });
  test("papers (review 324): with the Draw tab hidden behind the Board, sketchguide, sketch clear and sketchstroke still act on the paper, never the scene's sketch; the bands round the page are painted", [] {
    PadRig r;
    r.ed.command("sketch correct none");
    r.ed.command("draw source paper");
    r.ed.command("paper new Round324 Hidden");
    r.step();
    /* The bands: the paper is narrower than the tab, so its sides are the surround, not an old picture. */
    const Recti pic = r.ed.sketch_view_rect_for_test(), pad = r.ed.pad_rect_for_test();
    const Image &fb = r.ed.main_fb_for_test();
    const uint32_t band = fb.pixels[(size_t)(pad.y + pad.h / 2) * fb.width + (size_t)(pad.x + 2)];
    std::printf("    the page %dx%d in a pad %dx%d; the band %08X\n", pic.w, pic.h, pad.w, pad.h, (unsigned)band);
    CHECK(pic.w < pad.w && band == 0xFF2E2E30u);
    const Vec2 c = r.mid();
    r.stroke(line_pts({c.x - 50, c.y}, {c.x + 50, c.y}, 10));
    CHECK(r.ed.paper_for_test().strokes.size() == 1);
    const Sketch &scene = r.ed.sketch_for_test();
    const size_t scene_strokes = scene.strokes.size();
    const Vec2 scene_vp = scene.vp[0];
    const int scene_persp = scene.perspective;
    r.ed.command("window Board");  // (the Draw tab now behind the Board: not drawn)
    for (int i = 0; i < 4; i++) r.step();
    r.ed.command("sketchguide perspective 2");
    r.ed.command("sketchguide vp 0 0.25 0.45");
    r.ed.command("sketchstroke 10 10 60 20 110 30");
    CHECK(r.ed.paper_for_test().perspective == 2 && std::fabs(r.ed.paper_for_test().vp[0].x - 0.25f) < 1e-4f && r.ed.paper_for_test().strokes.size() == 2);
    r.ed.command("sketch clear");
    CHECK(r.ed.paper_for_test().strokes.empty());
    CHECK(scene.strokes.size() == scene_strokes && scene.perspective == scene_persp && scene.vp[0].x == scene_vp.x);
    r.ed.command("window Draw");
    r.step();
    /* A stroke begun in the band beside the page draws nothing. */
    r.stroke(line_pts({(float)pad.x + 4, c.y}, {(float)pad.x + 30, c.y + 5}, 8));
    CHECK(r.ed.paper_for_test().strokes.empty());
    r.ed.command("paper delete");
    r.ed.command("draw source scene");
    r.ed.command("sketch off");
  });
  test("papers (review 324): the open paper picked again keeps its unsaved stroke; a paper from outside the project is copied in under a free name; a rename to nothing is refused; the Game view takes no pen on Paper", [] {
    PadRig r;
    r.ed.command("sketch place flat");
    r.ed.command("sketch correct none");
    r.ed.command("draw source paper");
    r.ed.command("paper new Round324 Keep");
    r.step();
    r.step({PadRig::ev(platform::EventType::MouseMove, (int)r.mid().x, (int)r.mid().y)});
    const Vec2 c = r.mid();
    r.stroke(line_pts({c.x - 50, c.y}, {c.x + 50, c.y}, 10));
    CHECK(r.ed.paper_dirty_for_test());
    r.ed.command("paper open Round324 Keep");  // (within the second: before the autosave)
    CHECK(r.ed.paper_for_test().strokes.size() == 1 && r.ed.paper_undo_depth_for_test() >= 1);
    r.ed.command("paper rename ...");
    CHECK(r.ed.paper_name_for_test() == "Round324 Keep");
    /* Outside the project: a copy in Assets/Papers, the outside file left alone. */
    r.ed.command("paper save");
    const std::string outside = fs::join(fs::temp_dir(), "blendity_round324_outside");
    fs::make_dirs(outside);
    const std::string out_file = fs::join(outside, "Round324 Keep.paper");
    CHECK(fs::copy_file(fs::join(fs::join(r.ed.assets_dir_for_test(), "Papers"), "Round324 Keep.paper"), out_file) || fs::exists(out_file));
    r.ed.command("paper open " + out_file);
    std::printf("    opened from outside as %s\n", r.ed.paper_name_for_test().c_str());
    CHECK(r.ed.paper_name_for_test() == "Round324 Keep 2" && r.ed.paper_for_test().strokes.size() == 1);
    fs::remove_file(out_file);
    r.ed.command("paper delete");
    r.ed.command("paper open Round324 Keep");
    r.ed.command("paper delete");
    r.ed.command("draw source scene");
    r.ed.command("sketch off");
  });
  test("papers (review 324): on Paper a pen stroke over the Game view draws nothing in the scene; a paper of 500 Airbrush strokes saves (time printed)", [] {
    Editor ed;
    using platform::EventType;
    ed.init_headless(1600, 1000);
    ed.set_clock_for_test(100.0);
    ed.command("layout 2 by 3");
    ed.step_frame_headless();
    ed.command("sketch on");
    ed.command("draw source paper");
    ed.command("paper new Round324 Game");
    const size_t before = ed.sketch_for_test().strokes.size();
    const Recti g = ed.game_rect_for_test();
    const int x0 = g.x + g.w / 3, y0 = g.y + g.h / 2;
    ed.step_frame_headless({pen_ev(EventType::MouseMove, x0, y0)});
    ed.step_frame_headless({pen_ev(EventType::MouseDown, x0, y0)});
    for (int i = 1; i <= 10; i++) ed.step_frame_headless({pen_ev(EventType::MouseMove, x0 + 20 * i, y0 + 3 * i)});
    ed.step_frame_headless({pen_ev(EventType::MouseUp, x0 + 200, y0 + 30)});
    CHECK(ed.sketch_for_test().strokes.size() == before && ed.paper_for_test().strokes.empty());
    /* The autosave's cost: 500 Airbrush strokes, as round 320's timing. */
    const SketchBrush &b = sketch_brush_presets()[5];
    for (int k = 0; k < 500; k++) {
      SketchStroke st;
      st.color = b.color, st.width = b.width, st.brush = 5, st.opacity = b.opacity, st.soft = b.soft;
      const float x = 0.1f + (k / 50) * 0.1f, y = 0.1f + (k % 50) * 0.016f;
      for (int i = 0; i < 40; i++) st.pts.push_back({x + i * 0.003f, y + 0.01f * std::sin(i * 0.3f), 0.8f}), st.raw.push_back(st.pts.back());
      ed.add_sketch_stroke_for_test(st);
    }
    const double t0 = now_seconds();
    ed.command("paper save");
    const double t1 = now_seconds();
    std::printf("    a paper of 500 Airbrush strokes (40 points each): saved in %.1f ms\n", (t1 - t0) * 1000.0);
    ed.command("paper delete");
    ed.command("draw source scene");
    ed.command("sketch off");
  });
  test("a vanishing point set from the console while the Scene view is a hidden tab (an empty rect) leaves the guide and the camera finite", [] {
    PadRig r;  // (the Drawing layout: the Scene view a tab behind the Draw tab)
    r.ed.command("draw source scene");
    r.ed.command("sketchguide perspective 2");
    r.ed.command("sketchguide vp 0 0.3 0.4");
    r.step();
    const Sketch &s = r.ed.sketch_for_test();
    const SceneCamera &cam = r.ed.scene_camera_for_test();
    std::printf("    the scene's point (%.2f, %.2f), the camera yaw %.1f pitch %.1f\n", s.vp[0].x, s.vp[0].y, cam.yaw, cam.pitch);
    CHECK(std::isfinite(s.vp[0].x) && std::isfinite(s.vp[0].y) && std::isfinite(s.vp[1].x) && std::isfinite(cam.yaw) && std::isfinite(cam.pitch));
    r.ed.command("sketchguide perspective off");
    r.ed.command("sketch off");
  });
}

void tests_round323() {
  test("a pen display's keys over the pad: Ctrl+= / Ctrl+Shift+= and Ctrl+- zoom about the pen, Ctrl+1 is 100%, Ctrl+0 fits, 4 and 6 turn the canvas 15 degrees, 5 sets it upright", [] {
    PadRig r;
    using platform::EventType;
    const Vec2 c = r.mid(), at{c.x + 120.0f, c.y + 40.0f};
    auto key = [&](int k, int mods = 0) {
      platform::Event d = PadRig::ev(EventType::KeyDown, (int)at.x, (int)at.y, k), u = PadRig::ev(EventType::KeyUp, (int)at.x, (int)at.y, k);
      d.mods = u.mods = mods;
      r.step({PadRig::ev(EventType::MouseMove, (int)at.x, (int)at.y)});
      r.step({d});
      r.step({u});
    };
    const auto &v = r.ed.pad_view_for_test();
    const Vec2 q0 = r.ed.pad_from_screen_for_test(at);
    key(platform::KEY_EQUALS, platform::MOD_CTRL);
    const Vec2 s1 = r.ed.pad_to_screen_for_test(c + (q0 - c) * v.zoom);
    std::printf("    Ctrl+=: zoom %.3f, the spot under the pen at (%.1f, %.1f)\n", v.zoom, s1.x, s1.y);
    CHECK(std::fabs(v.zoom - 1.25f) < 1e-3f && length(s1 - at) < 1.0f);
    key(platform::KEY_EQUALS, platform::MOD_CTRL | platform::MOD_SHIFT);
    CHECK(std::fabs(v.zoom - 1.5625f) < 1e-3f);
    key(platform::KEY_MINUS, platform::MOD_CTRL);
    CHECK(std::fabs(v.zoom - 1.25f) < 1e-3f);
    key('1', platform::MOD_CTRL);
    CHECK(std::fabs(v.zoom - 1.0f) < 1e-4f);
    key('6');
    CHECK(std::fabs(v.angle - 15.0f) < 1e-3f);
    key('4');
    key('4');
    CHECK(std::fabs(v.angle + 15.0f) < 1e-3f);
    key('5');
    CHECK(v.angle == 0.0f);
    r.ed.command("draw view zoom 3");
    key('0', platform::MOD_CTRL);
    CHECK(v.zoom == 1.0f && v.pan_x == 0.0f);
    for (const char *id : {"draw.zoom_in", "draw.zoom_out", "draw.zoom_actual", "draw.turn_left", "draw.turn_right", "draw.turn_reset"}) CHECK(r.ed.run_action_for_test(id));
    r.ed.command("sketch off");
  });
  test("the wheel over the pad (a dial set to scroll) does what More > Wheel / Dial says: zoom, the brush's size, the canvas's turn or its opacity; Ctrl with it always zooms; a sideways wheel turns the canvas", [] {
    PadRig r;
    using platform::EventType;
    const Vec2 c = r.mid();
    const int x = (int)c.x + 100, y = (int)c.y;
    auto wheel = [&](float dy, float dx = 0.0f, int mods = 0) {
      platform::Event w = PadRig::ev(EventType::Wheel, x, y);
      w.wheel_y = dy, w.wheel_x = dx, w.mods = mods;
      r.step({PadRig::ev(EventType::MouseMove, x, y)});
      r.step({w});
    };
    const auto &v = r.ed.pad_view_for_test();
    CHECK(r.click("draw:More") && r.hover("submenu:Wheel / Dial") && r.click("menu:Brush Size") && r.ed.pad_wheel_mode_for_test() == 1);
    const float w0 = r.ed.sketch_width_for_test();
    wheel(2.0f);
    std::printf("    size: %.2f -> %.2f, zoom %.2f\n", w0, r.ed.sketch_width_for_test(), v.zoom);
    CHECK(std::fabs(r.ed.sketch_width_for_test() - w0 * 1.21f) < 1e-3f && v.zoom == 1.0f);
    wheel(1.0f, 0.0f, platform::MOD_CTRL);
    CHECK(std::fabs(v.zoom - 1.15f) < 1e-3f);
    r.ed.command("draw view fit");
    r.ed.command("draw wheel turn");
    wheel(-2.0f);
    CHECK(std::fabs(v.angle + 10.0f) < 1e-3f);
    r.ed.command("draw wheel opacity");
    const float o0 = r.ed.sketch_brush_opacity_for_test();
    wheel(-2.0f);
    CHECK(std::fabs(r.ed.sketch_brush_opacity_for_test() - std::max(0.02f, o0 - 0.1f)) < 1e-4f);
    r.ed.command("draw view fit");
    r.ed.command("draw wheel zoom");
    wheel(0.0f, 3.0f);
    CHECK(std::fabs(v.angle - 15.0f) < 1e-3f && v.zoom == 1.0f);
    /* Kept in the preferences. */
    r.ed.command("draw wheel size");
    const std::string text = r.ed.brush_prefs_text_for_test();
    Editor back;
    back.init_headless(800, 600);
    CHECK(text.find("draw_wheel=1") != std::string::npos && back.brush_pref_for_test("draw_wheel", "1") && back.pad_wheel_mode_for_test() == 1);
    r.ed.command("draw wheel nothing");  // (the usage: nothing changes)
    CHECK(r.ed.pad_wheel_mode_for_test() == 1);
    r.ed.command("sketch off");
  });
}

/* Round 388 (task 0365): Photoshop's blend modes, clipping and layer masks, selections with fill and delete. */
static void tests_round388() {
  test("sketch blend modes (round 388): Photoshop's 27 by name; the separable ones by their formulas on a known pair of colours; Hue, Saturation and Color keep the backdrop's luminosity, Luminosity takes the source's; Darker Color picks the darker", [] {
    auto rgb = [](int r, int g, int b) { return (uint32_t)((r << 16) | (g << 8) | b); };
    auto r_of = [](uint32_t c) { return (int)((c >> 16) & 255); };
    auto lum = [](uint32_t c) { return 0.3f * ((c >> 16) & 255) + 0.59f * ((c >> 8) & 255) + 0.11f * (c & 255); };
    const uint32_t d = rgb(64, 128, 192), s = rgb(153, 51, 230);  // (R: d 0.25, s 0.6)
    CHECK(kSketchBlendCount == 27 && sketch_blend_index("soft-light") == kSketchSoftLight && sketch_blend_index("LINEAR dodge") == kSketchLinearDodge &&
          sketch_blend_index("nope") == -1 && std::string(sketch_blend_name(kSketchHardMix)) == "Hard Mix");
    struct Want {
      int mode, r;
    };
    /* R by hand: Multiply 0.15, Screen 0.70, Overlay (d < 0.5) 2ds = 0.30, Darken 0.25, Lighten 0.6, Color Burn 1-min(1, 0.75/0.6) = 0,
     * Color Dodge 0.25/0.4 = 0.625, Linear Burn 0 (clamped), Linear Dodge 0.85, Soft Light (s > 0.5, d <= 0.25: D = 0.5) 0.25 + 0.2 * 0.25 = 0.30,
     * Hard Light 1 - 2 * 0.75 * 0.4 = 0.40, Vivid Light dodge(0.25, 0.2) = 0.3125, Linear Light 0.45, Pin Light max(0.25, 0.2) = 0.25,
     * Hard Mix 0.85 < 1: 0, Difference 0.35, Exclusion 0.85 - 0.3 = 0.55, Subtract 0, Divide 0.25/0.6 = 0.4167. */
    const Want want[] = {{kSketchMultiply, 38}, {kSketchScreen, 179}, {kSketchOverlay, 77}, {kSketchDarken, 64}, {kSketchLighten, 153}, {kSketchColorBurn, 0},
                         {kSketchColorDodge, 160}, {kSketchLinearBurn, 0}, {kSketchLinearDodge, 217}, {kSketchSoftLight, 77}, {kSketchHardLight, 102},
                         {kSketchVividLight, 80}, {kSketchLinearLight, 115}, {kSketchPinLight, 64}, {kSketchHardMix, 0}, {kSketchDifference, 89},
                         {kSketchExclusion, 140}, {kSketchSubtract, 0}, {kSketchDivide, 107}};
    int worst = 0;
    for (const Want &w : want) {
      const int got = r_of(sketch_blend_rgb(d, s, w.mode));
      if (std::abs(got - w.r) > std::abs(worst)) worst = got - w.r;
      if (std::abs(got - w.r) > 1) std::printf("    %s: R %d, wanted %d\n", sketch_blend_name(w.mode), got, w.r);
    }
    std::printf("    19 separable modes on R: worst %d off\n", worst);
    CHECK(std::abs(worst) <= 1);
    const float ld = lum(d), ls = lum(s);
    const float hue = lum(sketch_blend_rgb(d, s, kSketchHue)), satu = lum(sketch_blend_rgb(d, s, kSketchSaturation)), col = lum(sketch_blend_rgb(d, s, kSketchColor)),
                lumi = lum(sketch_blend_rgb(d, s, kSketchLuminosity));
    std::printf("    luminosity: backdrop %.1f, source %.1f; Hue %.1f, Saturation %.1f, Color %.1f, Luminosity %.1f\n", ld, ls, hue, satu, col, lumi);
    CHECK(std::fabs(hue - ld) < 1.5f && std::fabs(satu - ld) < 1.5f && std::fabs(col - ld) < 1.5f && std::fabs(lumi - ls) < 1.5f);
    CHECK(sketch_blend_rgb(d, s, kSketchDarkerColor) == d && sketch_blend_rgb(d, s, kSketchLighterColor) == s);
  });
  test("clipping and layer masks (round 388): a layer clipped to the one under it shows only where that one is, released it shows whole; a mask from a selection shows the layer only inside it, inverted only outside, off whole; Dissolve puts whole pixels down", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const Recti s = ed.scene_rect_for_test();
    auto px_at = [&](int x, int y) {
      const Image &fb = ed.main_fb_for_test();
      return fb.pixels[(size_t)y * fb.width + x];
    };
    auto blue = [](uint32_t c) { return (int)(c & 255); };
    auto red = [](uint32_t c) { return (int)((c >> 16) & 255); };
    auto is_line = [](uint32_t c) { return (c & 255) > 240 && ((c >> 16) & 255) < 30 && ((c >> 8) & 255) < 30; };  // (the blue line, not the grey ground)
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch width 30");
    const int y1 = s.h * 3 / 10, y2 = y1 * 2, xs = s.w / 5, xe = s.w * 4 / 5, xl = s.x + s.w * 3 / 10, xr = s.x + s.w * 7 / 10;
    auto line = [&](int y) { ed.command(strprintf("sketchstroke %d %d %d %d", xs, y, xe, y)); };
    ed.command("sketch color FF0000");
    line(y1);
    ed.command("sketch layer add Blue");
    ed.command("sketch color 0000FF");
    line(y1);
    line(y2);
    ed.step_frame_headless();
    const bool both_blue = blue(px_at(xl, s.y + y1)) > 200 && blue(px_at(xl, s.y + y2)) > 200;
    ed.command("sketch layer clip");
    ed.step_frame_headless();
    const uint32_t on_red = px_at(xl, s.y + y1), off_red = px_at(xl, s.y + y2);
    std::printf("    clipped: over the red %06X, where the red isn't %06X\n", on_red & 0xFFFFFF, off_red & 0xFFFFFF);
    CHECK(both_blue && is_line(on_red) && !is_line(off_red) && ed.sketch_for_test().layers[1].clip);
    /* The base hidden: what is clipped to it hides too (review 388: it had read a stale base). */
    ed.command("sketch layer 0");
    ed.command("sketch hide");
    ed.step_frame_headless();
    const bool hidden_with_base = !is_line(px_at(xl, s.y + y1));
    ed.command("sketch show");
    ed.command("sketch layer 1");
    std::printf("    the base hidden: the clipped layer hidden too %d\n", (int)hidden_with_base);
    CHECK(hidden_with_base);
    ed.command("sketch layer clip");
    ed.step_frame_headless();
    CHECK(blue(px_at(xl, s.y + y2)) > 200 && !ed.sketch_for_test().layers[1].clip);
    /* A mask from a selection over the left half of the lines. */
    ed.command(strprintf("sketch select rect %d %d %d %d", s.w / 10, s.h / 10, s.w / 2, s.h * 9 / 10));
    ed.command("sketch layer mask add");
    ed.step_frame_headless();
    const bool left_shows = is_line(px_at(xl, s.y + y2)), right_hidden = !is_line(px_at(xr, s.y + y2));
    ed.command("sketch layer mask invert");
    ed.step_frame_headless();
    const bool inverted = !is_line(px_at(xl, s.y + y2)) && is_line(px_at(xr, s.y + y2));
    ed.command("sketch layer mask off");
    ed.step_frame_headless();
    const bool off_whole = is_line(px_at(xl, s.y + y2)) && is_line(px_at(xr, s.y + y2));
    std::printf("    mask: left shows %d, right hidden %d; inverted %d; off, whole %d\n", (int)left_shows, (int)right_hidden, (int)inverted, (int)off_whole);
    CHECK(left_shows && right_hidden && inverted && off_whole);
    ed.command("sketch layer mask delete");
    /* Dissolve at half opacity: along the blue line over the background, pixels are either the line or the background. */
    ed.command("sketch opacity 0.5");
    ed.command("sketch layer blend dissolve");
    ed.step_frame_headless();
    int full = 0, none = 0, mixed = 0;
    const uint32_t ground = px_at(xl, s.y + y2 + s.h / 10);  // (the ground beside the line)
    for (int x = xl; x < xr; x++) {
      const uint32_t c = px_at(x, s.y + y2);
      if (is_line(c)) full++;
      else if (std::abs(blue(c) - blue(ground)) < 8 && std::abs(red(c) - red(ground)) < 8) none++;
      else mixed++;
    }
    std::printf("    Dissolve at 0.5: %d pixels the line, %d the background, %d between\n", full, none, mixed);
    CHECK(full > 50 && none > 50 && mixed < (full + none) / 10);
    ed.command("sketch layer blend soft light");
    CHECK(ed.sketch_for_test().layers[1].blend == kSketchSoftLight);
    ed.command("sketch off");
  });
  test("clipping in a stack (round 388, re-check): a layer clipped right above a group clips to the group's picture, not to the layer under the group; two layers clipped to one base both show over it, the base's opacity carried; a Select drag with the pen's eraser end selects and erases nothing", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const Recti s = ed.scene_rect_for_test();
    auto px_at = [&](int x, int y) {
      const Image &fb = ed.main_fb_for_test();
      return fb.pixels[(size_t)y * fb.width + x];
    };
    auto is_blue = [](uint32_t c) { return (c & 255) > 240 && ((c >> 16) & 255) < 30 && ((c >> 8) & 255) < 30; };
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch width 30");
    const int y1 = s.h * 2 / 10, y3 = s.h * 6 / 10, xs = s.w / 5, xe = s.w * 4 / 5, xm = s.x + s.w / 2;
    auto line = [&](int y) { ed.command(strprintf("sketchstroke %d %d %d %d", xs, y, xe, y)); };
    ed.command("sketch color FF0000");
    line(y3);  // (layer 0: red, low)
    ed.command("sketch layer add Lines");
    ed.command("sketch color 00C000");
    line(y1);  // (layer 1: green, high)
    ed.command("sketch layer group G");  // (layer 1 in a group, the group above it)
    ed.command("sketch layer add Shade");
    ed.command("sketch color 0000FF");
    line(y1);
    line(y3);
    ed.command("sketch layer clip");
    ed.step_frame_headless();
    const Sketch &sk = ed.sketch_for_test();
    const int shade = sk.active_layer;
    const bool on_group = is_blue(px_at(xm, s.y + y1)), off_group = !is_blue(px_at(xm, s.y + y3));
    std::printf("    clipped above the group (base %d, a group %d): over the group's line %d, over the layer under the group %d\n", sk.clip_base(shade),
                (int)(sk.clip_base(shade) >= 0 && sk.layers[(size_t)sk.clip_base(shade)].is_group), (int)on_group, (int)!off_group);
    CHECK(sk.layers[(size_t)shade].clip && sk.clip_base(shade) >= 0 && sk.layers[(size_t)sk.clip_base(shade)].is_group && on_group && off_group);
    /* Two layers clipped to one base, the base at half opacity (the stack flattened to one layer first). */
    ed.command("sketch layer flatten");
    ed.command("sketch clear");
    ed.command("sketch layer 0");
    ed.command("sketch color FF0000");
    line(y1);
    ed.command("sketch opacity 0.5");
    ed.command("sketch layer add A");
    ed.command("sketch color 0000FF");
    line(y1);
    line(y3);
    ed.command("sketch layer clip");
    ed.command("sketch layer add B");
    ed.command("sketch color 00FF00");
    ed.command(strprintf("sketchstroke %d %d %d %d", s.w / 2, y1, xe, y1));
    ed.command("sketch layer clip");
    ed.step_frame_headless();
    const Sketch &sk2 = ed.sketch_for_test();
    const int a = (int)sk2.layers.size() - 2, b = (int)sk2.layers.size() - 1;
    const uint32_t over_a = px_at(s.x + s.w * 3 / 10, s.y + y1), over_b = px_at(s.x + s.w * 7 / 10, s.y + y1), off = px_at(s.x + s.w * 3 / 10, s.y + y3);
    std::printf("    two clipped to one base at 0.5 (bases %d, %d): A over it %06X, B over it %06X, A where the base isn't %06X\n", sk2.clip_base(a), sk2.clip_base(b),
                over_a & 0xFFFFFF, over_b & 0xFFFFFF, off & 0xFFFFFF);
    CHECK(sk2.clip_base(a) == sk2.clip_base(b) && sk2.clip_base(a) >= 0 && (over_a & 255) > 120 && (over_a & 255) < 235 && ((over_b >> 8) & 255) > 120 &&
          ((over_b >> 8) & 255) < 235 && (off & 255) < 200);
    /* The Select tool with the pen's eraser end: a selection, no stroke cut. */
    const size_t strokes = sk2.strokes.size();
    ed.sketch_select_tool_for_test(1);
    const int x0 = s.x + s.w / 4, yy0 = s.y + s.h / 10, x1 = s.x + s.w / 2, yy1 = s.y + s.h * 3 / 10;
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, x0, yy0, 1.0f, true)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseDown, x0, yy0, 1.0f, true)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, x1, yy1, 1.0f, true)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseUp, x1, yy1, 1.0f, true)});
    ed.step_frame_headless();
    std::printf("    the eraser end with Select: a selection of %zu corners; strokes %zu (were %zu)\n", ed.sketch_selection_for_test().size(), ed.sketch_for_test().strokes.size(), strokes);
    CHECK(ed.sketch_selection_for_test().size() == 4u && ed.sketch_for_test().strokes.size() == strokes);
    ed.sketch_select_tool_for_test(0);
    ed.command("sketch off");
  });
  test("selections, fill and delete (round 388): a rectangle selected and filled puts a filled shape in the colour on the active layer; Delete cuts a line where the selection crosses it, the pieces outside stay; the Select tool's drag on the pad makes the selection; undo brings the line back; a new paper is the Draw tab's canvas; an unknown verb warns", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const Recti s = ed.scene_rect_for_test();
    auto px_at = [&](int x, int y) {
      const Image &fb = ed.main_fb_for_test();
      return fb.pixels[(size_t)y * fb.width + x];
    };
    auto green = [](uint32_t c) { return (int)((c >> 8) & 255); };
    auto is_line = [](uint32_t c) { return (c & 255) > 240 && ((c >> 16) & 255) < 30 && ((c >> 8) & 255) < 30; };
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch fill");  // (no selection: refused)
    const size_t before = ed.sketch_for_test().strokes.size();
    ed.command("sketch color 00C000");
    ed.command(strprintf("sketch select rect %d %d %d %d", s.w / 4, s.h / 4, s.w / 2, s.h / 2));
    ed.command("sketch fill");
    ed.step_frame_headless();
    const Sketch &sk = ed.sketch_for_test();
    const bool filled = sk.strokes.size() == before + 1 && sk.strokes.back().filled && green(px_at(s.x + s.w * 3 / 8, s.y + s.h * 3 / 8)) > 150;
    /* A line across, then the middle third deleted. */
    ed.command("sketch select none");
    ed.command("sketch width 20");
    ed.command("sketch color 0000FF");
    const int y = s.h * 3 / 4;
    ed.command(strprintf("sketchstroke %d %d %d %d %d %d %d %d", s.w / 10, y, s.w * 3 / 10, y, s.w * 6 / 10, y, s.w * 9 / 10, y));
    ed.step_frame_headless();  // (a frame between: the line its own undo step)
    const size_t lines = sk.strokes.size();
    ed.command(strprintf("sketch select rect %d %d %d %d", s.w * 4 / 10, y - 40, s.w * 7 / 10, y + 40));
    ed.command("sketch delete");
    ed.step_frame_headless();
    const bool cut = sk.strokes.size() == lines + 1 && !is_line(px_at(s.x + s.w * 11 / 20, s.y + y)) && is_line(px_at(s.x + s.w * 2 / 10, s.y + y));
    ed.command("undo");
    ed.step_frame_headless();
    const bool back = ed.sketch_for_test().strokes.size() == lines && is_line(px_at(s.x + s.w * 11 / 20, s.y + y));  // (undo replaced the scene: its sketch again)
    std::printf("    filled %d; the line cut in two %d (%zu strokes, from %zu); undone %d\n", (int)filled, (int)cut, sk.strokes.size(), lines, (int)back);
    CHECK(filled && cut && back);
    /* The Select tool: a drag on the view makes a rectangle selection. */
    ed.command("sketch select none");
    ed.sketch_select_tool_for_test(1);
    const int x0 = s.x + s.w / 3, yy0 = s.y + s.h / 3, x1 = s.x + s.w / 2, yy1 = s.y + s.h / 2;
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, x0, yy0)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseDown, x0, yy0)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, x1, yy1)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseUp, x1, yy1)});
    ed.step_frame_headless();
    const size_t corners = ed.sketch_selection_for_test().size();
    std::printf("    the Select tool's drag: a selection of %zu corners\n", corners);
    CHECK(corners == 4u);
    /* A click without a drag deselects; a selection with no area is refused (review 388). */
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, x0, yy0)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseDown, x0, yy0)});
    ed.step_frame_headless();
    ed.step_frame_headless({pen_ev(platform::EventType::MouseUp, x0, yy0)});
    ed.step_frame_headless();
    const bool click_deselects = ed.sketch_selection_for_test().empty();
    ed.command(strprintf("sketch select rect %d %d %d %d", 100, 100, 100, 300));
    CHECK(click_deselects && ed.sketch_selection_for_test().empty());
    /* Ctrl+D deselects and leaves the selected object alone (review 388: Duplicate had run too). */
    ed.command("select Cube");
    ed.command(strprintf("sketch select rect %d %d %d %d", 100, 100, 300, 300));
    const size_t objects = ed.scene().objects().size();
    platform::Event ctrl_d = pen_ev(platform::EventType::KeyDown, x0, yy0);
    ctrl_d.key = platform::KEY_D, ctrl_d.mods = platform::MOD_CTRL;
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, x0, yy0)});
    ed.step_frame_headless({ctrl_d});
    ed.step_frame_headless();
    std::printf("    Ctrl+D: the selection %zu points, objects %zu (were %zu)\n", ed.sketch_selection_for_test().size(), ed.scene().objects().size(), objects);
    CHECK(ed.sketch_selection_for_test().empty() && ed.scene().objects().size() == objects);
    ed.sketch_select_tool_for_test(0);
    ed.command("sketch off");
    /* A new paper: the pad draws on it. An unknown verb: a warning naming it. */
    ed.command("draw source scene");
    ed.command("paper open No Such Paper R388");
    CHECK(ed.draw_source_for_test() == 0);  // (review 388: a failed open switches nothing)
    ed.command("paper new R388 Paper");
    CHECK(ed.draw_source_for_test() == 2);
    /* A group's bottom layer has nothing in its group to clip to. */
    ed.command("sketch layer group G388");
    ed.command("sketch layer 0");
    ed.command("sketch layer clip");
    CHECK(!ed.sketch_for_test().layers[0].clip);
    std::vector<LogEntry> log;
    const size_t since = Log::fetch(0, log);
    ed.command("sketch frobnicate 2");
    log.clear();
    Log::fetch(since, log);
    CHECK(!log.empty() && log.back().level == LogLevel::Warning && log.back().text.find("no verb 'frobnicate'") != std::string::npos);
    ed.command("paper delete");
  });
  test("clipping, masks, blend modes and fills in the scene file (round 388): saved and loaded as they were", [] {
    Scene a;
    SketchLayer base, top;
    top.clip = true, top.blend = kSketchSoftLight;
    top.mask.on = true, top.mask.invert = true, top.mask.enabled = false;
    top.mask.shapes = {{{0.1f, 0.1f}, {0.5f, 0.1f}, {0.5f, 0.5f}}, {{0.6f, 0.6f}, {0.9f, 0.6f}, {0.9f, 0.9f}, {0.6f, 0.9f}}};
    a.sketch.layers = {base, top};
    SketchStroke st;
    st.layer = 1, st.filled = true, st.closed = true, st.pts = {{0.1f, 0.1f, 1}, {0.2f, 0.1f, 1}, {0.2f, 0.2f, 1}};
    a.sketch.strokes.push_back(st);
    Scene b;
    std::string err;
    CHECK(load_scene_text(save_scene_text(a), b, err));
    const SketchLayer &l = b.sketch.layers.size() == 2 ? b.sketch.layers[1] : SketchLayer{};
    CHECK(l.clip && l.blend == kSketchSoftLight && l.mask.on && l.mask.invert && !l.mask.enabled && l.mask.shapes.size() == 2u && l.mask.shapes[1].size() == 4u);
    CHECK(b.sketch.strokes.size() == 1u && b.sketch.strokes[0].filled);
  });
}

/* Round 390 (task 0367): Illustrator's shapes, the Pen, fills, artboards and SVG. */
static void tests_round390() {
  auto near2 = [](Vec2 a, Vec2 b, float tol) { return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol; };
  auto pt = [](const SketchPoint &p) { return Vec2{p.x, p.y}; };
  test("Illustrator's shapes (round 390): a rectangle's corners, an ellipse on its equation, a polygon's first point straight up, a star's points alternating at half the radius; a fill under the line on screen, Stroke None the fill alone; each one undo step", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const Recti v = ed.scene_rect_for_test();
    const float h = (float)v.h;
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch color 0000ff");
    ed.command("sketch width 6");
    ed.command("sketch fillcolor ff0000");
    ed.command("sketch shape rect 100 100 300 200");
    const SketchStroke r = ed.sketch_for_test().strokes.back();
    const bool rect = r.pts.size() == 5 && r.closed && near2(pt(r.pts[0]), {100 / h, 100 / h}, 1e-6f) && near2(pt(r.pts[2]), {300 / h, 200 / h}, 1e-6f) &&
                      near2(pt(r.pts[4]), pt(r.pts[0]), 0.0f) && r.fill == 0xFFFF0000u && (r.color & 0xFFFFFF) == 0x0000FF && r.width == 6.0f;
    ed.command("sketch shape ellipse 400 100 600 200");
    const SketchStroke e = ed.sketch_for_test().strokes.back();
    float worst = 0.0f;
    for (const SketchPoint &p : e.pts) worst = std::max(worst, std::fabs(std::pow((p.x - 500 / h) / (100 / h), 2.0f) + std::pow((p.y - 150 / h) / (50 / h), 2.0f) - 1.0f));
    ed.command("sketch shape polygon 6 100 300 300 500");
    const SketchStroke g = ed.sketch_for_test().strokes.back();
    const bool poly = g.pts.size() == 7 && near2(pt(g.pts[0]), {200 / h, 300 / h}, 1e-5f);
    ed.command("sketch shape star 5 400 300 600 500");
    const SketchStroke st = ed.sketch_for_test().strokes.back();
    const Vec2 c{500 / h, 400 / h};
    const bool star = st.pts.size() == 11 && std::fabs(length(pt(st.pts[0]) - c) - 100 / h) < 1e-5f && std::fabs(length(pt(st.pts[1]) - c) - 50 / h) < 1e-5f;
    std::printf("    rect %d; the ellipse's points off its equation by %.2g at most; polygon %d; star %d\n", (int)rect, worst, (int)poly, (int)star);
    CHECK(rect && e.pts.size() == 65 && worst < 1e-4f && poly && star);
    /* On screen: red inside, the blue line on its edge; Stroke None - no line. */
    ed.step_frame_headless();
    const Image &fb = ed.main_fb_for_test();
    auto px = [&](int x, int y) { return fb.pixels[(size_t)(v.y + y) * fb.width + (v.x + x)]; };
    auto red = [](uint32_t c) { return ((c >> 16) & 255) > 200 && (c & 255) < 60; };
    auto blue = [](uint32_t c) { return (c & 255) > 200 && ((c >> 16) & 255) < 60; };
    const bool inside_red = red(px(200, 150)), edge_blue = blue(px(200, 100));
    ed.command("sketch strokecolor none");
    ed.command("sketch fillcolor 00ff00");
    ed.command("sketch shape rect 700 100 900 200");
    const SketchStroke &n = ed.sketch_for_test().strokes.back();
    ed.step_frame_headless();
    const uint32_t mid = px(800, 150), edge = px(800, 101);
    const bool green_mid = ((mid >> 8) & 255) > 200 && ((mid >> 16) & 255) < 60, no_line = !blue(edge);
    std::printf("    the fill red inside %d, the line blue on the edge %d; Stroke None: width %.1f, green inside %d, no line %d\n", (int)inside_red, (int)edge_blue, n.width, (int)green_mid, (int)no_line);
    CHECK(inside_red && edge_blue && n.width == 0.0f && green_mid && no_line);
    const size_t before = ed.sketch_for_test().strokes.size();
    ed.command("undo");
    CHECK(ed.sketch_for_test().strokes.size() == before - 1);
    ed.command("sketch shape polygon 2 0 0 10 10");  // (refused: under three sides)
    ed.command("sketch shape rect 5 5 5 50");         // (refused: no width)
    CHECK(ed.sketch_for_test().strokes.size() == before - 1);
    ed.command("sketch off");
  });
  test("the Pen (round 390): anchors with handles make a Bezier path - its ends exact, its middle on the cubic, 16 points a segment; clicking the first anchor on the pad closes it, a drag pulls mirrored handles; Esc ends a path before it ends the tool", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const Recti v = ed.scene_rect_for_test();
    const float h = (float)v.h;
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch fillcolor none");
    ed.command("sketch pen 100 300 200 200");
    ed.command("sketch pen 400 300");
    ed.command("sketch pen end");
    const SketchStroke &p = ed.sketch_for_test().strokes.back();
    const Vec2 p0{100 / h, 300 / h}, c1{200 / h, 200 / h}, p3{400 / h, 300 / h};
    const Vec2 half = p0 * 0.125f + c1 * 0.375f + p3 * 0.375f + p3 * 0.125f;  // (t = 1/2: the in-handle of a corner anchor is the anchor)
    std::printf("    %zu anchors, %zu points; the middle at (%.4f, %.4f), the cubic's (%.4f, %.4f)\n", p.bez.size() / 3, p.pts.size(), p.pts[8].x, p.pts[8].y, half.x, half.y);
    CHECK(p.bez.size() == 6 && p.pts.size() == 17 && near2(pt(p.pts[0]), p0, 1e-6f) && near2(pt(p.pts[16]), p3, 1e-6f) && near2(pt(p.pts[8]), half, 1e-5f) && !p.closed);
    /* On the pad by the mouse: a click, a drag, a click on the first anchor. */
    ed.sketch_vec_tool_for_test(5);
    auto ev = [&](platform::EventType t, int x, int y) {
      platform::Event e = pen_ev(t, v.x + x, v.y + y);
      e.pointer = platform::Pointer::Mouse, e.pen = false;
      return e;
    };
    const size_t n0 = ed.sketch_for_test().strokes.size();
    ed.step_frame_headless({ev(platform::EventType::MouseMove, 300, 400)});
    ed.step_frame_headless({ev(platform::EventType::MouseDown, 300, 400)});
    ed.step_frame_headless({ev(platform::EventType::MouseUp, 300, 400)});
    ed.step_frame_headless({ev(platform::EventType::MouseMove, 500, 400)});
    ed.step_frame_headless({ev(platform::EventType::MouseDown, 500, 400)});
    ed.step_frame_headless({ev(platform::EventType::MouseMove, 540, 440)});
    ed.step_frame_headless({ev(platform::EventType::MouseUp, 540, 440)});
    const size_t anchors = ed.sketch_pen_anchors_for_test();
    ed.step_frame_headless({ev(platform::EventType::MouseMove, 302, 401)});
    ed.step_frame_headless({ev(platform::EventType::MouseDown, 302, 401)});
    ed.step_frame_headless({ev(platform::EventType::MouseUp, 302, 401)});
    const SketchStroke &q = ed.sketch_for_test().strokes.back();
    const bool closed = ed.sketch_for_test().strokes.size() == n0 + 1 && q.closed && q.bez.size() == 6;
    const bool mirrored = closed && near2(q.bez[5], {540 / h, 440 / h}, 1e-5f) && near2(q.bez[4], {460 / h, 360 / h}, 1e-5f);
    std::printf("    by the mouse: %zu anchors before the close; closed %d, the handles mirrored %d\n", anchors, (int)closed, (int)mirrored);
    CHECK(anchors == 2 && closed && mirrored && ed.sketch_pen_anchors_for_test() == 0);
    /* Esc with a path under way ends the path; the tool stays on. */
    ed.command("sketch pen 100 100");
    ed.command("sketch pen 200 100");
    platform::Event esc = ev(platform::EventType::KeyDown, 300, 400);
    esc.key = platform::KEY_ESCAPE;
    ed.step_frame_headless({esc});
    CHECK(ed.sketch_pen_anchors_for_test() == 0 && ed.sketch_for_test().strokes.back().bez.size() == 6 && ed.sketch_active_for_test());
    ed.command("sketch off");
  });
  test("SVG out and in (round 390): a drawing exported and read back has the same layers, blend, points, Pen anchors and fills; another program's SVG - path commands absolute and relative, each element, a group's transform, style= - lands fitted to the view; artboards cut the export and are saved", [&] {
    const std::string dir = fs::join(fs::temp_dir(), "blendity_round390");
    fs::make_dirs(dir);
    const std::string file = fs::join(dir, "drawing.svg");
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch fillcolor 336699");
    ed.command("sketch shape star 5 100 100 300 300");
    ed.command("sketch fillcolor none");
    ed.command("sketch pen 400 300 450 200");
    ed.command("sketch pen 600 300 650 400");
    ed.command("sketch pen 700 200");
    ed.command("sketch pen end");
    ed.command("sketch layer add Inks");
    ed.command("sketch layer blend multiply");
    ed.command("sketchstroke 100 500 300 520");
    ed.command("sketch svg export " + file);
    const Sketch a = ed.sketch_for_test();
    Editor ed2;
    ed2.init_headless(1400, 900);
    ed2.step_frame_headless();
    ed2.command("sketch on");
    ed2.command("sketch clear");
    ed2.command("sketch svg import " + file);
    const Sketch &b = ed2.sketch_for_test();
    float worst = 0.0f;
    bool same = b.strokes.size() == a.strokes.size();
    for (size_t i = 0; same && i < a.strokes.size(); i++) {
      const SketchStroke &x = a.strokes[i], &y = b.strokes[i];
      same = x.pts.size() == y.pts.size() && x.bez.size() == y.bez.size() && x.fill == y.fill && x.closed == y.closed && std::fabs(x.width - y.width) < 1e-3f;
      for (size_t k = 0; same && k < x.pts.size(); k++) worst = std::max(worst, length(pt(x.pts[k]) - pt(y.pts[k])));
      for (size_t k = 0; same && k < x.bez.size(); k++)  // (an open path's first in-handle and last out-handle shape nothing: SVG has no place for them)
        if (x.closed || (k != 1 && k != x.bez.size() - 1)) worst = std::max(worst, length(x.bez[k] - y.bez[k]));
    }
    const bool layers = b.layers.size() >= 2 && b.layers[b.strokes.back().layer].name == "Inks" && b.layers[b.strokes.back().layer].blend == kSketchMultiply;
    std::printf("    %zu strokes back, the points %.2g off at most, the layers and Multiply %d\n", b.strokes.size(), worst, (int)layers);
    CHECK(same && worst < 1e-3f && layers);
    /* Another program's SVG. */
    const std::string foreign = fs::join(dir, "foreign.svg");
    fs::write_file(foreign, R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100">
  <g transform="translate(10,20) scale(2)" style="stroke:#00ff00; stroke-width:1">
    <rect x="0" y="0" width="10" height="5" fill="none"/>
  </g>
  <path d="M10 10 L20 10 h5 v5 C30 20 35 20 40 15 s10-5 15 0 Q60 10 65 15 T75 15 z m5 5 l5 0 a5 5 0 0 1 10 0" fill="#ff0000"/>
  <circle cx="50" cy="50" r="10" fill="blue"/>
  <ellipse cx="50" cy="80" rx="10" ry="5" fill="rgb(0,128,0)" opacity="0.5"/>
  <line x1="0" y1="0" x2="100" y2="100" stroke="black"/>
  <polyline points="0,90 10,95 20,90" fill="none" stroke="#123"/>
  <polygon points="80,80 90,80 85,90"/>
  <defs><rect x="0" y="0" width="5" height="5"/></defs>
</svg>)svg");
    Editor ed3;
    ed3.init_headless(1400, 900);
    ed3.step_frame_headless();
    ed3.command("sketch on");
    ed3.command("sketch clear");
    ed3.command("sketch svg import " + foreign);
    const Sketch &f = ed3.sketch_for_test();
    const SketchStroke &rect = f.strokes[0];
    const float s = 0.8f / 100.0f;
    const bool rect_ok = rect.pts.size() == 5 && near2(pt(rect.pts[0]), {0.1f + 10 * s, 0.1f + 20 * s}, 1e-5f) && near2(pt(rect.pts[2]), {0.1f + 30 * s, 0.1f + 30 * s}, 1e-5f) &&
                         rect.fill == 0 && (rect.color & 0xFFFFFF) == 0x00FF00 && std::fabs(rect.width - 2.0f * s * 1000.0f) < 1e-3f;
    const SketchStroke &path = f.strokes[1];
    const bool path_ok = path.closed && path.fill == 0xFFFF0000u && near2(pt(path.pts[0]), {0.1f + 10 * s, 0.1f + 10 * s}, 1e-5f);
    const SketchStroke &sub2 = f.strokes[2];  // (the second subpath: from (10, 10) where z left it, m5 5, l5 0, then the arc's 10 0 - its end at (30, 15))
    const bool arc_ok = near2(pt(sub2.pts.back()), {0.1f + 30 * s, 0.1f + 15 * s}, 1e-4f) && sub2.bez.empty();
    const SketchStroke &ell = f.strokes[4];
    const bool ell_ok = (ell.fill >> 24) == 128 && (ell.fill & 0xFFFFFF) == 0x008000;
    std::printf("    %zu strokes from the foreign SVG on '%s'; the group's rect %d, the path %d, the arc's end %d, the ellipse half seen %d\n", f.strokes.size(),
                f.layers[f.strokes[0].layer].name.c_str(), (int)rect_ok, (int)path_ok, (int)arc_ok, (int)ell_ok);
    CHECK(f.strokes.size() == 8 && rect_ok && path_ok && arc_ok && ell_ok && f.layers[f.strokes[0].layer].name == "SVG foreign");
    /* An artboard: the export's view box is it; the paper text keeps it, the fill and the Pen's path. */
    ed.command("sketch artboard add Logo 100 100 300 300");
    const std::string cut = fs::join(dir, "logo.svg");
    ed.command("sketch svg export " + cut + " Logo");
    std::string text;
    fs::read_file(cut, text);
    const float h = (float)ed.scene_rect_for_test().h;
    char vb[96];
    std::snprintf(vb, sizeof(vb), "viewBox=\"%.3f", 100 / h * 1000.0f);
    std::string want = vb;
    while (want.back() == '0') want.pop_back();
    Sketch back;
    float aspect = 0.0f;
    uint32_t color = 0;
    const bool loaded = load_paper_text(save_paper_text(ed.sketch_for_test(), 1.0f, 0xFFFFFFFFu), back, aspect, color);
    const bool kept = loaded && back.artboards.size() == 1 && back.artboards[0].name == "Logo" && back.strokes.size() == ed.sketch_for_test().strokes.size() &&
                      back.strokes[0].fill == ed.sketch_for_test().strokes[0].fill && back.strokes[1].bez.size() == 9;
    std::printf("    the artboard's view box %d; the paper text keeps the artboard, the fill and the path %d\n", (int)(text.find(want) != std::string::npos), (int)kept);
    CHECK(text.find(want) != std::string::npos && kept);
    ed.command("sketch artboard remove Logo");
    CHECK(ed.sketch_for_test().artboards.empty());
    fs::remove_file(file), fs::remove_file(foreign), fs::remove_file(cut);
    ed.command("sketch off");
  });
  test("SVG's hard cases (round 390 review): numbers after Z end the path (it had hung), Z Z closes once, opacity set both ways counts once, a gradient's fill is its fallback or none, a transform that overflows leaves the shape out; a broken Pen group in the file keeps the stroke's points", [&] {
    auto read = [](const std::string &body, std::vector<SketchSvgLayer> &layers) {
      std::string err;
      layers.clear();
      return sketch_svg_read("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\">" + body + "</svg>", layers, err);
    };
    std::vector<SketchSvgLayer> l;
    const bool z_number = read("<path d=\"M0 0 L10 0 L10 10 Z 5 5\" stroke=\"#000\" fill=\"none\"/><path d=\"M0 0 L5 5 z#\" stroke=\"#000\"/>", l) && l.size() == 1 && l[0].strokes.size() == 2;
    read("<path d=\"M0 0 C10 0 20 0 30 0 L30 30 Z Z\" stroke=\"#000\" fill=\"none\"/>", l);
    const bool zz = l.size() == 1 && l[0].strokes.size() == 1 && l[0].strokes[0].pts.size() == 49;
    read("<rect x=\"0\" y=\"0\" width=\"10\" height=\"10\" fill=\"#ff0000\" opacity=\"0.5\" style=\"opacity:0.5\"/>", l);
    const bool once = l.size() == 1 && (l[0].strokes[0].fill >> 24) == 128;
    read("<rect width=\"10\" height=\"10\" fill=\"url(#g) #00ff00\"/><rect width=\"10\" height=\"10\" fill=\"url(#g)\" stroke=\"#000\"/>", l);
    const bool url = l.size() == 1 && l[0].strokes.size() == 2 && (l[0].strokes[0].fill & 0xFFFFFF) == 0x00FF00 && l[0].strokes[1].fill == 0;
    read("<g transform=\"matrix(1e30 0 0 1e30 0 0)\"><g transform=\"scale(1e30)\"><rect width=\"10\" height=\"10\"/></g></g><rect width=\"10\" height=\"10\" stroke=\"#000\" stroke-width=\"1e30\"/>", l);
    const bool overflow = l.size() == 1 && l[0].strokes.size() == 1 && std::isfinite(l[0].strokes[0].width) && l[0].strokes[0].width <= 200.0f;
    Sketch back;
    float aspect = 0.0f;
    uint32_t color = 0;
    const std::string text = "blendity_paper 1\npaper 1 4294967295\nsketch_layer Layer\nsketch_stroke 0 0 0 4278190080 2 0 0 0 0 0 0 0 0 2 0 0 1 1 1 1 0 1 1 0 1 0 fill 4294901760 bez 2 0 0 0 0 0.5\n";
    const bool loaded = load_paper_text(text, back, aspect, color) && back.strokes.size() == 1 && back.strokes[0].pts.size() == 2 && back.strokes[0].bez.empty() && back.strokes[0].fill == 0xFFFF0000u;
    std::printf("    numbers after Z %d, Z Z %d, opacity once %d, url %d, overflow left out %d, a cut-short Pen group %d\n", (int)z_number, (int)zz, (int)once, (int)url, (int)overflow, (int)loaded);
    CHECK(z_number && zz && once && url && overflow && loaded);
  });
  test("the vector tools' edges (round 390 review): Esc ends a console Pen path with no tool picked, picking another tool keeps a path under way, Restyle refuses to hide strokes and leaves a locked layer alone", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const Recti v = ed.scene_rect_for_test();
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch fillcolor none");
    ed.command("sketch pen 100 100");
    ed.command("sketch pen 200 100");
    platform::Event esc = pen_ev(platform::EventType::KeyDown, v.x + 300, v.y + 300);
    esc.pointer = platform::Pointer::Mouse, esc.pen = false, esc.key = platform::KEY_ESCAPE;
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, v.x + 300, v.y + 300)});
    ed.step_frame_headless({esc});
    const bool esc_ended = ed.sketch_pen_anchors_for_test() == 0 && ed.sketch_for_test().strokes.size() == 1 && ed.sketch_active_for_test();
    ed.command("sketch pen 100 200");
    ed.command("sketch pen 200 200");
    ed.sketch_vec_tool_for_test(1);
    const bool kept = ed.sketch_pen_anchors_for_test() == 0 && ed.sketch_for_test().strokes.size() == 2;
    ed.command("sketch select rect 0 0 400 400");
    ed.command("sketch strokecolor none");
    ed.command("sketch restyle");
    const bool refused = ed.sketch_for_test().strokes[0].width > 0.0f;
    ed.command("sketch strokecolor 0000ff");
    ed.command("sketch layer lock");
    ed.command("sketch restyle");
    const bool locked_left = (ed.sketch_for_test().strokes[0].color & 0xFFFFFF) != 0x0000FF;
    ed.command("sketch layer unlock");
    std::printf("    Esc ended the console path %d, another tool kept it %d, Restyle refused %d, the locked layer left %d\n", (int)esc_ended, (int)kept, (int)refused, (int)locked_left);
    CHECK(esc_ended && kept && refused && locked_left);
    ed.command("sketch off");
  });
  test("the HCI rerun's two (round 393): a new paper's strokes (no layer listed) go into its SVG; a console shape on a paper before any view is drawn is read against the stand-in view (1080 high, the page at the paper's aspect), not a thousand view heights out", [&] {
    Sketch fresh;
    SketchStroke st;
    st.pts = {{0.1f, 0.1f, 1.0f}, {0.5f, 0.2f, 1.0f}};
    fresh.strokes.push_back(st);
    const std::string svg = sketch_svg_text(fresh, {0.0f, 0.0f}, {1.0f, 1.0f});
    std::vector<SketchSvgLayer> back;
    std::string err;
    const bool layered = svg.find("<path") != std::string::npos && sketch_svg_read(svg, back, err) && back.size() == 1 && back[0].strokes.size() == 1;
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("paper new R393Paper");
    ed.command("sketch shape rect 100 100 300 200");  // (no frame drawn: the pad has no rect yet)
    const Sketch &p = ed.paper_for_test();
    const bool sane = !p.strokes.empty() && std::fabs(p.strokes.back().pts[2].x - 300.0f / 1080.0f) < 1e-4f && std::fabs(p.strokes.back().pts[2].y - 200.0f / 1080.0f) < 1e-4f;
    std::printf("    a paper's implicit layer exported %d; the shape's far corner (%.3f, %.3f) in view heights\n", (int)layered, p.strokes.empty() ? -1.0f : p.strokes.back().pts[2].x,
                p.strokes.empty() ? -1.0f : p.strokes.back().pts[2].y);
    CHECK(layered && sane);
    ed.command("paper delete");
  });
  test("the Eraser across a filled rectangle drawn on the pad (round 390 review): its pieces are lines - no fill, no path", [&] {
    PadRig r;
    r.ed.command("sketch place flat");
    r.ed.command("sketch fillcolor ff0000");
    const Vec2 c = r.mid();
    using platform::EventType;
    r.ed.sketch_vec_tool_for_test(1);
    r.step({pen_ev(EventType::MouseMove, (int)c.x - 100, (int)c.y - 60)});
    r.step({pen_ev(EventType::MouseDown, (int)c.x - 100, (int)c.y - 60)});
    r.step({pen_ev(EventType::MouseMove, (int)c.x + 100, (int)c.y + 60)});
    r.step({pen_ev(EventType::MouseUp, (int)c.x + 100, (int)c.y + 60)});
    const Sketch &s = r.ed.sketch_for_test();
    const bool made = s.strokes.size() == 1 && s.strokes[0].fill == 0xFFFF0000u;
    r.ed.sketch_vec_tool_for_test(0);
    CHECK(r.click("brush:Eraser"));
    r.step({pen_ev(EventType::MouseMove, (int)c.x, (int)c.y - 120)});
    r.step({pen_ev(EventType::MouseDown, (int)c.x, (int)c.y - 120)});
    for (int i = 1; i <= 12; i++) r.step({pen_ev(EventType::MouseMove, (int)c.x, (int)c.y - 120 + i * 20)});
    r.step({pen_ev(EventType::MouseUp, (int)c.x, (int)c.y + 120)});
    r.step();
    bool lines = s.strokes.size() >= 2;
    for (const SketchStroke &st : s.strokes) lines = lines && st.fill == 0 && st.bez.empty() && !st.closed;
    std::printf("    the rectangle made %d; the Eraser's %zu pieces lines %d\n", (int)made, s.strokes.size(), (int)lines);
    CHECK(made && lines);
  });
  test("vector strokes under the other tools (round 390): Free Transform moves a Pen path's anchors with its points; the eraser's and a selection's cuts leave lines, not shapes", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const float h = (float)ed.scene_rect_for_test().h;
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch fillcolor ff0000");
    ed.command("sketch pen 100 100 150 50");
    ed.command("sketch pen 300 100");
    ed.command("sketch pen 200 250");
    ed.command("sketch pen close");
    ed.command("sketch transform move 40 0");
    ed.command("sketch transform commit");
    const SketchStroke &p = ed.sketch_for_test().strokes.back();
    const bool moved = p.bez.size() == 9 && near2(p.bez[0], {140 / h, 100 / h}, 1e-5f) && near2(pt(p.pts[0]), p.bez[0], 1e-5f) && p.fill == 0xFFFF0000u;
    ed.command("sketch select rect 0 0 200 400");
    ed.command("sketch delete");
    bool lines = !ed.sketch_for_test().strokes.empty();
    for (const SketchStroke &st : ed.sketch_for_test().strokes) lines = lines && st.fill == 0 && st.bez.empty();
    std::printf("    the path moved with its anchors %d; the cut pieces lines %d (%zu)\n", (int)moved, (int)lines, ed.sketch_for_test().strokes.size());
    CHECK(moved && lines);
    ed.command("sketch off");
  });
}

/* Round 389 (task 0366): Free Transform, and the brush's tilt. */
static void tests_round389() {
  auto bounds = [](const Sketch &s, int layer, Vec2 &lo, Vec2 &hi) {
    lo = {1e30f, 1e30f}, hi = {-1e30f, -1e30f};
    for (const SketchStroke &st : s.strokes)
      for (const SketchPoint &p : st.pts)
        if (st.layer == layer) lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}, hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
  };
  test("Free Transform (round 389): scale doubles the drawing about its box's centre and its widths; rotate 90 turns a level line upright; distort puts the box's corners on the points given; with a selection only what is inside moves; Esc puts it back; a commit is one undo step", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const Recti v = ed.scene_rect_for_test();
    ed.command("sketch on");
    ed.command("sketch clear");
    ed.command("sketch width 4");
    ed.command(strprintf("sketchstroke %d %d %d %d", v.w / 4, v.h / 2, v.w / 2, v.h / 2));
    ed.step_frame_headless();
    const Sketch &s = ed.sketch_for_test();
    Vec2 lo0, hi0, lo, hi;
    bounds(s, 0, lo0, hi0);
    const float w0 = s.strokes[0].width;
    ed.command("sketch transform scale 2");
    bounds(s, 0, lo, hi);
    const Vec2 c0 = (lo0 + hi0) * 0.5f, c1 = (lo + hi) * 0.5f;
    std::printf("    scale 2: width %.3f -> %.3f view heights across, %.2f -> %.2f px wide; the centre moved %.5f\n", hi0.x - lo0.x, hi.x - lo.x, w0, s.strokes[0].width, length(c1 - c0));
    CHECK(std::fabs((hi.x - lo.x) - 2.0f * (hi0.x - lo0.x)) < 1e-3f && length(c1 - c0) < 1e-3f && std::fabs(s.strokes[0].width - 2.0f * w0) < 0.2f);
    ed.step_frame_headless();
    ed.command("sketch transform rotate 90");
    bounds(s, 0, lo, hi);
    std::printf("    rotate 90: %.3f across, %.3f down\n", hi.x - lo.x, hi.y - lo.y);
    CHECK(hi.y - lo.y > 5.0f * (hi.x - lo.x));
    /* Distort: a filled rectangle's corners land on four points. */
    ed.command("sketch clear");
    ed.command(strprintf("sketch select rect %d %d %d %d", 100, 100, 300, 200));
    ed.command("sketch fill");
    ed.command("sketch select none");
    ed.command(strprintf("sketch transform distort %d %d %d %d %d %d %d %d", 120, 90, 330, 120, 310, 260, 90, 220));
    const Vec2 want[4] = {{120, 90}, {330, 120}, {310, 260}, {90, 220}};
    float worst = 0.0f;
    const SketchStroke &fill = s.strokes.back();
    for (int k = 0; k < 4 && (size_t)k < fill.pts.size(); k++) {
      const Vec2 got{v.x + fill.pts[(size_t)k].x * v.h, v.y + fill.pts[(size_t)k].y * v.h};
      worst = std::max(worst, length(got - Vec2(v.x + want[k].x, v.y + want[k].y)));
    }
    std::printf("    distort: the corners %.2f px from where they were sent\n", worst);
    CHECK(fill.filled && fill.pts.size() == 4u && worst < 0.5f);
    /* A selection: of two lines only the upper moves. */
    ed.command("sketch clear");
    ed.command(strprintf("sketchstroke %d %d %d %d", 200, 200, 400, 200));
    ed.command(strprintf("sketchstroke %d %d %d %d", 200, 500, 400, 500));
    ed.step_frame_headless();
    const float lower_y = s.strokes[1].pts[0].y;
    ed.command(strprintf("sketch select rect %d %d %d %d", 150, 150, 450, 250));
    ed.command("sketch transform move 0 100");
    float upper_y = 0.0f, lower_now = 0.0f;
    for (const SketchStroke &st : s.strokes) (st.pts[0].y < lower_y - 1e-4f || st.pts[0].y > lower_y + 1e-4f ? upper_y : lower_now) = st.pts[0].y;
    std::printf("    with a selection: the upper line now %.1f px down (was 200), the lower %.1f (was 500)\n", upper_y * v.h, lower_now * v.h);
    CHECK(std::fabs(upper_y * v.h - 300.0f) < 1.0f && std::fabs(lower_now * v.h - 500.0f) < 1.0f);
    /* Ctrl+T, a drag inside the box, Esc: back. Then a drag and Enter: one undo step. */
    ed.command("sketch select none");
    ed.step_frame_headless();
    const size_t steps0 = ed.undo_steps_for_test();
    const std::vector<SketchStroke> before = s.strokes;
    const int mx = v.x + 300, my = v.y + 350;
    auto key = [&](int k, int mods) {
      platform::Event e = pen_ev(platform::EventType::KeyDown, mx, my);
      e.key = k, e.mods = mods;
      ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, mx, my)});
      ed.step_frame_headless({e});
    };
    auto drag_inside = [&] {
      ed.step_frame_headless({pen_ev(platform::EventType::MouseDown, mx, my)});
      ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, mx + 50, my)});
      ed.step_frame_headless({pen_ev(platform::EventType::MouseUp, mx + 50, my)});
    };
    key(platform::KEY_T, platform::MOD_CTRL);
    const bool began = ed.sketch_transforming_for_test();
    drag_inside();
    const bool moved = std::fabs(s.strokes[0].pts[0].x - before[0].pts[0].x) * v.h > 40.0f;
    key(platform::KEY_ESCAPE, 0);
    const bool back = !ed.sketch_transforming_for_test() && std::fabs(s.strokes[0].pts[0].x - before[0].pts[0].x) < 1e-5f && ed.sketch_for_test().strokes.size() == before.size();
    key(platform::KEY_T, platform::MOD_CTRL);
    drag_inside();
    key(platform::KEY_ENTER, 0);
    ed.step_frame_headless();
    const size_t steps = ed.undo_steps_for_test() - steps0;
    ed.command("undo");
    ed.step_frame_headless();
    const bool undone = std::fabs(ed.sketch_for_test().strokes[0].pts[0].x - before[0].pts[0].x) < 1e-5f;
    std::printf("    Ctrl+T %d, the drag moved it %d, Esc put it back %d; Enter: %zu step(s), undone %d\n", (int)began, (int)moved, (int)back, steps, (int)undone);
    CHECK(began && moved && back && steps == 1u && undone);
    ed.command("sketch off");
  });
  test("Photoshop's keys in the Adobe preset (round 389): H picks the Hand tool (Q still does), Space held and a drag pans the Scene view, in Sculpt too", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.command("keymap adobe");
    ed.step_frame_headless();
    const Recti v = ed.scene_rect_for_test();
    const int mx = v.x + v.w / 2, my = v.y + v.h / 2;
    auto ev = [&](platform::EventType t, int k = 0) {
      platform::Event e = pen_ev(t, mx, my);
      e.pointer = platform::Pointer::Mouse, e.pen = false, e.key = k;
      return e;
    };
    ed.step_frame_headless({ev(platform::EventType::MouseMove)});
    ed.step_frame_headless({ev(platform::EventType::KeyDown, platform::KEY_H)});
    ed.step_frame_headless({ev(platform::EventType::KeyUp, platform::KEY_H)});
    const bool hand = ed.tool_for_test() == (int)Tool::View;
    ed.set_tool_for_test(Tool::Move);
    const Vec3 before = ed.scene_camera_for_test().pivot;
    ed.step_frame_headless({ev(platform::EventType::KeyDown, platform::KEY_SPACE)});
    ed.step_frame_headless({ev(platform::EventType::MouseDown)});
    platform::Event move = ev(platform::EventType::MouseMove);
    move.x += 120, move.y += 40;
    ed.step_frame_headless({move});
    platform::Event up = ev(platform::EventType::MouseUp);
    up.x += 120, up.y += 40;
    ed.step_frame_headless({up});
    ed.step_frame_headless({ev(platform::EventType::KeyUp, platform::KEY_SPACE)});
    const float panned = length(ed.scene_camera_for_test().pivot - before);
    /* In Sculpt the left button is the brush's - Space still takes it for the pan. */
    ed.command("create cube");
    ed.command("sculpt on");
    ed.step_frame_headless({ev(platform::EventType::MouseMove)});  // (the pointer back where the first drag began)
    const Vec3 before2 = ed.scene_camera_for_test().pivot;
    ed.step_frame_headless({ev(platform::EventType::KeyDown, platform::KEY_SPACE)});
    ed.step_frame_headless({ev(platform::EventType::MouseDown)});
    ed.step_frame_headless({move});
    ed.step_frame_headless({up});
    ed.step_frame_headless({ev(platform::EventType::KeyUp, platform::KEY_SPACE)});
    const float panned2 = length(ed.scene_camera_for_test().pivot - before2);
    std::printf("    H: the Hand tool %d; Space + drag moved the pivot %.3f m, in Sculpt %.3f m (Sculpt %d)\n", (int)hand, panned, panned2, (int)ed.sculpt_for_test());
    CHECK(hand && panned > 0.01f && panned2 > 0.01f && ed.sculpt_for_test());
  });
  test("Free Transform at its edges (round 389 review): a corner drag on one level line scales it by the drag along the box's diagonal, not by its height; a distort whose corners cross is refused; the box's middle lands where the quad's diagonals cross; an undo mid-transform is Esc (the drawing as it was, no step undone), another source keeps it first", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.set_clock_for_test(100.0);
    ed.step_frame_headless();
    const Recti v = ed.scene_rect_for_test();
    ed.command("sketch on");
    ed.command("sketch clear");
    const int y = v.h / 2, x0 = v.w / 4, x1 = v.w / 2;
    ed.command(strprintf("sketchstroke %d %d %d %d", x0, y, x1, y));
    ed.step_frame_headless();
    Vec2 lo0, hi0, lo, hi;
    bounds(ed.sketch_for_test(), 0, lo0, hi0);
    /* Ctrl+T, then the top-right corner (6 px above the line: the box is 12 px at least) dragged 20 px right and 1 down. */
    const int mx = v.x + x1, my = v.y + y - 6;
    platform::Event ctrl_t = pen_ev(platform::EventType::KeyDown, v.x + (x0 + x1) / 2, v.y + y);
    ctrl_t.key = platform::KEY_T, ctrl_t.mods = platform::MOD_CTRL;
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, v.x + (x0 + x1) / 2, v.y + y)});
    ed.step_frame_headless({ctrl_t});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, mx, my)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseDown, mx, my)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseMove, mx + 20, my + 1)});
    ed.step_frame_headless({pen_ev(platform::EventType::MouseUp, mx + 20, my + 1)});
    bounds(ed.sketch_for_test(), 0, lo, hi);
    const float ratio = (hi.x - lo.x) / (hi0.x - lo0.x);
    std::printf("    a corner of one level line dragged 20 px: %.3f times as long (a sliver box had made it 6)\n", ratio);
    CHECK(ratio > 1.01f && ratio < 1.15f);
    ed.command("sketch transform cancel");
    /* A distort whose corners cross: refused, nothing moved. */
    const std::vector<SketchStroke> before = ed.sketch_for_test().strokes;
    ed.command(strprintf("sketch transform distort %d %d %d %d %d %d %d %d", 100, 100, 300, 300, 300, 100, 100, 300));
    CHECK(!ed.sketch_transforming_for_test() && ed.sketch_for_test().strokes.size() == before.size() &&
          std::fabs(ed.sketch_for_test().strokes[0].pts[0].x - before[0].pts[0].x) < 1e-6f);
    /* The middle: a dot at a filled square's centre lands where the distorted quad's diagonals cross. */
    ed.command("sketch clear");
    ed.command(strprintf("sketch select rect %d %d %d %d", 100, 100, 300, 300));
    ed.command("sketch fill");
    ed.command("sketch select none");
    ed.command(strprintf("sketchstroke %d %d %d %d", 199, 200, 201, 200));
    ed.command(strprintf("sketch transform distort %d %d %d %d %d %d %d %d", 100, 100, 340, 120, 300, 300, 80, 260));
    const Sketch &s = ed.sketch_for_test();
    const SketchStroke &dot = s.strokes.back();
    const Vec2 mid{v.x + (dot.pts.front().x + dot.pts.back().x) * 0.5f * v.h, v.y + (dot.pts.front().y + dot.pts.back().y) * 0.5f * v.h};
    /* The diagonals (100,100)-(300,300) and (340,120)-(80,260) cross where t solves p0 + t (p2 - p0) = p1 + u (p3 - p1). */
    const Vec2 p0{100, 100}, p1{340, 120}, p2{300, 300}, p3{80, 260};
    const Vec2 r = p2 - p0, q = p3 - p1;
    const float t = ((p1.x - p0.x) * q.y - (p1.y - p0.y) * q.x) / (r.x * q.y - r.y * q.x);
    const Vec2 cross_at{v.x + p0.x + r.x * t, v.y + p0.y + r.y * t};
    std::printf("    the square's middle went to (%.1f, %.1f); the diagonals cross at (%.1f, %.1f)\n", mid.x - v.x, mid.y - v.y, cross_at.x - v.x, cross_at.y - v.y);
    CHECK(length(mid - cross_at) < 1.5f);
    /* An undo mid-transform lets it go; another source keeps it first. */
    ed.step_frame_headless();
    const std::vector<SketchStroke> was = ed.sketch_for_test().strokes;
    const std::string top = ed.undo_label_for_test(0);
    ed.command("sketch transform begin");
    ed.command("sketch transform move 40 0");
    ed.command("undo");
    bool same = ed.sketch_for_test().strokes.size() == was.size();
    for (size_t i = 0; same && i < was.size(); i++) same = std::fabs(ed.sketch_for_test().strokes[i].pts[0].x - was[i].pts[0].x) < 1e-6f;
    const bool let_go = !ed.sketch_transforming_for_test() && same && ed.undo_label_for_test(0) == top;
    ed.step_frame_headless();
    const size_t n = ed.sketch_for_test().strokes.size();
    ed.command("sketch transform begin");
    ed.command("sketch transform move 40 0");
    ed.command("draw source paper");
    const bool kept = !ed.sketch_transforming_for_test();
    ed.command("draw source scene");
    std::printf("    an undo let it go %d; another source kept it first %d; the scene's strokes %zu (were %zu)\n", (int)let_go, (int)kept, ed.sketch_for_test().strokes.size(), n);
    CHECK(let_go && kept && ed.sketch_for_test().strokes.size() == n);
    ed.command("sketch off");
  });
  test("the pen's tilt on the Draw tab (round 389): the Pencil (Tilt 0.8) at half pressure with the pen tilted 60 degrees widens the line by 0.8 * sin 60; the Pen (no Tilt) doesn't; a brush's Tilt is saved", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("sketch brush Pencil");
    const float flat = ed.sketch_tilted_for_test(0.5f, 0.0f, 0.0f), tilted = ed.sketch_tilted_for_test(0.5f, 60.0f, 0.0f);
    ed.command("sketch brush Pen");
    const float pen = ed.sketch_tilted_for_test(0.5f, 60.0f, 0.0f);
    std::printf("    Pencil at 0.5: upright %.3f, tilted 60 %.3f (want %.3f); Pen tilted %.3f\n", flat, tilted, 0.5f * (1.0f + 0.8f * std::sin(60.0f * 0.0174533f)), pen);
    CHECK(std::fabs(flat - 0.5f) < 1e-5f && std::fabs(tilted - 0.5f * (1.0f + 0.8f * std::sin(60.0f * 0.0174533f))) < 1e-3f && std::fabs(pen - 0.5f) < 1e-5f);
    ed.command("sketch brush Pencil");
    ed.command("sketch brush tilt 0.3");
    CHECK(ed.sketch_brush_prefs_text_for_test().find("Pencil|0|") != std::string::npos && ed.sketch_brush_prefs_text_for_test().find("|0.3\n") != std::string::npos);
  });
}

static void tests_draw_tab_0841() {
  test("Draw tab (0841): Canvas, Layers and Erase work in the pad and Ink restores the last brush", [] {
    PadRig r;
    CHECK(r.ed.sketch_active_for_test() && !r.ed.sketch_world_input_for_test());
    CHECK(r.click("draw:Canvas") && r.click("menu:Game Camera") && r.ed.draw_source_for_test() == 1);
    CHECK(r.click("draw:Canvas") && r.click("menu:Scene Camera") && r.ed.draw_source_for_test() == 0);
    const Sketch &s = r.ed.sketch_for_test();
    const size_t layers = s.layers.size();
    CHECK(layers > 0);
    if (!layers) return;
    const std::string first = "menu:1. " + s.layers.front().name;
    CHECK(r.click("draw:Layers") && r.click("menu:New Layer"));
    CHECK(s.layers.size() == layers + 1 && s.active_layer == (int)layers);
    CHECK(r.click("draw:Layers") && r.click(first) && s.active_layer == 0);
    r.ed.command("sketch place flat");
    r.ed.command("sketch brush Marker");
    r.ed.sketch_select_tool_for_test(1);
    CHECK(r.click("draw:Erase") && r.ed.sketch_brush_for_test() == 6);
    CHECK(r.click("draw:Ink") && r.ed.sketch_brush_for_test() == 4);
    const Vec2 c = r.mid();
    r.stroke(line_pts({c.x - 120, c.y}, {c.x + 120, c.y}, 16));
    CHECK(s.strokes.size() == 1 && s.strokes.front().brush == 4);
    const size_t cap = r.ed.stroke_capacity_for_test();
    r.step();
    CHECK(cap >= 2 && r.ed.stroke_capacity_for_test() == cap);
    CHECK(r.click("draw:Erase"));
    r.stroke(line_pts({c.x, c.y - 32}, {c.x, c.y + 32}, 8));
    CHECK(s.strokes.size() == 2);
    CHECK(r.ed.run_action_for_test("draw.brush") && r.ed.sketch_brush_for_test() == 4);
  });
  test("Draw tab (0841): Scene pointer stays independent, explicit overlay remains available to scripts", [] {
    PadRig r;
    r.ed.command("window Scene");
    for (int k = 0; k < 4; ++k) r.step();
    const Recti scene = r.ed.scene_rect_for_test();
    CHECK(scene.w > 320 && scene.h > 220);
    const auto line = line_pts({100, 130}, {280, 150}, 12);
    const Sketch &s = r.ed.sketch_for_test();
    pen_stroke(r.ed, line);
    CHECK(s.strokes.empty());
    r.ed.command("sketch on");
    CHECK(r.ed.sketch_world_input_for_test());
    pen_stroke(r.ed, line);
    CHECK(s.strokes.size() == 1);
    r.ed.command("sketch off");
    CHECK(r.ed.run_action_for_test("draw.sketch"));
    for (int k = 0; k < 4; ++k) r.step();
    CHECK(r.ed.window_rect_for_test(WindowKind::Draw).w > 0);
    CHECK(r.ed.sketch_active_for_test() && !r.ed.sketch_world_input_for_test());
  });
}

// These are synthetic pointer events through the editor, not a physical tablet.
static void tests_drawing_context_0857() {
  using platform::EventType;
  test("0857: active layer and brush follow the pen, simulated pressure lands on that layer and erasing cuts it", [] {
    PadRig r;
    auto &ed = r.ed;
    Recti info;
    CHECK(r.click("draw:Layers") && r.click("menu:New Layer"));
    ed.command("sketch place flat");
    ed.command("sketch correct none");
    ed.command("sketch brush Marker");
    r.step();
    const auto &doc = ed.sketch_for_test();
    const int i = doc.active_layer;
    CHECK(i > 0 && (size_t)i < doc.layers.size());
    if (i <= 0 || (size_t)i >= doc.layers.size()) return;
    const std::string layer = std::to_string(i + 1) + ". " + doc.layers[(size_t)i].name;
    CHECK(ed.button_rect_for_test("layers:active:Scene sketch:" + layer, info));
    ed.brush_pref_for_test("draw_palette", "0 10000 1");
    r.step();
    CHECK(ed.button_rect_for_test("draw:context:Scene camera | Ink | " + layer, info));
    CHECK(ed.draw_palette_shown_for_test() && info.intersect(ed.draw_palette_rect_for_test()).empty());
    const int x = (int)r.mid().x, y = (int)r.mid().y;
    r.step({pen_ev(EventType::MouseMove, x - 120, y, 0.25f)});
    r.step({pen_ev(EventType::MouseDown, x - 120, y, 0.25f)});
    for (int j = 1; j <= 16; ++j) r.step({pen_ev(EventType::MouseMove, x - 120 + 15 * j, y, 0.75f)});
    r.step({pen_ev(EventType::MouseUp, x + 120, y, 0.75f)});
    CHECK(doc.strokes.size() == 1);
    if (doc.strokes.size() != 1 || doc.strokes.front().pts.empty()) return;
    const auto &stroke = doc.strokes.front();
    CHECK(stroke.layer == i && stroke.brush == 4);
    CHECK_NEAR(stroke.pts.front().w, 0.25f, 1e-5f);
    CHECK_NEAR(stroke.pts.back().w, 0.75f, 1e-5f);
    r.step({pen_ev(EventType::MouseMove, x, y - 40, 1, true)});
    CHECK(ed.button_rect_for_test("draw:context:Scene camera | Erase | " + layer, info));
    r.step({pen_ev(EventType::MouseDown, x, y - 40, 1, true)});
    for (int j = -3; j <= 4; ++j) r.step({pen_ev(EventType::MouseMove, x, y + 10 * j, 1, true)});
    r.step({pen_ev(EventType::MouseUp, x, y + 40, 1, true)});
    CHECK(doc.strokes.size() == 2);
    ed.command("undo");
    r.step();
    CHECK(ed.sketch_for_test().strokes.size() == 1);
  });

  test("0857: touch in Tablet Mode leaves the sketch alone and layer state follows a source switch", [] {
    PadRig r;
    auto &ed = r.ed;
    ed.command("window tablet on");
    ed.command("sketch layer lock");
    for (int i = 0; i < 3; ++i) r.step();
    const auto &doc = ed.sketch_for_test();
    Recti badge;
    CHECK(!doc.layers.empty());
    if (doc.layers.empty()) return;
    const auto name = doc.layers.front().name;
    CHECK(ed.button_rect_for_test("draw:context:Scene camera | Ink | 1. locked " + name, badge));
    const auto c = r.mid();
    r.stroke(line_pts({c.x - 80,c.y}, {c.x + 80,c.y}, 8));
    CHECK(doc.strokes.empty());
    ed.command("sketch layer unlock");
    auto finger = [&](EventType kind, int offset) {
      auto event = PadRig::ev(kind, (int)c.x + offset, (int)c.y);
      event.pointer = platform::Pointer::Touch;
      r.step({event});
    };
    finger(EventType::MouseDown, -50);
    finger(EventType::MouseMove, 50);
    CHECK(ed.button_rect_for_test("draw:context:Scene camera | Touch navigation | 1. " + name, badge));
    finger(EventType::MouseUp, 50);
    CHECK(doc.strokes.empty());
    ed.command("window tablet off");
    ed.command("draw source game");
    r.step();
    CHECK(ed.button_rect_for_test("draw:context:Game camera | Ink | 1. " + name, badge));
    ed.command("draw source paper");
    for (int i = 0; i < 3; ++i) r.step();
    const auto &paper = ed.paper_for_test();
    const int i = paper.active_layer;
    CHECK(i >= 0 && (size_t)i < paper.layers.size());
    if (i < 0 || (size_t)i >= paper.layers.size()) return;
    const auto entry = std::to_string(i + 1) + ". " + paper.layers[(size_t)i].name;
    CHECK(ed.button_rect_for_test("draw:context:Paper | Ink | " + entry, badge));
    CHECK(ed.button_rect_for_test("layers:active:Paper:" + entry, badge));
    const size_t n = paper.strokes.size();
    r.stroke(line_pts({c.x-40,c.y}, {c.x+40,c.y}, 10));
    CHECK(paper.strokes.size() == n + 1 && doc.strokes.empty());
  });

  test("0857: crossing from Draw into Board ends ink at the last in-pad sample, returning while held adds nothing", [] {
    PadRig r;
    auto &ed = r.ed;
    ed.dock_reset_for_test("H(0.55,L(21:0),L(24:0))");
    ed.command("sketch place flat");
    ed.command("sketch correct none");
    for (int i = 0; i < 3; ++i) r.step();
    const int x = (int)r.mid().x, y = (int)r.mid().y;
    const Recti board = ed.window_rect_for_test(WindowKind::Board);
    CHECK(board.w > 200);
    const int bx = board.x + board.w / 2;
    const auto &doc = ed.sketch_for_test();
    r.step({pen_ev(EventType::MouseMove, x - 100, y)});
    r.step({pen_ev(EventType::MouseDown, x - 100, y)});
    r.step({pen_ev(EventType::MouseMove, x, y)});
    r.step({pen_ev(EventType::MouseMove, bx, y)});
    CHECK(doc.strokes.size() == 1);
    r.step({pen_ev(EventType::MouseMove, x + 150, y)});
    r.step({pen_ev(EventType::MouseUp, x + 150, y)});
    CHECK(doc.strokes.size() == 1 && doc.strokes[0].pts.size() == 2);
    r.stroke(line_pts({(float)bx, (float)y}, {(float)bx + 80, (float)y}, 8));
    Recti badge;
    CHECK(ed.button_rect_for_test("board:context:Select", badge));
    CHECK(doc.strokes.size() == 1 && !ed.sketch_world_input_for_test());
    ed.sketch_vec_tool_for_test(1);
    r.step({pen_ev(EventType::MouseDown, x, y - 60)});
    r.step({pen_ev(EventType::MouseMove, bx, y + 60)});
    r.step({pen_ev(EventType::MouseUp, bx, y + 60)});
    CHECK(doc.strokes.size() == 1);
    r.stroke({{(float)x - 40, (float)y - 40}, {(float)x + 40, (float)y + 40}});
    CHECK(doc.strokes.size() == 2);
  });

  test("0857: switching source restores a dragged vanishing point. Shared overlay selection belongs to its starting view", [] {
    PadRig r;
    auto &ed = r.ed;
    ed.dock_reset_for_test("H(0.56,L(21:0),L(0:0))");
    ed.command("sketchguide perspective 1");
    ed.command("sketchguide follow off");
    ed.command("sketchguide vp 0 0.5 0.5");
    for (int k = 0; k < 3; ++k) r.step();
    const auto pad = ed.pad_rect_for_test();
    const int x = pad.x + pad.h / 2, y = pad.y + pad.h / 2;
    const Vec2 original = ed.sketch_for_test().vp[0];
    const auto depth = ed.undo_steps_for_test();
    r.step({pen_ev(EventType::MouseMove, x, y)});
    r.step({pen_ev(EventType::MouseDown, x, y)});
    r.step({pen_ev(EventType::MouseMove, x + 80, y + 40)});
    CHECK(length(ed.sketch_for_test().vp[0] - original) > 0.01f);
    ed.command("draw source paper");
    const int paper_depth = ed.paper_undo_depth_for_test();
    r.step({pen_ev(EventType::MouseUp, x + 80, y + 40)});
    CHECK(length(ed.sketch_for_test().vp[0] - original) < 1e-6f);
    CHECK(ed.undo_steps_for_test() == depth && ed.paper_undo_depth_for_test() == paper_depth);
    ed.command("draw source scene");
    ed.command("sketchguide perspective off");
    ed.command("sketch on");  // Explicit legacy Scene overlay alongside Draw.
    ed.sketch_select_tool_for_test(1);
    r.step();
    const auto view = ed.scene_rect_for_test();
    CHECK(view.w > 200);
    r.step({pen_ev(EventType::MouseDown, x, y)});
    r.step({pen_ev(EventType::MouseMove, x+30, y+40)});
    r.step({pen_ev(EventType::MouseMove, view.x+150, view.y+150)});
    r.step({pen_ev(EventType::MouseUp, view.x+150, view.y+150)});
    CHECK(ed.sketch_selection_for_test().empty());
    r.stroke({{(float)x, (float)y}, {(float)x+60, (float)y+60}});
    CHECK(ed.sketch_selection_for_test().size() == 4);
  });

  test("0857: a hidden pad drops unfinished ink, Editing Undo never removes a finished stroke", [] {
    PadRig r;
    auto &ed = r.ed;
    ed.dock_reset_for_test("H(0.76,L(21,19,24,0:0),L(22:0))");
    ed.command("sketch place flat");
    ed.command("sketch correct none");
    for (int i = 0; i < 3; ++i) r.step();
    const Vec2 c = r.mid();
    r.stroke(line_pts({c.x-110, c.y}, {c.x+110, c.y}, 16));
    CHECK(ed.sketch_for_test().strokes.size() == 1);
    const auto depth = ed.undo_steps_for_test();
    r.step({pen_ev(EventType::MouseDown, (int)c.x, (int)c.y + 90)});
    r.step({pen_ev(EventType::MouseMove, (int)c.x + 100, (int)c.y + 90)});
    ed.command("window Board");
    r.step();
    r.step({pen_ev(EventType::MouseUp, (int)c.x + 100, (int)c.y + 90)});
    ed.command("window Draw");
    for (int i = 0; i < 4; ++i) r.step();
    CHECK(ed.sketch_for_test().strokes.size() == 1 && ed.undo_steps_for_test() == depth);
    const auto png = fs::join(test_dir(), "0857-image.png");
    std::vector<uint32_t> pixels(64 * 48, 0xFF808080u);
    CHECK(write_png(png, pixels.data(), 64, 48, 64));
    ed.command("window Editing");
    ed.command("develop open " + png);
    ed.command("develop set Exposure.Exposure 1");
    for (int i = 0; i < 3; ++i) r.step();
    auto &image = ed.edit_doc_for_test();
    Recti status;
    CHECK(image.can_undo() && ed.button_rect_for_test("editing:context:Adjust | " + image.label(), status));
    r.stroke(line_pts({c.x-90, c.y}, {c.x+90, c.y}, 12));
    CHECK(ed.run_action_for_test("edit.undo"));
    CHECK(image.can_redo() && ed.undo_steps_for_test() == depth && ed.sketch_for_test().strokes.size() == 1);
    ed.command("window Draw");
    for (int i = 0; i < 4; ++i) r.step();
    CHECK(ed.sketch_for_test().strokes.size() == 1 && !ed.sketch_world_input_for_test());
  });
}

void run_sketch_tests() {
  tests_drawing_context_0857();
  tests_draw_tab_0841();
  tests_round243();
  tests_round244();
  tests_round245();
  tests_round246();
  tests_round247();
  tests_round248();
  tests_round253();
  tests_round254();
  tests_round318();
  tests_round319();
  tests_round320();
  tests_round320_review();
  tests_round321();
  tests_round323();
  tests_round324();
  tests_round388();
  tests_round389();
  tests_round390();
}
