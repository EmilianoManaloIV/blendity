// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"

#include <limits>

namespace {
MeshPtr sample_triangle() {
  auto m = std::make_shared<Mesh>();
  m->positions = {{0,0,0},{1,0,0},{0,1,0}};
  m->face_offsets = {0,3};
  m->corner_verts = {0,1,2};
  m->uvs = {{0,0},{1,0},{0,1}};
  m->custom_normals = {normalize({1,2,3}),{0,0,1},{}};
  m->shape_keys.push_back({"Raised",{{},{},{0,0,1}}});
  m->color_attributes.push_back({"Seam", ColorAttribute::Domain::Corner,
                                  {{1,0,0,1},{0,1,0,1},{0,0,1,1}}, m->corner_verts});
  return m;
}
}  // namespace

void run_shared_object_edits_tests() {
  test("0995: a mirrored uneven scale preserves custom shading, shape offsets and corner seams on a shared mesh", [] {
    const auto source = sample_triangle();
    const auto original = source->version;
    const auto turn = Quat::euler({30,50,10});
    for (const Vec3 scale : {Vec3(-2,3,0.5f), Vec3(-2,-3,0.5f), Vec3(2,3,0.5f)}) {
      auto copy = source;
      const Mat4 rs = Mat4::trs({},turn,scale);
      const Mat4 normal = rs.inverse().transposed();
      CHECK(meshops::apply_rotation_scale(copy,turn,scale));
      CHECK(copy != source && copy->version != original);
      CHECK(source->version == original && source->corner_verts.front() == 0);
      CHECK(source->positions[1] == Vec3(1,0,0) && source->shape_keys[0].delta[2] == Vec3(0,0,1));
      CHECK(length(copy->custom_normals[0] - normalize(normal.dir(source->custom_normals[0]))) < 1e-5f);
      CHECK(dot(copy->face_normal(0),copy->custom_normals[1]) > 0.9999f);
      CHECK(copy->custom_normals[2] == Vec3());
      CHECK(length(copy->shape_keys[0].delta[2] - rs.dir({0,0,1})) < 1e-5f);
      const auto &colors = copy->color_attributes.front();
      CHECK(colors.corners == copy->corner_verts);
      for (size_t i = 0; i < 3; ++i) {
        const auto v = copy->corner_verts[i];
        CHECK(length(copy->uvs[i] - source->uvs[v]) < 1e-6f);
        CHECK(colors.rgba[i].xyz() == source->color_attributes.front().rgba[v].xyz());
      }
    }
    auto refused = source;
    for (float axis : {0.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
      CHECK(!meshops::apply_rotation_scale(refused,turn,{1,axis,1}));
      CHECK(refused == source && source->version == original);
    }
  });

  test("0995: Reset XForm rejects a flattened duplicate and preserves normals through Undo and reload", [] {
    Editor ed;
    ed.init_headless(800,600);
    auto *origin = ed.scene().create("Source");
    const auto first = origin->id;
    origin->add<MeshFilter>()->mesh = sample_triangle();
    origin->add<MeshRenderer>()->materials = {make_material("Shared",{1,0,0})};
    ed.select_for_test(first,false);
    ed.commit_change("Create source");
    ed.step_frame_headless();
    ed.command("duplicate");
    ed.step_frame_headless();
    auto *copy = ed.selected_object();
    CHECK(copy && copy->id != first);
    if (!copy || copy->id == first) return;
    const auto second = copy->id;
    auto base = origin->mesh_filter()->mesh;
    CHECK(copy->mesh_filter()->mesh == base);
    copy->set_local_scale({2,0,3});  // A saved Transform can be singular even though the Console rejects it.
    ed.commit_change("Flatten copy");
    ed.step_frame_headless();
    const auto depth = ed.undo_depth_for_test();
    ed.command("meshop apply_transform");
    ed.step_frame_headless();
    CHECK(copy->mesh_filter()->mesh == base && copy->local().scale == Vec3(2,0,3));
    CHECK(ed.undo_depth_for_test() == depth);
    copy->set_local_scale({-2,3,0.5f});
    copy->set_local_euler({10,50,20});
    ed.commit_change("Mirror copy");
    ed.step_frame_headless();
    const Mat4 world = copy->world_matrix();
    const auto expected = normalize(world.inverse().transposed().dir(base->custom_normals.front()));
    ed.command("meshop apply_transform");
    ed.step_frame_headless();
    auto verify = [&](Scene &scene, bool applied) {
      auto *a = scene.find(first), *b = scene.find(second);
      CHECK(a && b && a->mesh_filter() && b->mesh_filter());
      if (!a || !b || !a->mesh_filter() || !b->mesh_filter()) return;
      const auto ma = a->mesh_filter()->mesh, mb = b->mesh_filter()->mesh;
      CHECK(ma && mb && ma->custom_normals_fit() && mb->custom_normals_fit());
      if (!ma || !mb || !ma->custom_normals_fit() || !mb->custom_normals_fit()) return;
      CHECK((ma != mb) == applied);
      CHECK(length(ma->custom_normals[0] - normalize({1,2,3})) < 1e-5f);
      CHECK(length(normalize(b->world_matrix().inverse().transposed().dir(mb->custom_normals[0])) - expected) < 1e-5f);
      CHECK(mb->shape_keys.size() == 1 && mb->shape_keys[0].delta.size() == 3);
      if (mb->shape_keys.size() == 1 && mb->shape_keys[0].delta.size() == 3)
        CHECK(length(b->world_matrix().dir(mb->shape_keys[0].delta[2]) - world.dir({0,0,1})) < 1e-5f);
      CHECK(b->local().scale == (applied ? Vec3(1) : Vec3(-2,3,0.5f)));
      CHECK(length(b->world_matrix().point(mb->positions[1]) - world.point({1,0,0})) < 1e-5f);
    };
    verify(ed.scene(),true);
    ed.command("undo");
    verify(ed.scene(),false);
    ed.command("redo");
    verify(ed.scene(),true);
    Scene restored;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()),restored,error));
    verify(restored,true);
  });

  test("0995: Edit Mode detaches only the resized duplicate and undo restores its shared base", [] {
    Editor ed;
    ed.init_headless(800,600);
    ed.command("create Cube");
    ed.step_frame_headless();
    auto *original = ed.selected_object();
    CHECK(original && original->mesh_filter());
    if (!original || !original->mesh_filter()) return;
    const auto id = original->id;
    const auto before = original->mesh_filter()->mesh;
    const auto positions = before->positions;
    ed.command("duplicate");
    ed.step_frame_headless();
    auto *copy = ed.selected_object();
    CHECK(copy && copy->id != id && copy->mesh_filter()->mesh == before);
    if (!copy || copy->id == id) return;
    const auto other = copy->id;
    ed.command("edit vertex all");
    ed.step_frame_headless();
    ed.command("editop dimensions 3 - - local");
    ed.step_frame_headless();
    CHECK(original->mesh_filter()->mesh == before && before->positions == positions);
    CHECK(copy->mesh_filter()->mesh != before && copy->mesh_filter()->mesh->positions != positions);
    ed.command("undo");
    auto *a = ed.scene().find(id), *b = ed.scene().find(other);
    CHECK(a && b && a->mesh_filter()->mesh == b->mesh_filter()->mesh && a->mesh_filter()->mesh->positions == positions);
  });

  test("0995: editing and applying a duplicate's modifier keeps the source stack and shared material slots independent", [] {
    Editor ed;
    ed.init_headless(800,600);
    auto *a = ed.scene().create("Stack");
    const auto source = a->id;
    a->add<MeshFilter>()->mesh = primitives::cube();
    auto paint = make_material("Paint",{0.2f,0.4f,0.6f});
    a->add<MeshRenderer>()->materials = {paint,paint};
    a->add<TriangulateModifier>()->min_vertices = 5;
    ed.select_for_test(source,false);
    ed.commit_change("Shared stack");
    ed.step_frame_headless();
    ed.command("duplicate");
    ed.step_frame_headless();
    auto *b = ed.selected_object();
    CHECK(b && b->id != source && b->get<TriangulateModifier>());
    if (!b || !b->get<TriangulateModifier>()) return;
    const auto target = b->id;
    CHECK(b->mesh_filter()->mesh == a->mesh_filter()->mesh);
    CHECK(a->get<TriangulateModifier>() != b->get<TriangulateModifier>());
    b->get<TriangulateModifier>()->min_vertices = 4;
    ed.commit_change("Triangulate copied quads");
    ed.step_frame_headless();
    ed.command("material Metal");
    ed.step_frame_headless();
    auto verify = [&](Scene &scene, bool applied) {
      auto *original = scene.find(source), *edited = scene.find(target);
      CHECK(original && edited);
      if (!original || !edited) return;
      const auto *stack = original->get<TriangulateModifier>();
      CHECK(stack && stack->min_vertices == 5);
      CHECK((edited->get<TriangulateModifier>() == nullptr) == applied);
      const auto m = original->mesh_filter()->mesh, n = edited->mesh_filter()->mesh;
      CHECK(m->face_count() == 6 && n->face_count() == (applied ? 12u : 6u));
      CHECK((m != n) == applied);
      const GameObject::EvaluateNowScope now;
      CHECK(original->evaluated_mesh()->face_count() == 6);
      CHECK(edited->evaluated_mesh()->face_count() == 12);
      const auto &left = original->get<MeshRenderer>()->materials;
      const auto &right = edited->get<MeshRenderer>()->materials;
      CHECK(left.size() == 2 && right.size() == 2);
      if (left.size() != 2 || right.size() != 2) return;
      CHECK(left[0] && left[0] == left[1] && left[0] == right[1]);
      CHECK(right[0] && right[0] != left[0]);
    };
    verify(ed.scene(),false);
    ed.command("applymods");
    ed.step_frame_headless();
    verify(ed.scene(),true);
    ed.command("undo");
    verify(ed.scene(),false);
    ed.command("redo");
    verify(ed.scene(),true);
    Scene restored;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()),restored,error));
    verify(restored,true);
  });
}
