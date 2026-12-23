// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ac123/overlay.h"

#include <set>

namespace {
using namespace bl::ac123;

struct OverlayFixture {
  Image image;
  Canvas canvas;
  Recti view{4, 6, 64, 64};
  RenderTarget rt;
  Compound preview;
  OverlayData data;
  Mat4 matrix;

  OverlayFixture() {
    image.resize(80, 80);
    canvas.begin(&image);
    rt.width = rt.height = 64;
    rt.depth.assign(4096, 1.0f);
    rt.ids.assign(4096, 19);
    preview.owner = data.owner = 12;
    preview.source = data.source = 42;
    preview.parts.emplace_back();
    auto &p = preview.parts.front();
    p.id = preview.high_water = 1;
    p.center = {0, 0, 0.5f};
    p.size = {0.5f, 0.5f, 0.5f};
  }

  OverlayCounts draw() { return draw_overlay(canvas, nullptr, view, rt, matrix, preview, data); }
};
}  // namespace

void run_ac123_overlay_tests() {
  using namespace bl::ac123;
  test("0980: X-ray dims each occluded segment without replacing the scene, depth or picks", [] {
    for (bool trigger : {false, true}) {
      OverlayFixture f;
      f.preview.parts.front().trigger = trigger;
      f.data.mode = OverlayMode::XRay;
      const auto background = Color::hex(0x101020);
      f.canvas.fill_rect({0, 0, 80, 80}, background);
      // A horizontal occluder cuts through both vertical sides of the box.
      std::fill_n(f.rt.depth.begin(), 32 * 64, 0.1f);
      const auto depth = f.rt.depth;
      const auto ids = f.rt.ids;
      const auto original = f.image.pixels;
      f.data.visible = false;
      CHECK(f.draw().unknown == 0 && f.image.pixels == original);
      f.data.visible = true;
      CHECK(f.draw().unknown == 0);
      const auto dim = Color::to_vec(f.image.row(34)[28]);
      const auto bright = Color::to_vec(f.image.row(42)[28]);
      if (trigger) CHECK(bright.y > dim.y && dim.y > dim.x && dim.y > dim.z);
      else CHECK(bright.x > dim.x && dim.x > dim.y && dim.x > dim.z);
      CHECK(f.image.row(38)[36] == background && f.image.row(0)[0] == background);
      CHECK(f.rt.depth == depth && f.rt.ids == ids);
      // Move the view four pixels right and expose the formerly hidden edge.
      f.canvas.fill_rect({0, 0, 80, 80}, background);
      f.matrix = Mat4::translate({0.125f, 0, 0});
      std::fill(f.rt.depth.begin(), f.rt.depth.end(), 1.0f);
      f.draw();
      const auto moved = Color::to_vec(f.image.row(34)[32]);
      CHECK(trigger ? moved.y > dim.y : moved.x > dim.x);
      CHECK(f.image.row(34)[28] == background);
      f.matrix = Mat4{};
      f.data.mode = OverlayMode::Collision;
      CHECK(f.draw().unknown == 0 && f.image.row(38)[36] == Color::hex(0x141923));
    }
  });
  test("0980: X-ray clips a crossing edge and stays dim without scene depth", [] {
    OverlayFixture f;
    f.data.mode = OverlayMode::XRay;
    f.rt.depth.clear();
    f.matrix = Mat4::translate({-0.95f, 0, 0});
    const auto original = f.image.pixels;
    CHECK(f.draw().unknown == 0);
    CHECK(original != f.image.pixels);
    for (int y = 0; y < f.image.height; ++y)
      for (int x = 0; x < f.image.width; ++x)
        if (!f.view.contains(x, y)) CHECK(f.image.row(y)[x] == original[size_t(y) * f.image.width + x]);
    CHECK(f.canvas.clip().contains(0, 0));
  });
  test("0980: saved compounds share neutral wire colors and apply the owner transform once", [] {
    OverlayFixture f;
    auto trigger = f.preview.parts.front();
    trigger.trigger = true;
    trigger.id = f.preview.high_water = 2;
    trigger.center.x = 1;
    f.preview.parts.push_back(trigger);
    Renderer3D renderer;
    Renderer3D::OverlayRecord record;
    renderer.record_overlays(&record);
    draw_saved_wires(renderer, Mat4::translate({2, 0, 0}), f.preview);
    renderer.record_overlays(nullptr);
    CHECK(record.ops.size() == 48);
    if (record.ops.size() != 48) return;
    for (size_t i = 0; i < 24; ++i) {
      const auto &dim = record.ops[i], &bright = record.ops[i + 24];
      CHECK(!dim.depth_test && bright.depth_test && bright.value > 0);
      CHECK(dim.a == bright.a && dim.b == bright.b);
      CHECK(dim.color == Color::hex(0x7CFC6C, 65) && bright.color == Color::hex(0x7CFC6C, 230));
    }
    CHECK_NEAR(record.ops.front().a.x, 1.75f, 1e-6f);
    CHECK_NEAR(record.ops[12].a.x, 2.75f, 1e-6f);
  });
  test("Auto Collider overlay drops readings when a preview is invalidated", [] {
    OverlayFixture f;
    FitResult fit;
    fit.compound = f.preview;
    fit.status = Status::Ready;
    fit.cost = 2;
    f.data.mode = OverlayMode::Coverage;
    f.data.refresh(fit);
    CHECK(f.data.coverage.empty() && f.data.excess.empty() && !f.data.cost.empty());
    fit.missed = 0.125;
    fit.excess = 0.25;
    f.data.refresh(fit);
    CHECK(!f.data.coverage.empty() && !f.data.excess.empty());
    f.data.samples.push_back({OverlayMode::Coverage, Observation::Pass, {0, 0, 0.5f}});
    fit.status = Status::Stale;
    f.data.refresh(fit);
    CHECK(f.data.coverage.empty() && f.data.cost.empty() && f.data.excess.empty());
    CHECK(f.data.samples.empty() && f.draw().unknown == 1);
  });

  test("Auto Collider overlay states remain distinct without colour", [] {
    std::set<std::string> symbols, names;
    for (Observation state : {Observation::Pass, Observation::Caution, Observation::Blocked, Observation::Unknown}) {
      auto label = overlay_label(state);
      CHECK(*label.symbol && symbols.insert(label.symbol).second);
      names.insert(label.name);
    }
    const std::set<std::string> expected{"Pass", "Caution", "Blocked", "Unknown"};
    CHECK(names == expected);
  });

  test("Auto Collider overlay filters modes, stale evidence and orphaned parts", [] {
    OverlayFixture f;
    for (auto mode : {OverlayMode::Coverage, OverlayMode::Excess, OverlayMode::Overlap,
                      OverlayMode::Cost, OverlayMode::Clearance})
      f.data.samples.push_back({mode, Observation::Caution, {0, 0, 0.5f}, 1});
    for (const auto &s : f.data.samples) {
      f.data.mode = s.mode;
      auto result = f.draw();
      CHECK(result.caution == 1 && result.visible == 1 && result.unknown == 0);
    }
    ++f.data.owner;
    CHECK(f.draw().unknown == 1 && f.draw().visible == 0);
    --f.data.owner;
    ++f.data.source;
    CHECK(f.draw().unknown == 1 && f.draw().visible == 0);
    --f.data.source;
    f.data.samples.back().part = 9;
    CHECK(f.draw().unknown == 1 && f.draw().visible == 0);
    f.data.samples.clear();
    CHECK(f.draw().unknown == 1);
  });

  test("Auto Collider overlay preserves scene depth, picks and pixels across idle redraws", [] {
    OverlayFixture f;
    f.matrix = Mat4::translate({0.25f, 0, 0});
    f.data.samples = {{OverlayMode::Coverage, Observation::Blocked, {0, 0, 0.5f}},
                      {OverlayMode::Coverage, Observation::Pass, {-0.5f, 0, 0.5f}},
                      {OverlayMode::Coverage, Observation::Caution, {0, 0, -1}}};
    f.rt.depth[32 * 64 + 40] = 0.25f;
    const auto depth = f.rt.depth;
    const auto ids = f.rt.ids;
    const auto initial = f.image.pixels;
    CHECK(f.draw().visible == 0 && f.image.pixels == initial);
    f.data.mode = OverlayMode::Coverage;
    const auto result = f.draw();
    CHECK(result.visible == 1 && result.blocked == 1 && result.pass == 1 && result.caution == 1);
    CHECK(f.image.row(38)[44] == initial[38 * 80 + 44]);
    CHECK(f.image.row(38)[28] == overlay_label(Observation::Pass).color);
    const auto once = f.image.pixels;
    CHECK(f.draw().visible == 1 && f.image.pixels == once);
    CHECK(f.rt.depth == depth && f.rt.ids == ids);
    f.rt.depth.clear();
    CHECK(f.draw().visible == 0);
  });

  test("0976: isolated preview colors solid and trigger wires by role", [] {
    OverlayFixture f;
    auto &parts = f.preview.parts;
    parts.front().center.x = -0.5f;
    auto trigger = parts.front();
    trigger.center.x = 0.5f;
    trigger.id = f.preview.high_water = 2;
    trigger.trigger = true;
    parts.push_back(trigger);
    const auto original = f.image.pixels;
    f.draw();
    CHECK(f.image.pixels == original);
    f.data.mode = OverlayMode::Coverage;
    f.draw();
    CHECK(f.image.pixels == original);
    f.data.mode = OverlayMode::Collision;
    f.data.visible = false;
    CHECK(f.draw().unknown == 0 && f.image.pixels == original);
    CHECK(f.data.mode == OverlayMode::Collision && parts.size() == 2);
    f.data.visible = true;
    CHECK(f.draw().unknown == 0);
    // The vertical sides lie 8 pixels either side of each projected center.
    auto left = Color::to_vec(f.image.row(38)[12]);
    auto right = Color::to_vec(f.image.row(38)[44]);
    CHECK(left.x > 0.5f && left.x > left.y && left.x > left.z);
    CHECK(right.y > 0.5f && right.y > right.x && right.y > right.z);
    parts[0].trigger = true;
    parts[1].trigger = false;
    f.draw();
    CHECK(Color::to_vec(f.image.row(38)[12]).y > 0.5f);
    CHECK(Color::to_vec(f.image.row(38)[44]).x > 0.5f);
    CHECK(preview_wire_color(false, 230) == Color::hex(preview_wire_color(false), 230));
  });

  test("Auto Collider collision only isolates translated wires inside the pane", [] {
    for (auto shape : {Shape::Box, Shape::Sphere, Shape::Capsule, Shape::Hull}) {
      OverlayFixture f;
      auto &p = f.preview.parts.front();
      p.shape = shape;
      if (shape != Shape::Box) p.size = {};
      if (shape == Shape::Sphere || shape == Shape::Capsule) p.radius = 0.2f;
      if (shape == Shape::Capsule) p.height = 0.8f;
      if (shape == Shape::Hull) {
        p.hull.vertices = {{0, 0, 0}, {0.25f, 0, 0}, {0, 0.25f, 0}, {0, 0, 0.25f}};
        p.hull.triangles = {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
      }
      f.data.mode = OverlayMode::Collision;
      f.matrix = Mat4::translate({0.5f, 0, 0});
      const auto outside = f.image.row(0)[0];
      CHECK(f.draw().unknown == 0);
      const auto background = f.image.row(6)[4];
      CHECK(background != outside && f.image.row(0)[0] == outside);
      bool wire = false, red = false;
      for (int y = 6; y < 70; ++y)
        for (int x = 4; x < 68; ++x)
          if (f.image.row(y)[x] != background) {
            CHECK(x > 36);
            wire = true;
            auto c = Color::to_vec(f.image.row(y)[x]);
            red |= c.x > 0.5f && c.x > c.y && c.x > c.z;
          }
      CHECK(wire && red && f.canvas.clip().contains(0, 0));
      p.trigger = true;
      CHECK(f.draw().unknown == 0);
      bool green = false;
      for (auto pixel : f.image.pixels) {
        auto c = Color::to_vec(pixel);
        green |= c.y > 0.5f && c.y > c.x && c.y > c.z;
      }
      CHECK(green);
      if (shape == Shape::Hull) {
        p.hull.triangles.front()[0] = 99;
        CHECK(f.draw().unknown == 1);
      }
    }
  });
}
