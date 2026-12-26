// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_image_inspect.h"
#include "a126_image_resolution.h"

#include <string>

namespace bl::artist126::image {

enum class Format { Auto, PNG, JPEG, EXR, HDR };
enum class Destination { Unity, Unreal, Godot, Blender };

struct Options {
  Destination destination = Destination::Unity;
  bool png = true;
  bool jpeg = false;
  bool exr = false;
  bool hdr = false;
  int max_edge = 8192;
  bool compact = false;
};

struct Choice {
  Format format = Format::Auto;
  Size size;
  bool ready = false;
  std::string reason;
};

/* A refused choice leaves the source untouched and explains which option needs a decision. */
Choice choose(const Bitmap &source, Role role, const Options &options, Format requested = Format::Auto,
              Preset preset = Preset::Auto, int custom_edge = 0);

}  // namespace bl::artist126::image
