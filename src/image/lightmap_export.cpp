// SPDX-License-Identifier: GPL-2.0-or-later
#include "lightmap_export.h"
#include "../core/core.h"

#include <algorithm>
#include <charconv>
#include <exception>
#include <utility>

namespace bl::image_export {
namespace {

LightmapCopy failure(std::string message) {
  return {{}, {}, {}, {}, std::move(message)};
}

const char *check_resolution(uint32_t width, uint32_t height, const std::string &resolution) {
  if (resolution.empty() || resolution == "auto" || resolution == "original") return nullptr;
  unsigned edge = 0;
  const char *end = resolution.data() + resolution.size();
  const auto parsed = std::from_chars(resolution.data(), end, edge);
  if (parsed.ec != std::errc{} || parsed.ptr != end || !edge) return "Choose a positive lightmap size.";
  // A finished atlas has no chart ownership map for a seam-safe resize.
  if (std::max(width, height) > edge) return "Rebake at the requested lightmap size to preserve chart padding.";
  return nullptr;
}

artist126::codec::Result plane_exr(const ll125::AtlasPage &page, const std::vector<float> &plane,
                                   Role role, Receiver target, bool zip) {
  Bitmap bitmap;
  bitmap.width = int(page.width);
  bitmap.height = int(page.height);
  bitmap.is_float = true;
  const size_t channels = role == Role::Lightmap ? 3 : 4;
  bitmap.rgbaf.resize(size_t(page.width) * page.height * 4, 1.0f);
  for (size_t y = 0; y < page.height; ++y) {
    const float *row = plane.data() + (page.height - y - 1) * page.width * channels;
    float *out = bitmap.rgbaf.data() + y * page.width * 4;
    for (size_t x = 0; x < page.width; ++x)
      std::copy_n(row + x * channels, channels, out + x * 4);
  }
  if (!zip) return artist126::codec::encode_local_uncompressed_exr(bitmap);
  return encode(bitmap, role, {Format::EXR}, target);
}

LightmapCopy exr_files(const ll125::AtlasPage &page, Receiver target, bool zip) {
  LightmapCopy copy;
  auto color = plane_exr(page, page.color, Role::Lightmap, target, zip);
  if (!color.error.empty()) return failure(std::move(color.error));
  copy.color = std::move(color.bytes);
  if (!page.direction.empty()) {
    auto direction = plane_exr(page, page.direction, Role::Packed, target, zip);
    if (!direction.error.empty()) return failure(std::move(direction.error));
    copy.direction = std::move(direction.bytes);
  }
  if (!page.mask.empty()) {
    auto mask = plane_exr(page, page.mask, Role::Packed, target, zip);
    if (!mask.error.empty()) return failure(std::move(mask.error));
    copy.mask = std::move(mask.bytes);
  }
  return copy;
}

}  // namespace

std::string atlas_issue(uint32_t width, uint32_t height, const export_preferences::Fields &settings) {
  if (const char *error = check_resolution(width, height, settings.resolution)) return error;
  const auto format = to_lower(settings.format);
  if (!format.empty() && format != "auto" && format != "hdr")
    return "Scene Atlas requires linear HDR. Choose Automatic or Linear HDR instead of " + settings.format + ".";
  if (!settings.compression.empty() && settings.compression != "auto" && settings.compression != "0")
    return "Scene Atlas requires uncompressed data. Choose Automatic or Uncompressed.";
  return {};
}

LightmapCopy export_lightmap(const ll125::AtlasPage &source, const export_preferences::Fields &lightmap,
                             Receiver target, bool local_file) {
  try {
    if (const char *error = check_resolution(source.width, source.height, lightmap.resolution)) return failure(error);
    const std::string format = to_lower(lightmap.format);
    const bool exr = format == "exr";
    if (!exr && !format.empty() && format != "auto" && format != "hdr")
      return failure("Choose linear HDR or FLOAT EXR for lightmaps.");
    const bool automatic = lightmap.compression.empty() || lightmap.compression == "auto";
    if (!automatic && lightmap.compression != "0")
      return failure("Use automatic compression or 0 for uncompressed lightmap data.");
    if (exr && !automatic && !local_file)
      return failure("Uncompressed EXR is available for local files only. Choose automatic for ZIP FLOAT.");
    // Under /fp:fast unordered comparisons in range checks can miss a NaN.
    for (const auto *plane : {&source.color, &source.direction, &source.mask})
      for (float sample : *plane)
        if (!finite_bits(sample)) return failure("The lightmap contains a non-finite sample.");
    // Reuse the wire validator for both formats, including light IDs and direction divisors.
    // Release the temporary BAP1 storage before allocating the EXR planes.
    {
      LightmapCopy copy;
      if (!ll125::encode_atlas(source, copy.atlas)) return failure("Check the lightmap planes and light assignments.");
      if (!exr) return copy;
    }
    return exr_files(source, target, automatic);
  }
  catch (const std::exception &error) {
    return failure(std::string("Lightmap export failed: ") + error.what());
  }
}

}  // namespace bl::image_export
