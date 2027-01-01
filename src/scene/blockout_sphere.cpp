// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_sphere.h"
#include "../core/hash.h"

#include <algorithm>
#include <cmath>

namespace bl {
namespace {

constexpr double degree = 3.14159265358979323846 / 180.0;
using blockout::SideClass;

struct Profile {
  double start, end, height, radius;
  bool inverted;
};

bool finite_dimensions(const BlockoutPiece &s) {
  return finite_bits(s.radius) && finite_bits(s.sphere_cut) && finite_bits(s.sphere_height) &&
         (!s.room || finite_bits(s.sphere_opening));
}

bool profile(const BlockoutPiece &s, Profile &p) {
  if (!finite_dimensions(s)) return false;
  p.radius = std::min(1e6, std::fabs((double)s.radius));
  p.inverted = s.sphere_inverted;
  p.end = std::clamp((double)s.sphere_cut, 1.0, 180.0);
  p.start = s.room ? std::clamp((double)s.sphere_opening, 0.0, p.end - 1) : 0;
  if (s.room && s.open_top) {
    if (!p.inverted && p.start == 0) p.start = p.end / 4;
    if (p.inverted && p.end == 180) p.end -= (p.end - p.start) / 4;
  }
  p.height = s.sphere_height == 0 ? p.radius * (std::cos(p.start * degree) - std::cos(p.end * degree)) :
                                    std::min(1e6, (double)s.sphere_height);
  return p.radius > 0 && p.height > 0;
}

// Keep a ring at the equator when the cut crosses it, even with an odd number of bands.
double latitude(const Profile &p, int i, int bands) {
  if (i == 0) return p.start;
  if (i == bands) return p.end;
  if (p.end == 90 && bands >= 8) {
    // The smooth rim has only one row of curved faces to average. Narrow
    // that row gradually, retaining the pole, aperture and equator exactly.
    const double t = (double)i / bands;
    const double latitude = t + 0.6 * t * t * t * (1 - t);
    return p.start + (p.end - p.start) * latitude;
  }
  if (p.start >= 90 || p.end <= 90) return p.start + (p.end - p.start) * i / bands;
  const int mid = std::clamp((int)std::round(bands * (90 - p.start) / (p.end - p.start)), 1, bands - 1);
  if (i <= mid) return p.start + (90 - p.start) * i / mid;
  return 90 + (p.end - 90) * (i - mid) / (bands - mid);
}

struct Surface {
  Mesh &mesh;
  int segments;
  bool inverted;
  SideClass side;

  uint32_t ring(double x, double y, double z) {
    const uint32_t first = (uint32_t)mesh.vert_count();
    const double sign = inverted ? -1 : 1;
    // Rotate about X, preserving winding on a bowl.
    for (int j = 0; j < segments; ++j) {
      const double a = 360 * degree * j / segments;
      mesh.add_vert({(float)(x * std::cos(a)), (float)(sign * y), (float)(sign * z * std::sin(a))});
      if (x == 0) break;
    }
    return first;
  }

  void band(uint32_t top, uint32_t bottom, bool north, bool south) {
    for (int j = 0; j < segments; ++j) {
      const int next = (j + 1) % segments;
      if (north) mesh.add_face({top, bottom + next, bottom + j});
      else if (south) mesh.add_face({top + j, top + next, bottom});
      else mesh.add_face({top + j, top + next, bottom + next, bottom + j});
    }
  }

  void cap(uint32_t first, bool top) {
    std::vector<uint32_t> face(segments);
    for (int i = 0; i < segments; ++i) face[i] = first + (top ? segments - 1 - i : i);
    const SideClass inside = top == inverted ? SideClass::Floor : SideClass::Ceiling;
    mesh.add_face(face.data(), face.size(), nullptr, (int)(side == SideClass::Wall ? inside : side));
  }
};

std::shared_ptr<Mesh> volume(const Profile &p, const blockout::Piece &piece, SideClass side,
                             RoomGrowth grow = {}, double slab = 0) {
  auto mesh = std::make_shared<Mesh>();
  Surface surface{*mesh, piece.segments, p.inverted, side};
  const double high = std::cos(p.start * degree), low = std::cos(p.end * degree);
  uint32_t last = 0;
  for (int i = 0; i <= piece.rings; ++i) {
    const double angle = latitude(p, i, piece.rings);
    const double cosine = std::cos(angle * degree);
    const double t = (cosine - low) / (high - low);
    const double radial = angle == 180 ? 0 : std::sin(angle * degree);
    // Only grow a closed pole. A cut ends in the same plane on both solids so air clears the rim.
    const double rise = p.start == 0 ? std::max(0.0, (cosine - std::max(0.0, low)) /
                                                (1 - std::max(0.0, low))) : 0;
    const double drop = p.end == 180 ? std::max(0.0, (std::min(0.0, high) - cosine) /
                                                (1 + std::min(0.0, high))) : 0;
    const double y = (t - 0.5) * p.height + grow.up * rise - grow.down * drop;
    const uint32_t current = surface.ring((p.radius + grow.x) * radial, y, (p.radius + grow.z) * radial);
    if (i == 0 && p.start > 0) surface.cap(current, true);
    if (i > 0) surface.band(last, current, i == 1 && p.start == 0, angle == 180);
    last = current;
  }
  if (slab > 0) {
    const double radial = std::sin(p.end * degree);
    const uint32_t foot = surface.ring((p.radius + grow.x) * radial, -p.height / 2 - slab, (p.radius + grow.z) * radial);
    surface.band(last, foot, false, false);
    last = foot;
  }
  if (p.end < 180) surface.cap(last, false);
  if (side == SideClass::Wall) {
    mesh->face_material.resize(mesh->face_count());
    for (auto &slot : mesh->face_material) if (!slot) slot = (int)side;
  }
  return mesh;
}

uint64_t profile_key(const blockout::Piece &piece, const Profile &p, const RoomGrowth &grow, double slab) {
  uint64_t key = hash_mix(kFnvBasis, piece.segments * 256 + piece.rings);
  key = hash_mix(key, (piece.room ? 2 : 0) + (p.inverted ? 1 : 0));
  for (double n : {p.start, p.end, p.height, p.radius, grow.x, grow.z, grow.up, slab})
    key = mix_bytes(key, &n, sizeof(n));
  return key;
}

}  // namespace

bool generated_hemisphere(const blockout::Piece &piece) {
  if (piece.shape != blockout::Shape::Mesh || !piece.mesh || piece.room || piece.stacked_material ||
      piece.segments < 3 || piece.segments > 256 || piece.rings < 2 || piece.rings > 128 || !(piece.radius > 0)) return false;
  const Mesh &mesh = *piece.mesh;
  const size_t count = (size_t)piece.segments * piece.rings + 1;
  if (mesh.face_count() != count || mesh.vert_count() != count) return false;
  const Vec3 pole = mesh.positions.front();
  if (pole.x != 0 || pole.z != 0 || pole.y == 0) return false;
  // Match the generator's key for explicit height or the default circular profile.
  Profile p{0, 90, 2.0 * std::fabs(pole.y), piece.radius, pole.y < 0};
  if (profile_key(piece, p, {}, 0) == piece.mesh_key) return true;
  p.height = p.radius * (1.0 - std::cos(90.0 * degree));
  return profile_key(piece, p, {}, 0) == piece.mesh_key;
}

void blockout_sphere_bounds(const BlockoutPiece &s, Vec3 &lo, Vec3 &hi) {
  Profile p;
  if (!profile(s, p)) {
    lo = hi = Vec3(0.0f);
    return;
  }
  const float radius = (float)(p.radius * std::sin(std::clamp(90.0, p.start, p.end) * degree));
  hi = Vec3(radius, (float)(p.height / 2), radius);
  lo = -hi;
}

void blockout_sphere_geometry(const BlockoutPiece &s, blockout::Piece &piece, std::string *why) {
  // With /fp:fast a NaN can pass the default-value comparisons. Check its bits before taking the shortcut.
  if (finite_dimensions(s) && s.sphere_cut == 180 && s.sphere_height == 0 &&
      (!piece.room || (!s.open_top && s.sphere_opening == 0))) return;
  Profile p;
  RoomGrowth grow;
  if (!profile(s, p) || (piece.room && !blockout_room_growth(piece, grow))) {
    if (why) *why = "the sphere has invalid dimensions or a flattened transform";
    piece.radius = 0;
    return;
  }
  const double slab = !piece.room || p.end == 180 || s.sphere_open_rim ? 0 :
                      (p.inverted ? (s.open_top ? 0 : piece.ceiling) : piece.floor) * grow.floor_local_per_metre;
  const uint64_t key = profile_key(piece, p, grow, slab);
  piece.mesh_key = key;
  // Snapshots are taken even on idle frames. Reuse immutable operands across identical pieces.
  struct Entry {
    uint64_t key = 0;
    std::shared_ptr<const Mesh> solid;
    std::shared_ptr<const blockout::RoomStack> room;
  };
  static thread_local Entry cache[16];
  static thread_local unsigned next = 0;
  for (const Entry &e : cache) {
    if (e.key != key || (!e.solid && !e.room)) continue;
    piece.mesh = e.solid;
    piece.room_stack = e.room;
    break;
  }
  if (piece.room && !piece.room_stack) {
    auto room = std::make_shared<blockout::RoomStack>();
    room->bare = piece.wall == 0 && slab == 0;
    room->parts.push_back({volume(p, piece, SideClass::Wall), true});
    if (!room->bare) room->parts.push_back({volume(p, piece, SideClass::Outside, grow, slab), false});
    piece.room_stack = room;
    cache[next++ % 16] = {key, nullptr, room};
  }
  if (!piece.room) {
    if (!piece.mesh) {
      piece.mesh = volume(p, piece, SideClass::Outside);
      cache[next++ % 16] = {key, piece.mesh, nullptr};
    }
    piece.shape = blockout::Shape::Mesh;
    piece.stacked_intersect = piece.op == blockout::Op::Intersect;
    piece.blend = 0;
  }
}

}  // namespace bl
