// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/decal_attachment.h"
#include "../src/scene/decal_state.h"

namespace {
Mesh shoulder() {
  Mesh m;
  m.positions = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
  const uint32_t corners[] = {0, 1, 2};
  const Vec2 uv[] = {{0, 0}, {1, 0}, {.5f, 1}};
  m.add_face(corners, 3, uv);
  return m;
}

void check_pose(const Mat4 &a, const Mat4 &b) {
  for (int i = 0; i < 16; ++i) CHECK_NEAR(a.m[i], b.m[i], 1e-5f);
}

void pose_test() {
  auto m = shoulder();
  const auto rest = m.positions;
  const Mat4 authored = Mat4::translate({.1f, -.2f, .01f});
  Mat4 pose = authored;
  std::string anchor, warning;
  decal::Target target{&m, {}, 10};
  CHECK(decal::attach(target, pose, anchor, warning));
  CHECK(!anchor.empty() && warning.empty());
  const auto recorded = anchor;
  Mat4 halfway;
  for (int frame : {0, 1, 2, 1, 0}) {
    const Mat4 skin = Mat4::translate({.15f * frame, .03f, .1f}) *
                      Mat4::rotate(Quat::axis_angle({1, 0, 0}, .7f * frame));
    for (size_t i = 0; i < rest.size(); ++i) m.positions[i] = skin.point(rest[i]);
    m.touch();
    pose = authored;
    CHECK(decal::attach(target, pose, anchor, warning));
    check_pose(pose, skin * authored);
    if (frame == 1) halfway = pose;
  }
  target.world = Mat4::translate({3, -2, 1}) * Mat4::scale({-2, 1, .5f});
  pose = authored;
  CHECK(decal::attach(target, pose, anchor, warning));
  check_pose(pose, target.world * Mat4::translate({0, .03f, .1f}) * authored);
  // Replaying the stored anchor from the same pose must reproduce the same mark.
  target.world = {};
  const Mat4 skin = Mat4::translate({.15f, .03f, .1f}) * Mat4::rotate(Quat::axis_angle({1, 0, 0}, .7f));
  for (size_t i = 0; i < rest.size(); ++i) m.positions[i] = skin.point(rest[i]);
  m.touch();
  anchor = recorded;
  pose = authored;
  CHECK(decal::attach(target, pose, anchor, warning));
  check_pose(pose, halfway);
}

void cloth_test() {
  Mesh cloth = shoulder();
  // A folded layer can approach the original surface without becoming its owner.
  for (auto p : std::vector<Vec3>(cloth.positions)) {
    p.z -= .04f;
    cloth.positions.push_back(p);
  }
  cloth.add_face({3, 4, 5});
  cloth.touch();
  decal::Target target{&cloth, {}, 3};
  std::string anchor, warning;
  Mat4 pose;
  CHECK(decal::attach(target, pose, anchor, warning));
  cloth.positions[2].z = .4f;
  cloth.touch();
  pose = {};
  CHECK(decal::attach(target, pose, anchor, warning));
  CHECK_NEAR(pose.translation().z, .2f, 1e-5f);
  CHECK_NEAR(pose.column(2).y, -.196116f, 1e-5f);
  decal::Projector projector;
  projector.world = pose;
  projector.mode = 1;
  projector.width = projector.height = .25f;
  auto result = decal::project(projector, {target});
  CHECK(result.size() == 1);
  if (result.empty()) return;
  for (auto point : result[0].mesh.positions) CHECK(point.z > .1f);
  // A hidden triangle cannot send the mark onto the lower layer.
  cloth.set_face_hidden(0, true);
  pose = {};
  CHECK(!decal::attach(target, pose, anchor, warning));
  CHECK(!warning.empty());
}

void reconstruction_test() {
  auto m = shoulder();
  decal::Target target{&m, {}, 9};
  Mat4 authored = Mat4::translate({.12f, -.26f, 0});
  Mat4 pose = authored;
  std::string anchor, warning;
  CHECK(decal::attach(target, pose, anchor, warning));
  m = meshops::subdivide_simple(m);
  pose = authored;
  CHECK(decal::attach(target, pose, anchor, warning));
  check_pose(pose, authored);
  const auto saved = anchor;
  Mesh duplicate = shoulder();
  for (auto p : std::vector<Vec3>(duplicate.positions)) duplicate.positions.push_back(p);
  duplicate.add_face({3, 4, 5});
  duplicate.touch();
  target.mesh = &duplicate;
  pose = authored;
  CHECK(!decal::attach(target, pose, anchor, warning));
  CHECK(!warning.empty() && anchor == saved);
  check_pose(pose, authored);
  target.mesh = &m;
  target.id = 12;
  CHECK(!decal::attach(target, pose, anchor, warning));
  CHECK(anchor == saved);
  target.id = 9;
  anchor = "v1 9 damaged";
  CHECK(!decal::attach(target, pose, anchor, warning));
  anchor.clear();
  m.corner_verts[0] = UINT32_MAX;
  CHECK(!decal::attach(target, pose, anchor, warning));
}

void rock_test() {
  auto rock = primitives::uv_sphere(1, 32, 16);
  auto &m = *rock;
  const Mat4 authored = Mat4::translate({0, 1, 0}) *
                        Mat4::rotate(Quat::axis_angle({1, 0, 0}, -kPi * .5f));
  decal::Target target{&m, {}, 17};
  std::string anchor, warning;
  Mat4 pose = authored;
  CHECK(decal::attach(target, pose, anchor, warning));
  for (auto &p : m.positions) p *= 1 + .08f * p.y * p.y;
  m.touch();
  pose = authored;
  CHECK(decal::attach(target, pose, anchor, warning));
  CHECK_NEAR(pose.translation().y, 1.08f, 1e-4f);
  decal::Projector projector;
  projector.world = pose;
  projector.width = projector.height = .4f;
  projector.mode = 1;
  const auto patches = decal::project(projector, {target});
  CHECK(patches.size() == 1);
  if (patches.empty()) return;
  const auto &mesh = patches[0].mesh;
  CHECK(mesh.has_uvs());
  for (auto uv : mesh.uvs) CHECK(finite_bits(uv.x) && finite_bits(uv.y));
}
void editor_test() {
  Editor ed;
  ed.init_headless(800, 600);
  ed.clear_selection_for_test();
  ed.scene().clear();
  auto *host = ed.scene().create("Sleeve");
  auto m = std::make_shared<Mesh>(shoulder());
  std::swap(m->corner_verts[1], m->corner_verts[2]);
  m->shape_keys.push_back({"Lift", std::vector<Vec3>(m->vert_count(), {.35f, .1f, 0})});
  m->touch();
  host->add<MeshFilter>()->mesh = m;
  auto *renderer = host->add<MeshRenderer>();
  renderer->materials = {make_material("Fabric", {.2f, .3f, .4f})};
  ed.select_object(host->id);
  ed.volume_commit("Create a sleeve");
  const std::string image = "Assets/Textures/Shoulder.png";
  const auto path = resolve_asset_path(image);
  fs::make_dirs(fs::parent(path));
  const uint32_t mark[] = {0xffff0000, 0x00000000, 0xff008080, 0xff0000ff};
  CHECK(write_png(path, mark, 2, 2, 2, true));
  ed.command("decal add Assets/Textures/Shoulder.png");
  auto *g = ed.active_object_for_test();
  CHECK(g && g->get<SurfaceDecal>() && g->mesh_filter() && g->mesh_filter()->mesh);
  if (!g || !g->get<SurfaceDecal>() || !g->mesh_filter() || !g->mesh_filter()->mesh) return;
  const auto id = g->id;
  const auto start = g->mesh_filter()->mesh;
  const auto center = g->world_matrix().point(start->bounds().center());
  ed.command("decal freeze");
  renderer->set_shape_weight("Lift", 1);
  ed.volume_commit("Raise the arm");
  ed.command("save ShoulderFrozen");
  CHECK(g->mesh_filter()->mesh == start);
  ed.command("decal auto");
  ed.command("save ShoulderTracking");
  auto current = g->mesh_filter()->mesh;
  CHECK(current && current != start && !g->get<SurfaceDecal>()->anchor.empty());
  if (!current) return;
  // Mesh positions are stored in projector space. The front placement rotates X into -X.
  const Vec3 moved = g->world_matrix().point(current->bounds().center());
  CHECK_NEAR(moved.x - center.x, .35f, 1e-4f);
  CHECK_NEAR(moved.y - center.y, .1f, 1e-4f);
  const auto anchor = g->get<SurfaceDecal>()->anchor;
  Scene loaded;
  std::string error;
  CHECK(load_scene(ed.scene().path, loaded, error));
  auto *saved = loaded.find(id);
  CHECK(saved && saved->get<SurfaceDecal>() && saved->get<SurfaceDecal>()->anchor == anchor);
  CHECK(loaded.object_count() == 2);
  ed.command("undo");
  ed.step_frame_headless();
  auto *undone = ed.scene().find(id);
  CHECK(undone && undone->get<SurfaceDecal>() && undone->get<SurfaceDecal>()->frozen);
  CHECK(ed.scene().object_count() == 2);
}

}  // namespace

void run_decal_attachment_tests() {
  test("1643 Freeze holds a sleeve decal while automatic tracking follows the shape and survives reload", editor_test);
  test("1643 A shoulder marking follows the same skin points while scrubbing poses", pose_test);
  test("1643 A folded sheet keeps the mark on its original face and respects hiding", cloth_test);
  test("1643 Subdivision preserves the image direction and ambiguous sheets pause reconstruction", reconstruction_test);
  test("1643 A sculpted pole stays attached with finite UVs across the seam", rock_test);
}
