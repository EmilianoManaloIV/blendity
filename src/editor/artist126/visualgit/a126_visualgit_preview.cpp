// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_visualgit_preview.h"

#include "../../../image/image.h"
#include "../../../../extern/fast_float/fast_float.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <unordered_map>

#ifdef BL_WITH_ZSTD
#  include <zstd.h>
#endif

namespace bl::artist126::visualgit {
namespace {

using Text = std::string_view;
constexpr int edge = preview_edge;
constexpr unsigned image_edge_limit = 4096;
constexpr size_t max_face_corners = 128;
constexpr size_t max_obj_corners = 200000;
constexpr size_t max_scene_objects = 4096;
constexpr uint32_t background = 0xff282522;
constexpr uint32_t foreground = 0xffe9c18b;

Preview unavailable(const char *reason) {
  return {std::string("Preview unavailable: ") + reason, {}};
}

Preview canvas(std::string label) {
  return {std::move(label), std::vector<uint32_t>(edge * edge, background)};
}

Text line(Text &input) {
  const size_t end = input.find('\n');
  const Text current = input.substr(0, end);
  input.remove_prefix(end == Text::npos ? input.size() : end + 1);
  return current;
}

Text word(Text &input) {
  constexpr Text spaces = " \t\r";
  const size_t start = input.find_first_not_of(spaces);
  if (start == Text::npos) {
    input = {};
    return {};
  }
  input.remove_prefix(start);
  const size_t end = input.find_first_of(spaces);
  const Text current = input.substr(0, end);
  input.remove_prefix(current.size());
  return current;
}

bool skip_quoted_name(Text &input) {
  const size_t start = input.find_first_not_of(" \t");
  if (start == Text::npos || input[start] != '"') return false;
  for (size_t i = start + 1; i < input.size(); ++i) {
    if (input[i] == '\\') ++i;
    else if (input[i] == '"') {
      input.remove_prefix(i + 1);
      return true;
    }
  }
  return false;
}

template<typename T> bool integer(Text token, T &value) {
  if (token.empty()) return false;
  const char *end = token.data() + token.size();
  const auto result = std::from_chars(token.data(), end, value);
  return result.ec == std::errc() && result.ptr == end;
}

bool number(Text token, double &value) {
  if (!token.empty() && token.front() == '+') token.remove_prefix(1);
  if (token.empty()) return false;
  const char *end = token.data() + token.size();
  const auto result = fast_float::from_chars(token.data(), end, value);
  return result.ec == std::errc() && result.ptr == end && finite_bits(value);
}

struct Point {
  double x = 0, y = 0;
};

Point project(double x, double y, double z) {
  return {x + 0.5 * z, -y + 0.35 * z};
}

bool obj_vertex(Text row, Point &point) {
  double x = 0, y = 0, z = 0;
  if (!number(word(row), x) || !number(word(row), y) || !number(word(row), z)) return false;
  if (std::max({std::abs(x), std::abs(y), std::abs(z)}) > 1e30) return false;
  point = project(x, y, z);
  return true;
}

bool obj_face(Text row, size_t vertex_count, std::vector<size_t> &corners) {
  const size_t start = corners.size();
  for (Text token = word(row); !token.empty() && token.front() != '#'; token = word(row)) {
    if (corners.size() - start == max_face_corners || corners.size() == max_obj_corners) return false;
    int64_t index = 0;
    if (!integer(token.substr(0, token.find('/')), index)) return false;
    const int64_t count = static_cast<int64_t>(vertex_count);
    if (index == 0 || index < -count) return false;
    // OBJ relative indices are resolved at the face, positive indices at the end of the file.
    corners.push_back(static_cast<size_t>(index < 0 ? count + index : index - 1));
  }
  return corners.size() - start >= 3;
}

// Fill the projected polygon with even-odd scanlines so concave faces retain their silhouette.
bool paint_face(Preview &out, const std::vector<Point> &vertices, const size_t *face, size_t count) {
  bool painted = false;
  std::array<double, max_face_corners> crossings;
  for (int y = 0; y < edge; ++y) {
    const double scan = y + 0.5;
    size_t size = 0;
    for (size_t i = 0, j = count - 1; i < count; j = i++) {
      const Point a = vertices[face[j]], b = vertices[face[i]];
      if ((a.y > scan) != (b.y > scan)) crossings[size++] = a.x + (scan - a.y) * (b.x - a.x) / (b.y - a.y);
    }
    std::sort(crossings.begin(), crossings.begin() + size);
    for (size_t i = 1; i < size; i += 2) {
      const int lo = std::max(0, static_cast<int>(std::ceil(crossings[i - 1] - 0.5)));
      const int hi = std::min(edge, static_cast<int>(std::ceil(crossings[i] - 0.5)));
      if (lo >= hi) continue;
      std::fill_n(out.pixels.begin() + y * edge + lo, hi - lo, foreground);
      painted = true;
    }
  }
  return painted;
}

Preview obj_preview(Text input) {
  std::vector<Point> vertices;
  std::vector<size_t> ends, corners;
  while (!input.empty()) {
    Text row = line(input);
    const Text key = word(row);
    if (key == "v") {
      Point point;
      if (vertices.size() == max_obj_corners || !obj_vertex(row, point)) return unavailable("invalid or oversized OBJ");
      vertices.push_back(point);
    }
    else if (key == "f") {
      if (!obj_face(row, vertices.size(), corners)) return unavailable("invalid or oversized OBJ face");
      ends.push_back(corners.size());
    }
  }
  if (corners.empty()) return unavailable("OBJ contains no faces");
  Point lo{1e31, 1e31}, hi{-1e31, -1e31};
  for (size_t index : corners) {
    if (index >= vertices.size()) return unavailable("OBJ references a missing vertex");
    const Point p = vertices[index];
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
  }
  const double extent = std::max(hi.x - lo.x, hi.y - lo.y);
  if (extent <= 1e-30) return unavailable("OBJ has no visible silhouette");
  const Point center{(lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5};
  const double scale = (edge - 4) / extent;
  for (Point &p : vertices) p = {(p.x - center.x) * scale + edge / 2, (p.y - center.y) * scale + edge / 2};
  auto out = canvas("Mesh silhouette · " + std::to_string(ends.size()) + " faces");
  bool painted = false;
  size_t start = 0;
  for (size_t end : ends) {
    painted |= paint_face(out, vertices, corners.data() + start, end - start);
    start = end;
  }
  return painted ? std::move(out) : unavailable("OBJ has no visible silhouette");
}

uint32_t channel(double value) {
  return static_cast<uint32_t>(std::clamp(value, 0.0, 1.0) * 255 + 0.5);
}

uint32_t rgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
  return a << 24 | r << 16 | g << 8 | b;
}

struct Swatch {
  std::array<double, 3> color{};
  double alpha = 1.0;
  bool has_color = false;
};

bool read_swatch(Text key, Text row, bool native, Swatch &swatch) {
  if (key == (native ? "Base_Color" : "Kd")) {
    for (double &component : swatch.color)
      if (!number(word(row), component)) return false;
    swatch.has_color = true;
  }
  else if (key == (native ? "Alpha" : "d") || (!native && key == "Tr")) {
    if (!number(word(row), swatch.alpha)) return false;
    if (key == "Tr") swatch.alpha = 1.0 - swatch.alpha;
  }
  return true;
}

Preview material_preview(Text input, bool native) {
  if (native) {
    Text header = line(input);
    if (word(header) != "blendity_material" || word(header) != "1" || !word(header).empty())
      return unavailable("unsupported material format");
  }
  std::vector<Swatch> swatches;
  Swatch current;
  while (!input.empty()) {
    Text row = line(input);
    const Text key = word(row);
    if (!native && key == "newmtl") {
      if (current.has_color) swatches.push_back(current);
      if (swatches.size() == 16) return unavailable("too many material swatches");
      current = {};
    }
    else if (!read_swatch(key, row, native, current)) return unavailable("invalid material swatch");
  }
  if (current.has_color) swatches.push_back(current);
  if (swatches.empty()) return unavailable("material has no base color");
  auto out = canvas(native ? "Material · base color" : "Materials · diffuse color (" + std::to_string(swatches.size()) + ")");
  for (int y = 0; y < edge; ++y) {
    const Swatch &s = swatches[y * swatches.size() / edge];
    const auto value = [native](double c) { return channel(native ? linear_to_srgb(static_cast<float>(std::clamp(c, 0.0, 1.0))) : c); };
    std::fill_n(out.pixels.begin() + y * edge, edge, rgba(value(s.color[0]), value(s.color[1]), value(s.color[2]), channel(s.alpha)));
  }
  return out;
}

struct SceneObject {
  uint64_t parent = 0;
  bool active = false, has_transform = false;
  Mat4 world;
};

bool scene_transform(Text row, SceneObject &object, const std::vector<SceneObject> &parents,
                     const std::unordered_map<uint64_t, size_t> &indices) {
  if (object.has_transform) return false;
  float values[13];
  for (float &v : values) {
    double read = 0.0;
    if (!number(word(row), read) || std::abs(read) > 1e20) return false;
    v = static_cast<float>(read);
  }
  if (!word(row).empty()) return false;
  const Quat q(values[3], values[4], values[5], values[6]);
  const double magnitude = std::sqrt(static_cast<double>(q.x) * q.x + static_cast<double>(q.y) * q.y +
                                     static_cast<double>(q.z) * q.z + static_cast<double>(q.w) * q.w);
  if (magnitude <= 1e-30) return false;
  const Quat rotation(static_cast<float>(q.x / magnitude), static_cast<float>(q.y / magnitude),
                      static_cast<float>(q.z / magnitude), static_cast<float>(q.w / magnitude));
  object.world = Mat4::trs({values[0], values[1], values[2]}, rotation, {values[7], values[8], values[9]});
  if (object.parent) {
    const auto found = indices.find(object.parent);
    if (found == indices.end() || !parents[found->second].has_transform) return false;
    object.world = parents[found->second].world * object.world;
  }
  for (float v : object.world.m) if (!finite_bits(v)) return false;
  object.has_transform = true;
  return true;
}

bool skip_scene_binary(Text &row, Text &input) {
  uint64_t id = 0, length = 0;
  if (!integer(word(row), id) || !skip_quoted_name(row)) return false;
  // Both native blob headers have three metadata words followed by "bin" and a length.
  for (int i = 0; i < 3; ++i) if (word(row).empty()) return false;
  const Text encoding = word(row);
  if (encoding.empty()) return true;  // Legacy text mesh.
  if (encoding != "bin" || !integer(word(row), length) || !word(row).empty() ||
      length >= input.size() || input[static_cast<size_t>(length)] != '\n') return false;
  input.remove_prefix(static_cast<size_t>(length + 1));
  return true;
}

Point scene_point(Vec3 position) {
  const Point p = project(position.x, position.y, position.z);
  // Common coordinates for both versions. Compress the distant range without auto-fitting each side.
  const auto coordinate = [](double v) { return (edge - 1) * 0.5 + 14.0 * (v / (4.0 + std::abs(v))); };
  return {coordinate(p.x), coordinate(p.y)};
}

void paint_marker(Preview &out, Vec3 position, uint32_t color) {
  const Point p = scene_point(position);
  const int x = static_cast<int>(std::lround(p.x)), y = static_cast<int>(std::lround(p.y));
  out.pixels[y * edge + x] = color;
  out.pixels[y * edge + x - 1] = color;
  out.pixels[y * edge + x + 1] = color;
}

Preview scene_preview(Text input) {
#ifdef BL_WITH_ZSTD
  std::string decompressed;
#endif
  if (input.substr(0, 4) == "\x28\xb5\x2f\xfd") {
#ifdef BL_WITH_ZSTD
    const auto size = ZSTD_getFrameContentSize(input.data(), input.size());
    if (size == ZSTD_CONTENTSIZE_UNKNOWN || size == ZSTD_CONTENTSIZE_ERROR || size > preview_max_bytes)
      return unavailable("invalid or oversized compressed scene");
    decompressed.resize(static_cast<size_t>(size));
    const size_t decoded = ZSTD_decompress(decompressed.data(), decompressed.size(), input.data(), input.size());
    if (ZSTD_isError(decoded) || decoded != decompressed.size()) return unavailable("invalid compressed scene");
    input = decompressed;
#else
    return unavailable("compressed scene requires Zstandard");
#endif
  }
  Text header = line(input);
  if (word(header) != "blendity_scene" || word(header) != "1" || !word(header).empty()) return unavailable("unsupported scene format");
  std::vector<SceneObject> objects;
  std::unordered_map<uint64_t, size_t> indices;
  size_t depth = 0;
  while (!input.empty()) {
    Text row = line(input);
    const Text key = word(row);
    if (depth == 0 && key == "object") {
      uint64_t id = 0, parent = 0;
      if (objects.size() == max_scene_objects || !integer(word(row), id) || !id ||
          !integer(word(row), parent) || !skip_quoted_name(row) || !indices.emplace(id, objects.size()).second)
        return unavailable("invalid or oversized scene hierarchy");
      const Text active = word(row);
      if ((active != "0" && active != "1") || !word(row).empty()) return unavailable("invalid scene object");
      objects.push_back({parent, active == "1", false, {}});
      depth = 1;
    }
    else if (!depth && (key == "mesh" || key == "pointcloud")) {
      if (!skip_scene_binary(row, input)) return unavailable("invalid scene asset block");
    }
    else if (depth == 1 && key == "transform") {
      if (!scene_transform(row, objects.back(), objects, indices)) return unavailable("invalid scene transform");
    }
    else if (depth == 1 && key == "component") depth = 2;
    else if (depth && key == "end") {
      if (depth == 1 && !objects.back().has_transform) return unavailable("missing scene transform");
      --depth;
    }
    else if (depth && key == "object") return unavailable("incomplete scene object");
  }
  if (depth) return unavailable("incomplete scene object");
  auto out = canvas("Scene layout · " + std::to_string(objects.size()) + " objects");
  for (const auto &object : objects) {
    const Vec3 tip = object.world.point({0.0f, 0.0f, 0.5f});
    if (finite_bits(tip.x) && finite_bits(tip.y) && finite_bits(tip.z)) paint_marker(out, tip, 0xff77705e);
    paint_marker(out, object.world.translation(), object.active ? foreground : 0xff9d8f7f);
  }
  return out;
}

uint32_t field(Text bytes, size_t offset, size_t count, bool big_endian = false) {
  uint32_t value = 0;
  for (size_t i = 0; i < count; ++i) {
    const size_t shift = 8 * (big_endian ? count - i - 1 : i);
    value |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[offset + i])) << shift;
  }
  return value;
}

bool image_dimensions(uint32_t w, uint32_t h) {
  return w > 0 && h > 0 && w <= image_edge_limit && h <= image_edge_limit;
}

bool safe_png(Text bytes) {
  if (bytes.size() < 33 || bytes.substr(0, 8) != "\x89PNG\r\n\x1a\n" ||
      field(bytes, 8, 4, true) != 13 || bytes.substr(12, 4) != "IHDR") return false;
  const auto w = field(bytes, 16, 4, true), h = field(bytes, 20, 4, true);
  if (!image_dimensions(w, h)) return false;
  const auto depth = field(bytes, 24, 1), color = field(bytes, 25, 1), interlace = field(bytes, 28, 1);
  if (field(bytes, 26, 2) || interlace > 1) return false;
  const unsigned channels[] = {1, 0, 3, 1, 2, 0, 4};
  if (color >= std::size(channels) || !channels[color]) return false;
  const bool low_depth = depth == 1 || depth == 2 || depth == 4;
  if (depth != 8 && !(depth == 16 && color != 3) && !(low_depth && (color == 0 || color == 3))) return false;

  const auto scanlines = [bits = depth * channels[color]](size_t width, size_t height) {
    return width ? ((width * bits + 7) / 8 + 1) * height : 0;
  };
  size_t expected = scanlines(w, h);
  if (interlace) {
    constexpr size_t sx[] = {0, 4, 0, 2, 0, 1, 0}, sy[] = {0, 0, 4, 0, 2, 0, 1};
    constexpr size_t dx[] = {8, 8, 4, 4, 2, 2, 1}, dy[] = {8, 8, 8, 4, 4, 2, 2};
    expected = 0;
    for (size_t pass = 0; pass < 7; ++pass)
      expected += scanlines((w + dx[pass] - 1 - sx[pass]) / dx[pass], (h + dy[pass] - 1 - sy[pass]) / dy[pass]);
  }
  if (expected > 64 * 1024 * 1024) return false;

  std::vector<uint8_t> compressed;
  for (size_t at = 33; at + 12 <= bytes.size();) {
    const size_t length = field(bytes, at, 4, true);
    if (length > bytes.size() - at - 12) return false;
    const Text type = bytes.substr(at + 4, 4);
    if (type == "IHDR") return false;
    if (type == "IDAT") {
      const auto *first = reinterpret_cast<const uint8_t *>(bytes.data() + at + 8);
      compressed.insert(compressed.end(), first, first + length);
    }
    if (type == "IEND") {
      if (length != 0 || compressed.empty()) return false;
      // The existing decoder inflates without a cap. First require exactly the bounded scanline stream.
      std::vector<uint8_t> raw;
      return zlib_inflate(compressed.data(), compressed.size(), raw, true, expected) && raw.size() == expected;
    }
    at += 12 + length;
  }
  return false;
}

bool safe_bmp(Text bytes) {
  if (bytes.size() < 54 || bytes.substr(0, 2) != "BM") return false;
  const auto w = field(bytes, 18, 4), signed_h = field(bytes, 22, 4);
  const auto h = signed_h & 0x80000000u ? 0u - signed_h : signed_h;
  const size_t header = field(bytes, 14, 4), offset = field(bytes, 10, 4);
  const auto depth = field(bytes, 28, 2);
  if (!image_dimensions(w, h) || header < 40 || offset > bytes.size() || offset < 14 ||
      header > offset - 14 || field(bytes, 26, 2) != 1) return false;
  if (depth == 8) return offset - 14 - header >= 256 * 4;
  return depth == 24 || depth == 32;
}

bool safe_tga(Text bytes) {
  if (bytes.size() < 18 || field(bytes, 1, 1) != 0) return false;
  const auto w = field(bytes, 12, 2), h = field(bytes, 14, 2), depth = field(bytes, 16, 1), type = field(bytes, 2, 1);
  if (!image_dimensions(w, h)) return false;
  if (type == 2 || type == 10) {
    if (depth != 16 && depth != 24 && depth != 32) return false;
  }
  else if ((type != 3 && type != 11) || depth != 8) return false;
  const size_t start = 18 + field(bytes, 0, 1);
  if (start > bytes.size()) return false;
  size_t left = static_cast<size_t>(w) * h, at = start;
  const size_t stride = depth / 8;
  if (type == 2 || type == 3) return left * stride <= bytes.size() - start;
  while (left && at < bytes.size()) {
    const auto packet = field(bytes, at++, 1);
    const size_t count = (packet & 127) + 1, length = (packet & 128 ? 1 : count) * stride;
    if (count > left || length > bytes.size() - at) return false;
    at += length;
    left -= count;
  }
  return left == 0;
}

Preview image_preview(Text ext, Text bytes) {
  Bitmap picture;
  std::string error;
  const bool jpeg = ext == ".jpg" || ext == ".jpeg";
  if (jpeg) {
    if (!decode_jpeg_lib(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(), picture, error, image_edge_limit))
      return unavailable("invalid, oversized, or unsupported JPEG");
  }
  else {
    const bool safe = ext == ".png" ? safe_png(bytes) : ext == ".bmp" ? safe_bmp(bytes) : safe_tga(bytes);
    // The generic decoder checks magic before TGA. Reject any collision with a different decoder.
    const bool tga = ext == ".tga";
    if (!safe || (tga && (bytes.substr(0, 2) == "\xff\xd8" || bytes.substr(0, 2) == "#?" ||
                         bytes.substr(0, 2) == "BM" || bytes.substr(0, 4) == "\x76\x2f\x31\x01" ||
                         bytes.substr(0, 4) == "8BPS" || bytes.substr(0, 4) == "\x89PNG")) ||
        !decode_image_own(std::string(bytes), picture, error))
      return unavailable("invalid, oversized, or unsupported image");
  }
  const int w = picture.width, h = picture.height;
  if (!image_dimensions(w, h) || picture.rgba8.size() != static_cast<size_t>(w) * h * 4)
    return unavailable("invalid decoded image");
  auto out = canvas("Image · " + std::to_string(w) + " × " + std::to_string(h));
  const int longest = std::max(w, h);
  const int dw = std::max(1, (w * edge + longest / 2) / longest), dh = std::max(1, (h * edge + longest / 2) / longest);
  for (int y = 0; y < dh; ++y) {
    for (int x = 0; x < dw; ++x) {
      const int sy = (2 * y + 1) * h / (2 * dh), sx = (2 * x + 1) * w / (2 * dw);
      const auto *p = &picture.rgba8[(static_cast<size_t>(sy) * w + sx) * 4];
      out.pixels[(y + (edge - dh) / 2) * edge + x + (edge - dw) / 2] = rgba(p[0], p[1], p[2], p[3]);
    }
  }
  return out;
}

}  // namespace

Preview preview(Text path, Text bytes) {
  if (bytes.empty()) return unavailable("no file data");
  if (bytes.size() > preview_max_bytes) return unavailable("file exceeds the size limit");
  const size_t dot = path.find_last_of('.');
  if (dot == Text::npos || path.size() - dot > 6) return unavailable("unsupported file type");
  std::string ext(path.substr(dot));
  for (char &c : ext) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  if (ext == ".obj") return obj_preview(bytes);
  if (ext == ".mat" || ext == ".mtl") return material_preview(bytes, ext == ".mat");
  if (ext == ".scene") return scene_preview(bytes);
  if (ext == ".png" || ext == ".bmp" || ext == ".tga" || ext == ".jpg" || ext == ".jpeg") return image_preview(ext, bytes);
  return unavailable("unsupported file type");
}

}  // namespace bl::artist126::visualgit
