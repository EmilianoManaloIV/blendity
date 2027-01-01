// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/link_capabilities.h"
#include "../texture/artist126/a126_codec_convert.h"
#include "artist126/a126_image_choice.h"

namespace bl::image_export {

using artist126::image::Format;
using artist126::image::Role;

struct Receiver {
  bool png = false, jpeg = false, exr_zip = false, alpha = false;
  int max_edge = 0;
};

Receiver receiver(const link127::Report &rows);
Receiver local_receiver();  // File export only. Never substitute for a disconnected peer.

struct Options {
  Format format = Format::PNG;
  int png_level = 6;
  int jpeg_quality = 92;
};

struct Loss {
  bool alpha = false, hdr = false, precision = false;
  bool any() const { return alpha || hdr || precision; }
};

struct Check {
  bool supported = false;
  Loss loss;
  std::string message;
};

// Check resized, straight RGBA pixels on the worker. Show message before accepting loss.
// Scope approval to this immutable job. Recheck the session and revision before delivery.
Check check(const Bitmap &source, Role role, const Options &options, Receiver target);
artist126::codec::Result encode(const Bitmap &source, Role role, const Options &options,
                                Receiver target, Loss accepted = {});

}  // namespace bl::image_export
