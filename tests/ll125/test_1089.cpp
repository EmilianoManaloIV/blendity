// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_compare.h"

namespace {
using namespace bl::ll125;

CameraFrame reference_frame(bool linear = false) {
  LookCapture look{1, LookProfile::Blendity, "build1", "gpu1", "imageA",
                   "mansion", "revision1", "door", "eyePose", 42, 1750000, 7,
                   3, 3, {1,1,2,2}, LookEye::Mono, LookProjection::Perspective,
                   1, 9, 50, 36, 1, 0, 0, LookOutput::Display, 0, "sRGB",
                   "standard", {}, "high", "off", "off"};
  if (linear) {
    look.output = LookOutput::Linear;
    look.color_space = "linear-sRGB";
    look.view = "identity";
  }
  return {look, {{1,1,1,2}, {1,1,1,3}, {0,0,0,0}, {0,0,0,0}}};
}

CameraFrame receiver(CameraFrame frame) {
  frame.look.image = "imageB";
  frame.look.profile = LookProfile::UnityUrp;
  return frame;
}
}  // namespace

void run_ll125_1089_tests() {
  using namespace bl::ll125;
  test("Camera reference keeps its cropped display pixels and axial distances after redraw", [] {
    auto look = reference_frame().look;
    RenderTarget target;
    uint32_t backing[15]{};
    target.width = target.height = 3;
    target.color = backing;
    target.stride = 5;
    backing[6] = Color::rgba(1,0,0);
    backing[7] = Color::rgba(0,1,0);
    backing[11] = Color::rgba(0,0,1);
    target.depth.assign(9, 1);
    target.depth[4] = .5f;
    target.depth[5] = 0;
    CameraFrame saved{};
    CHECK(capture_reference(look, target, saved) == CompareStatus::Ready);
    backing[6] = 0;
    target.depth[4] = 1;
    CHECK(saved.pixels.size() == 4);
    if (saved.pixels.size() != 4) return;
    CHECK(saved.pixels[0].r == 1 && saved.pixels[1].g == 1 && saved.pixels[2].b == 1);
    CHECK_NEAR(saved.pixels[0].depth_m, 1.8, 1e-6);
    CHECK(saved.pixels[1].depth_m == 1 && saved.pixels[2].depth_m == 0);
  });

  test("Missing HDR, invalid depth and cancelled refresh keep the previous camera reference", [] {
    auto look = reference_frame(true).look;
    look.projection = LookProjection::Orthographic;
    look.sensor_mm = 0;
    RenderTarget target;
    target.width = target.height = 3;
    target.depth.assign(9, .5f);
    CameraFrame saved{};
    CHECK(capture_reference(look, target, saved) == CompareStatus::Unsupported);
    target.want_hdr = true;
    target.hdr.assign(9, Vec3{4,2,1});
    CHECK(capture_reference(look, target, saved) == CompareStatus::Ready);
    look.image = "replacement";
    target.hdr[4].x = 2;
    std::atomic_bool cancel{true};
    CHECK(capture_reference(look, target, saved, &cancel) == CompareStatus::Cancelled);
    target.hdr[8].x = -1;
    CHECK(capture_reference(look, target, saved) == CompareStatus::Unsupported);
    target.hdr[8].x = 1;
    target.depth[8] = std::numeric_limits<float>::quiet_NaN();
    CHECK(capture_reference(look, target, saved) == CompareStatus::Invalid);
    CHECK(saved.look.image == "imageA" && saved.pixels.size() == 4);
    if (!saved.pixels.empty()) CHECK(saved.pixels[0].r == 4 && saved.pixels[0].depth_m == 5);
  });

  test("Matching camera readbacks have zero error in both output modes", [] {
    for (bool linear : {false, true}) {
      auto a = reference_frame(linear);
      auto d = compare_frames(a, receiver(a));
      CHECK(d.status == CompareStatus::Ready && d.samples == 4 && d.overlap == 2);
      CHECK(d.mean_abs_y == 0 && d.median_relative_y == 0 && d.median_delta_e == 0);
      CHECK(d.mean_depth_m == 0 && d.silhouette_fraction == 0 && d.heat.size() == 4);
      for (auto p : d.heat) CHECK(p.selected && !p.silhouette && p.depth_m == 0 && p.color == 0);
    }
  });

  test("Changed camera pose, eye, shift or stale revision prevents a difference map", [] {
    auto a = reference_frame();
    auto check = [&](CameraFrame b) {
      auto d = compare_frames(a,b);
      CHECK(d.status == CompareStatus::Mismatch && d.heat.empty() && d.samples == 0);
    };
    auto b = receiver(a);
    b.look.pose = "shifted";
    check(b);
    CHECK(compare_frames(a,b).mismatch == LookMismatch::Camera);
    b = receiver(a);
    b.look.eye = LookEye::Left;
    check(b);
    b = receiver(a);
    b.look.shift_x = .1;
    check(b);
    b = receiver(a);
    b.look.revision = "old";
    check(b);
  });

  test("Shifted silhouette counts both edges and measures metres only on shared foreground", [] {
    auto a = reference_frame();
    auto b = receiver(a);
    b.pixels[0].depth_m = 0;
    b.pixels[1].depth_m = 2.5f;
    b.pixels[2].depth_m = 3;
    auto d = compare_frames(a,b);
    CHECK(d.status == CompareStatus::Ready && d.silhouette_fraction == .5);
    CHECK(d.overlap == 1 && d.mean_depth_m == .5);
    CHECK(d.heat.size() == 4);
    if (d.heat.size() != 4) return;
    CHECK(d.heat[0].silhouette && d.heat[2].silhouette && !d.heat[1].silhouette);
    CHECK(d.heat[0].depth_m == 0 && d.heat[1].depth_m == .5f);
  });

  test("Missing lamp on one patch changes absolute light and nonblack relative median", [] {
    auto a = reference_frame(true);
    a.pixels[0] = {4,4,4,2};
    auto b = receiver(a);
    b.pixels[0] = {1,1,1,2};
    auto d = compare_frames(a,b);
    CHECK(d.status == CompareStatus::Ready && d.nonblack == 2);
    CHECK_NEAR(d.mean_abs_y, .75, 1e-6);
    CHECK_NEAR(d.median_relative_y, .375, 1e-6);
    CHECK(d.heat.size() == 4 && d.heat[0].color == 3 && d.heat[1].color == 0);
    CHECK(d.median_delta_e == 0);
  });

  test("Inverted normal loses diffuse green only on the affected patch", [] {
    auto a = reference_frame(true);
    a.pixels[1] = {0,1,0,3};
    auto b = receiver(a);
    b.pixels[1] = {0,0,0,3};
    auto d = compare_frames(a,b);
    CHECK(d.status == CompareStatus::Ready && d.heat.size() == 4);
    if (d.heat.size() != 4) return;
    CHECK_NEAR(d.heat[1].color, .7152, 1e-6);
    CHECK(d.heat[0].color == 0 && d.silhouette_fraction == 0);
  });

  test("Red to blue material uses display CIEDE2000 and excludes masked changes", [] {
    auto a = reference_frame();
    a.pixels[0] = {1,0,0,2};
    auto b = receiver(a);
    b.pixels[0] = {0,0,1,2};
    b.pixels[1] = {0,0,0,0};
    auto d = compare_frames(a,b,{255,0,0,0});
    CHECK(d.status == CompareStatus::Ready && d.samples == 1 && d.overlap == 1);
    CHECK_NEAR(d.median_delta_e, 52.88, .02);
    CHECK(d.mean_abs_y == 0 && d.silhouette_fraction == 0 && d.heat.size() == 4);
    if (d.heat.size() != 4) return;
    CHECK_NEAR(d.heat[0].color, 52.88, .02);
    CHECK(!d.heat[1].selected && !d.heat[1].silhouette && d.heat[1].color == 0);
    CHECK_NEAR(compare_frames(a,b,{0,1,0,0}).median_delta_e, 100, .01);
  });

  test("RGB-only receivers must declare missing depth and report only color differences", [] {
    for (bool linear : {false, true}) {
      auto a = reference_frame(linear);
      auto b = receiver(a);
      b.pixels.assign(4, CameraPixel{});
      auto missing = compare_frames(a,b);
      CHECK(missing.status == CompareStatus::Invalid && missing.heat.empty());
      b.has_depth = false;
      auto d = compare_frames(a,b,{1,0,0,0});
      CHECK(d.status == CompareStatus::ColorOnly && d.samples == 1 && d.overlap == 0);
      CHECK(d.heat.size() == 4 && d.heat[0].selected && !d.heat[0].silhouette);
      if (d.heat.size() != 4) continue;
      CHECK_NEAR(d.heat[0].color, linear ? 1 : 100, .01);
      if (linear) {
        CHECK_NEAR(d.mean_abs_y, 1, 1e-6);
        CHECK_NEAR(d.median_relative_y, 1, 1e-6);
      } else {
        CHECK_NEAR(d.median_delta_e, 100, .01);
      }
      b.pixels[0].depth_m = 0;
      CHECK(compare_frames(a,b).status == CompareStatus::Invalid);
    }
  });

  test("Incomplete or invalid camera inputs and empty or cancelled comparisons return no map", [] {
    auto a = reference_frame();
    auto b = receiver(a);
    auto refused = [](const CameraDifference &d, CompareStatus status) {
      CHECK(d.status == status && d.heat.empty() && d.samples == 0);
    };
    std::atomic_bool cancel{true};
    refused(compare_frames(a,b,{},&cancel), CompareStatus::Cancelled);
    refused(compare_frames(a,b,{0,0,0,0}), CompareStatus::Empty);
    refused(compare_frames(a,b,{1}), CompareStatus::Invalid);
    for (CameraPixel bad : {CameraPixel{0,0,0,-1}, CameraPixel{0,0,0,10},
                            CameraPixel{2,0,0,1}, CameraPixel{0,std::numeric_limits<float>::infinity(),0,0}}) {
      b.pixels.back() = bad;
      refused(compare_frames(a,b), CompareStatus::Invalid);
    }
    b.pixels.clear();
    refused(compare_frames(a,b), CompareStatus::Invalid);
    b = receiver(a);
    b.look.crop[0] = 2;
    refused(compare_frames(a,b), CompareStatus::Invalid);
    b = receiver(a);
    b.look.image.clear();
    refused(compare_frames(a,b), CompareStatus::Invalid);
  });
}
