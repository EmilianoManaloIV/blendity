// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_image_choice.h"

namespace bl::artist126::image {
namespace {

const char *destination_name(Destination destination) {
  switch (destination) {
    case Destination::Unity: return "Unity";
    case Destination::Unreal: return "Unreal";
    case Destination::Godot: return "Godot";
    case Destination::Blender: return "Blender";
  }
  return nullptr;
}

std::string unsupported(const char *destination, const char *format) {
  return std::string(destination) + " cannot receive " + format + " textures with the current capabilities.";
}

const char *byte_alternative(const Info &info, const Options &options) {
  if (options.png) return " Choose PNG.";
  if (options.jpeg && info.srgb && !info.transparent && !info.alpha_data) {
    return " Choose JPEG to accept lossy color compression.";
  }
  return "";
}

Choice choose_format(Format requested, Size size, const Info &info, const Options &options, const char *destination) {
  if (requested == Format::Auto) {
    if (info.hdr) {
      if (options.exr) return {Format::EXR, size, true, {}};
      return {requested, size, false, "Linear floating-point pixels need EXR. " + unsupported(destination, "EXR")};
    }
    if (options.compact && info.srgb && !info.transparent && options.jpeg) {
      return {Format::JPEG, size, true, "JPEG reduces transfer size with lossy color compression."};
    }
    if (options.png) return {Format::PNG, size, true, {}};
    if (info.srgb && !info.transparent && options.jpeg) {
      return {requested, size, false, unsupported(destination, "PNG") + " Choose JPEG to accept lossy color compression."};
    }
    return {requested, size, false, "Preserving these pixels requires PNG. " + unsupported(destination, "PNG")};
  }

  switch (requested) {
    case Format::PNG:
      if (info.hdr) {
        return {requested, size, false, options.exr ? "PNG would reduce floating-point precision and range. Choose EXR."
                                                  : "PNG would reduce floating-point precision and range. " +
                                                        unsupported(destination, "EXR")};
      }
      if (!options.png) {
        return {requested, size, false, unsupported(destination, "PNG") + byte_alternative(info, options)};
      }
      return {requested, size, true, {}};
    case Format::JPEG:
      if (info.hdr) {
        return {requested, size, false, options.exr ? "JPEG would lose floating-point precision and range. Choose EXR."
                                                  : "JPEG would lose floating-point precision and range. " +
                                                        unsupported(destination, "EXR")};
      }
      if (info.transparent || info.alpha_data) {
        return {requested, size, false, options.png ? "JPEG would remove the alpha channel. Choose PNG."
                                                  : "JPEG would remove the alpha channel. " + unsupported(destination, "PNG")};
      }
      if (!info.srgb) {
        return {requested, size, false, options.png ? "JPEG would change linear or material channel values. Choose PNG."
                                                  : "JPEG would change linear or material channel values. " +
                                                        unsupported(destination, "PNG")};
      }
      if (!options.jpeg) {
        return {requested, size, false, unsupported(destination, "JPEG") + (options.png ? " Choose PNG." : "")};
      }
      return {requested, size, true, "JPEG uses lossy color compression."};
    case Format::EXR:
      if (!info.hdr) {
        const char *alternative = byte_alternative(info, options);
        const std::string next = *alternative ? alternative : " " + unsupported(destination, "PNG");
        return {requested, size, false, "EXR export requires linear floating-point input." + next};
      }
      if (!options.exr) return {requested, size, false, unsupported(destination, "EXR")};
      return {requested, size, true, {}};
    case Format::HDR:
      if (!info.hdr) {
        return {requested, size, false, std::string("Radiance HDR export is unavailable for texture transfers.") +
                                            byte_alternative(info, options)};
      }
      return {requested, size, false, options.exr ? "Radiance HDR cannot preserve full RGBA precision. Choose EXR."
                                               : "Radiance HDR export is unavailable for texture transfers."};
    case Format::Auto: break;
  }
  return {requested, size, false, "Unsupported texture format."};
}

}  // namespace

Choice choose(const Bitmap &source, Role role, const Options &options, Format requested, Preset preset, int custom_edge) {
  const char *destination = destination_name(options.destination);
  if (!destination) return {requested, {}, false, "Unsupported texture destination."};
  const Info info = inspect(source, role);
  if (!info.valid) return {requested, {}, false, "Invalid decoded texture data."};

  const Size size = resolve(source.width, source.height, preset, custom_edge, options.max_edge);
  if (size.width == 0) {
    const char *reason = preset == Preset::Original ? "The original exceeds the destination's size limit."
                                                  : "The selected size is unsupported by the destination.";
    return {requested, {}, false, std::string(reason) + " Choose a supported resolution."};
  }

  return choose_format(requested, size, info, options, destination);
}

}  // namespace bl::artist126::image
