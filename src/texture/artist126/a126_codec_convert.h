// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../image/image.h"

namespace bl::artist126::codec {

enum class Format { Png, Jpeg, Exr };

struct Settings {
  Format format = Format::Png;
  int png_level = 6;
  int jpeg_quality = 92;
  bool data = false;
  bool exr_zip = false;
  bool include_alpha = true;  // PNG only
};

struct Result {
  std::string bytes, error;
  bool reused = false;
};

// Use the resolved, tightly packed bitmap. Resizing and format selection happen upstream.
Result convert(const Bitmap &source, Settings settings = {});

// Single-use encoders. Call convert to share results across export and transfer paths.
Result encode_color(const Bitmap &source, const Settings &settings);
Result encode_exr(const Bitmap &source, const Settings &settings);

// File export only. Negotiated texture transfers still require ZIP FLOAT.
Result encode_local_uncompressed_exr(const Bitmap &source);

}  // namespace bl::artist126::codec
