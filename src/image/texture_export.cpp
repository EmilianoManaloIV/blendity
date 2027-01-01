// SPDX-License-Identifier: GPL-2.0-or-later
#include "texture_export.h"

#include "../core/core.h"
#include "../texture/artist126/a126_codec_outputs.h"
#include "artist126/a126_image_resize.h"

#include <algorithm>
#include <charconv>

namespace bl::image_export {
namespace {

bool decimal(const std::string &text, int &value) {
  if (text.empty() || text.front() == '-') return false;
  const char *end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, value);
  return parsed.ec == std::errc{} && parsed.ptr == end;
}

artist126::image::Size texture_size(const Bitmap &source, const std::string &resolution, int limit) {
  using artist126::image::Preset;
  Preset preset = Preset::Auto;
  int edge = 0;
  if (resolution == "original") preset = Preset::Original;
  else if (!resolution.empty() && resolution != "auto") {
    if (!decimal(resolution, edge) || edge == 0) return {};
    // A cap above the original size still sends only the source pixels.
    edge = std::min(edge, std::max(source.width, source.height));
    preset = Preset::Custom;
  }
  return artist126::image::resolve(source.width, source.height, preset, edge, limit);
}

const char *texture_options(const export_preferences::Fields &fields, bool linear_float, Options &options) {
  const std::string format = to_lower(fields.format);
  if (format.empty() || format == "auto") options.format = linear_float ? Format::EXR : Format::PNG;
  else if (format == "png") options.format = Format::PNG;
  else if (format == "jpeg") options.format = Format::JPEG;
  else if (format == "exr") options.format = Format::EXR;
  else return "Choose PNG, JPEG or EXR for the texture copy.";

  if (fields.compression.empty() || fields.compression == "auto") return nullptr;
  if (options.format == Format::EXR) return "Choose automatic compression for ZIP FLOAT EXR.";
  int compression = 0;
  if (!decimal(fields.compression, compression) || compression > 100)
    return "Choose texture compression from 0 to 100.";
  if (options.format == Format::PNG) options.png_level = artist126::codec::png_level(compression);
  if (options.format == Format::JPEG) options.jpeg_quality = std::max(1, compression);
  return nullptr;
}

TextureCopy refused(const char *message) {
  TextureCopy copy;
  copy.decision.message = copy.payload.error = message;
  return copy;
}

}  // namespace

TextureCopy export_texture(const Bitmap &source, Role role, const export_preferences::Fields &texture,
                           Receiver target, Loss accepted) {
  if (target.max_edge <= 0) return refused("The receiver has not enabled texture transfer.");
  TextureCopy copy;
  if (const char *error = texture_options(texture, source.is_float, copy.options)) return refused(error);
  copy.size = texture_size(source, texture.resolution, target.max_edge);
  if (!copy.size.width) return refused("Check the original dimensions and the receiver's resolution limit.");

  Bitmap resized;
  const bool scale = source.width != copy.size.width || source.height != copy.size.height;
  if (scale && !artist126::image::resize(source, role, copy.size, resized))
    return refused("Check the source pixels or choose a smaller texture copy.");

  const Bitmap &pixels = scale ? resized : source;
  copy.decision = check(pixels, role, copy.options, target);
  if (!copy.decision.supported || (copy.decision.loss.any() && !accepted.any()))
    copy.payload.error = copy.decision.message;
  else
    copy.payload = encode(pixels, role, copy.options, target, accepted);
  return copy;
}

}  // namespace bl::image_export
