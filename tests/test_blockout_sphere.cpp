// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/blockout_object.h"

#include <limits>

namespace {

blockout::Piece snapshot_sphere(const BlockoutPiece &s) {
  return s.to_piece(1513, Mat4::identity());
}

// Cast from the air. The first face must point back at the viewer, including on a ceiling.
float sphere_hit(const Mesh &mesh, Vec3 dir) {
  const Ray ray{{0.037f, 0.021f, 0.053f}, dir};
  float closest = -1;
  Vec3 normal;
  for (size_t f = 0; f < mesh.face_count(); ++f) {
    const uint32_t *v = mesh.face_verts(f);
    const float d = ray_triangle(ray, mesh.positions[v[0]], mesh.positions[v[1]], mesh.positions[v[2]]);
    if (d <= 0 || (closest > 0 && d >= closest)) continue;
    closest = d;
    normal = mesh.face_normal(f);
  }
  if (closest > 0) CHECK(dot(normal, dir) < 0);
  return closest;
}

Mesh built_sphere(const BlockoutPiece &s, bool window = false) {
  std::vector<blockout::Piece> pieces{snapshot_sphere(s)};
  if (window) {
    BlockoutPiece cut;
    cut.opening = 2;
    cut.width = cut.depth = 1.6f;
    cut.sill = 0;
    cut.head = 1;
    pieces.push_back(cut.to_piece(1514, Mat4::translate({0, -0.5f, 1.8f})));
  }
  Mesh mesh;
  blockout::Settings settings;
  settings.cell = 0.08f;
  blockout::Report report;
  CHECK(blockout::build(pieces, settings, mesh, nullptr, &report));
  CHECK(report.skipped.empty());
  CHECK(mesh.face_count() > 0);
  CHECK(meshops::open_edge_count(mesh) == 0);
  meshops::triangulate(mesh);
  return mesh;
}

}  // namespace

void test_blockout_sphere() {
  test("blockout sphere: default solids and rooms keep the round primitive", [] {
    BlockoutPiece s;
    s.shape = 2;
    for (bool room : {false, true}) {
      s.room = room;
      const auto p = snapshot_sphere(s);
      CHECK(p.shape == blockout::Shape::Sphere && p.room == room && !p.mesh && !p.room_stack);
    }
  });

  test("blockout sphere: cut angle, height and segments shape a closed solid", [] {
    BlockoutPiece s;
    s.shape = 2;
    s.radius = 2;
    s.segments = 16;
    s.rings = 6;
    for (float angle : {60.0f, 90.0f, 135.0f, 180.0f}) {
      s.sphere_cut = angle;
      s.sphere_height = angle == 180 ? 3.0f : 0;
      auto p = snapshot_sphere(s);
      CHECK(p.mesh && !p.room);
      if (!p.mesh) continue;
      Vec3 lo, hi;
      blockout_piece_bounds(s, lo, hi);
      const auto bounds = p.mesh->bounds();
      CHECK_NEAR(bounds.max.x, angle == 60 ? std::sqrt(3.0) : 2.0, 1e-5);
      CHECK_NEAR(bounds.max.x, hi.x, 1e-5);
      CHECK_NEAR(bounds.min.y, lo.y, 1e-5);
      CHECK_NEAR(bounds.max.y - bounds.min.y, angle == 180 ? 3 : 2 * (1 - std::cos(angle * 3.141592653589793 / 180)), 1e-5);
      CHECK(meshops::open_edge_count(*p.mesh) == 0);
      CHECK(p.mesh->face_count() == (size_t)(16 * 6 + (angle < 180)));
      for (size_t f = 0; f < p.mesh->face_count(); ++f)
        CHECK(dot(p.mesh->face_normal(f), p.mesh->face_center(f)) > 0);
      CHECK(snapshot_sphere(s).mesh == p.mesh);
    }
    s.segments = 8;
    const auto coarse = snapshot_sphere(s);
    CHECK(coarse.mesh && coarse.mesh->face_count() == 8 * 6);
    CHECK(built_sphere(s).face_count() > 0);
  });

  test("blockout sphere: dome floor and bowl ceiling close the air on opposite sides", [] {
    BlockoutPiece s;
    s.shape = 2;
    s.room = true;
    s.radius = 2;
    s.sphere_cut = 90;
    s.wall = 0.4f;
    s.floor = 0.3f;
    s.ceiling = 0.5f;
    for (bool inverted : {false, true}) {
      s.sphere_inverted = inverted;
      s.sphere_open_rim = false;
      const auto p = snapshot_sphere(s);
      CHECK(p.room_stack && p.room_stack->parts.size() == 2);
      if (!p.room_stack || p.room_stack->parts.size() != 2) continue;
      const auto &parts = p.room_stack->parts;
      CHECK(parts[0].air && !parts[1].air);
      const auto outside = parts[1].mesh->bounds();
      CHECK_NEAR(outside.max.x, 2.4, 1e-5);
      CHECK_NEAR(inverted ? outside.max.y : -outside.min.y, inverted ? 1.5 : 1.3, 1e-5);
      const Vec3 rim(0, inverted ? 1.0f : -1.0f, 0);
      const Mesh closed = built_sphere(s);
      CHECK_NEAR(sphere_hit(closed, rim), 1, 0.12);
      CHECK_NEAR(sphere_hit(closed, -rim), 1, 0.12);
      CHECK(sphere_hit(closed, {1, 0, 0}) > 1.4f);
      s.sphere_open_rim = true;
      CHECK(snapshot_sphere(s).mesh_key != p.mesh_key);
      const Mesh open = built_sphere(s);
      CHECK(sphere_hit(open, rim) < 0);
      CHECK(sphere_hit(open, -rim) > 0);
    }
  });

  test("blockout sphere: a polar aperture and window pierce the shell without removing other walls", [] {
    BlockoutPiece s;
    s.shape = 2;
    s.room = true;
    s.radius = 2;
    s.wall = 0.4f;
    s.sphere_height = 3;
    const auto before = snapshot_sphere(s);
    const Mesh full = built_sphere(s);
    CHECK_NEAR(sphere_hit(full, {0, 1, 0}), 1.5, 0.12);
    CHECK_NEAR(sphere_hit(full, {0, -1, 0}), 1.5, 0.12);
    CHECK_NEAR(sphere_hit(full, {1, 0, 0}), 2, 0.12);
    s.sphere_opening = 30;
    CHECK(snapshot_sphere(s).mesh_key != before.mesh_key);
    const Mesh mesh = built_sphere(s, true);
    CHECK(sphere_hit(mesh, {0, 1, 0}) < 0);
    CHECK(sphere_hit(mesh, {0, -1, 0}) > 1.3f);
    CHECK(sphere_hit(mesh, {0, 0, 1}) < 0);
    CHECK(sphere_hit(mesh, {0, 0, -1}) > 1.7f);
  });

  test("blockout sphere: wall and slab thickness survive a scaled room and zero thickness opens the rim", [] {
    BlockoutPiece s;
    s.shape = 2;
    s.room = true;
    s.sphere_cut = 90;
    s.radius = 2;
    s.wall = 0.4f;
    s.floor = 0.6f;
    const auto p = s.to_piece(1513, Mat4::scale({2, 3, 1}));
    CHECK(p.room_stack && p.room_stack->parts.size() == 2);
    if (!p.room_stack || p.room_stack->parts.size() != 2) return;
    const auto bounds = p.room_stack->parts[1].mesh->bounds();
    CHECK_NEAR(bounds.max.x, 2.2, 1e-5);
    CHECK_NEAR(bounds.max.z, 2.4, 1e-5);
    CHECK_NEAR(bounds.min.y, -1.2, 1e-5);
    s.floor = 0;
    s.open_top = true;
    const Mesh through = built_sphere(s);
    CHECK(sphere_hit(through, {0, 1, 0}) < 0);
    CHECK(sphere_hit(through, {0, -1, 0}) < 0);
    CHECK(sphere_hit(through, {1, 0, 0}) > 1.5f);
  });

  test("blockout sphere: invalid dimensions are refused and a repaired cut rebuilds", [] {
    BlockoutPiece s;
    s.shape = 2;
    s.sphere_cut = std::numeric_limits<float>::quiet_NaN();
    std::string why;
    const auto invalid = s.to_piece(1513, Mat4::identity(), &why);
    CHECK(!why.empty() && !invalid.mesh && invalid.radius == 0);
    s.sphere_cut = 90;
    s.segments = -1;
    s.rings = 0;
    const auto p = snapshot_sphere(s);
    CHECK(p.mesh && p.mesh->face_count() == 7);
  });

  test("blockout sphere: invalid height or room aperture cannot select the default primitive", [] {
    for (bool room : {false, true}) {
      BlockoutPiece s;
      s.shape = 2;
      s.room = room;
      float &dimension = room ? s.sphere_opening : s.sphere_height;
      dimension = std::numeric_limits<float>::quiet_NaN();
      std::string why;
      const auto invalid = s.to_piece(1513, Mat4::identity(), &why);
      CHECK(!why.empty() && invalid.radius == 0 && !invalid.mesh && !invalid.room_stack);
    }
  });

  test("blockout sphere: the smallest cap stays centred and changing pole or radius invalidates the snapshot", [] {
    BlockoutPiece s;
    s.shape = 2;
    s.sphere_cut = 1;
    s.radius = 100;
    s.segments = 16;
    s.rings = 4;
    const auto dome = snapshot_sphere(s);
    CHECK(dome.mesh && closed_manifold(*dome.mesh));
    if (!dome.mesh) return;
    const auto bounds = dome.mesh->bounds();
    CHECK_NEAR(bounds.max.y, 0.00761524, 1e-6);
    CHECK_NEAR(bounds.min.y, -bounds.max.y, 1e-6);
    CHECK_NEAR(bounds.max.x, 1.74524, 1e-5);
    s.sphere_inverted = true;
    const auto bowl = snapshot_sphere(s);
    CHECK(bowl.mesh && bowl.mesh_key != dome.mesh_key);
    if (!bowl.mesh) return;
    CHECK_NEAR(bowl.mesh->positions.front().y, bounds.min.y, 1e-6);
    CHECK(signed_volume(*bowl.mesh) > 0);
    s.radius = 50;
    const auto small = snapshot_sphere(s);
    CHECK(small.mesh && small.mesh_key != bowl.mesh_key);
    if (small.mesh) CHECK_NEAR(small.mesh->bounds().max.x, bounds.max.x * 0.5f, 1e-5);
    s.radius = std::numeric_limits<float>::infinity();
    std::string why;
    const auto bad = s.to_piece(1513, Mat4::identity(), &why);
    CHECK(!bad.mesh && bad.radius == 0 && !why.empty());
  });
}
