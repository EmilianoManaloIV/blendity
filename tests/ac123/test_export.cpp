// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/export.h"
#include "../../src/scene/ac123/api.h"
#include "../../src/scene/ac123/save.h"

namespace {
using namespace bl::ac123;

struct ExportFixture {
  Mesh mesh;
  ExportItem item;
  ExportOptions options;
  std::shared_ptr<ExportSnapshot> snapshot = std::make_shared<ExportSnapshot>();

  ExportFixture() {
    mesh.positions = {{0,0,0}, {1,0,0}, {0,1,0}};
    mesh.add_face({0,1,2});
    FitInput in;
    in.positions = mesh.positions;
    in.face_offsets = mesh.face_offsets;
    in.corner_verts = mesh.corner_verts;
    auto &set = snapshot->compound;
    set.source = snapshot->source = geometry_source(in);
    set.owner = 7;
    set.high_water = 42;
    Part p;
    p.id = 12;
    p.center = {-2,0,0};
    p.size = {1,3,1};
    set.parts.push_back(p);
    p.id = 42;
    p.center.x = 2;
    set.parts.push_back(p);
    item.mesh = &mesh;
    item.name = snapshot->name = "Door";
    item.collision = snapshot;
    options.collider_names = 2;
    options.materials = false;
  }
};
}  // namespace

void run_ac123_export_tests() {
  using namespace bl::ac123;
  test("Auto Collider export captures installed parts and blocks stale fallback", [] {
    ExportFixture f;
    GameObject g;
    g.id = 7;
    g.add<MeshFilter>()->mesh = std::make_shared<Mesh>(f.mesh);
    auto *component = g.add<CompoundColliderComponent>();
    component->data = "cc1 ";
    CHECK(!attach_export(g, f.item.name, f.item));
    CHECK(encode_compound(f.snapshot->compound, component->data));
    CHECK(attach_export(g, f.item.name, f.item));
    ExportBatch batch;
    CHECK(prepare_export({f.item}, f.options, batch).empty());
    ++f.snapshot->compound.source;
    CHECK(encode_compound(f.snapshot->compound, component->data));
    CHECK(attach_export(g, f.item.name, f.item));
    CHECK(prepare_export({f.item}, f.options, batch).find("12 42") != std::string::npos);
  });

  test("Auto Collider export keeps the doorway and applies a mirrored transform once", [] {
    ExportFixture f;
    f.item.world.m[0] = -1;
    f.item.world.m[12] = 10;
    ExportBatch batch;
    CHECK(prepare_export({f.item}, f.options, batch).empty());
    CHECK(batch.items.size() == 3);
    if (batch.items.size() != 3) return;
    for (int i = 1; i <= 2; ++i) {
      const auto &it = batch.items[i];
      CHECK(it.collider);
      CHECK(it.name == (i == 1 ? "UCX_Door_00" : "UCX_Door_01"));
      const auto b = it.mesh->bounds().transformed(it.world);
      CHECK_NEAR(b.min.x, i == 1 ? 11.5 : 7.5, 1e-5);
      CHECK_NEAR(b.max.x, i == 1 ? 12.5 : 8.5, 1e-5);
    }
    const auto path = fs::join(test_dir(), "ac123_door.obj");
    CHECK(export_file(path, {f.item}, f.options));
    std::string obj;
    CHECK(fs::read_file(path, obj));
    CHECK(obj.find("o UCX_Door_01") != std::string::npos);
  });

  test("Auto Collider export rejects stale owners before replacing the file", [] {
    ExportFixture f;
    f.mesh.positions[0].x = .5f;
    const auto path = fs::join(test_dir(), "ac123_keep.obj");
    CHECK(fs::write_file(path, "keep"));
    std::string error, bytes;
    CHECK(!export_file(path, {f.item}, f.options, &error));
    CHECK(error.find("stale geometry") != std::string::npos);
    CHECK(error.find("12 42") != std::string::npos);
    CHECK(fs::read_file(path, bytes) && bytes == "keep");
    f.options.collider_names = 0;
    CHECK(export_file(path, {f.item}, f.options));
  });

  test("Auto Collider export lists unsupported owners and refuses lossy settings", [] {
    ExportFixture f;
    ExportBatch batch;
    auto reject = [&] { CHECK(!prepare_export({f.item}, f.options, batch).empty()); };
    f.options.apply_modifiers = false;
    reject();
    f.options.apply_modifiers = true;
    f.snapshot->dependencies = "edited";
    reject();
    f.snapshot->dependencies.clear();
    auto &p = f.snapshot->compound.parts.back();
    p.trigger = true;
    ExportFixture g;
    g.snapshot->compound.owner = 9;
    g.snapshot->name = g.item.name = "Second";
    g.snapshot->compound.parts.front().layer = 1;
    auto errors = prepare_export({f.item, g.item}, f.options, batch);
    CHECK(errors.find("Owner 7") != std::string::npos && errors.find("Owner 9") != std::string::npos);
    CHECK(batch.items.empty());
    p.trigger = false;
    p.material = "Ice";
    reject();
    p.material.clear();
    p.mask = 0;
    reject();
    p.mask.reset();
    f.item.world.m[4] = .2f;
    reject();
    f.item.world = Mat4();
    f.options.format = int(ExportFormat::PLY);
    reject();
    f.options.format = int(ExportFormat::OBJ);
    ExportItem extra;
    extra.mesh = &f.mesh;
    extra.name = "UCX Door 00";
    CHECK(!prepare_export({f.item, extra}, f.options, batch).empty());
    f.options.collider_names = 1;
    f.item.name = f.snapshot->name = "Door_Collider";
    reject();
    f.item.name = f.snapshot->name = "Door";
    CHECK(prepare_export({f.item}, f.options, batch).empty());
    f.mesh.shape_keys.emplace_back();
    reject();
    f.mesh.shape_keys.clear();
    f.mesh.face_offsets = {0};
    reject();
  });

  test("Auto Collider export checks decoded sphere, rotated capsule and hull bounds", [] {
    ExportFixture f;
    auto &parts = f.snapshot->compound.parts;
    parts[0].shape = Shape::Sphere;
    parts[0].radius = .25f;
    parts[1].shape = Shape::Capsule;
    parts[1].height = 2;
    parts[1].radius = .3f;
    parts[1].rotation = Quat::axis_angle({0,0,1}, 1.5707963f);
    ac123::Part hull;
    hull.id = 34;
    hull.shape = Shape::Hull;
    hull.hull.vertices = {{0,0,0},{1,0,0},{0,1,0},{0,0,1}};
    hull.hull.triangles = {{0,2,1},{0,1,3},{0,3,2},{1,2,3}};
    parts.push_back(hull);
    f.options.collider_names = 3;
    ExportBatch batch;
    CHECK(prepare_export({f.item}, f.options, batch).empty());
    CHECK(batch.items.size() == 4);
    for (const auto &p : parts) {
      auto changed = p;
      changed.center.z += .01f;
      CHECK(!export_bounds_match(p, changed, Mat4()));
    }
    auto upright = parts[1];
    upright.rotation = {};
    CHECK(!export_bounds_match(parts[1], upright, Mat4()));
  });
}
