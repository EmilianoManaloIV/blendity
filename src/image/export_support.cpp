// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_support.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>

namespace bl::image_export {

Receiver receiver(const link127::Report &rows) {
  if (!link127::supports(rows, "texture126")) return {};
  const int edge = link127::supports(rows, "edge8192") ? 8192 : link127::supports(rows, "edge4096") ? 4096 : 2048;
  return {true, link127::supports(rows, "jpeg"),
          link127::supports(rows, "hdr126") && link127::supports(rows, "exrzip"),
          link127::supports(rows, "alpha126"), edge};
}

Receiver local_receiver() {
  return {true, true, true, true, std::numeric_limits<int>::max()};
}

namespace {

const char *unsupported(const Bitmap &source, Role role, const Options &options, Receiver target) {
  if (target.max_edge <= 0) return "The receiver has not enabled image transfer.";
  if (std::max(source.width, source.height) > target.max_edge) return "Reduce the image to the receiver's size limit.";
  if (options.format != Format::EXR && size_t(source.width) * source.height > 16384u * 16384u)
    return "The image exceeds the PNG and JPEG encoder limit.";
  switch (options.format) {
    case Format::PNG:
      if (!target.png) return "The receiver cannot read PNG.";
      if (options.png_level < 0 || options.png_level > 9) return "PNG compression must be 0 to 9.";
      break;
    case Format::JPEG:
      if (!target.jpeg) return "The receiver cannot read JPEG.";
      if (role != Role::Color) return "JPEG would damage data channel precision. Choose PNG or EXR.";
      if (options.jpeg_quality < 1 || options.jpeg_quality > 100) return "JPEG quality must be 1 to 100.";
      if (source.width > UINT16_MAX || source.height > UINT16_MAX) return "JPEG dimensions must fit in 16 bits.";
      break;
    case Format::EXR:
      if (!target.exr_zip) return "The receiver has not enabled ZIP FLOAT EXR.";
      if (!exr_available()) return "This build has no OpenEXR encoder.";
      if (!source.is_float) return "ZIP FLOAT EXR requires linear floating-point pixels.";
      break;
    default: return "Choose PNG, JPEG or EXR.";
  }
  if (role == Role::Packed && !target.alpha) return "The receiver must preserve packed alpha data.";
  return nullptr;
}

Loss losses(const Bitmap &source, const artist126::image::Info &info, bool jpeg, bool exr, bool alpha) {
  Loss loss;
  loss.precision = jpeg || (source.is_float && !exr);
  loss.alpha = !alpha && (info.transparent || info.alpha_data);
  // Storage precision alone does not tell us whether highlights will actually clip.
  if (!source.is_float || (exr && alpha)) return loss;
  for (size_t i = 0; i < source.rgbaf.size(); ++i) {
    const float sample = source.rgbaf[i];
    if (i % 4 == 3) {
      if ((!alpha && sample != 1.0f) || (!exr && (sample < 0 || sample > 1))) loss.alpha = true;
    }
    else if (!exr && (sample < 0 || sample > 1)) loss.hdr = true;
  }
  return loss;
}

Bitmap converted_copy(const Bitmap &source, bool exr, bool alpha, bool srgb) {
  if (exr || !source.is_float) {
    Bitmap copy = source;
    for (size_t i = 3; i < copy.rgbaf.size(); i += 4) copy.rgbaf[i] = 1.0f;
    for (size_t i = 3; i < copy.rgba8.size(); i += 4) copy.rgba8[i] = 255;
    return copy;
  }

  Bitmap copy;
  copy.width = source.width;
  copy.height = source.height;
  copy.rgba8.resize(source.rgbaf.size());
  for (size_t i = 0; i < source.rgbaf.size(); ++i) {
    float value = std::clamp(source.rgbaf[i], 0.0f, 1.0f);
    if (i % 4 == 3) {
      if (!alpha) value = 1.0f;
    }
    else if (srgb) value = linear_to_srgb(value);
    copy.rgba8[i] = static_cast<uint8_t>(std::lround(255.0f * value));
  }
  return copy;
}

}  // namespace

Check check(const Bitmap &source, Role role, const Options &options, Receiver target) {
  const auto info = artist126::image::inspect(source, role);
  if (!info.valid) return {false, {}, "Check the image dimensions, role and pixel values."};
  if (const char *error = unsupported(source, role, options, target)) return {false, {}, error};

  const bool jpeg = options.format == Format::JPEG;
  const bool alpha = target.alpha && !jpeg;
  const Loss loss = losses(source, info, jpeg, options.format == Format::EXR, alpha);
  std::string message;
  if (loss.alpha) message += alpha ? "Alpha values outside 0 to 1 will clip. " : "The copy will lose alpha. ";
  if (loss.hdr) message += "HDR values outside 0 to 1 will clip. ";
  if (source.is_float && loss.precision) message += "The copy will have 8-bit precision. ";
  if (jpeg) message += "JPEG reduces color precision even at maximum quality. ";
  if (loss.any()) message += "Continue with this copy?";
  return {true, loss, message};
}

artist126::codec::Result encode(const Bitmap &source, Role role, const Options &options,
                                Receiver target, Loss accepted) {
  namespace codec = artist126::codec;
  const Check decision = check(source, role, options, target);
  if (!decision.supported) return {{}, decision.message};
  const Loss loss = decision.loss;
  if (loss.alpha != accepted.alpha || loss.hdr != accepted.hdr || loss.precision != accepted.precision)
    return {{}, loss.any() ? decision.message : "The export changed. Review the current settings."};

  const bool jpeg = options.format == Format::JPEG;
  const bool exr = options.format == Format::EXR;
  codec::Settings settings;
  settings.format = jpeg ? codec::Format::Jpeg : exr ? codec::Format::Exr : codec::Format::Png;
  settings.data = role != Role::Color;
  settings.include_alpha = target.alpha && !jpeg;
  settings.png_level = options.png_level;
  settings.jpeg_quality = options.jpeg_quality;
  settings.exr_zip = exr;
  if (!loss.alpha && (!source.is_float || exr)) return codec::convert(source, settings);
  try {
    return codec::convert(converted_copy(source, exr, settings.include_alpha, !settings.data), settings);
  }
  catch (const std::exception &) {
    return {{}, "Could not allocate the image copy. Reduce its resolution."};
  }
}

}  // namespace bl::image_export
