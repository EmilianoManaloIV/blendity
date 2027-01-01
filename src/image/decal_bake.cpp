// SPDX-License-Identifier: GPL-2.0-or-later
#include "decal_bake.h"
#include "../scene/uv.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bl::decal {
namespace {

constexpr int max_size = 4096;
constexpr int color = 0, mask = 1, normal = 2, ao = 5, height = 6, emission = 7;

bool valid_mesh(const Mesh &m) {
  if (m.face_offsets.size() < 2 || m.face_offsets.front() != 0 ||
      m.face_offsets.back() != m.corner_count()) return false;
  for (size_t f = 0; f < m.face_count(); ++f) {
    if (m.face_offsets[f + 1] < m.face_offsets[f] || m.face_offsets[f + 1] - m.face_offsets[f] < 3)
      return false;
  }
  for (uint32_t v : m.corner_verts) {
    if (v >= m.positions.size()) return false;
    const Vec3 p = m.positions[v];
    if (!finite_bits(p.x) || !finite_bits(p.y) || !finite_bits(p.z)) return false;
  }
  return true;
}

bool finite_uv(Vec2 p) { return finite_bits(p.x) && finite_bits(p.y); }

double area(Vec2 a, Vec2 b, Vec2 c) {
  return (double(b.x) - a.x) * (double(c.y) - a.y) - (double(b.y) - a.y) * (double(c.x) - a.x);
}

struct Triangle {
  Vec2 p[3];
  uint32_t vertex[3]{};
  float x0, x1, y0, y1;
  explicit Triangle(Vec2 a, Vec2 b, Vec2 c) : p{a, b, c},
      x0(std::min({a.x, b.x, c.x})), x1(std::max({a.x, b.x, c.x})),
      y0(std::min({a.y, b.y, c.y})), y1(std::max({a.y, b.y, c.y})) {}
};

// A shared edge or vertex has zero common area. Test every separating axis
// so even subpixel overlaps are caught before the artist paints a texture.
bool separated(const Triangle &a, const Triangle &b) {
  const double sign = area(a.p[0], a.p[1], a.p[2]) > 0 ? 1 : -1;
  for (int i = 0; i < 3; ++i) {
    const Vec2 start = a.p[i], end = a.p[(i + 1) % 3];
    // A fused multiply-subtract can leave a nonzero determinant when
    // the third point is the edge endpoint. Contact there is exact.
    auto outside = [&](Vec2 p) {
      return (p.x == end.x && p.y == end.y) || sign * area(start, end, p) <= 0;
    };
    if (outside(b.p[0]) && outside(b.p[1]) && outside(b.p[2])) return true;
  }
  return false;
}

// Adjacent cells can evaluate x/n and (x+1)/n - 1/n differently.
// Compare only this pair, so a third face on another UV island cannot
// change the answer. Never modify stored or sampled UVs.
bool roundoff_contact(const Triangle &a, const Triangle &b) {
  Triangle left = a, right = b;
  constexpr float tolerance = std::numeric_limits<float>::epsilon();
  bool changed = false;
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      if (a.vertex[i] != b.vertex[j]) continue;
      const auto diff = a.p[i] - b.p[j];
      if (std::fabs(diff.x) > tolerance || std::fabs(diff.y) > tolerance) continue;
      if (diff.x == 0 && diff.y == 0) continue;
      changed = true;
      left.p[i] = right.p[j] = (a.p[i] + b.p[j]) * .5f;
    }
  }
  if (!changed) return false;
  auto winding = [](const Triangle &t) { return area(t.p[0], t.p[1], t.p[2]); };
  if (winding(left) * winding(a) <= 0 || winding(right) * winding(b) <= 0) return false;
  return separated(left, right) || separated(right, left);
}

bool overlaps(std::vector<Triangle> &tris) {
  std::sort(tris.begin(), tris.end(), [](const Triangle &a, const Triangle &b) { return a.x0 < b.x0; });
  std::vector<const Triangle *> active;
  for (const Triangle &t : tris) {
    active.erase(std::remove_if(active.begin(), active.end(),
                               [&](const Triangle *a) { return a->x1 <= t.x0; }), active.end());
    for (const Triangle *a : active) {
      if (a->y0 >= t.y1 || a->y1 <= t.y0) continue;
      if (!separated(t, *a) && !separated(*a, t) && !roundoff_contact(t, *a)) return true;
    }
    active.push_back(&t);
  }
  return false;
}

bool valid_image(const Bitmap &m) {
  if (!m.width && !m.height) return m.rgba8.empty() && m.rgbaf.empty();
  if (m.width < 1 || m.height < 1 || m.width > 16384 || m.height > 16384) return false;
  const size_t count = size_t(m.width) * m.height * 4;
  if (!m.is_float) return m.rgba8.size() == count;
  return m.rgbaf.size() == count &&
         std::all_of(m.rgbaf.begin(), m.rgbaf.end(), [](float v) { return finite_bits(v); });
}

bool valid_maps(const Maps &maps) {
  return std::all_of(maps.begin(), maps.end(), valid_image);
}

bool is_color(int channel) { return channel == color || channel == emission; }

float unit(float x) { return std::clamp(x, 0.0f, 1.0f); }

Vec4 read(const Bitmap &m, size_t i, int channel) {
  Vec4 value;
  for (int c = 0; c < 4; ++c) {
    if (m.is_float) value[c] = unit(m.rgbaf[4 * i + c]);
    else {
      const uint8_t byte = m.rgba8[4 * i + c];
      value[c] = is_color(channel) && c < 3 ? srgb_byte_to_linear(byte) : byte / 255.0f;
    }
  }
  return value;
}

void write(Bitmap &m, size_t i, int channel, Vec4 value) {
  for (int c = 0; c < 4; ++c) {
    const float v = unit(value[c]);
    m.rgba8[4 * i + c] = uint8_t(std::lround(255.0f * (is_color(channel) && c < 3 ? linear_to_srgb(v) : v)));
  }
}

int texel(int x, int count, bool tile) {
  return tile ? (x % count + count) % count : std::clamp(x, 0, count - 1);
}

Vec4 sample(const Bitmap &m, Vec2 uv, int channel, bool tile = false) {
  if (tile) {
    uv.x -= std::floor(uv.x);
    uv.y -= std::floor(uv.y);
  }
  const float x = unit(uv.x) * m.width - 0.5f, y = (1.0f - unit(uv.y)) * m.height - 0.5f;
  const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
  auto fetch = [&](int px, int py) {
    Vec4 v = read(m, size_t(texel(py, m.height, tile)) * m.width + texel(px, m.width, tile), channel);
    // Interpolate transparent pixels in premultiplied space to avoid a dark outline.
    if (channel == color) v = Vec4(v.xyz() * v.w, v.w);
    return v;
  };
  Vec4 result = lerp(lerp(fetch(x0, y0), fetch(x0 + 1, y0), x - x0),
                     lerp(fetch(x0, y0 + 1), fetch(x0 + 1, y0 + 1), x - x0), y - y0);
  if (channel == color && result.w > 0) result = Vec4(result.xyz() / result.w, result.w);
  return result;
}

Vec2 center(int x, int y, int size) {
  return {(x + 0.5f) / size, 1.0f - (y + 0.5f) / size};
}

Bitmap canvas(const Bitmap &input, int channel, int size, Vec4 fallback) {
  if (!input.is_float && input.width == size && input.height == size) return input;
  Bitmap out;
  out.width = out.height = size;
  out.rgba8.resize(size_t(size) * size * 4);
  for (int y = 0; y < size; ++y)
    for (int x = 0; x < size; ++x)
      write(out, size_t(y) * size + x, channel,
            input.width ? sample(input, center(x, y, size), channel) : fallback);
  return out;
}

Vec4 neutral(int channel) {
  if (channel == normal) return {0.5f, 0.5f, 1, 1};
  if (channel == color || channel == ao || channel == mask) return {1, 1, 1, 1};
  if (channel == 3 || channel == height) return {0.5f, 0.5f, 0.5f, 1};
  return {0, 0, 0, 1};
}

Vec3 decode_normal(Vec3 rgb) {
  Vec3 n = normalize(rgb * 2.0f - Vec3(1));
  return length_sq(n) > 0 ? n : Vec3(0, 0, 1);
}

Vec3 combine(Vec3 base, Vec3 detail) {
  // Reorient detail around the existing normal. A flat decal keeps the host's relief.
  Vec3 a = base + Vec3(0, 0, 1);
  Vec3 b = detail * Vec3(-1, -1, 1);
  if (a.z < 1e-5f) return base;
  return normalize(a * (dot(a, b) / a.z) - b);
}

Vec3 detail_normal(const Maps &images, Vec2 uv, float strength) {
  Vec3 n = images[normal].width ? decode_normal(sample(images[normal], uv, normal).xyz()) : Vec3(0, 0, 1);
  const Bitmap &h = images[height];
  if (!h.width || strength == 0) return n;
  Vec2 dx(1.0f / h.width, 0), dy(0, 1.0f / h.height);
  float x = sample(h, uv - dx, height).x - sample(h, uv + dx, height).x;
  float y = sample(h, uv - dy, height).x - sample(h, uv + dy, height).x;
  return combine(n, normalize(Vec3(x * strength, y * strength, 1.0f)));
}

struct Orientation {
  Vec2 u{1, 0}, v{0, 1};
  // Resolve the decal's tangent axes in the destination UV frame.
  Orientation() = default;
  Orientation(const Triangle &dst, const Vec2 *src) {
    Vec2 a = dst.p[1] - dst.p[0], b = dst.p[2] - dst.p[0];
    Vec2 c = src[1] - src[0], d = src[2] - src[0];
    Vec2 axis = a * d.y - b * c.y;
    if (length(axis) < 1e-12f) return;
    u = axis / length(axis);
    if (area(src[0], src[1], src[2]) < 0) u = u * -1.0f;
    v = Vec2(-u.y, u.x);
    if (area(dst.p[0], dst.p[1], dst.p[2]) * area(src[0], src[1], src[2]) < 0) v = v * -1.0f;
  }
  Vec3 rotate(Vec3 n) const {
    Vec2 a = u * n.x + v * n.y;
    return {a.x, a.y, n.z};
  }
};

template<class Sample>
void raster(const Triangle &t, const Vec2 *src, int size, std::vector<uint8_t> &used, Sample apply) {
  const double total = area(t.p[0], t.p[1], t.p[2]);
  if (total == 0) return;
  const int x0 = int(std::floor(unit(t.x0) * size)), x1 = int(std::ceil(unit(t.x1) * size));
  const int y0 = int(std::floor((1 - unit(t.y1)) * size)), y1 = int(std::ceil((1 - unit(t.y0)) * size));
  const Orientation frame(t, src);
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) {
      const size_t i = size_t(y) * size + x;
      if (used[i]) continue;
      const Vec2 p = center(x, y, size);
      const double a = area(p, t.p[1], t.p[2]) / total, b = area(t.p[0], p, t.p[2]) / total;
      const double c = 1.0 - a - b;
      if (a < -1e-7 || b < -1e-7 || c < -1e-7) continue;
      used[i] = 1;
      apply(i, src[0] * float(a) + src[1] * float(b) + src[2] * float(c), frame);
    }
  }
}

void pad(Maps &maps, std::vector<uint8_t> &used, int size, bool transparent) {
  // Extend RGB, but keep the transparent pixels transparent on a standalone decal.
  for (int step = 1; step <= 4; ++step) {
    bool changed = false;
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size; ++x) {
        const size_t i = size_t(y) * size + x;
        if (used[i]) continue;
        const size_t neighbors[] = {x ? i - 1 : i, x + 1 < size ? i + 1 : i,
                                    y ? i - size : i, y + 1 < size ? i + size : i};
        for (size_t j : neighbors) {
          if (used[j] != step) continue;
          for (int k = 0; k < int(maps.size()); ++k) {
            Bitmap &m = maps[k];
            if (m.width != size || m.height != size || m.is_float) continue;
            const int count = transparent && k == color ? 3 : 4;
            std::copy_n(m.rgba8.data() + 4 * j, count, m.rgba8.data() + 4 * i);
          }
          changed = true;
          used[i] = uint8_t(step + 1);
          break;
        }
      }
    }
    if (!changed) break;
  }
}

void stamp(const Maps &images, Maps &out, size_t i, Vec2 uv, const Orientation &frame, bool overlay,
           float opacity, float strength) {
  const Vec4 ink = images[color].width ? sample(images[color], uv, color) : Vec4(1, 1, 1, 1);
  float weight = ink.w * opacity;
  if (images[mask].width) {
    const Vec4 coverage = sample(images[mask], uv, mask);
    weight *= coverage.x * coverage.w;
  }
  if (weight <= 0) return;
  const bool shaded = images[ao].width != 0;
  if (overlay || images[color].width || shaded) {
    const Vec4 old = read(out[color], i, color);
    Vec3 rgb = images[color].width || overlay ? ink.xyz() : old.xyz();
    if (shaded) rgb *= sample(images[ao], uv, ao).x;
    write(out[color], i, color, overlay ? Vec4(rgb, weight) : Vec4(lerp(old.xyz(), rgb, weight), old.w));
  }
  if (images[normal].width || images[height].width) {
    const Vec3 n = frame.rotate(detail_normal(images, uv, strength));
    const Vec3 old = decode_normal(read(out[normal], i, normal).xyz());
    const Vec3 mixed = overlay ? n : normalize(lerp(old, combine(old, n), weight));
    write(out[normal], i, normal, Vec4(mixed * 0.5f + Vec3(0.5f), 1));
  }
  for (int k = 3; k < int(images.size()); ++k) {
    if (!images[k].width) continue;
    Vec4 value = sample(images[k], uv, k);
    if (k != emission) value = Vec4(Vec3(value.x), 1);
    const Vec4 old = read(out[k], i, k);
    write(out[k], i, k, overlay ? value : lerp(old, value, weight));
  }
}

bool validate_patch(const Patch &p) {
  const Mesh &mesh = p.mesh;
  if (!valid_mesh(mesh) || !mesh.has_uvs() || p.host_uv.size() != mesh.corner_count()) return false;
  for (size_t f = 0; f < mesh.face_count(); ++f)
    if (mesh.face_offsets[f + 1] - mesh.face_offsets[f] != 3) return false;
  for (size_t c = 0; c < mesh.corner_count(); ++c) {
    Vec2 dst = p.host_uv[c], src = mesh.uvs[c];
    if (!finite_uv(dst) || !finite_uv(src) || dst.x < -1e-5f || dst.x > 1.00001f ||
        dst.y < -1e-5f || dst.y > 1.00001f || std::fabs(src.x) > 2 || std::fabs(src.y) > 2) return false;
  }
  return true;
}

}  // namespace

std::string uv_issue(const Mesh &mesh) {
  if (!valid_mesh(mesh)) return "The target needs valid faces before UV projection.";
  if (!mesh.has_uvs()) return "Missing UVs. Generate unique UVs or use a wrapped mesh.";
  for (Vec2 uv : mesh.uvs) {
    if (!finite_uv(uv)) return "Invalid UVs. Repair the UV layout before projection.";
    if (uv.x < -1e-5f || uv.x > 1.00001f || uv.y < -1e-5f || uv.y > 1.00001f)
      return "Repeating UVs would duplicate the decal. Generate unique UVs or use a wrapped mesh.";
  }
  std::vector<Triangle> triangles;
  std::vector<uint32_t> local;
  for (size_t f = 0; f < mesh.face_count(); ++f) {
    meshops::triangulate_face_local(mesh, f, local);
    if (local.empty()) return "This face needs a usable UV area.";
    const size_t offset = mesh.face_offsets[f];
    for (size_t j = 0; j < local.size(); j += 3) {
      const Vec2 *uv = mesh.uvs.data() + offset;
      const Vec2 a = uv[local[j]], b = uv[local[j + 1]], c = uv[local[j + 2]];
      if (std::fabs(area(a, b, c)) < 1e-14) return "Collapsed UVs need a new layout.";
      triangles.emplace_back(a, b, c);
      for (size_t k = 0; k < 3; ++k)
        triangles.back().vertex[k] = mesh.corner_verts[offset + local[j + k]];
    }
  }
  if (overlaps(triangles)) return "Overlapping UVs would repeat the decal. Generate unique UVs or use a wrapped mesh.";
  return {};
}

bool unique_uv(Mesh &mesh) {
  if (!valid_mesh(mesh)) return false;
  Mesh derived = mesh;
  derived.uvs.clear();
  if (!uvops::smart_project(derived, nullptr, 60.0f, 0.02f) || !uv_issue(derived).empty()) return false;
  mesh.uvs.swap(derived.uvs);
  mesh.touch();
  return true;
}

bool remap(const Mesh &original, const Mesh &derived, int slot, Maps &base, int size, std::string &error) {
  error.clear();
  if (size < 1 || size > max_size || !valid_maps(base) || !valid_mesh(original) ||
      !original.has_uvs() || original.face_offsets != derived.face_offsets ||
      original.corner_verts != derived.corner_verts || !uv_issue(derived).empty()) {
    error = "Cannot transfer the original maps to this UV layout.";
    return false;
  }
  for (Vec2 uv : original.uvs) {
    if (!finite_uv(uv)) {
      error = "The original UVs contain invalid coordinates.";
      return false;
    }
  }
  Maps out;
  for (int k = 0; k < int(base.size()); ++k)
    if (base[k].width) out[k] = canvas({}, k, size, neutral(k));
  std::vector<uint8_t> used(size_t(size) * size);
  std::vector<uint32_t> local;
  for (size_t f = 0; f < original.face_count(); ++f) {
    if (original.material_of(f) != slot) continue;
    meshops::triangulate_face_local(original, f, local);
    for (size_t j = 0; j < local.size(); j += 3) {
      Vec2 src[3], dst[3];
      for (int k = 0; k < 3; ++k) {
        size_t c = original.face_offsets[f] + local[j + k];
        src[k] = original.uvs[c];
        dst[k] = derived.uvs[c];
      }
      raster(Triangle(dst[0], dst[1], dst[2]), src, size, used,
             [&](size_t i, Vec2 uv, const Orientation &frame) {
        for (int k = 0; k < int(base.size()); ++k) {
          if (!base[k].width) continue;
          Vec4 v = sample(base[k], uv, k, true);
          if (k == normal) v = Vec4(frame.rotate(decode_normal(v.xyz())) * 0.5f + Vec3(0.5f), v.w);
          write(out[k], i, k, v);
        }
      });
    }
  }
  if (std::none_of(used.begin(), used.end(), [](uint8_t v) { return v != 0; })) {
    error = "No texels for this material slot. Increase the texture resolution.";
    return false;
  }
  pad(out, used, size, false);
  base = std::move(out);
  return true;
}

bool bake(const Maps &images, const Patch *patch, Maps &base, int size, float opacity,
          float height_strength, std::string &error) {
  error.clear();
  if (size < 1 || size > max_size || !finite_bits(opacity) || !finite_bits(height_strength) ||
      !valid_maps(images) || (patch && !valid_maps(base))) {
    error = "Use valid maps and a bake resolution between 1 and 4096.";
    return false;
  }
  if (std::none_of(images.begin(), images.end(), [](const Bitmap &m) { return m.width > 0; })) {
    error = "Choose an image or a material map for this decal.";
    return false;
  }
  if (patch && !validate_patch(*patch)) {
    error = "The decal has no usable UV projection. Check the target UVs or choose a wrapped mesh.";
    return false;
  }
  opacity = unit(opacity);
  height_strength = std::clamp(height_strength, -1024.0f, 1024.0f);
  Maps out;
  const Bitmap empty;
  for (int k = 0; k < int(images.size()); ++k) {
    const bool needed = k != mask && (images[k].width || (k == normal && images[height].width) ||
                                        (k == color && (!patch || images[ao].width)));
    if (!needed) continue;
    Vec4 fill = neutral(k);
    if (!patch && k == color) fill = Vec4(0, 0, 0, 0);
    out[k] = canvas(patch ? base[k] : empty, k, size, fill);
  }
  std::vector<uint8_t> used(size_t(size) * size);
  if (!patch) {
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size; ++x) {
        const size_t i = size_t(y) * size + x;
        stamp(images, out, i, center(x, y, size), Orientation{}, true, opacity, height_strength);
        used[i] = out[color].rgba8[4 * i + 3] > 0;
      }
    }
    pad(out, used, size, true);
    base = std::move(out);
    return true;
  }
  for (size_t c = 0; c < patch->host_uv.size(); c += 3) {
    const Vec2 *dst = patch->host_uv.data() + c;
    raster(Triangle(dst[0], dst[1], dst[2]), patch->mesh.uvs.data() + c, size, used,
           [&](size_t i, Vec2 uv, const Orientation &frame) {
      stamp(images, out, i, uv, frame, false, opacity, height_strength);
    });
  }
  if (std::none_of(used.begin(), used.end(), [](uint8_t v) { return v != 0; })) {
    error = "The decal covers no texels. Increase the bake resolution or enlarge the decal.";
    return false;
  }
  for (int k = 0; k < int(out.size()); ++k)
    if (out[k].width) base[k] = std::move(out[k]);
  return true;
}

}  // namespace bl::decal
