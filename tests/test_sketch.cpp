// SPDX-License-Identifier: GPL-2.0-or-later
// Legacy sketch data, research geometry and linked edge paths.
#include "test_common.h"

#include "../src/scene/sketch.h"
#include "../src/scene/edge_path.h"
#include "../src/scene/curve.h"
#include "../src/research/sketch_lift.h"

#include <algorithm>
#include <limits>
#include <sstream>

using namespace bl;

namespace {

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

}

static void tests_round247() {
  test("the lift: a box-and-cylinder scaffold drawn in 3-point perspective, its ends wobbled a pixel, lifts to within 10 % of the true depths (the gate), through the solver", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("camera 35 -25 6 0.5 0.4 0.5");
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
  });
}

static void tests_legacy_art() {
  test("save and load keep a layer's lock, blend and group; a file without the line loads with the defaults", [] {
    Scene scene;
    scene.sketch.layers.resize(3);
    scene.sketch.layers[0].locked = true;
    scene.sketch.layers[0].blend = 2;
    scene.sketch.layers[1].name = "Inks";
    scene.sketch.layers[1].group = 2;
    scene.sketch.layers[2].name = "Group";
    scene.sketch.layers[2].is_group = true;
    const std::string text = save_scene_text(scene);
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
  test("SVG's hard cases (round 390 review): numbers after Z end the path (it had hung), Z Z closes once, opacity set both ways counts once, a gradient's fill is its fallback or none, a transform that overflows leaves the shape out; a broken Pen group in the file keeps the stroke's points", [] {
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

  test("1692: resaving a legacy scene keeps the drawing camera and the stroke's world canvas", [] {
    const std::string legacy =
        "blendity_scene 1\n"
        "scene \"Reference\"\n"
        "sketch_layer 1 1 2 Ink\n"
        "sketch_layer_view 30 -15 55 1 2 3 8\n"
        "sketch_active 0 7 0\n"
        "sketch_perspective 2 -1 0.5 2 0.5 0.75 3 0\n"
        "sketch_canvas 7 1 2 3 4 0 0 1 0 1 0 Side wall\n"
        "sketch_stroke 0 7 1 4280295456 2 0 0 0 0 0 0 0 0 2 0 0 1 2 1 0.5 0 1 1 0 1 0\n";
    Scene scene, reopened;
    std::string err;
    CHECK(load_scene_text(legacy, scene, err));
    CHECK(load_scene_text(save_scene_text(scene), reopened, err));
    const Sketch &art = reopened.sketch;
    CHECK(art.layers.size() == 1 && art.canvases.size() == 1 && art.strokes.size() == 1);
    if (art.layers.empty() || art.canvases.empty() || art.strokes.empty()) return;
    const SketchLayer &ink = art.layers.front();
    CHECK(ink.has_view && ink.view_yaw == 30 && ink.view_pitch == -15 && ink.view_fov == 55 && ink.view_dist == 8);
    CHECK(length(ink.view_pivot - Vec3{1, 2, 3}) == 0);
    CHECK(art.perspective == 2 && !art.follow_camera && art.vp[0].x == -1 && art.vp[1].x == 2);
    const SketchCanvas &wall = art.canvases.front();
    CHECK(wall.id == 7 && wall.kind == 1 && wall.name == "Side wall" && art.active_canvas == wall.id);
    CHECK(length(wall.origin - Vec3{2, 3, 4}) == 0 && length(wall.u - Vec3{0, 0, 1}) == 0 && length(wall.v - Vec3{0, 1, 0}) == 0);
    const SketchStroke &line = art.strokes.front();
    CHECK(line.canvas == wall.id && line.kind == StrokeKind::Line && line.pts.size() == 2);
    CHECK(line.pts.size() == 2 && line.pts[1].x == 2 && line.pts[1].y == 1 && line.pts[1].w == 0.5f);
  });

  test("1692: the camera on an otherwise blank default layer survives a scene save", [] {
    Scene scene, reopened;
    std::string err;
    CHECK(load_scene_text("blendity_scene 1\nscene Reference\nsketch_layer 1 1 2 Layer\nsketch_layer_view 30 -15 55 1 2 3 8\n", scene, err));
    CHECK(load_scene_text(save_scene_text(scene), reopened, err));
    const auto &layers = reopened.sketch.layers;
    CHECK(layers.size() == 1 && layers.front().has_view && layers.front().view_yaw == 30 && layers.front().view_dist == 8);
  });
  test("1692: an empty artboard survives saving a scene without ink", [] {
    Scene scene, reopened;
    scene.sketch.layers.resize(1);
    scene.sketch.artboards.push_back({"Cover", {0.25f, 0.5f}, {1.5f, 1.0f}});
    std::string err;
    CHECK(load_scene_text(save_scene_text(scene), reopened, err));
    const auto &boards = reopened.sketch.artboards;
    CHECK(boards.size() == 1);
    if (boards.size() != 1) return;
    CHECK(boards[0].name == "Cover" && boards[0].lo.x == 0.25f && boards[0].lo.y == 0.5f &&
          boards[0].hi.x == 1.5f && boards[0].hi.y == 1.0f);
  });

  test("1692: saved papers retain the artboard, path, fill and background", [] {
    Sketch art;
    art.layers.resize(1);
    art.artboards.push_back({"Logo", {0.1f, 0.1f}, {0.3f, 0.3f}});
    SketchStroke stroke;
    stroke.closed = true;
    stroke.fill = 0xFFFF0000u;
    stroke.pts = {{0.1f, 0.1f, 1}, {0.2f, 0.1f, 1}, {0.2f, 0.2f, 1}};
    stroke.bez = {{0.1f, 0.1f}, {0.1f, 0.1f}, {0.1f, 0.1f}, {0.2f, 0.1f}, {0.2f, 0.1f},
                  {0.2f, 0.1f}, {0.2f, 0.2f}, {0.2f, 0.2f}, {0.2f, 0.2f}};
    art.strokes.push_back(stroke);
    Sketch back;
    float aspect = 0.0f;
    uint32_t color = 0;
    CHECK(load_paper_text(save_paper_text(art, 1.5f, 0xFFF7F1E3u), back, aspect, color));
    CHECK(aspect == 1.5f && color == 0xFFF7F1E3u);
    CHECK(back.artboards.size() == 1 && back.artboards[0].name == "Logo");
    CHECK(back.strokes.size() == 1 && back.strokes[0].fill == stroke.fill && back.strokes[0].bez.size() == 9);
  });

  test("1692: old sketch commands leave the saved scene alone and paint and VR remain available", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    SketchStroke stroke;
    stroke.pts = {{0.1f, 0.1f, 1}, {0.9f, 0.9f, 1}};
    ed.add_sketch_stroke_for_test(stroke);
    const std::string before = save_scene_text(ed.scene());
    const auto &verbs = console_command_names();
    for (const char *verb : {"sketch", "sketchguide", "sketchstroke", "sketchcanvas", "sketchlift", "sketchline",
                             "sketchcircle", "sketchbuild", "sketchproject", "sketchtrace", "paper"})
      CHECK(std::find(verbs.begin(), verbs.end(), verb) == verbs.end());
    for (const char *line : {"sketch on", "sketch clear", "sketchguide perspective 3", "sketchstroke 0 0 1 1",
                             "sketchcanvas ground", "sketchlift", "sketchline 0 0 0 1 0 0", "sketchcircle 0 0 0 1",
                             "sketchbuild box", "sketchproject", "sketchtrace edge", "paper new Retired",
                             "paper delete", "editop sketch_box", "edittool sketch_cylinder"}) {
      ed.command(line);
      CHECK(!ed.sketch_active_for_test() && ed.paper_name_for_test().empty() && ed.draw_point_count() == SIZE_MAX);
    }
    CHECK(save_scene_text(ed.scene()) == before);
    ed.command("create Cube");
    ed.command("surface new RetiredSketchPaint");
    ed.step_frame_headless();
    ed.command("paint on");
    CHECK(ed.paint_for_test());
    ed.command("paint off");
    ed.command("vr sketch on");
    CHECK(ed.vr_sketch_for_test());
  });

  test("1692: retired and unknown draw verbs cannot start or reset a modeling stroke", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    ed.command("create Cube");
    const size_t objects = ed.scene().object_count();
    const char *invalid[] = {"draw source paper", "draw paper white", "draw view fit", "draw tools hide",
                             "draw wheel size", "draw nonsense 48", "draw VIEW zoom 2"};
    for (const char *line : invalid) {
      ed.command(line);
      CHECK(ed.draw_point_count() == SIZE_MAX && ed.scene().object_count() == objects);
    }
    ed.command("draw");
    ed.command("drawpoint 0 0 0");
    CHECK(ed.draw_point_count() == 1);
    for (const char *line : invalid) {
      ed.command(line);
      CHECK(ed.draw_point_count() == 1);
    }
    for (const char *shape : kDrawShapes) {
      ed.command(std::string("draw ") + shape);
      CHECK(ed.draw_point_count() == 0);
    }
  });
}

void run_sketch_tests() {
  test("1559: Edge mode creates a linked rail path without editing the mesh, undo removes the curve", [] {
    Editor ed;
    ed.init_headless(940, 680);
    ed.command("create Cube");
    ed.step_frame_headless();
    auto *source = ed.active_object_for_test();
    CHECK(source && source->mesh_filter() && source->mesh_filter()->mesh);
    if (!source || !source->mesh_filter() || !source->mesh_filter()->mesh) return;
    const auto id = source->id;
    const auto &mesh = *source->mesh_filter()->mesh;
    const auto count = mesh.edge_cache().size();
    if (!count) return;
    auto edge = mesh.edge_cache().front();
    ed.command("edit edge");
    ed.command(strprintf("vsel %u %u", edge.first, edge.second));
    ed.command("edittool edge_curve");
    ed.step_frame_headless();
    auto *object = ed.active_object_for_test();
    CHECK(object && object->curve() && object->get<edge_path::Link>());
    if (!object || !object->curve() || !object->get<edge_path::Link>()) return;
    const auto path_id = object->id;
    CHECK(object->curve()->points.size() == 2 && object->curve()->local_path().valid());
    CHECK(ed.scene().find(id)->mesh_filter()->mesh->edge_cache().size() == count);
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, err));
    auto *saved = back.find(path_id);
    CHECK(saved && saved->get<edge_path::Link>() && edge_path::source_of(*saved->get<edge_path::Link>()) == back.find(id));
    ed.command("undo");
    CHECK(!ed.scene().find(path_id) && ed.scene().find(id));
  });
  test("1559: duplicate follows its own transformed railing mesh while a curve copied alone keeps its source", [] {
    Editor ed;
    ed.init_headless(940, 680);
    auto &scene = ed.scene();
    auto *root = scene.create("Landing");
    root->set_local_position({4, 2, -6});
    root->set_local_euler({0, 90, 0});
    root->set_local_scale({2, 1, 3});
    auto *src = scene.create("Rail", root);
    auto &mesh = src->add<MeshFilter>()->mesh;
    mesh = std::make_shared<Mesh>();
    mesh->positions = {{0,0,0}, {2,0,0}};
    mesh->loose_edges = {Mesh::edge_key(0,1)};
    auto *path = edge_path::create(scene, *src, {{0,1}, false}, "Path", true);
    CHECK(path);
    if (!path) return;
    scene.set_parent(path, root, 0, false);
    const auto source_id = src->id, path_id = path->id;
    auto source = [](GameObject *g) -> GameObject * {
      auto *link = g ? g->get<edge_path::Link>() : nullptr;
      return link ? edge_path::source_of(*link) : nullptr;
    };
    ed.select_object(root->id);
    ed.mark_changed_for_test("Create railing");
    ed.step_frame_headless();
    ed.command("duplicate");
    ed.step_frame_headless();
    auto *copy = ed.active_object_for_test();
    CHECK(copy && copy != root && copy->children.size() == 2);
    if (!copy || copy == root || copy->children.size() != 2) return;
    const auto copy_id = copy->id;
    auto *rail = copy->children[1], *curve = copy->children[0];
    CHECK(source(curve) == rail && source(path) == src);
    if (!curve->curve()) return;
    ed.command("position 10 5 2");
    ed.step_frame_headless();
    CHECK(length(curve->world_matrix().point(curve->curve()->points[1].position) -
                 rail->world_matrix().point({2,0,0})) < 1e-4f);
    ed.command("undo");
    ed.command("undo");
    CHECK(!ed.scene().find(copy_id));
    auto *original = ed.scene().find(path_id);
    CHECK(original && source(original) == ed.scene().find(source_id));
    if (!original) return;
    ed.select_object(path_id);
    ed.command("duplicate");
    ed.step_frame_headless();
    CHECK(ed.active_object_for_test() != original && source(ed.active_object_for_test()) == ed.scene().find(source_id));
  });
  test("1559: separate runs and closed paths preserve corners and reject branches and collapsed edges", [] {
    Mesh m;
    m.positions = {{0,0,0}, {1,0,0}, {1,0,1}, {2,1,1}, {3,2,2}};
    auto key = Mesh::edge_key;
    m.loose_edges = {key(0,1), key(1,2), key(0,2), key(2,3), key(3,4)};
    auto runs = edge_path::paths(m, {key(0,1), key(1,2), key(0,2), key(3,4)});
    CHECK(runs.size() == 2);
    if (runs.size() != 2) return;
    CHECK(!runs[0].closed && runs[0].vertices.size() == 2);
    CHECK(runs[1].closed && runs[1].vertices.size() == 3);
    CHECK(edge_path::paths(m, {key(0,2), key(1,2), key(2,3)}).empty());
    CHECK(edge_path::paths(m, {key(0,4)}).empty());
    m.positions[1] = m.positions[0];
    CHECK(edge_path::paths(m, {key(0,1)}).empty());
    m.positions[1].x = std::numeric_limits<float>::quiet_NaN();
    CHECK(edge_path::paths(m, {key(0,1)}).empty());
  });
  test("1559: only linked paths follow source edits and real edge splits require review", [] {
    Scene scene;
    auto *src = scene.create("Rail");
    src->set_local_position({2,3,4});
    src->set_local_scale({-1,2,3});
    auto &mesh = src->add<MeshFilter>()->mesh;
    mesh = std::make_shared<Mesh>();
    mesh->positions = {{0,0,0}, {2,0,0}};
    mesh->loose_edges = {Mesh::edge_key(0,1)};
    auto *path = edge_path::create(scene, *src, {{0,1}, false}, "Follow", true);
    auto *copy = edge_path::create(scene, *src, {{0,1}, false}, "Independent", false);
    CHECK(path && copy && !copy->get<edge_path::Link>());
    if (!path || !copy) return;
    CHECK(length(path->world_matrix().point({2,0,0}) - Vec3(0,3,4)) < 1e-5f);
    mesh->positions[1].x = 4;
    mesh->touch();
    edge_path::refresh(*path);
    edge_path::refresh(*copy);
    CHECK(path->curve()->points[1].position.x == 4 && copy->curve()->points[1].position.x == 2);
    mesh->positions.push_back({2,0,0});
    mesh->loose_edges = {Mesh::edge_key(0,2), Mesh::edge_key(1,2)};
    mesh->touch();
    edge_path::refresh(*path);
    CHECK(path->curve()->points.size() == 2 && !edge_path::accept(*path));
    CHECK(edge_path::preview(*path) && path->curve()->points.size() == 2);
    CHECK(edge_path::accept(*path) && path->curve()->points.size() == 3);
    mesh->loose_edges.pop_back();
    mesh->touch();
    CHECK(!edge_path::preview(*path));
    CHECK(path->curve()->points.size() == 3);
    CHECK(edge_path::detach(*path) && !path->get<edge_path::Link>());
  });
  tests_round243();
  tests_round247();
  tests_legacy_art();
}
