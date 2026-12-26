// SPDX-License-Identifier: GPL-2.0-or-later
// Image IO and textures.
//
// Blender reads images through ImBuf + OpenImageIO, libpng, libjpeg and
// OpenEXR (blender/source/blender/imbuf). None of those are available here, so
// the formats artists actually use for textures are decoded in plain C++:
//   PNG (all colour types, 1-16 bit, Adam7), baseline JPEG, TGA (raw/RLE),
//   BMP (8/24/32 bit) and Radiance .hdr (RGBE) for environment maps.
// Textures keep Blender's per-image colour space: "sRGB" for colour maps and
// "Non-Color" for data (normal / roughness / metallic maps).
// Theory: Fundamentals of Computer Graphics ch. 11 "Texture Mapping"
// (11.1 Looking Up Texture Values, 11.3 Antialiasing Texture Lookups).
#pragma once

#include "../core/math.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bl {

/* Decoded pixels: 8-bit RGBA (as stored in the file) or float RGBA (HDR). */
struct Bitmap {
  int width = 0, height = 0;
  bool is_float = false;
  std::vector<uint8_t> rgba8;  // 4 bytes per pixel, R G B A
  std::vector<float> rgbaf;    // 4 floats per pixel, linear
};

bool decode_image(const std::string &bytes, Bitmap &out, std::string &error);
// Optional libjpeg only. A nonzero limit rejects large images before decompression.
bool decode_jpeg_lib(const uint8_t *data, size_t size, Bitmap &out, std::string &error, unsigned max_edge = 0);
/* The same through Blendity's own decoders only, whatever set_image_library_codecs says and without touching that
 * switch - safe while other threads decode (round 484: `unity mapstats decoders` reads one image both ways). */
bool decode_image_own(const std::string &bytes, Bitmap &out, std::string &error);
bool decode_psd(const uint8_t *data, size_t size, Bitmap &out, std::string &error);  // (round 399: the composite image)
bool load_image(const std::string &path, Bitmap &out, std::string &error);
bool image_extension_supported(const std::string &ext);

/* Encoders for render output. Pixels are 0xAARRGGBB with the given stride. */
bool write_jpeg(const std::string &path, const uint32_t *pixels, int width, int height, int stride, int quality = 92);
std::string encode_jpeg(const uint32_t *pixels, int width, int height, int stride, int quality = 92);
/* A one-page PDF of the picture, the page `long_mm` millimetres on its long side (task 0306). */
std::string encode_pdf_image(const uint32_t *pixels, int width, int height, int stride, float long_mm = 297.0f, int quality = 92);
/* Linear float RGB (3 floats per pixel) as Radiance RGBE. */
bool write_hdr(const std::string &path, const float *rgb, int width, int height);
/* OpenEXR (when built with Blender's libraries): linear RGB, half or full float. */
/* alpha (optional, one float a pixel): an RGBA EXR (a transparent render, task 0035). */
bool write_exr(const std::string &path, const float *rgb, int width, int height, bool half = true, const float *alpha = nullptr);
bool exr_available();
/* Task 0114: an uncompressed scanline OpenEXR (half, float or uint channels; R G B and A, by their names' last part),
 * read without Blender's libraries - what MoonRay writes for Blendity. Float RGBA out (A 1 when absent). */
bool decode_exr_plain(const std::string &bytes, Bitmap &out, std::string &error);
/* Linear float RGB (3 floats per pixel, top row first) as a Portable Float Map (MoonRay's world maps). */
bool write_pfm(const std::string &path, const float *rgb, int width, int height);
/* Linear float RGB (top row first) as an uncompressed tiled OpenEXR with every mip level, box-filtered, wrapping
 * periodically - what maketx makes. MoonRay's texture system takes nothing else (it refuses untiled and unmipped files). */
bool write_texture_exr(const std::string &path, const float *rgb, int width, int height);
/* Use libjpeg-turbo / libpng for decoding when built with them (default on);
 * off = Blendity's own decoders (stress tests compare both). */
void set_image_library_codecs(bool on);
bool image_library_codecs();
/* zlib inflate (RFC 1950/1951); used by PNG, exposed for tests. False past `max_out` bytes (round 369: a package's
 * gzip can't inflate without end). */
bool zlib_inflate(const uint8_t *data, size_t size, std::vector<uint8_t> &out, bool has_zlib_header = true, size_t max_out = SIZE_MAX);

/* ---------------------------------------------------------- colour */
float srgb_to_linear(float c);
float linear_to_srgb(float c);
float srgb_byte_to_linear(uint8_t v);

/* ---------------------------------------------------------- textures */
enum class TexWrap { Repeat = 0, Extend = 1, Clip = 2, Mirror = 3 };
/* ThreePoint: the N64 RDP's filter, three texels instead of four (camera filters only; the
 * material Filter offers the first three). */
enum class TexFilter { Closest = 0, Linear = 1, Trilinear = 2, ThreePoint = 3 };

class Texture {
 public:
  std::string path;     // empty for generated images
  std::string name;
  bool srgb = true;     // colour data (sRGB) vs Non-Color data
  bool is_float = false;
  bool has_alpha = true;  // (round 399: any texel less than opaque - an engine compresses an opaque one at half the size)
  int width = 0, height = 0;
  int64_t mtime = 0;

  struct Level {
    int w = 0, h = 0;
    std::vector<uint32_t> px8;  // RGBA8 packed R | G<<8 | B<<16 | A<<24, as stored (sRGB or linear)
    std::vector<Vec4> pxf;      // linear float (HDR images)
  };
  std::vector<Level> levels;
  uint64_t pixel_revision = 0;  // includes small changes between Live Link stamp samples

  /* Builds the mip chain (box filter in linear space). */
  void build(const Bitmap &bmp, bool srgb_data);
  /* After editing base rows [y0, y1), update their descendants in place. Leaves texture metadata unchanged. */
  void refresh_mip_rows(int y0, int y1);
  /* Texel in linear RGBA. */
  Vec4 fetch(int level, int x, int y, TexWrap wrap) const;
  /* Filtered lookup; lod = log2(texels per pixel). */
  Vec4 sample(Vec2 uv, float lod, TexWrap wrap = TexWrap::Repeat, TexFilter filter = TexFilter::Trilinear) const;
  /* One mip level (clamped to the chain): Closest, 3-point, or bilinear (Linear / Trilinear). */
  Vec4 sample_level(Vec2 uv, int level, TexWrap wrap, TexFilter filter) const;
  size_t memory_bytes() const;
};
using TexturePtr = std::shared_ptr<const Texture>;

/* Cached load (reloads when the file changes on disk). */
TexturePtr texture_load(const std::string &path, bool srgb, std::string *error = nullptr);
void texture_cache_clear();
/* Round 422: the cached texture for a file, if one is loaded and current - never loading it (null otherwise). */
TexturePtr texture_cached(const std::string &path, bool srgb);
int64_t texture_file_mtime(const std::string &path);  // (0 when the file isn't there)
/* Round 425: where a texture's alpha comes from, by its import settings - Unity's Alpha Source (the .meta's alphaUsage):
 * 0 none (alpha 1), 1 the image's own (as decoded), 2 its grey (the mean of R, G and B). A rule the scene layer sets
 * (the Unity import's .meta lookup); none set, or -1 from it: the image's own. Applied as each file is loaded. */
using TextureAlphaRule = int (*)(const std::string &path);
void texture_set_alpha_rule(TextureAlphaRule rule);
/* A decoded image's alpha made as `alpha_usage` says (0 / 1 / 2 above). */
void apply_alpha_usage(Bitmap &bmp, int alpha_usage);
/* Drops a file's cached textures (it was rewritten: a bake, task 0036; the modification time can stay the same
 * within a second). */
void texture_cache_forget(const std::string &path);
size_t texture_cache_size();
/* The cache's byte budget (task 0050): past it, the least recently used textures nothing else holds are let go (a
 * material still using one keeps it; it is loaded again when asked for after that). Default: a quarter of the
 * machine's memory, at most 2 GB. 0 = no budget. */
void texture_cache_set_budget(size_t bytes);
size_t texture_cache_budget();
size_t texture_cache_bytes();  // what the cached textures hold

/* Blender's generated test images (Image > New > Generated Type). */
TexturePtr texture_uv_grid(int size = 1024);
TexturePtr texture_color_grid(int size = 1024);

/* LOD for a pixel footprint given UV derivatives (FoCG 11.3). */
inline float texture_lod(const Texture &t, Vec2 duvdx, Vec2 duvdy) {
  float dx = std::max(std::fabs(duvdx.x) * t.width, std::fabs(duvdx.y) * t.height);
  float dy = std::max(std::fabs(duvdy.x) * t.width, std::fabs(duvdy.y) * t.height);
  float d = std::max(dx, dy);
  return d > 1e-8f ? std::log2(d) : 0.0f;
}

}  // namespace bl
