// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ac123/inspector.h"
#include "../../src/scene/ac123/model.h"
#include "../../src/scene/ac123/profiles.h"

#include <limits>

void run_ac123_inspector_tests() {
  using namespace bl::ac123;
  test("0956: presets reset fit parameters and invalid capsules block preview", [] {
    InspectorOptions o;
    o.padding = 0.25f;
    choose_preset(o, static_cast<int>(ProfileId::Stairs));
    CHECK(o.preset == static_cast<int>(ProfileId::Stairs));
    CHECK(o.limit == 48 && o.padding == 0);
    o.limit = 7;
    o.padding = 0.05f;
    choose_preset(o, -1);
    CHECK(o.limit == 7 && o.padding == 0.05f && inspector_problem(o).empty());
    for (int limit : {0, 65}) {
      o.limit = limit;
      CHECK(!inspector_problem(o).empty());
    }
    o.limit = 64;
    for (float pad : {-0.1f, 1.1f, std::numeric_limits<float>::quiet_NaN()}) {
      o.padding = pad;
      CHECK(!inspector_problem(o).empty());
    }
    o.padding = 1;
    CHECK(inspector_problem(o).empty());
    o.height = 2 * o.radius;
    CHECK(inspector_problem(o).find("radius") != std::string::npos);
    o.height = std::numeric_limits<float>::infinity();
    CHECK(!inspector_problem(o).empty());
    o.height = 2;
    o.radius = 0;
    CHECK(!inspector_problem(o).empty());
    CHECK(applied_label(true, 0).find("refit") != std::string::npos);
    CHECK(applied_label(true, 2).find("2") != std::string::npos);
    CHECK(applied_label(false, 0) != applied_label(true, 0));
  });

  test("0956: keyboard edits a part without changing its sibling and restores inheritance", [] {
    Compound set;
    set.parts.resize(2);
    set.parts.front().id = 9;
    auto &p = set.parts.back();
    p.id = 3;
    p.size = {1, 1, 1};
    ui::Context u;
    u.record_buttons = true;
    Image image;
    image.resize(500, 450);
    const Recti area{10, 10, 480, 420};
    double t = 0;
    auto frame = [&] {
      u.begin_frame(&image, t += 0.1);
      ui::Layout lay{area, area.y};
      bool changed = edit_part(u, lay, p);
      u.end_frame();
      u.in = {};
      return changed;
    };
    auto key = [&](int code) {
      u.in.key_pressed[code] = true;
      bool changed = frame();
      frame();
      return changed;
    };
    auto type = [&](const char *s) {
      u.in.text = s;
      frame();
    };
    u.focus_first_in(area);
    frame();
    frame();
    CHECK(key(platform::KEY_SPACE));
    CHECK(p.locked && u.controls.size() == 1);
    CHECK(key(platform::KEY_SPACE));
    CHECK(!p.locked);
    key(platform::KEY_TAB);
    type("2.5");
    CHECK(key(platform::KEY_TAB));
    CHECK_NEAR(p.center.x, 2.5f, 1e-6f);
    // Center Y and Z, angles XYZ and box dimensions XYZ precede Material.
    for (int i = 0; i < 8; ++i) key(platform::KEY_TAB);
    type("Rubber");
    key(platform::KEY_TAB);
    CHECK(p.material == "Rubber");
    type("31");
    CHECK(key(platform::KEY_TAB));
    CHECK(p.layer == 31);
    CHECK(key(platform::KEY_SPACE));
    CHECK(p.trigger);
    u.focus_request(u.id("layer"));
    frame();
    frame();
    type("-1");
    CHECK(key(platform::KEY_ENTER));
    CHECK(!p.layer);
    // Leaving Material untouched must not mark an automatic part manual.
    u.focus_request(u.id("material"));
    frame();
    frame();
    CHECK(!key(platform::KEY_TAB));
    CHECK(p.material == "Rubber");
    CHECK(p.id == 3 && set.parts.front().id == 9);
    CHECK(!set.parts.front().trigger && set.parts.front().material.empty());
    auto number_count = [&] {
      int n = 0;
      for (const auto &control : u.controls)
        if (std::string(control.kind) == "number") ++n;
      return n;
    };
    const int box_fields = number_count();
    p.shape = bl::ac123::Shape::Hull;
    frame();
    CHECK(number_count() == box_fields - 3);
  });

  test("0956: advanced preview validates before generation and cancel restores basic controls", [] {
    Editor ed;
    ed.init_headless(1360, 2100);
    ed.viewport_device_for_test(1);
    ed.set_render_cache_verify(false);
    ed.command("create Cube");
    ed.record_buttons_for_test(true);
    r34_steps(ed, 3);
    auto *g = ed.active_object_for_test();
    CHECK(g);
    if (!g) return;
    auto &c = ed.auto_colliders();
    const auto before = ed.undo_depth_for_test();
    Recti r;
    auto shown = [&](const char *label) { return ed.button_rect_for_test(label, r); };
    auto click = [&](const char *label) {
      CHECK(shown(label));
      if (!shown(label)) return;
      r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
      r34_steps(ed, 2);
    };
    CHECK(shown("Preview Colliders"));
    c.options.height = 0.1f;
    click("Advanced Preview");
    CHECK(c.options.advanced);
    CHECK(!shown("Generate Preview") && !shown("Apply Pending Parts"));
    CHECK(!c.busy() && !c.pending(g->id));
    click("Cancel and Return to Basic");
    CHECK(!c.options.advanced && shown("Preview Colliders"));
    c.options.height = 1.8f;
    click("Advanced Preview");
    CHECK(shown("Generate Preview") && !shown("Preview Colliders"));
    click("Generate Preview");
    for (int i = 0; c.busy() && i < 120; ++i) {
      CHECK(!shown("Apply Pending Parts"));
      ed.step_frame_headless();
    }
    r34_steps(ed, 2);
    CHECK(shown("Apply Pending Parts") && !shown("Generate Preview"));
    const auto *draft = c.pending(g->id);
    CHECK(draft && !draft->parts.empty());
    CHECK(!c.pending(g->id + 1));
    if (draft && !draft->parts.empty()) {
      auto bad = draft->parts.front();
      bad.layer = 32;
      CHECK(!c.edit(bad));
      draft = c.pending(g->id);
      CHECK(draft && !draft->parts.empty() && draft->parts.front().layer != 32);
    }
    CHECK(!g->get<CompoundColliderComponent>() && ed.undo_depth_for_test() == before);
    click("Cancel and Return to Basic");
    CHECK(!g->get<CompoundColliderComponent>() && ed.undo_depth_for_test() == before);
    CHECK(!c.pending(g->id) && !c.busy());
    g->add<ColliderComponent>();
    r34_steps(ed, 2);
    CHECK(!shown("Advanced Preview") && !shown("Preview Colliders"));
  });
}
