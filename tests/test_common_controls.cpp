// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/common_controls.h"

#include <limits>

namespace {
using namespace bl;
using namespace bl::platform;

struct Controls {
  ui::Context u;
  Image image;
  Recti panel{8, 8, 284, 700};
  std::string query = "wall", details = "Replace the edited wall with the preview?";
  ui::Id revision = 1;
  const char *caller = "wall panel";
  bool available = true, changed = false, handler = true;
  int undos = 0, replacements = 0;
  double now = 0;

  Controls() {
    image.resize(300, 720);
    u.scale = 2;
    u.font.set_pixel_height(26);
    u.record_buttons = true;
  }

  void frame(int key = 0, int mods = 0) {
    if (key) {
      u.in.key_pressed[key] = true;
      u.in.key_mods[key] = mods;
    }
    now += 0.05;
    u.begin_frame(&image, now);
    ui::Layout lay{panel, panel.y, 0, u.row_h(), u.px(2)};
    ui::common::status(u, lay, ui::common::Status::Warning, "The wall has local edits. Review before replacing.");
    CHECK(lay.y > panel.y + lay.row_h + lay.spacing);
    changed = ui::common::search(u, lay, u.id("filter"), query);
    ui::common::progress(u, lay, "Sync", 0.5f);
    if (ui::common::undo(u, lay, available)) ++undos;
    std::function<void()> apply;
    if (handler) apply = [this] { ++replacements; };
    u.push_id(caller);
    ui::common::conflict(u, lay, revision, details, apply);
    u.pop_id();
    u.end_frame();
    u.in = {};
  }

  void open() {
    frame();
    u.focus_first_in(u.button_rects.at("Review Conflict"));
    frame();
    frame(KEY_ENTER);
    frame();
    CHECK(u.any_popup_open());
    CHECK(u.focus_rect() == u.button_rects.at("menu:Keep Current"));
  }
};
}  // namespace

void run_common_controls_tests() {
  using namespace bl::platform;
  test("common controls: switching panels cannot replace a different preview with the same revision (1465)", [] {
    Controls c;
    c.open();
    c.frame(KEY_TAB);
    CHECK(c.u.focus_rect() == c.u.button_rects.at("menu:Replace"));
    c.caller = "ceiling panel";
    c.details = "Replace the ceiling?";
    c.frame(KEY_ENTER);
    CHECK(c.replacements == 0);
    CHECK(!c.u.any_popup_open());
  });

  test("common controls: at 300 px and 200% search, undo and review work by keyboard (1465)", [] {
    Controls c;
    c.u.focus_first_in(c.panel);
    c.frame();
    c.u.in.text = "room";
    c.frame();
    CHECK(c.changed && c.query == "room");
    c.frame(KEY_ESCAPE);
    CHECK(c.changed && c.query == "wall");
    c.u.focus_first_in(c.panel);
    c.frame();
    c.frame(KEY_TAB);
    CHECK(c.u.focus_rect() == c.u.button_rects.at("Undo"));
    c.frame(KEY_SPACE);
    CHECK(c.undos == 1);
    c.available = false;
    c.frame(KEY_ENTER);
    CHECK(c.undos == 1);
    c.frame(KEY_TAB);
    CHECK(c.u.focus_rect() == c.u.button_rects.at("Review Conflict"));
    c.frame(KEY_TAB, MOD_SHIFT);
    c.frame();
    CHECK(c.u.focus_rect() == c.u.button_rects.at("Undo"));
    c.frame(KEY_TAB);
    c.frame(KEY_ENTER);
    c.frame();
    for (const auto &control : c.u.controls) {
      CHECK(control.tab_stop);
      CHECK(control.r.intersect(control.clip) == control.r);
      CHECK(control.r.x >= 0 && control.r.right() <= c.image.width);
      CHECK(control.r.y >= 0 && control.r.bottom() <= c.image.height);
      const int inset = control.layer ? c.u.px(10) + c.u.font.line_height() - c.u.px(4) : c.u.px(8);
      CHECK(c.u.font.text_width(control.label) <= control.r.w - inset);
    }
    CHECK(c.u.focus_rect() == c.u.button_rects.at("menu:Keep Current"));
    c.frame(KEY_ENTER);
    CHECK(!c.u.any_popup_open() && c.replacements == 0);
    c.frame();
    CHECK(c.u.focus_rect() == c.u.button_rects.at("Review Conflict"));
    c.frame(KEY_ENTER);
    c.frame();
    c.frame(KEY_TAB);
    CHECK(c.u.focus_rect() == c.u.button_rects.at("menu:Replace"));
    c.frame(KEY_SPACE);
    c.frame();
    CHECK(!c.u.any_popup_open() && c.replacements == 1);
  });

  test("common controls: dismissal, stale previews and missing actions preserve the current wall (1465)", [] {
    Controls c;
    c.open();
    c.frame(KEY_TAB);
    c.frame(KEY_ESCAPE);
    CHECK(!c.u.any_popup_open() && c.replacements == 0);
    c.open();
    c.frame(KEY_TAB);
    ++c.revision;
    c.frame(KEY_ENTER);
    CHECK(!c.u.any_popup_open() && c.replacements == 0);
    c.details.clear();
    c.open();
    c.frame(KEY_TAB);
    c.frame(KEY_ENTER);
    CHECK(c.u.any_popup_open() && c.replacements == 0);
    c.frame(KEY_ESCAPE);
    c.details = "New preview";
    c.handler = false;
    c.open();
    c.frame(KEY_TAB);
    c.frame(KEY_ENTER);
    CHECK(c.u.any_popup_open() && c.replacements == 0);
  });

  test("common controls: dragging from Keep current to Replace cannot approve the change (1465)", [] {
    Controls c;
    c.open();
    const Recti keep = c.u.button_rects.at("menu:Keep Current");
    const Recti replace = c.u.button_rects.at("menu:Replace");
    c.u.in.mx = keep.x + 8;
    c.u.in.my = keep.y + 8;
    c.u.in.pressed[0] = c.u.in.down[0] = true;
    c.frame();
    c.u.in.mx = replace.x + 8;
    c.u.in.my = replace.y + 8;
    c.u.in.released[0] = true;
    c.frame();
    CHECK(c.replacements == 0 && c.u.any_popup_open());
    c.u.in.mx = replace.x + 8;
    c.u.in.my = replace.y + 8;
    c.u.in.pressed[0] = c.u.in.down[0] = true;
    c.frame();
    c.u.in.mx = replace.x + 8;
    c.u.in.my = replace.y + 8;
    c.u.in.released[0] = true;
    c.frame();
    CHECK(c.replacements == 1 && !c.u.any_popup_open());
  });

  test("common controls: unknown progress stays empty and completed work fills the track (1465)", [] {
    Controls c;
    const auto check_bar = [&](float fraction, int filled) {
      c.u.begin_frame(&c.image, 0.1);
      ui::Layout lay{c.panel, c.panel.y};
      ui::common::progress(c.u, lay, "Sync", fraction);
      c.u.end_frame();
      const auto row = c.image.row(lay.y - lay.spacing - 1) + c.panel.x;
      for (int x = 0; x < c.panel.w; ++x)
        CHECK(row[x] == (x < filled ? c.u.theme.progress : c.u.theme.well));
    };
    check_bar(-1, 0);
    check_bar(std::numeric_limits<float>::quiet_NaN(), 0);
    check_bar(0.5f, c.panel.w / 2);
    check_bar(2, c.panel.w);
  });
}
