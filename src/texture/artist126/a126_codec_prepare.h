// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_codec_outputs.h"
#include "../../image/artist126/a126_image_choice.h"
#include "../../image/artist126/a126_image_estimate.h"
#include "../../image/artist126/a126_image_inspect.h"
#include "../../image/artist126/a126_image_resize.h"

namespace bl::artist126::codec {

// Immutable snapshot of this texture's overrides and the destination's current permissions.
// Transport must recheck session and revision before applying the result.
struct Request {
  image::Role role = image::Role::Color;
  image::Options receiver{};
  image::Format requested = image::Format::Auto;
  image::Preset preset = image::Preset::Auto;
  int custom_edge = 0;
  int compression = -1;  // automatic, otherwise 0..100 from texture settings
  bool alpha_supported = false;
  bool exr_zip = false;
};

struct Copy {
  image::Choice choice{};
  Result payload;
  image::Estimate sizes{};
};

inline Copy prepare(const Bitmap &source, const Request &request) {
  Copy out;
  const auto info = image::inspect(source, request.role);
  if (!info.valid || request.compression < -1 || request.compression > 100) {
    out.payload.error = "Check the source pixels and texture compression setting.";
    return out;
  }
  if (!request.alpha_supported && (info.transparent || info.alpha_data)) {
    out.payload.error = "The destination cannot preserve this alpha channel. Keep the previous texture.";
    return out;
  }
  auto receiver = request.receiver;
  receiver.exr = receiver.exr && request.exr_zip && exr_available();
  out.choice = image::choose(source, request.role, receiver, request.requested, request.preset, request.custom_edge);
  if (!out.choice.ready) {
    out.payload.error = out.choice.reason;
    return out;
  }

  Settings settings;
  settings.data = request.role != image::Role::Color;
  switch (out.choice.format) {
    case image::Format::PNG:
      settings.png_level = png_level(request.compression);
      settings.include_alpha = info.transparent || info.alpha_data;
      break;
    case image::Format::JPEG:
      settings.format = Format::Jpeg;
      if (request.compression >= 0) settings.jpeg_quality = request.compression == 0 ? 1 : request.compression;
      break;
    case image::Format::EXR:
      settings.format = Format::Exr;
      settings.exr_zip = receiver.exr;
      break;
    default:
      out.payload.error = "Choose a supported texture format.";
      return out;
  }

  const auto size = out.choice.size;
  Bitmap resized;
  const bool scale = source.width != size.width || source.height != size.height;
  if (scale && !image::resize(source, request.role, size, resized)) {
    out.payload.error = "The texture copy could not be resized.";
    return out;
  }
  out.payload = convert(scale ? resized : source, settings);
  if (!out.payload.bytes.empty())
    out.sizes = image::estimate(size, out.payload.bytes.size(), 0, source.is_float ? 16 : 4);
  return out;
}

}  // namespace bl::artist126::codec
