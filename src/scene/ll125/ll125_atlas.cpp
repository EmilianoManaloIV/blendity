// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_atlas.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace bl::ll125 {
namespace {
using Bytes = std::vector<uint8_t>;
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);

template <class T>
void put(Bytes &b, T value) {
  for (size_t i = 0; i < sizeof(T); ++i) b.push_back(uint8_t(value >> (8 * i)));
}
void put(Bytes &b, float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  put(b, bits);
}

// Callers verify the entire fixed header and then the exact plane lengths before reading.
struct Reader {
  const uint8_t *p;
  template <class T>
  void read(T &v) {
    v = 0;
    for (size_t i = 0; i < sizeof(T); ++i) v |= T(*p++) << (8 * i);
  }
  void read(float &v) {
    uint32_t bits;
    read(bits);
    std::memcpy(&v, &bits, sizeof(bits));
  }
};

constexpr size_t header = 48;
size_t pixels(const AtlasPage &a) {
  if (!a.width || !a.height || a.width > 2048 || a.height > 2048 || (a.flags & ~7u)) return 0;
  bool assigned = false;
  for (size_t i = 0; i < 4; ++i) {
    if (!a.lights[i]) continue;
    assigned = true;
    for (size_t j = 0; j < i; ++j)
      if (a.lights[i] == a.lights[j]) return 0;
  }
  if (assigned != bool(a.flags & AtlasMask)) return 0;
  return a.width * a.height;
}
size_t page_size(const AtlasPage &a, size_t n) {
  return header + 4 * n * (3 + ((a.flags & AtlasDirection) ? 4 : 0) + ((a.flags & AtlasMask) ? 4 : 0));
}
bool unit(float x) { return x >= 0 && x <= 1; }
bool valid_samples(const AtlasPage &a, size_t n) {
  if (a.color.size() != n * 3 || a.direction.size() != ((a.flags & AtlasDirection) ? n * 4 : 0) ||
      a.mask.size() != ((a.flags & AtlasMask) ? n * 4 : 0))
    return false;
  for (float c : a.color)
    if (!std::isfinite(c) || c < 0) return false;
  for (size_t i = 0; i < a.direction.size(); i += 4) {
    float length2 = 0;
    for (size_t j = 0; j < 3; ++j) {
      const float d = 2 * a.direction[i + j] - 1;
      length2 += d * d;
    }
    const float divisor = a.direction[i + 3];
    if (!(length2 <= 1.00001f) || !unit(divisor) || divisor == 0) return false;
  }
  for (size_t i = 0; i < a.mask.size(); ++i)
    if (!unit(a.mask[i]) || (!a.lights[i % 4] && a.mask[i] != 1)) return false;
  return true;
}
bool valid_binding(const AtlasBinding &b) {
  if (!b.page || !b.geometry || !b.placement || !b.lighting || !std::isfinite(b.texels_per_meter) ||
      b.texels_per_meter <= 0)
    return false;
  for (size_t i = 0; i < 2; ++i) {
    const float scale = b.st[i], offset = b.st[i + 2];
    if (!(scale > 0 && unit(offset) && scale <= 1 - offset && offset + scale > offset)) return false;
  }
  return true;
}
}  // namespace

uint64_t atlas_hash(const Bytes &bytes) {
  uint64_t h = 14695981039346656037ULL;
  for (auto v : bytes) h = (h ^ v) * 1099511628211ULL;
  return h;
}

bool encode_atlas(const AtlasPage &a, Bytes &bytes) {
  const size_t n = pixels(a);
  if (!n || !valid_samples(a, n)) return false;
  Bytes b{'B', 'A', 'P', '1'};
  b.reserve(page_size(a, n));
  put(b, a.width);
  put(b, a.height);
  put(b, a.flags);
  for (auto id : a.lights) put(b, id);
  for (auto plane : {&a.color, &a.direction, &a.mask})
    for (float value : *plane) put(b, value);
  bytes.swap(b);
  return true;
}

bool decode_atlas(const Bytes &bytes, uint64_t expected_page, AtlasPage &page) {
  if (!expected_page || bytes.size() < header || std::memcmp(bytes.data(), "BAP1", 4)) return false;
  Reader r{bytes.data() + 4};
  AtlasPage a;
  r.read(a.width);
  r.read(a.height);
  r.read(a.flags);
  for (auto &id : a.lights) r.read(id);
  const size_t n = pixels(a);
  if (!n || bytes.size() != page_size(a, n) || atlas_hash(bytes) != expected_page) return false;
  a.color.resize(n * 3);
  if (a.flags & AtlasDirection) a.direction.resize(n * 4);
  if (a.flags & AtlasMask) a.mask.resize(n * 4);
  for (auto plane : {&a.color, &a.direction, &a.mask})
    for (float &value : *plane) r.read(value);
  if (!valid_samples(a, n)) return false;
  page = std::move(a);
  return true;
}

bool encode_binding(const AtlasBinding &a, Bytes &bytes) {
  if (!valid_binding(a)) return false;
  Bytes b{'B', 'A', 'B', '1'};
  put(b, a.page);
  put(b, a.geometry);
  put(b, a.placement);
  put(b, a.lighting);
  put(b, a.texels_per_meter);
  for (float v : a.st) put(b, v);
  bytes.swap(b);
  return true;
}

bool decode_binding(const Bytes &bytes, AtlasBinding &binding) {
  if (bytes.size() != 56 || std::memcmp(bytes.data(), "BAB1", 4)) return false;
  Reader r{bytes.data() + 4};
  AtlasBinding a;
  r.read(a.page);
  r.read(a.geometry);
  r.read(a.placement);
  r.read(a.lighting);
  r.read(a.texels_per_meter);
  for (float &v : a.st) r.read(v);
  if (!valid_binding(a)) return false;
  binding = a;
  return true;
}

bool atlas_matches(const AtlasBinding &a, const AtlasBinding &b) {
  return valid_binding(a) && a.page == b.page && a.geometry == b.geometry && a.placement == b.placement &&
         a.lighting == b.lighting && a.texels_per_meter == b.texels_per_meter && a.st == b.st;
}

bool atlas_uv(const AtlasBinding &b, std::array<float, 2> uv, bool top_left, std::array<float, 2> &result) {
  if (!valid_binding(b) || !unit(uv[0]) || !unit(uv[1])) return false;
  for (size_t i = 0; i < 2; ++i) uv[i] = uv[i] * b.st[i] + b.st[i + 2];
  if (top_left) uv[1] = 1 - uv[1];
  result = uv;
  return true;
}
}  // namespace bl::ll125
