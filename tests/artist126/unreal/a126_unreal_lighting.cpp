// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/BlendityLinkReflection.h"

namespace bl::artist126::unreal {
namespace {

using BlendityLighting::PlaceBox;
using BlendityLighting::XYZ;

void test_capture_bounds_and_eye() {
  const XYZ center{1.25, -2.5, 3.75};
  const XYZ size{8, 2, 6};
  const auto offset_eye = PlaceBox(center, size, {-1.5, 4.25, 9}, .75);
  CHECK(offset_eye.Center == (XYZ{375, 125, -250}));
  CHECK(offset_eye.HalfExtent == (XYZ{300, 400, 100}));
  CHECK(offset_eye.EyeOffset == (XYZ{525, -275, 675}));
  CHECK(offset_eye.Transition == 75);

  const auto centered_eye = PlaceBox(center, size, center, .75);
  CHECK(centered_eye.Center == offset_eye.Center);
  CHECK(centered_eye.HalfExtent == offset_eye.HalfExtent);
  CHECK(centered_eye.EyeOffset == (XYZ{0, 0, 0}));
  CHECK(centered_eye.Transition == offset_eye.Transition);
}

void test_capture_center_edit_with_fixed_eye() {
  const XYZ size{8, 2, 6};
  const XYZ eye{-1.5, 4.25, 9};
  const auto moved_box = PlaceBox({-.5, 2, -1}, size, eye, .75);
  CHECK(moved_box.Center == (XYZ{-100, -50, 200}));
  CHECK(moved_box.HalfExtent == (XYZ{300, 400, 100}));
  CHECK(moved_box.EyeOffset == (XYZ{1000, -100, 225}));
}

void test_capture_transition_limits() {
  const XYZ origin{};
  CHECK(PlaceBox(origin, {8, 2, 6}, origin, 0).Transition == 0);
  CHECK(PlaceBox(origin, {8, 2, 6}, origin, 1).Transition == 100);
  CHECK(PlaceBox(origin, {2, 8, 6}, origin, 5).Transition == 100);
  CHECK(PlaceBox(origin, {8, 2, 6}, origin, 5).Transition == 100);
  CHECK(PlaceBox(origin, {8, 6, 2}, origin, 5).Transition == 100);
  CHECK_NEAR(PlaceBox(origin, {8, 6, .0001}, origin, 5).Transition, .005, 1e-12);
}

}  // namespace

void test_lighting() {
  test("Unreal reflection capture can move its eye independently of its nonuniform bounds", test_capture_bounds_and_eye);
  test("Unreal reflection capture keeps its world eye when the box center moves", test_capture_center_edit_with_fixed_eye);
  test("Unreal reflection capture transition stays within its thinnest half extent", test_capture_transition_limits);
}

}  // namespace bl::artist126::unreal
