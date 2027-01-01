// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/raycast.h"
#include "../src/scene/stroke_object.h"
#include "../src/texture/paint_layer.h"

namespace {
using namespace platform;

struct Controls {
  Editor ed;
  int id = 0;

  explicit Controls(WindowKind kind, int width = 480, float scale = 1.0f) {
    ed.init_headless(1200, 800);
    ed.set_guides_for_test(false);
    // Headless normally expands every field. Use the live editor default.
    ed.set_essentials_for_test(true);
    ed.set_ui_scale_for_test(scale);
    ed.command("select Cube");
    id = ed.open_window_for_test(kind, width, 660);
    CHECK(ed.window_for_test(id));
    ui().record_buttons = true;
    settle();
  }

  ui::Context &ui() { return ed.window_for_test(id)->ui; }

  void step(std::vector<Event> events = {}) { ed.step_window_headless(id, std::move(events)); }
  void settle() { step(); step(); }

  void key(int k, int mods = 0) {
    Event e;
    e.type = EventType::KeyDown;
    e.key = k;
    e.mods = mods;
    step({e});
    e.type = EventType::KeyUp;
    step({e});
  }

  void mouse(EventType type, int x, int y) {
    Event e;
    e.type = type;
    e.x = x;
    e.y = y;
    step({e});
  }

  void press(Recti r) {
    const int x = r.x + r.w / 2, y = r.y + r.h / 2;
    for (auto type : {EventType::MouseMove, EventType::MouseDown, EventType::MouseUp})
      mouse(type, x, y);
  }

  // A recorded widget can be scrolled out of view. Re-read its position
  // after the wheel event, since the visible area can change with the layout.
  Recti visible(const std::string &name, const std::string &kind = {}) {
    for (int attempt = 0; attempt < 7; ++attempt) {
      Recti target;
      if (kind.empty()) {
        const auto it = ui().button_rects.find(name);
        if (it != ui().button_rects.end()) target = it->second;
      }
      for (const auto &c : ui().controls) {
        if (c.layer != 0 || c.clip.empty()) continue;
        if (kind.empty()) {
          if (target.empty() || target.y != c.r.y || target.x != c.r.x) continue;
          if (std::string(c.kind) == "checkbox") target = c.r;
        } else {
          if (c.kind != kind || c.label != name) continue;
          target = c.r;
        }
        const Recti clip = c.clip;
        if (target.x < clip.x || target.right() > clip.right()) break;
        if (target.y >= clip.y && target.bottom() <= clip.bottom()) return target;
        Event wheel;
        wheel.type = EventType::Wheel;
        wheel.x = clip.x + clip.w / 2;
        wheel.y = clip.y + clip.h / 2;
        wheel.wheel_y = (wheel.y - target.y - target.h / 2) / (3.0f * ui().row_h());
        mouse(EventType::MouseMove, wheel.x, wheel.y);
        step({wheel});
        break;
      }
      step();
    }
    std::printf("  Control unavailable: %s (%s)\n", name.c_str(), kind.c_str());
    CHECK(false);
    return {};
  }

  bool click(const std::string &name, const std::string &kind = {}) {
    Recti r = visible(name, kind);
    if (r.empty()) return false;
    press(r);
    settle();
    return true;
  }

  void type(const std::string &value, bool cancel = false) {
    key(KEY_A, MOD_CTRL);
    for (char ch : value) {
      Event e;
      e.type = EventType::Text;
      e.codepoint = static_cast<unsigned char>(ch);
      step({e});
    }
    key(cancel ? KEY_ESCAPE : KEY_ENTER);
    settle();
  }

  void number(const std::string &name, const std::string &value, bool cancel = false) {
    Recti r = visible(name);
    if (r.empty()) return;
    press(r);
    if (ui().edit_rect_for_test().empty()) press(r);
    CHECK(!ui().edit_rect_for_test().empty());
    if (!ui().edit_rect_for_test().empty()) type(value, cancel);
  }

  // Read a private tool setting through the same Copy shortcut an artist uses.
  void read_back(const std::string &name, const std::string &value) {
    number(name, value);
    Recti r = visible(name);
    if (r.empty()) return;
    press(r);
    if (ui().edit_rect_for_test().empty()) press(r);
    std::string text;
    const auto clipboard = ui().clipboard_set;
    ui().clipboard_set = [&](const std::string &s) { text = s; };
    key(KEY_C, MOD_CTRL);
    ui().clipboard_set = clipboard;
    key(KEY_ESCAPE);
    CHECK(!text.empty());
    if (!text.empty()) CHECK_NEAR(std::atof(text.c_str()), std::atof(value.c_str()), 0.0001);
  }

  template<class T> void set(const std::string &name, T &value, T expected) {
    number(name, std::to_string(expected));
    CHECK_NEAR(value, expected, 0.0001f);
    if (std::fabs(static_cast<double>(value) - expected) > 0.0001)
      std::printf("  %s expected %g, got %g\n", name.c_str(), double(expected), double(value));
  }

  void toggle(const std::string &name, bool &value) {
    const bool old = value;
    click(name);
    CHECK(value != old);
    if (value == old) std::printf("  %s did not toggle\n", name.c_str());
  }

  void choose(const std::string &current, int direction = 1) {
    if (!click(current, "combo")) return;
    std::vector<std::pair<std::string, Recti>> options;
    for (const auto &c : ui().controls)
      if (c.layer > 0 && std::string(c.kind) == "menu") options.push_back({c.label, c.r});
    for (int i = 0; i < static_cast<int>(options.size()); ++i) {
      if (options[static_cast<size_t>(i)].first != current) continue;
      const int index = i + direction;
      if (index < 0 || index >= static_cast<int>(options.size())) break;
      press(options[static_cast<size_t>(index)].second);
      settle();
      return;
    }
    std::printf("  Missing option after %s\n", current.c_str());
    CHECK(false);
    key(KEY_ESCAPE);
  }

  void pick(const std::string &name, const std::string &current, const std::string &next) {
    choose(current);
    const Recti selected = visible(next, "combo");
    if (selected.empty()) std::printf("  %s did not change from %s to %s\n", name.c_str(), current.c_str(), next.c_str());
  }

  void color(const std::string &name, Vec3 &value) {
    if (!click(name)) return;
    Recti slider;
    for (const auto &c : ui().controls) {
      if (c.layer > 0 && std::string(c.kind) == "slider") {
        slider = c.r;
        break;
      }
    }
    CHECK(!slider.empty());
    if (slider.empty()) return;
    const Vec3 old = value;
    press(slider);
    settle();
    CHECK(value != old);
    key(KEY_ESCAPE);
    settle();
  }

  uint32_t swatch(const std::string &name) {
    const Recti r = visible(name);
    if (r.empty()) return 0;
    const auto &fb = ed.window_for_test(id)->fb;
    const int x = r.x + r.w / 2, y = r.y + r.h / 2;
    if (x < 0 || x >= fb.width || y < 0 || y >= fb.height) return 0;
    return fb.pixels[static_cast<size_t>(y) * fb.width + x];
  }

  void change_swatch(const std::string &name) {
    uint32_t before = swatch(name);
    if (!click(name)) return;
    for (const auto &c : ui().controls) {
      if (c.layer == 0 || std::string(c.kind) != "slider") continue;
      const Recti r = c.r;
      press(r);
      settle();
      break;
    }
    key(KEY_ESCAPE);
    settle();
    CHECK(before != swatch(name));
  }

  MeshPtr mesh() {
    auto *g = ed.scene().find_by_name("Cube");
    return g && g->mesh_filter() ? g->mesh_filter()->mesh : nullptr;
  }

  void start(const std::string &command) {
    ed.command(command);
    settle();
  }
};

void automasking(Controls &p, PaintAutomaskFields &b) {
  if (p.ui().button_rects.count("field:Topology") == 0) p.click("Automasking", "foldout");
  p.toggle("field:Topology", b.am_topology);
  p.toggle("field:Mesh Boundary", b.am_boundary);
  p.set("field:Propagation Steps", b.am_boundary_steps, 4);
  p.pick("field:Cavity", "Off", "Cavity");
  CHECK(b.am_cavity == 1);
  p.set("field:Cavity Factor", b.am_cavity_factor, 1.4f);
  p.set("field:Cavity Blur", b.am_cavity_blur, 3);
  p.toggle("field:View Normal", b.am_view_normal);
  p.set("field:View Limit", b.am_view_limit, 75.0f);
  p.set("field:View Falloff", b.am_view_falloff, 0.5f);
  p.toggle("field:Area Normal", b.am_area_normal);
  p.set("field:Area Limit", b.am_area_limit, 35.0f);
  p.set("field:Area Falloff", b.am_area_falloff, 0.4f);
}

void extra_sculpt(Controls &p) {
  p.start("sculpt on");
  p.start("sculpt mask fill");
  auto mesh = p.mesh();
  CHECK(mesh && p.ed.sculpt_colors_for_test(*mesh));
  if (!mesh) return;
  p.click("field:Show Mask");
  CHECK(!p.ed.sculpt_colors_for_test(*mesh));
  p.start("sculpt group islands");
  mesh = p.mesh();
  p.click("field:Show Groups");
  CHECK(p.ed.sculpt_colors_for_test(*mesh));
  p.click("field:Show Groups");
  CHECK(!p.ed.sculpt_colors_for_test(*mesh));
  p.read_back("field:Dyntopo Detail", "0.45");
  p.read_back("field:Target Faces", "400");
  for (const auto *label : {"field:Preserve Sharp", "field:Preserve Boundary", "field:Adaptive Scale"}) {
    Recti r = p.visible(label);
    if (r.empty()) continue;
    const auto &fb = p.ed.window_for_test(p.id)->fb;
    const int x = r.x + p.ui().px(4), y = r.y + r.h / 2;
    if (x < 0 || x >= fb.width || y < 0 || y >= fb.height) continue;
    const auto color = fb.pixels[static_cast<size_t>(y) * fb.width + x];
    p.click(label);
    CHECK(fb.pixels[static_cast<size_t>(y) * fb.width + x] != color);
  }
  p.read_back("field:Group", "1");
  p.read_back("field:DynaMesh Resolution", "16");
  p.read_back("field:DynaMesh Smooth", "1");
  const auto before = p.mesh()->face_count();
  p.click("DynaMesh");
  CHECK(p.mesh()->face_count() > before);
  p.start("undo");
  CHECK(p.mesh()->face_count() == before);
}

void paint_images(Controls &p) {
  p.start("surface new Controls1633Images");
  p.start("paint on");
  CHECK(p.ed.paint_for_test());
  const std::string name = fs::join(scratch_project(), "controls1633.png");
  const uint32_t values[] = {0xFF000000u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFF000000u};
  CHECK(write_png(name, values, 2, 2, 2, false));
  p.start("paint grain " + name);
  p.start("paint stencil " + name);
  p.set("field:Grain Scale", p.ed.paint_brush_for_test().grain_scale, 1.5f);
  p.read_back("field:Stencil Offset X", "42");
  p.read_back("field:Stencil Offset Y", "-18");
  p.read_back("field:Stencil Scale", "2.5");
  p.ed.paint_command_for_test({"paint", "bucketmode", "1"});
  p.settle();
  p.click("field:Gradient");
  p.change_swatch("field:From");
  p.change_swatch("field:To");
  p.pick("field:Along", "Y", "Z");
  p.click("field:Gradient");
  CHECK(!p.ui().button_rects.count("field:From"));
}

void weight_fields(Controls &p) {
  p.start("vgroup add First");
  p.start("vgroup add Second");
  p.start("weightpaint on");
  CHECK(p.ed.weight_paint_for_test());
  auto &b = p.ed.wp_brush_for_test();
  p.pick("field:Brush", "Add Weight", "Subtract");
  CHECK(b.mode == 1);
  p.set("field:Weight", b.weight, 0.6f);
  p.pick("field:Falloff", "Smooth", "Sphere");
  CHECK(b.falloff == 1);
  p.toggle("field:Unified Strength", p.ed.weight_bank_for_test().unified_strength);
  p.toggle("field:Mirror X", b.mirror_x);
  p.toggle("field:Front Faces Only", b.front_only);
  automasking(p, b);
  auto *cube = p.ed.scene().find_by_name("Cube");
  MeshPtr m = mesh_make_mutable(cube->mesh_filter()->mesh);
  CHECK(m && m->vertex_groups.size() == 2);
  if (!m || m->vertex_groups.size() != 2) return;
  for (auto &group : m->vertex_groups) group.weights.assign(m->vert_count(), 0.75f);
  p.click("Normalize All");
  const auto &groups = p.mesh()->vertex_groups;
  CHECK_NEAR(groups[0].weights[0] + groups[1].weights[0], 1.0f, 0.0001f);
}

void vertex_fields(Controls &p) {
  p.start("colorattr add First point");
  p.start("colorattr add Second corner");
  p.start("colorattr active First");
  p.start("vpaint on");
  CHECK(p.ed.vertex_paint_for_test());
  auto &b = p.ed.vp_brush_for_test();
  p.pick("field:Layer", "First", "Second");
  CHECK(p.mesh()->active_color == p.mesh()->find_color("Second"));
  p.pick("field:Blend", "Mix", "Add");
  CHECK(b.blend == 1);
  p.set("field:Alpha", b.alpha, 0.55f);
  p.color("field:Color", b.color);
  p.pick("field:Falloff", "Smooth", "Sphere");
  CHECK(b.falloff == 1);
  p.toggle("field:Mirror X", b.mirror_x);
  p.toggle("field:Front Faces Only", b.front_only);
  automasking(p, b);
  p.pick("field:Brush", "Draw", "Blur");
  CHECK(b.tool == 1);
}

void sculpt_fields(Controls &p) {
  auto &b = p.ed.sculpt_brush_mut_for_test();
  p.pick("field:Brush", kSculptBrushes[b.kind], "Smooth");
  CHECK(b.kind == 1);
  // Smooth is also a falloff. Choose a distinct brush before testing that menu.
  p.pick("field:Brush", "Smooth", "Grab");
  CHECK(b.kind == 2);
  p.pick("field:Falloff", kWeightFalloffs[b.falloff], "Sphere");
  CHECK(b.falloff == 1);
  p.toggle("field:Carve", b.carve);
  p.toggle("field:Front Faces Only", b.front_only);
  p.pick("field:Pressure", kSculptPressure[b.pressure], "Size");
  CHECK(b.pressure == 2);
  p.toggle("field:Use Tilt", b.tilt);
  p.set("field:Tilt Strength", b.tilt_strength, 0.4f);
  p.toggle("field:Mirror X", b.sym_x);
  p.toggle("field:Mirror Y", b.sym_y);
  p.toggle("field:Mirror Z", b.sym_z);
  p.set("field:Radial", b.radial, 5);
  p.set("field:Lazy Mouse", b.lazy, 12.0f);
  p.pick("field:Stroke", kSculptStrokes[b.stroke], "Drag Dot");
  CHECK(b.stroke == 1);
  p.toggle("field:Alpha Turns", b.alpha_turn);
  p.toggle("field:Unified Strength", p.ed.sculpt_bank_for_test().unified_strength);
}

void paint_fields(Controls &p) {
  auto &b = p.ed.paint_brush_for_test();
  p.color("field:Color", b.color);
  p.set("field:Roughness", b.roughness, 0.31f);
  p.set("field:Metallic", b.metallic, 0.62f);
  p.color("field:Emission", b.emission);
  const auto channel = [&](const char *label, PaintChannel c) {
    const int old = b.channels;
    p.click(label);
    CHECK((b.channels ^ old) == paint_channel_bit(c));
  };
  channel("field:Paints Color", PaintColor);
  channel("field:Paints Roughness", PaintRough);
  channel("field:Paints Metallic", PaintMetal);
  channel("field:Paints Height", PaintHeight);
  channel("field:Paints Emission", PaintEmit);
  p.pick("field:Tip", "Round", "Flat");
  CHECK(b.tip == 1);
  p.set("field:Tip Ratio", b.tip_ratio, 0.45f);
  p.pick("field:Tip", "Flat", "Bristle");
  CHECK(b.tip == 2);
  p.set("field:Bristles", b.bristles, 9);
  p.pick("field:Mode", "Paint", "Smudge");
  CHECK(b.mode == 1);
  p.set("field:Wet", b.wet, 0.3f);
  p.set("field:Jitter Hue", b.jitter_h, 0.12f);
  p.set("field:Jitter Saturation", b.jitter_s, 0.24f);
  p.set("field:Jitter Value", b.jitter_v, 0.36f);
  p.set("field:Hardness", b.hardness, 0.78f);
  p.set("field:Opacity", b.opacity, 0.55f);
  p.toggle("field:Unified Opacity", p.ed.paint_bank_for_test().unified_strength);
  p.toggle("field:Unified Color", p.ed.paint_bank_for_test().unified_color);
  p.set("field:Flow", b.flow, 0.37f);
  p.set("field:Spacing", b.spacing, 0.82f);
  p.toggle("field:Hardness Pressure", b.hardness_pressure);
  p.toggle("field:Spacing Pressure", b.spacing_pressure);
  p.set("field:Lazy Mouse", b.lazy, 16.0f);
  p.pick("field:Pressure", "Opacity", "Size");
  CHECK(b.pressure == 2);
  p.toggle("field:Erase", b.erase);
  p.toggle("field:Mirror X", b.sym_x);
  p.toggle("field:Mirror Y", b.sym_y);
  p.toggle("field:Mirror Z", b.sym_z);
  p.click("field:Paint on Textures Canvas");
  CHECK(p.ed.paint_canvas_state_for_test().find("2d 1") != std::string::npos);
}
}  // namespace

#include "test_controls_1633_buttons.inl"

void run_controls_1633_tests() {
  run_controls_1633_buttons();
  test("1633 Sculpt overlays, remesh controls and DynaMesh undo", [] {
    Controls p(WindowKind::Tools);
    extra_sculpt(p);
  });
  test("1633 Paint grain, stencil and gradient settings survive a redraw", [] {
    Controls p(WindowKind::Tools);
    paint_images(p);
  });
  test("1633 Weight Paint automasking and Normalize All change the selected mesh", [] {
    Controls p(WindowKind::Rigging);
    weight_fields(p);
  });
  test("1633 Vertex Paint switches layers, blend mode, brush and automasking", [] {
    Controls p(WindowKind::Inspector, 270, 1.5f);
    vertex_fields(p);
  });
  test("1633 Dynamic Subdivision adds a level and undoes as one operation", [] {
    Controls p(WindowKind::Tools);
    p.start("sculpt on");
    const int before = p.ed.sculpt_subdiv_levels_for_test();
    const auto steps = p.ed.undo_steps_for_test();
    p.number("field:Dynamic Subdivision", "1");
    CHECK(p.ed.sculpt_subdiv_levels_for_test() == 1);
    CHECK(p.ed.undo_steps_for_test() == steps + 1);
    p.start("undo");
    CHECK(p.ed.sculpt_subdiv_levels_for_test() == before);
  });
  test("1633 A stroke canopy uses the chosen card count, radius and normals", [] {
    Controls p(WindowKind::Tools);
    p.start("strokeobj on");
    p.start("strokeobj new");
    p.pick("field:Kind", "Card", "Ribbon");
    p.pick("field:Normals", "Own", "Surface");
    auto *g = p.ed.strokeobj_object_for_test();
    CHECK(g && g->get<Strokes>() && g->get<Strokes>()->normals == 1);
    p.read_back("field:Fill Count", "13");
    p.read_back("field:Fill Radius", "2");
    p.click("strokes:Fill Canopy");
    CHECK(p.ed.strokeobj_cards_for_test() == 13);
    p.click("Canopy Centre from Strokes");
    g = p.ed.strokeobj_object_for_test();
    CHECK(g && g->get<Strokes>() && g->get<Strokes>()->normals == 2);
  });
  test("1633 Construction guide inputs place a line through the selected world point", [] {
    Controls p(WindowKind::Tools);
    p.start("edit edge");
    p.number("field:Guide Through X", "2");
    p.number("field:Guide Through Y", "3");
    p.number("field:Guide Through Z", "4");
    p.pick("field:Guide Direction", "Along X", "Along Y");
    const auto n = p.ed.guide_count_for_test();
    p.click("guides:Add");
    CHECK(p.ed.guide_count_for_test() == n + 1);
    auto *g = p.ed.last_guide_for_test();
    CHECK(g && g->p == Vec3(2, 3, 4) && g->d == Vec3(0, 1, 0));
  });
  test("1633 Material slot changes and removal of unused slots survive redraw", [] {
    Controls p(WindowKind::Inspector);
    auto *cube = p.ed.scene().find_by_name("Cube");
    CHECK(cube && cube->mesh_renderer());
    if (!cube || !cube->mesh_renderer()) return;
    auto &slots = cube->mesh_renderer()->materials;
    if (slots.empty()) p.click("+");
    const size_t n = slots.size();
    p.click("+");
    CHECK(slots.size() == n + 1);
    p.click("-");
    CHECK(slots.size() == n);
    p.click("+");
    CHECK(slots.size() == n + 1);
    p.click("Remove Unused Slots");
    CHECK(slots.size() == 1);
  });
  test("1633 Camera alignment and light range use the Inspector controls", [] {
    Controls p(WindowKind::Inspector);
    p.start("select Main Camera");
    auto *cam = p.ed.scene().find_by_name("Main Camera");
    CHECK(cam);
    if (!cam) return;
    const Vec3 old = cam->world_position();
    p.click("Align to View");
    CHECK(cam->world_position() != old);
    p.start("create Point Light");
    auto *g = p.ed.active_object_for_test();
    CHECK(g && g->get<Light>());
    if (!g || !g->get<Light>()) return;
    p.number("field:Aim X", "0");
    p.number("field:Aim Y", "20");
    p.number("field:Aim Z", "0");
    p.click("light:Aim");
    CHECK_NEAR(g->get<Light>()->range, 1.25f * length(g->world_position() - Vec3(0, 20, 0)), 0.001f);
  });
  test("1633 Disabled Paint and Sculpt controls leave a camera outside brush modes", [] {
    Controls p(WindowKind::Tools, 250, 1.5f);
    p.start("select Main Camera");
    p.click("Paint");
    CHECK(!p.ed.paint_for_test());
    p.click("Sculpt");
    CHECK(!p.ed.sculpt_for_test());
  });
  test("1633 Vertex groups assign, deselect, select and remove weights", [] {
    Controls p(WindowKind::Rigging);
    p.click("Add Group");
    CHECK(p.mesh()->vertex_groups.size() == 1);
    if (p.mesh()->vertex_groups.empty()) return;
    p.start("edit vertex all");
    p.click("Assign");
    const auto weights = p.mesh()->vertex_groups[0].weights;
    CHECK(!weights.empty() && std::all_of(weights.begin(), weights.end(), [](float v) { return v > 0; }));
    p.click("Deselect");
    const auto selected = [&] {
      auto &v = p.ed.vert_sel_for_test();
      return std::count(v.begin(), v.end(), uint8_t(1));
    };
    CHECK(selected() == 0);
    p.click("Select");
    CHECK(static_cast<size_t>(selected()) == p.mesh()->vert_count());
    p.click("Remove from");
    const auto &after = p.mesh()->vertex_groups[0].weights;
    CHECK(std::all_of(after.begin(), after.end(), [](float v) { return v == 0; }));
  });
  test("1633 Modeling Tools selects all and makes guides from selected edges", [] {
    Controls p(WindowKind::Tools);
    p.start("edit edge");
    p.click("All");
    const auto &v = p.ed.vert_sel_for_test();
    CHECK(!v.empty() && std::all_of(v.begin(), v.end(), [](uint8_t x) { return x != 0; }));
    const auto before = p.ed.guide_count_for_test();
    p.click("Guides from Edges");
    CHECK(p.ed.guide_count_for_test() > before);
  });
  test("1633 Origin to Selected Elements moves the origin to a single vertex", [] {
    Controls p(WindowKind::Inspector);
    p.start("edit vertex");
    p.start("vsel 0");
    auto *cube = p.ed.active_object_for_test();
    CHECK(cube && p.mesh() && !p.mesh()->positions.empty());
    if (!cube || !p.mesh() || p.mesh()->positions.empty()) return;
    const Vec3 point = cube->world_matrix().point(p.mesh()->positions[0]);
    p.click("Origin to Selected Elements");
    CHECK_NEAR(length(cube->world_position() - point), 0.0f, 0.001f);
  });
  test("1633 Scene and selection checks distinguish a coincident duplicate", [] {
    Controls p(WindowKind::Tools);
    p.start("duplicate");
    p.click("Check Scene");
    CHECK(p.ui().button_rects.count("Remove Suggested (6)") != 0);
    p.click("Check Selection");
    CHECK(p.ui().button_rects.count("Remove Suggested (0)") != 0);
  });
  test("1633 Materials create an asset, assign it and open its UV editor", [] {
    Controls p(WindowKind::Materials, 760);
    const size_t before = p.ed.material_asset_paths_for_test().size();
    p.click("New Material Asset");
    auto m = p.ed.material_selected_for_test();
    CHECK(m && p.ed.material_asset_paths_for_test().size() == before + 1);
    if (!m) return;
    p.click("Assign to Selection");
    auto *g = p.ed.scene().find_by_name("Cube");
    CHECK(g && g->mesh_renderer() && !g->mesh_renderer()->materials.empty() &&
          g->mesh_renderer()->materials[0] == m);
    p.click("Edit UVs");
    CHECK(!p.ed.uv_slots_for_test().empty());
  });
  test("1633 UV overflow exposes hidden operations and Sync changes edit selection", [] {
    Controls p(WindowKind::UVEditor, 420);
    p.start("edit face");
    p.start("uvsel mode face");
    p.start("uvsel none");
    p.click("More");
    CHECK(p.ui().button_rects.count("menu:Clear Seam") != 0);
    p.key(KEY_ESCAPE);
    p.settle();
    p.click("Sync");
    p.start("uvsel all");
    auto &selection = p.ed.face_sel_for_test();
    CHECK(std::none_of(selection.begin(), selection.end(), [](uint8_t v) { return v != 0; }));
    p.click("Sync");
    p.start("uvsel all");
    CHECK(!selection.empty() && std::all_of(selection.begin(), selection.end(), [](uint8_t v) { return v != 0; }));
  });
  test("1633 Learn keeps Previous distinct from completion at narrow widths", [] {
    for (float scale : {1.0f, 1.5f}) {
      Controls p(WindowKind::Learn, 480, scale);
      p.start("lesson 2");
      const auto before = p.ed.lesson_for_test();
      CHECK(before > 0);
      const auto previous = p.visible("< Previous");
      for (const auto &c : p.ui().controls) {
        if (c.label == "Mark Complete & Continue" || c.label == "Completed - Next lesson >") {
          CHECK(c.r.intersect(previous).empty());
          CHECK(c.r.x >= c.clip.x && c.r.right() <= c.clip.right());
        }
      }
      p.click("< Previous");
      CHECK(p.ed.lesson_for_test() == before - 1);
    }
  });
  test("1633 Render opens the Lighting window through the Environment link", [] {
    Controls p(WindowKind::Render, 740);
    p.click("Open Lighting");
    p.ed.step_frame_headless();
    CHECK(!p.ed.window_rect_for_test(WindowKind::Lighting).empty());
  });
  test("1633 Editing split, adjustments, masks and Undo use the picture controls", [] {
    Controls p(WindowKind::Editing, 960);
    const std::string png = fs::join(scratch_project(), "controls1633-edit.png");
    std::vector<uint32_t> pixels(48 * 32, 0xFF808080u);
    CHECK(write_png(png, pixels.data(), 48, 32, 48));
    p.start("develop open " + png);
    p.start("develop add Exposure");
    p.start("develop add HSL");
    auto &doc = p.ed.edit_doc_for_test();
    CHECK(doc.stack().size() == 2);
    if (doc.stack().size() != 2) return;
    const auto first = doc.stack()[0].type;
    p.click("Before / After");
    CHECK(p.ed.edit_split_for_test() == 0.5f);
    p.click("^");
    CHECK(doc.stack()[1].type == first);
    p.click("v", "button");
    CHECK(doc.stack()[0].type == first);
    p.click("Undo");
    CHECK(doc.stack()[1].type == first);
    p.start("develop mask 0 paint 0.05 0.1 0.04");
    CHECK(!doc.stack()[0].mask.empty());
    if (doc.stack()[0].mask.empty()) return;
    p.click("Erase");
    p.click("Paint");
    p.click("Clear");
    const auto &mask = doc.stack()[0].mask[0].paint;
    CHECK(!mask.empty() && std::all_of(mask.begin(), mask.end(), [](uint8_t v) { return v == 0; }));
    p.click("Show", "button");
    CHECK(!p.ed.edit_mask_weights_for_test().empty());
  });
  test("1633 Editing applies the developed picture to its texture and camera", [] {
    Controls p(WindowKind::Editing, 960);
    auto texture = p.ed.new_texture_asset_for_test("Controls1633Apply");
    CHECK(texture);
    if (!texture) return;
    texture->width = texture->height = 128;
    texture->touch();
    const auto before = texture->layers.size();
    p.start("develop open texture " + texture->asset_path);
    p.start("develop set Exposure.Exposure 0.5");
    p.click("Apply to Texture");
    CHECK(texture->layers.size() == before + 1);
    auto *cam = p.ed.scene().find_by_name("Main Camera");
    CHECK(cam && cam->get<Camera>());
    if (!cam || !cam->get<Camera>()) return;
    const auto steps = p.ed.undo_steps_for_test();
    p.click("Use as Camera Look");
    CHECK(p.ed.undo_steps_for_test() > steps);
  });
  test("1633 Merge welds coincident vertices of two adjoining quads", [] {
    Controls p(WindowKind::Tools);
    auto mesh = std::make_shared<Mesh>();
    for (Vec3 v : {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(1, 0, 1), Vec3(0, 0, 1),
                   Vec3(1, 0, 0), Vec3(2, 0, 0), Vec3(2, 0, 1), Vec3(1, 0, 1)})
      mesh->add_vert(v);
    mesh->add_face({0, 3, 2, 1});
    mesh->add_face({4, 7, 6, 5});
    p.ed.active_object_for_test()->mesh_filter()->mesh = mesh;
    p.start("edit vertex");
    CHECK(p.ed.overlap_vert_pairs_for_test() == 2);
    p.click("Merge");
    CHECK(p.mesh()->vert_count() == 6 && p.ed.overlap_vert_pairs_for_test() == 0);
  });
  test("1633 Merge Instances creates a single mesh from a scatter dab", [] {
    Controls p(WindowKind::Tools);
    p.start("select Plane");
    p.start("scatter Sphere");
    p.start("scatter density 4");
    p.start("scatter radius 1");
    auto *ground = p.ed.scene().find_by_name("Plane");
    for (Vec3 spot : {Vec3(-3, 0, 0), Vec3(0, 0, -3), Vec3(-3, 0, -3), Vec3(3, 0, -3)}) {
      Vec2 px;
      if (!p.ed.project_for_test(spot, px)) continue;
      const Ray ray = p.ed.screen_ray_for_test(px);
      SceneHit hit;
      if (!scene_raycast(p.ed.scene(), ray.origin, ray.dir, 1e5f, hit) || hit.object != ground) continue;
      p.start(strprintf("scatter dab %g %g", px.x, px.y));
      break;
    }
    auto *parent = p.ed.scatter_parent_for_test();
    CHECK(parent && !parent->children.empty());
    if (!parent || parent->children.empty()) return;
    const auto faces = parent->children.size() * parent->children[0]->mesh_filter()->mesh->face_count();
    p.click("Merge Instances");
    auto *merged = p.ed.scene().find_by_name("Scatter Merged");
    CHECK(merged && merged->mesh_filter() && merged->mesh_filter()->mesh->face_count() == faces);
  });
  test("1633 Keyboard reaches the Sculpt brush menu, cancels and commits a choice", [] {
    Editor ed;
    ed.init_headless(1320, 850);
    ed.set_guides_for_test(false);
    ed.record_buttons_for_test(true);
    ed.command("select Cube");
    ed.command("window Modeling Tools");
    ed.command("sculpt on");
    for (int i = 0; i < 3; ++i) ed.step_frame_headless();
    const auto pane = ed.window_rect_for_test(WindowKind::Tools);
    CHECK(!pane.empty());
    if (pane.empty()) return;
    Event e;
    e.type = EventType::MouseMove;
    e.x = pane.x + pane.w / 2;
    e.y = pane.y + pane.h / 2;
    ed.step_frame_headless({e});
    auto tap = [&](int k) {
      Event key;
      key.type = EventType::KeyDown;
      key.key = k;
      ed.step_frame_headless({key});
      key.type = EventType::KeyUp;
      ed.step_frame_headless({key});
    };
    auto focused_brush = [&] {
      const Recti focus = ed.ui_for_test().focus_rect_for_test();
      for (const auto &c : ed.ui_for_test().controls) {
        if (c.layer == 0 && c.label == "Draw" && std::string(c.kind) == "combo" &&
            c.r.x == focus.x && c.r.y == focus.y && c.r.w == focus.w) return true;
      }
      return false;
    };
    tap(KEY_F6);
    for (int i = 0; i < 180 && !focused_brush(); ++i) tap(KEY_TAB);
    CHECK(focused_brush());
    if (!focused_brush()) return;
    tap(KEY_SPACE);
    CHECK(ed.popup_count_for_test() == 1);
    tap(KEY_DOWN);
    tap(KEY_ESCAPE);
    CHECK(ed.sculpt_brush_kind_for_test() == 0);
    CHECK(focused_brush());
    tap(KEY_SPACE);
    tap(KEY_DOWN);
    tap(KEY_ENTER);
    ed.step_frame_headless();
    CHECK(ed.sculpt_brush_kind_for_test() == 1);
  });
  test("1633 Export Textures opens only with a surface and can be cancelled", [] {
    Controls p(WindowKind::Textures, 490);
    CHECK(p.ui().disabled_reasons.count("Export Textures...") != 0);
    p.click("Export Textures...");
    CHECK(!p.ed.export_textures_dialog_for_test());
    p.start("surface new Controls1633Export");
    p.click("Export Textures...");
    CHECK(p.ed.export_textures_dialog_for_test());
    p.ed.close_dialog_for_test();
    p.settle();
    CHECK(!p.ed.export_textures_dialog_for_test());
  });
  test("1633 Delete Layout removes just the named saved workspace", [] {
    Editor ed;
    ed.init_headless(1366, 900);
    ed.set_guides_for_test(false);
    ed.record_buttons_for_test(true);
    ed.command("layout save Controls1633Delete");
    ed.step_frame_headless();
    ed.step_frame_headless();
    const auto exists = [&] {
      const auto names = ed.workspace_names_for_test();
      return std::find(names.begin(), names.end(), "Controls1633Delete") != names.end();
    };
    CHECK(exists());
    auto click = [&](const std::string &label) {
      Recti r;
      CHECK(ed.button_rect_for_test(label, r));
      if (r.empty()) return;
      Event e;
      e.x = r.x + r.w / 2;
      e.y = r.y + r.h / 2;
      for (auto kind : {EventType::MouseMove, EventType::MouseDown, EventType::MouseUp}) {
        e.type = kind;
        ed.step_frame_headless({e});
      }
      ed.step_frame_headless();
      ed.step_frame_headless();
    };
    Recti layout;
    for (const auto &c : ed.ui_for_test().controls)
      if (c.label == "Controls1633Delete" && std::string(c.kind) == "combo") layout = c.r;
    CHECK(!layout.empty());
    if (layout.empty()) return;
    Event e;
    e.type = EventType::MouseDown;
    e.x = layout.x + layout.w / 2;
    e.y = layout.y + layout.h / 2;
    ed.step_frame_headless({e});
    e.type = EventType::MouseUp;
    ed.step_frame_headless({e});
    ed.step_frame_headless();
    click("menu:Delete Layout...");
    click("Delete " + std::string("Controls1633Delete"));
    CHECK(!exists());
  });
  test("1633 Library download visibility follows the build and preference", [] {
    Editor ed;
    button1633_preferences(ed);
    const auto &status = launch::status();
    ed.command("update libson");
    ed.step_frame_headless();
    const auto visible = [&] { return ed.ui_for_test().button_rects.count("Download...") != 0; };
    const bool offered = !status.full && status.why != launch::Status::Chosen;
    CHECK(visible() == offered);
    if (offered) {
      // The click starts an external release lookup. Check the enabled guard offline.
      const auto r = button1633_preference(ed, "Download...");
      CHECK(!r.empty() && ed.ui_for_test().disabled_reasons.count("Download...") == 0);
    }
    ed.command("update libsoff");
    ed.step_frame_headless();
    CHECK(!visible());
    ed.command("update libson");
    ed.step_frame_headless();
    CHECK(visible() == offered);
  });
  test("1633 Sculpt brush fields respond to pointer input and keyboard value edits", [] {
    Controls p(WindowKind::Tools);
    p.start("sculpt on");
    CHECK(p.ed.sculpt_for_test());
    sculpt_fields(p);
  });
  test("1633 Sculpt numeric edits cancel with Escape at narrow width and high scale", [] {
    Controls p(WindowKind::Tools, 260, 1.5f);
    p.start("sculpt on");
    auto &b = p.ed.sculpt_brush_mut_for_test();
    const int old = b.radial;
    p.number("field:Radial", "8", true);
    CHECK(b.radial == old);
    p.set("field:Radial", b.radial, 8);
    p.toggle("field:Mirror Z", b.sym_z);
    p.click("field:Dyntopo");
    CHECK(p.ed.sculpt_dyntopo_for_test());
  });
  test("1633 Paint material channels, tips, pressure, color and canvas respond to edits", [] {
    Controls p(WindowKind::Tools);
    p.start("surface new Controls1633");
    p.click("Paint");
    CHECK(p.ed.paint_for_test());
    if (!p.ed.paint_for_test()) return;
    paint_fields(p);
  });
  test("1633 Scatter changes density, scale, rotation, alignment and tint", [] {
    Controls p(WindowKind::Tools, 260, 1.5f);
    p.start("scatter on");
    auto &b = p.ed.scatter_brush_for_test();
    p.set("field:Density", b.density, 2.0f);
    p.set("field:Scale Min", b.scale_min, 0.5f);
    p.set("field:Scale Max", b.scale_max, 2.0f);
    p.set("field:Rotate", b.rotate, 75.0f);
    p.pick("field:Align", "Surface Normal", "World Up");
    CHECK(b.align == 1);
    p.toggle("field:Tint", b.tint);
    p.color("field:Tint Color", b.tint_color);
  });
}
