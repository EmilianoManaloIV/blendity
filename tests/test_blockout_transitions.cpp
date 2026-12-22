// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/blockout_object.h"
#include "../src/scene/blockout_transitions.h"

using namespace bl;

namespace {
struct Walls {
  Mesh mesh;
  BlockoutSurface surface;
  blockout::Faces faces;
  Walls() {
    mesh.positions = {{-1,0,0},{0,0,0},{0,1,0},{-1,1,0},{1,0,0},{1,1,0}};
    mesh.face_offsets = {0,4,8};
    mesh.corner_verts = {0,1,2,3, 1,4,5,2};
    faces.piece = {1,2};
    faces.side = {0,0};
    surface.pieces.resize(2);
    for (int i = 0; i < 2; ++i) {
      auto &p = surface.pieces[i];
      p.id = i+1;
      p.materials[kClassSolid] = i ? "green.mat" : "red.mat";
      p.offset_u = i ? 0.75f : 0.25f;
    }
  }
  void finish() {
    std::vector<blockout::Piece> pieces(2);
    pieces[0].id = 1;
    pieces[1].id = 2;
    blockout_finish_mesh(mesh,faces,pieces,surface);
  }
};
}  // namespace

void tests_round988() {
  test("0988: touching walls fade into a neighbouring PNG in its own UV chart without moving the wall", [] {
    Walls walls;
    auto &m = walls.mesh;
    walls.finish();
    CHECK(!m.contacts);
    auto hash = blockout_mesh_hash(m);
    walls.surface.pieces[0].material_blend = 0.4f;
    walls.finish();
    CHECK(hash == blockout_mesh_hash(m));
    const auto &rm = m.render_mesh();
    CHECK(rm.contacts && rm.contacts->edges.size() == 2);
    if (!rm.contacts) return;

    const std::string path = fs::join(test_dir(), "wall988.png");
    const uint32_t pixels[] = {0xff0000ffu,0xff00ff00u,0xff0000ffu,0xff00ff00u};
    CHECK(write_png(path,pixels,2,2,2));
    std::vector<MaterialPtr> mats = {make_material("Red",{1,0,0}),make_material("Tile",Vec3(1))};
    mats[1]->base_map.path = path;
    mats[1]->filter = (int)TexFilter::Closest;
    mats[1]->metallic = 1;
    CHECK(mats[1]->textures().base);
    CHECK(rm.contacts->active(&mats));
    auto sample = [&](uint32_t face, float x) {
      SurfacePoint p;
      p.normal = p.local_normal = p.geo_normal = {0,0,1};
      p.local_position = {x,0.5f,0};
      p.uv = {x + walls.surface.pieces[face].offset_u,0.5f};
      p.contacts = rm.contacts.get();
      p.slots = &mats;
      p.face = face;
      return evaluate_material(*mats[face],p);
    };
    const auto left = sample(0,0), right = sample(1,0);
    CHECK(length(left.albedo - Vec3(0.5f,0.5f,0)) < 0.001f);
    CHECK(length(left.albedo - right.albedo) < 0.001f);
    CHECK(std::fabs(left.metallic - 0.5f) < 0.001f);
    CHECK(length(sample(0,-0.2f).albedo - Vec3(0.75f,0.25f,0)) < 0.001f);
    CHECK(length(sample(0,-0.4f).albedo - Vec3(1,0,0)) < 0.001f);
    // Rotated UV charts must agree on the same tangent-space normal at the join.
    const std::string normal = fs::join(test_dir(), "normal988.png");
    const uint32_t bump[] = {0xffff80ffu};
    CHECK(write_png(normal,bump,1,1,1));
    mats[1]->normal_map.path = normal;
    mats[1]->version++;
    walls.surface.pieces[1].rotation = 90;
    walls.finish();
    const auto &rotated = m.render_mesh();
    auto mapped = [&](uint32_t face) {
      SurfacePoint p;
      p.normal = p.local_normal = p.geo_normal = {0,0,1};
      p.tangent = face ? Vec4(0,-1,0,1) : Vec4(1,0,0,1);
      p.has_tangent = true;
      p.local_position = {0,0.5f,0};
      p.contacts = rotated.contacts.get();
      p.slots = &mats;
      p.face = face;
      return evaluate_material(*mats[face],p).normal;
    };
    CHECK(mapped(0).y < -0.1f);
    CHECK(length(mapped(0) - mapped(1)) < 0.001f);
    mats[1]->surface = (int)MaterialSurface::Transparent;
    CHECK(!rm.contacts->active(&mats));
    CHECK(length(sample(0,0).albedo - Vec3(1,0,0)) < 0.001f);
    m.touch();
    CHECK(!m.render_mesh().contacts);
  });

  test("0988: explicit Sharp wins, identical slots and disconnected coincident edges do not blend", [] {
    Walls w;
    w.surface.pieces[1].material_blend = 0.2f;
    auto &face = w.surface.pieces[0].face_surfaces;
    face.push_back({0,"",0,0});
    w.finish();
    CHECK(!w.mesh.contacts);
    face.front().blend = 0.5f;
    w.finish();
    CHECK(w.mesh.contacts && w.mesh.contacts->edges.front().width == 0.5f);
    w.surface.pieces[1].materials[kClassSolid] = "red.mat";
    w.finish();
    CHECK(!w.mesh.contacts);
    w.surface.pieces[1].materials[kClassSolid] = "green.mat";
    w.mesh.positions.push_back({0,0,0});
    w.mesh.positions.push_back({0,1,0});
    w.mesh.corner_verts[4] = 6;
    w.mesh.corner_verts[7] = 7;
    w.finish();
    CHECK(!w.mesh.contacts);
  });
}
