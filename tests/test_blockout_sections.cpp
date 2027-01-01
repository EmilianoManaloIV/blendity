// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/blockout_repair.h"
#include "../src/scene/material.h"
#include "../src/scene/blockout_extract.h"
#include "../src/scene/blockout_pair.h"
#include <algorithm>
#include "../src/scene/blockout_piece_stack.h"
#include "../src/scene/blockout_sections.h"
#include "../src/scene/blockout_selection.h"
#include "../src/scene/raycast.h"
#include "../src/scene/colliders.h"
#include "../src/scene/link_update.h"

namespace {

GameObject *section_root(Scene &scene, const char *name, GameObject *parent = nullptr) {
  auto *g = scene.create(name, parent);
  g->add<Blockout>()->cell = .08f;
  g->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  g->add<MeshRenderer>();
  return g;
}

GameObject *wall(Scene &scene, GameObject *owner) {
  auto *g = scene.create("Wall", owner);
  g->add<BlockoutPiece>()->size = {4,3,.4f};
  return g;
}

GameObject *hole(Scene &scene, GameObject *owner) {
  auto *g = scene.create("Door", owner);
  auto *p = g->add<BlockoutPiece>();
  p->opening = 1;
  p->depth = 2;
  g->set_local_position({0,-1.5f,0});
  return g;
}

bool hit_wall(Scene &scene, GameObject &host, float x, float z) {
  SceneHit hit;
  return scene_raycast(scene, {x,-.4f,z-.3f}, {0,0,1}, .6f, hit, [&](const GameObject &g) { return &g != &host; });
}

// Compare the complete polygon multiset including winding, UVs and material.
// Splitting may renumber vertices and change the order of faces.
using SurfaceRows = std::vector<std::vector<float>>;
SurfaceRows surface_rows(const std::vector<GameObject *> &objects) {
  SurfaceRows rows;
  for (const auto *g : objects) {
    if (!g || !g->active_in_hierarchy() || !g->mesh_filter() || !g->mesh_filter()->mesh) continue;
    const auto &m = *g->mesh_filter()->mesh;
    for (size_t i = 0; i < m.face_count(); ++i) {
      std::vector<float> row{float(m.material_of(i)), m.has_uvs() ? 1.f : 0.f};
      for (size_t k = m.face_offsets[i]; k < m.face_offsets[i+1]; ++k) {
        auto v = g->world_matrix().point(m.positions[m.corner_verts[k]]);
        row.insert(row.end(), {v.x, v.y, v.z});
        if (m.has_uvs()) row.insert(row.end(), {m.uvs[k].x, m.uvs[k].y});
      }
      rows.push_back(std::move(row));
    }
  }
  std::sort(rows.begin(), rows.end());
  return rows;
}

bool click_section(Editor &ed, const std::string &key) {
  Recti r;
  for (int i = 0; i < 4 && !ed.button_rect_for_test(key, r); ++i) ed.step_frame_headless();
  if (!ed.button_rect_for_test(key, r)) return false;
  platform::Event e;
  e.x = r.x + r.w / 2;
  e.y = r.y + r.h / 2;
  for (auto type : {platform::EventType::MouseMove,platform::EventType::MouseDown,platform::EventType::MouseUp}) {
    e.type = type;
    ed.step_frame_headless({e});
  }
  ed.step_frame_headless();
  return true;
}

}  // namespace

void tests_blockout_sections() {
  test("A joined mesh collider evaluates its two-copy Array once through edits and reopening", [] {
    Scene scene;
    auto *a = section_root(scene,"Array");
    auto *b = section_root(scene,"Other");
    b->set_local_position({20,0,0});
    auto *part = wall(scene,a);
    wall(scene,b);
    auto *array = a->add<ArrayModifier>();
    array->count = 2;
    array->relative_offset = Vec3(0);
    array->constant_offset = Vec3(5,0,0);
    a->add<ColliderComponent>()->shape = int(ColliderShape::Mesh);
    std::string error;
    CHECK(rebuild_blockout_preview(*a,error));
    auto *joined = join_editable_sections(scene,{a->id,b->id},"Joined",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined || !error.empty()) return;
    auto check = [](GameObject &section, float half_width) {
      const auto *mesh = section.evaluated_mesh();
      CHECK(mesh && section.mesh_filter() && section.mesh_filter()->mesh && !section.mesh_renderer());
      if (!mesh || !section.mesh_filter() || !section.mesh_filter()->mesh) return;
      CHECK(mesh->face_count() == 2 * section.mesh_filter()->mesh->face_count());
      CHECK_NEAR(mesh->bounds().min.x,-half_width,.0001f);
      CHECK_NEAR(mesh->bounds().max.x,5.f+half_width,.0001f);
    };
    check(*a,2);
    part->get<BlockoutPiece>()->size.x = 6;
    CHECK(rebuild_blockout_preview(*joined,error));
    check(*a,3);
    CHECK(rebuild_blockout_preview(*joined,error));
    check(*a,3);
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(scene,true),reopened,error));
    auto *saved = reopened.find(a->id);
    auto *root = reopened.find(joined->id);
    CHECK(saved && root);
    if (!saved || !root) return;
    check(*saved,3);
    CHECK(rebuild_blockout_preview(*root,error));
    check(*saved,3);
    reopened.find(part->id)->get<BlockoutPiece>()->size.x = 4;
    CHECK(rebuild_blockout_preview(*root,error));
    check(*saved,2);
  });

  test("Repeating a join with a whole-object mesh or convex collider offers Compound before moving anything", [] {
    Scene scene;
    auto *a = section_root(scene,"A");
    auto *b = section_root(scene,"B");
    auto *c = section_root(scene,"C");
    b->set_local_position({8,0,0});
    c->set_local_position({16,0,0});
    for (auto *g : {a,b,c}) wall(scene,g);
    std::string error;
    auto *joined = join_editable_sections(scene,{a->id,b->id},"Joined",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined || !error.empty()) return;
    auto *collider = joined->add<ColliderComponent>();
    for (auto shape : {ColliderShape::Mesh,ColliderShape::Convex}) {
      collider->shape = int(shape);
      const auto before = save_scene_text(scene,true);
      error.clear();
      CHECK(!join_editable_sections(scene,{c->id,joined->id},"Again",error));
      CHECK(error.find("Compound") != std::string::npos && error.find("collider") != std::string::npos);
      CHECK(save_scene_text(scene,true) == before);
    }
  });

  test("Volume Center weights distant closed cubes by occupied volume", [] {
    Scene scene;
    auto *a = section_root(scene,"Small");
    auto *b = section_root(scene,"Large");
    b->set_local_position({300,300,300});
    wall(scene,a)->get<BlockoutPiece>()->size = Vec3(1);
    wall(scene,b)->get<BlockoutPiece>()->size = Vec3(2);
    std::string error, notice;
    auto *joined = join_editable_sections(scene,{a->id,b->id},"Joined",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined || !error.empty()) return;
    CHECK(center_blockout_join(*joined,true,notice,error));
    CHECK(notice.empty() && error.empty());
    // The large cube contributes eight of the nine cubic metres.
    CHECK(length(joined->world_position() - Vec3(300.f * 8 / 9)) < .001f);
    CHECK(a->world_position() == Vec3(0) && b->world_position() == Vec3(300));
  });

  test("Ctrl+J keeps both walls' mesh colliders in their original world positions", [] {
    Editor ed;
    ed.init_headless(1280,840);
    auto *a = section_root(ed.scene(),"West");
    auto *b = section_root(ed.scene(),"East");
    b->set_local_position({8,2,3});
    const auto west = a->id, east = b->id;
    std::string error;
    for (auto *root : {a,b}) {
      wall(ed.scene(),root);
      CHECK(rebuild_blockout_preview(*root,error));
      root->add<ColliderComponent>()->shape = int(ColliderShape::Mesh);
    }
    // Play derives the mesh collider's bounds from its owner's evaluated surface.
    auto collision_bounds = [&] {
      AABB bounds;
      ed.scene().for_each([&](GameObject &g) {
        const auto *c = g.get<ColliderComponent>();
        if (!c || !c->enabled || c->shape != int(ColliderShape::Mesh) ||
            !g.active_in_hierarchy() || blockout_uses_as_piece(g)) return;
        const auto *mesh = g.evaluated_mesh();
        if (!mesh || !mesh->face_count()) return;
        const auto box = mesh->bounds().transformed(g.world_matrix());
        bounds.add(box.min);
        bounds.add(box.max);
      });
      return bounds;
    };
    ed.mark_changed_for_test("Two walls with mesh colliders");
    ed.select_object(a->id);
    ed.select_object_add(b->id);
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 3; ++i) ed.step_frame_headless();
    const auto before = collision_bounds();
    CHECK(before.valid());
    platform::Event key{};
    key.key = platform::KEY_J;
    key.mods = platform::MOD_CTRL;
    key.x = key.y = 500;
    key.type = platform::EventType::KeyDown;
    ed.step_frame_headless({key});
    key.type = platform::EventType::KeyUp;
    ed.step_frame_headless({key});
    CHECK(click_section(ed,"Apply Join Blockouts"));
    const auto after = collision_bounds();
    CHECK(after.valid());
    if (before.valid() && after.valid()) {
      CHECK(length(after.min - before.min) < .0001f);
      CHECK(length(after.max - before.max) < .0001f);
    }
    auto *section = ed.scene().find(east);
    CHECK(section && !section->mesh_renderer() && section->mesh_filter());
    if (!section || !section->mesh_filter() || section->children.empty()) return;
    auto *piece = section->children.front();
    auto *root = blockout_of_piece(*piece);
    if (!root || !piece->get<BlockoutPiece>()) return;
    const auto joined = root->id, wall_id = piece->id;
    piece->get<BlockoutPiece>()->size.x = 8;
    ed.mark_changed_for_test("Widen the east wall");
    ed.command("blockout wait");
    CHECK_NEAR(collision_bounds().max.x,12.f,.0001f);
    CHECK_NEAR(ed.scene().find(west)->evaluated_mesh()->bounds().max.x,2.f,.0001f);
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(ed.scene(),true),reopened,error));
    auto *saved = reopened.find(east);
    CHECK(saved && !saved->mesh_renderer() && saved->evaluated_mesh());
    if (!saved || !saved->evaluated_mesh()) return;
    CHECK_NEAR(saved->evaluated_mesh()->bounds().max.x,4.f,.0001f);
    reopened.find(wall_id)->get<BlockoutPiece>()->size.x = 10;
    CHECK(rebuild_blockout_preview(*reopened.find(joined),error));
    CHECK_NEAR(saved->evaluated_mesh()->bounds().max.x,5.f,.0001f);
    reopened.find(wall_id)->active = false;
    CHECK(rebuild_blockout_preview(*reopened.find(joined),error));
    CHECK(!saved->evaluated_mesh() || !saved->evaluated_mesh()->face_count());
  });

  test("A centered join keeps mirrored nested sections, cuts and unrelated siblings in world space", [] {
    Scene scene;
    auto *floor = scene.create("Floor");
    floor->set_local_position({10,4,-3});
    floor->set_local_scale({-2,3,.5f});
    auto *sibling = scene.create("Unrelated", floor);
    sibling->set_local_position({2,8,7});
    auto *a = section_root(scene,"A",floor);
    auto *folder = scene.create("Folder",floor);
    auto *b = section_root(scene,"B",folder);
    folder->set_local_position({6,2,4});
    auto *first = wall(scene,a);
    auto *second = wall(scene,b);
    auto *door = hole(scene,a);
    const Vec3 before = second->world_position();
    const Vec3 opening = door->world_position();
    const Vec3 unrelated = sibling->world_position();
    std::string error, notice;
    auto *joined = join_editable_sections(scene,{a->id,b->id},"Joined",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined || !error.empty()) return;
    const auto surface = surface_rows({joined});
    AABB bounds;
    for (auto index : joined->mesh_filter()->mesh->corner_verts)
      bounds.add(joined->world_matrix().point(joined->mesh_filter()->mesh->positions[index]));
    CHECK(center_blockout_join(*joined,false,notice,error));
    CHECK(length(joined->world_position() - bounds.center()) < .0001f);
    CHECK(second->world_position() == before && door->world_position() == opening);
    CHECK(sibling->world_position() == unrelated && sibling->parent == floor);
    CHECK(blockout_of_piece(*first) == joined && blockout_of_piece(*second) == joined);
    CHECK(rebuild_blockout_preview(*joined,error));
    const auto after = surface_rows({joined});
    CHECK(after.size() == surface.size());
    for (size_t i = 0; i < std::min(after.size(),surface.size()); ++i) {
      CHECK(after[i].size() == surface[i].size());
      for (size_t j = 0; j < std::min(after[i].size(),surface[i].size()); ++j)
        CHECK_NEAR(after[i][j],surface[i][j],.0001f);
    }
    auto *c = section_root(scene,"Another",floor);
    wall(scene,c)->set_local_position({12,0,0});
    auto *again = join_editable_sections(scene,{joined->id,c->id},"Again",error);
    CHECK(again && rebuild_blockout_preview(*again,error));
    if (!again || !error.empty()) return;
    CHECK(center_blockout_join(*again,false,notice,error));
    CHECK(length(second->world_position() - before) < .0001f);
    CHECK(length(door->world_position() - opening) < .0001f);
  });

  test("Open surfaces explain the bounding box fallback and singular parents refuse a join", [] {
    Scene scene;
    auto *parent = scene.create("Floor");
    auto *a = section_root(scene,"A",parent);
    auto *b = section_root(scene,"B",parent);
    wall(scene,a);
    wall(scene,b);
    b->set_local_position({8,0,0});
    std::string error, notice;
    parent->set_local_scale({1,0,1});
    CHECK(!join_editable_sections(scene,{a->id,b->id},"Invalid",error));
    CHECK(a->parent == parent && b->parent == parent && a->get<Blockout>() && b->get<Blockout>());
    parent->set_local_scale({1,1,1});
    error.clear();
    CHECK(rebuild_blockout_preview(*a,error));
    auto &open = *a->mesh_filter()->mesh;
    std::vector<uint8_t> remove(open.face_count(),0);
    if (remove.empty()) return;
    remove.front() = 1;
    meshops::delete_faces(open,remove);
    auto *joined = join_editable_sections(scene,{a->id,b->id},"Joined",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined || !error.empty()) return;
    CHECK(center_blockout_join(*joined,true,notice,error));
    CHECK(notice.find("Open") != std::string::npos && notice.find("Bounding Box Center") != std::string::npos);
    CHECK(length(joined->world_position() - Vec3(4,0,0)) < .001f);
  });

  test("Editable join retains the original opening and permits automatic and manual section cuts", [] {
    Scene scene;
    auto *a = section_root(scene, "East");
    auto *b = section_root(scene, "West");
    auto *c = section_root(scene, "Downstairs");
    b->set_local_position({0,0,.6f});
    c->set_local_position({0,0,4});
    auto *left = wall(scene, a);
    auto *right = wall(scene, b);
    wall(scene,c);
    auto *cut = hole(scene, a);
    auto *part = cut->get<BlockoutPiece>();
    std::string error;
    auto *joined = join_editable_sections(scene, {a->id,b->id,c->id}, "Joined", error);
    CHECK(joined && error.empty());
    if (!joined) return;
    CHECK(!a->mesh_filter() && !b->mesh_filter() && !c->mesh_filter());
    CHECK(blockout_of_piece(*left) == joined && blockout_of_piece(*right) == joined);
    CHECK(rebuild_blockout_preview(*joined,error));
    CHECK(!hit_wall(scene,*joined,.05f,0));
    CHECK(hit_wall(scene,*joined,.05f,.6f));
    auto targets = blockout_cut_targets(*cut);
    CHECK(targets.size() == 3 && targets[0].current && targets[0].touching && targets[1].touching && !targets[2].touching);
    part->cut_sections = "auto";
    CHECK(rebuild_blockout_preview(*joined,error));
    CHECK(!hit_wall(scene,*joined,.05f,0) && !hit_wall(scene,*joined,.05f,.6f));
    CHECK(hit_wall(scene,*joined,1.3f,.6f));
    part->cut_sections = b->get<BlockoutSection>()->key;
    CHECK(rebuild_blockout_preview(*joined,error));
    CHECK(hit_wall(scene,*joined,.05f,0) && !hit_wall(scene,*joined,.05f,.6f));
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(scene,true), reopened, error));
    auto *host = reopened.find(joined->id);
    CHECK(host && reopened.find(cut->id) && reopened.find(cut->id)->get<BlockoutPiece>()->cut_sections == part->cut_sections);
    if (host) {
      CHECK(rebuild_blockout_preview(*host,error));
      CHECK(hit_wall(reopened,*host,.05f,0) && !hit_wall(reopened,*host,.05f,.6f));
    }
  });

  test("Editable join retains texture placement under transformed parents", [] {
    Scene scene;
    auto *left = section_root(scene,"A");
    auto *right = section_root(scene,"B");
    left->set_local_position({13,4,8});
    left->set_local_scale({-2,1,1});
    right->set_local_position({22,0,0});
    wall(scene,left);
    wall(scene,right);
    std::string error;
    CHECK(rebuild_blockout_preview(*left,error));
    const auto prior = left->mesh_filter()->mesh;
    auto *result = join_editable_sections(scene,{left->id,right->id},"Both",error);
    CHECK(result && rebuild_blockout_preview(*result,error));
    if (!result) return;
    const auto &after = *result->mesh_filter()->mesh;
    CHECK(!prior->uvs.empty() && prior->uvs.size() <= after.uvs.size());
    if (prior->uvs.size() > after.uvs.size()) return;
    for (size_t f = 0; f < prior->face_count(); ++f) {
      for (size_t c = prior->face_offsets[f]; c < prior->face_offsets[f+1]; ++c) {
        const auto at = left->local_matrix().point(prior->positions[prior->corner_verts[c]]);
        bool matched = false;
        for (size_t d = after.face_offsets[f]; d < after.face_offsets[f+1]; ++d)
          if (length(after.positions[after.corner_verts[d]]-at) < .0001f &&
              length(after.uvs[d]-prior->uvs[c]) < .0001f) matched = true;
        CHECK(matched);
      }
    }
  });

  test("Automatic section discovery includes repeated doors without selecting the gap", [] {
    Scene scene;
    auto *a = section_root(scene, "First wall");
    auto *gap = section_root(scene, "Between doors");
    auto *b = section_root(scene, "Last wall");
    gap->set_local_position({5,0,0});
    b->set_local_position({10,0,0});
    wall(scene,a);
    wall(scene,gap);
    wall(scene,b);
    std::string error;
    auto *joined = join_editable_sections(scene,{a->id,gap->id,b->id},"Hall",error);
    CHECK(joined);
    if (!joined) return;
    auto *door = hole(scene,joined);
    auto *array = door->add<ArrayModifier>();
    array->count = 2;
    array->relative_offset = Vec3(0);
    array->constant_offset = Vec3(10,0,0);
    const auto targets = blockout_cut_targets(*door);
    CHECK(targets.size()==3 && targets[0].touching && !targets[1].touching && targets[2].touching);
    CHECK(rebuild_blockout_preview(*joined,error));
    CHECK(!hit_wall(scene,*joined,.05f,0) && !hit_wall(scene,*joined,10.05f,0));
    CHECK(hit_wall(scene,*joined,5.05f,0));
  });

  test("Joining another room preserves an automatic cut without widening its scope", [] {
    Scene scene;
    auto *a = section_root(scene, "West");
    auto *b = section_root(scene, "East");
    auto *c = section_root(scene, "New");
    b->set_local_position({0,0,.6f});
    c->set_local_position({0,0,-.6f});
    wall(scene,a);
    wall(scene,b);
    wall(scene,c);
    std::string error;
    auto *joined = join_editable_sections(scene,{a->id,b->id},"First",error);
    CHECK(joined);
    if (!joined) return;
    hole(scene,joined);
    CHECK(rebuild_blockout_preview(*joined,error));
    CHECK(!hit_wall(scene,*joined,.05f,0) && !hit_wall(scene,*joined,.05f,.6f));
    auto *result = join_editable_sections(scene,{joined->id,c->id},"Second",error);
    CHECK(result && rebuild_blockout_preview(*result,error));
    if (!result) return;
    CHECK(!hit_wall(scene,*result,.05f,0) && !hit_wall(scene,*result,.05f,.6f));
    CHECK(hit_wall(scene,*result,.05f,-.6f));
  });

  test("Editable join keeps nested curved-room handles, transforms, materials and hidden siblings", [] {
    Scene scene;
    auto *floor = scene.create("Floor");
    floor->set_local_scale({2,1,-3});
    auto *outer = section_root(scene,"Hall",floor);
    outer->set_local_euler({0,27,0});
    wall(scene,outer);
    auto *inner = section_root(scene,"Round",outer);
    inner->set_local_position({3,0,0});
    auto *hidden = wall(scene,outer);
    hidden->active = false;
    auto *g = scene.create("Shell",inner);
    inner->get<Blockout>()->material[kClassWalls] = "Plaster";
    auto *p = g->add<BlockoutPiece>();
    p->shape = 2;
    p->room = true;
    p->radius = 1.5f;
    p->segments = 12;
    p->rings = 6;
    std::vector<BlockoutHandle> before, after;
    blockout_handles(*p,{1,0,0},nullptr,before);
    auto corner = g->world_matrix().point({1,2,3});
    auto plan = prepare_blockout_selection(scene,{outer->id,inner->id},false,false,false);
    CHECK(plan.conflicts.empty() && plan.owners.size()==2);
    std::string error;
    auto *joined = join_editable_sections(scene,plan.owners,"Joined",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined) return;
    CHECK(!hidden->active && hidden->parent == outer && blockout_of_piece(*g) == joined);
    CHECK(g->world_matrix().point({1,2,3}) == corner);
    CHECK(p->material[kClassWalls] == "Plaster" && p->room && p->radius == 1.5f);
    blockout_handles(*p,{1,0,0},nullptr,after);
    CHECK(!before.empty() && before.size()==after.size());
    if (auto *side = blockout_handle_named(after,"radius")) {
      BlockoutPiece original = *p;
      blockout_handle_apply(*p,original,*side,.3f,false,1);
      CHECK(p->radius > original.radius && rebuild_blockout_preview(*joined,error));
    } else CHECK(false);
  });

  test("Joining overlapping rooms keeps the hallway and bathroom open in their original Blockout", [] {
    Editor ed;
    ed.init_headless(1280,840);
    auto *root = section_root(ed.scene(),"Basement");
    auto room = [&](const char *name, Vec3 pos, Vec3 size) {
      auto *g = ed.scene().create(name, root);
      auto *p = g->add<BlockoutPiece>();
      p->room = true; p->wall = .2f; p->size = size;
      g->set_local_position(pos);
      return g->id;
    };
    const auto basement = root->id;
    const auto hall = room("Primary Hallway",{-.875f,-.25f,2.1980228f},{15.25f,2,1.25f});
    const auto small = room("Room (4)",{4.425f,-.25f,3.4480228f},{1.25f,2,1.25f});
    const auto bath = room("Bathroom",{5.2750006f,0,4.823023f},{2.9499998f,2.5f,2.5f});
    ed.mark_changed_for_test("Rooms");
    ed.command("blockout wait");
    std::string error;
    CHECK(rebuild_blockout_preview(*root,error));
    Mesh before(*root->mesh_filter()->mesh);
    auto verify = [&](Scene &scene) {
      auto *host = scene.find(basement);
      CHECK(scene.find(hall)->parent == host);
      CHECK(blockout_of_piece(*scene.find(bath)) == host);
      CHECK(scene.find(small)->parent == scene.find(bath)->parent);
      CHECK(scene.find(small)->parent->parent == host);
      CHECK(rebuild_blockout_preview(*host,error));
      auto &mesh = *host->mesh_filter()->mesh;
      CHECK(mesh.positions == before.positions && mesh.corner_verts == before.corner_verts);
      CHECK(mesh.uvs.size() == before.uvs.size());
      for (size_t k=0;k<std::min(mesh.uvs.size(),before.uvs.size());++k)
        CHECK(mesh.uvs[k].x==before.uvs[k].x && mesh.uvs[k].y==before.uvs[k].y);
      SceneHit hit;
      CHECK(!scene_raycast(scene,{4.425f,0,3.25f},{0,0,1},1.4f,hit,[&](const GameObject &g){return &g!=host;}));
    };
    ed.select_object(bath);
    ed.select_object_add(small);
    ed.record_buttons_for_test(true);
    for (int i=0; i<3; ++i) ed.step_frame_headless();
    platform::Event key;
    key.key=platform::KEY_J; key.mods=platform::MOD_CTRL; key.x=key.y=500;
    key.type=platform::EventType::KeyDown; ed.step_frame_headless({key});
    key.type=platform::EventType::KeyUp; ed.step_frame_headless({key});
    CHECK(click_section(ed,"Apply Join Blockouts"));
    verify(ed.scene());
    ed.command("undo"); ed.step_frame_headless();
    CHECK(ed.scene().find(small)->parent == ed.scene().find(basement));
    ed.command("redo"); ed.step_frame_headless();
    verify(ed.scene());
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(ed.scene(),true),reopened,error));
    verify(reopened);
  });

  test("Ctrl+J defaults to one editable Blockout, supports undo, redo and Cut Sections", [] {
    Editor ed;
    ed.init_headless(1280,840);
    auto *a = section_root(ed.scene(),"West");
    auto *b = section_root(ed.scene(),"East");
    b->set_local_position({0,0,.4f});
    auto left = wall(ed.scene(),a)->id;
    auto right = wall(ed.scene(),b)->id;
    auto door = hole(ed.scene(),a)->id;
    ed.mark_changed_for_test("Two walls");
    ed.select_object(a->id);
    ed.select_object_add(b->id);
    ed.record_buttons_for_test(true);
    for (int i=0; i<3; ++i) ed.step_frame_headless();
    platform::Event key;
    key.key = platform::KEY_J;
    key.mods = platform::MOD_CTRL;
    key.x = key.y = 500;
    key.type = platform::EventType::KeyDown;
    ed.step_frame_headless({key});
    key.type = platform::EventType::KeyUp;
    ed.step_frame_headless({key});
    CHECK(click_section(ed,"Apply Join Blockouts"));
    auto joined = [&] { return blockout_of_piece(*ed.scene().find(left)) == blockout_of_piece(*ed.scene().find(right)); };
    CHECK(joined());
    if (joined()) CHECK(!hit_wall(ed.scene(),*blockout_of_piece(*ed.scene().find(right)),.05f,.4f));
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(!joined());
    ed.command("redo");
    ed.step_frame_headless();
    CHECK(joined());
    if (joined()) CHECK(!hit_wall(ed.scene(),*blockout_of_piece(*ed.scene().find(right)),.05f,.4f));
    ed.select_object(door);
    ed.command("blockout join --sections");
    CHECK(click_section(ed,"Current"));
    CHECK(click_section(ed,"Continue Through Shared Walls"));
    CHECK(click_section(ed,"Apply Cut Sections"));
    CHECK(ed.scene().find(door)->get<BlockoutPiece>()->cut_sections.empty());
    CHECK(!hit_wall(ed.scene(),*blockout_of_piece(*ed.scene().find(right)),.05f,.4f));
    ed.select_object(door);
    ed.command("blockout join --sections");
    CHECK(click_section(ed,"Automatic"));
    CHECK(click_section(ed,"Apply Cut Sections"));
    CHECK(ed.scene().find(door)->get<BlockoutPiece>()->cut_sections=="auto");
  });

  test("Joining preserves evaluated array copies, corner data and distinct embedded materials through edits and reopen", [] {
    Scene scene;
    auto *a = section_root(scene,"Office");
    auto *b = section_root(scene,"Stairwell");
    b->set_local_position({11,0,0});
    auto *first = wall(scene,a);
    auto *second = wall(scene,b);
    auto *array = a->add<ArrayModifier>();
    array->count = 2;
    array->relative_offset = Vec3(0);
    array->constant_offset = Vec3(5,0,0);
    auto mat1 = std::make_shared<Material>();
    auto mat2 = std::make_shared<Material>();
    a->mesh_renderer()->materials = {mat1};
    b->mesh_renderer()->materials = {mat2};
    std::string error;
    CHECK(rebuild_blockout_preview(*a,error));
    CHECK(rebuild_blockout_preview(*b,error));
    auto &source = *b->mesh_filter()->mesh;
    source.uvs[0] = Vec2(3.12345f,-7.4567f);
    source.face_smooth[0] = 1;
    source.color_attributes.push_back(source.make_color("Paint",ColorAttribute::Domain::Corner,Vec4(1,0,0,1)));
    source.render_color = 0;
    source.touch();
    const Mesh before(source);
    const Mesh array_before(*a->evaluated_mesh());
    CHECK(array_before.face_count() > a->mesh_filter()->mesh->face_count());
    auto *joined = join_editable_sections(scene,{a->id,b->id},"One",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined) return;
    auto verify = [&](const GameObject &g) {
      const auto &mesh = *g.mesh_filter()->mesh;
      CHECK(mesh.face_count() == array_before.face_count()+before.face_count());
      CHECK(mesh.corner_count() == array_before.corner_count()+before.corner_count());
      if (mesh.corner_count() != array_before.corner_count()+before.corner_count()) return;
      CHECK(mesh.has_uvs());
      if (!mesh.has_uvs()) return;
      const size_t start = array_before.corner_count();
      for (size_t i=0; i<before.corner_count(); ++i) {
        CHECK(mesh.uvs[start+i].x == before.uvs[i].x && mesh.uvs[start+i].y == before.uvs[i].y);
        CHECK(mesh.positions[mesh.corner_verts[start+i]] == before.positions[before.corner_verts[i]] + Vec3(11,0,0));
      }
      CHECK(mesh.smooth_of(array_before.face_count()));
      CHECK(mesh.render_colors() && mesh.render_colors()->rgba[start].y == 0);
      auto *mr = g.mesh_renderer();
      CHECK(mr->materials.size()==2 && mr->materials[0] && mr->materials[1] && mr->materials[0]!=mr->materials[1]);
      CHECK(mesh.material_of(0)!=mesh.material_of(array_before.face_count()));
    };
    verify(*joined);
    auto cache = b->get<BlockoutSection>()->cache;
    auto previous = cache->last;
    CHECK(previous && previous->mesh == b->get<BlockoutSection>()->original);
    first->get<BlockoutPiece>()->size.y += 1;
    CHECK(rebuild_blockout_preview(*joined,error));
    CHECK(cache->last == previous);
    verify(*joined);
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(scene,true),reopened,error));
    auto *host = reopened.find(joined->id);
    CHECK(host && rebuild_blockout_preview(*host,error));
    if (host) verify(*host);
    second->get<BlockoutPiece>()->size.y += .5f;
    CHECK(rebuild_blockout_preview(*joined,error));
    CHECK(previous != cache->last);
  });

  test("Named join preserves touching faces and ignores unrelated active objects", [] {
    Editor ed;
    ed.init_headless(1280,840);
    auto *a = section_root(ed.scene(),"EastRoom");
    auto *b = section_root(ed.scene(),"WestRoom");
    auto *other = section_root(ed.scene(),"OtherRoom");
    auto left = wall(ed.scene(),a)->id;
    auto right = wall(ed.scene(),b)->id;
    auto untouched = wall(ed.scene(),other)->id;
    auto other_id = other->id;
    b->set_local_position({4,0,0});
    ed.mark_changed_for_test("Touching walls");
    ed.select_object(other_id);
    ed.command("blockout wait");
    const auto faces = a->mesh_filter()->mesh->face_count() + b->mesh_filter()->mesh->face_count();
    ed.command("blockout join EastRoom, WestRoom");
    ed.command("blockout wait");
    auto *result = blockout_of_piece(*ed.scene().find(left));
    CHECK(result && result == blockout_of_piece(*ed.scene().find(right)));
    CHECK(result && result->mesh_filter()->mesh->face_count() == faces);
    CHECK(blockout_of_piece(*ed.scene().find(untouched)) == ed.scene().find(other_id));
  });

  test("Joining a nested wall carries its shared door while the unselected wall keeps the original", [] {
    Scene scene;
    auto *owner = section_root(scene,"Walls");
    auto *frame = scene.create("Nested",owner);
    auto *picked = wall(scene,frame);
    auto *left = wall(scene,owner);
    left->set_local_position({0,0,.7f});
    auto *door = hole(scene,owner);
    auto *other = section_root(scene,"Room");
    wall(scene,other)->set_local_position({7,0,0});
    std::string error;
    CHECK(rebuild_blockout_preview(*owner,error));
    CHECK(!hit_wall(scene,*owner,.05f,0) && !hit_wall(scene,*owner,.05f,.7f));
    auto plan = prepare_blockout_selection(scene,{frame->id,other->id},false,false,false,true);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 2);
    if (!plan.conflicts.empty() || plan.owners.size()!=2) return;
    CHECK(blockout_of_piece(*door)==owner && blockout_of_piece(*left)==owner);
    CHECK(rebuild_blockout_preview(*owner,error));
    CHECK(!hit_wall(scene,*owner,.05f,.7f) && hit_wall(scene,*owner,.8f,.7f));
    auto *result = join_editable_sections(scene,plan.owners,"Joined",error);
    CHECK(result && blockout_of_piece(*picked)==result && rebuild_blockout_preview(*result,error));
    if (!result) return;
    CHECK(!hit_wall(scene,*result,.05f,0) && hit_wall(scene,*result,.8f,0));
    CHECK(!hit_wall(scene,*result,.8f,.7f));
  });

  test("Joining rooms extends only through a shared wall and keeps the edited opening after reload", [] {
    Scene scene;
    auto *a = section_root(scene,"East");
    auto *b = section_root(scene,"West");
    auto *c = section_root(scene,"Nearby");
    auto *east = wall(scene,a)->get<BlockoutPiece>();
    auto *west = wall(scene,b)->get<BlockoutPiece>();
    east->room = west->room = true;
    east->size = west->size = {4,3,4};
    east->wall = .2f;
    west->wall = .35f;
    b->set_local_position({0,0,4.55f});
    b->set_local_scale({-1,1,1});
    wall(scene,c)->set_local_position({0,0,3.2f});
    auto *door = hole(scene,a);
    auto *input = door->get<BlockoutPiece>();
    input->depth = .4f;
    door->set_local_position({0,-1.5f,2.1f});
    std::string error;
    auto *joined = join_editable_sections(scene,{a->id,b->id},"Joined",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined) return;
    auto blocked = [](Scene &s, const GameObject &g, float x, float y) {
      SceneHit hit;
      return scene_raycast(s,{x,y,1.85f},{0,0,1},.9f,hit,[&](const GameObject &obj){ return &obj!=&g; });
    };
    CHECK(!blocked(scene,*joined,.28f,.4f));
    CHECK(blocked(scene,*joined,.65f,.4f) && blocked(scene,*joined,.05f,.85f));
    input->depth = .1f;
    CHECK(rebuild_blockout_preview(*joined,error) && blocked(scene,*joined,.05f,0));
    input->depth = .4f;
    input->width = 1.6f;
    door->set_local_position({.3f,-1.5f,2.1f});
    auto *again = join_editable_sections(scene,{joined->id,c->id},"Three",error);
    CHECK(again && rebuild_blockout_preview(*again,error));
    if (!again) return;
    CHECK(!blocked(scene,*again,.87f,0) && blocked(scene,*again,-.8f,0));
    CHECK(hit_wall(scene,*again,.05f,3.2f));
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(scene,true),reopened,error));
    auto *restored = reopened.find(again->id);
    CHECK(restored && rebuild_blockout_preview(*restored,error));
    if (restored) CHECK(!blocked(reopened,*restored,.87f,0) && hit_wall(reopened,*restored,.05f,3.2f));
  });

  test("An arched window continues through the adjoining wall without widening its rounded head", [] {
    Scene scene;
    auto *a = section_root(scene,"Window");
    auto *b = section_root(scene,"Back");
    wall(scene,a);
    wall(scene,b);
    b->set_local_position({0,0,.4f});
    b->set_local_euler({0,180,0});
    auto *p = hole(scene,a)->get<BlockoutPiece>();
    p->opening = 2;
    p->style = kWindowArched;
    p->width = 2;
    p->sill = .65f;
    p->head = 2.65f;
    p->depth = .6f;
    std::string error;
    auto *joined = join_editable_sections(scene,{a->id,b->id},"Joined",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined) return;
    auto hit = [&](float x, float y) {
      SceneHit h;
      return scene_raycast(scene,{x,y,.26f},{0,0,1},.5f,h,[&](const GameObject &g){return &g!=joined;});
    };
    CHECK(!hit(.1f,.9f) && hit(.95f,.9f) && hit(.1f,-1.15f));
  });

  test("A partial panel clears the opening on the Live Link mesh and mesh collider, refusing a skewed wall", [] {
    Scene scene;
    auto *a = section_root(scene,"Source");
    auto *b = section_root(scene,"Panel");
    wall(scene,a);
    auto *panel = wall(scene,b);
    panel->get<BlockoutPiece>()->size.x = 2;
    panel->set_local_position({1,0,.4f});
    auto *door = hole(scene,a);
    door->get<BlockoutPiece>()->depth = .6f;
    std::string error;
    auto *joined = join_editable_sections(scene,{a->id,b->id},"Shared",error);
    CHECK(joined && rebuild_blockout_preview(*joined,error));
    if (!joined) return;
    auto *collider = joined->add<ColliderComponent>();
    collider->shape = int(ColliderShape::Mesh);
    door->get<BlockoutPiece>()->width = 1.6f;
    CHECK(rebuild_blockout_preview(*joined,error));
    auto *member = link_update::visible(scene,joined->id);
    CHECK(member == joined && member->evaluated_mesh() && link_update::valid_geometry(*member->evaluated_mesh()));
    if (!member || !member->evaluated_mesh()) return;
    CHECK(!hit_wall(scene,*member,.6f,.4f) && hit_wall(scene,*member,1.1f,.4f));
    Scene physics;
    auto *proxy = physics.create("Collision");
    proxy->add<MeshFilter>()->mesh = collider_mesh(*collider,*member->evaluated_mesh());
    proxy->add<MeshRenderer>();
    CHECK(!hit_wall(physics,*proxy,.6f,.4f) && hit_wall(physics,*proxy,1.1f,.4f));
    auto before = joined->mesh_filter()->mesh;
    panel->set_local_euler({0,-7,0});
    CHECK(!rebuild_blockout_preview(*joined,error));
    CHECK(error.find(std::to_string(door->id)) != std::string::npos && joined->mesh_filter()->mesh == before);
  });

  test("Bathroom and joined rooms become editable without duplicating walls or losing the hallway", [] {
    for (bool together : {false, true}) {
      Scene scene;
      auto *owner = section_root(scene, "Workshop Blockout");
      owner->add<ColliderComponent>()->shape = int(ColliderShape::Mesh);
      auto *group = together ? scene.create("Joined Rooms", owner) : owner;
      auto room = [&](GameObject *parent, const char *name, Vec3 pos, Vec3 size) {
        auto *g = scene.create(name, parent);
        auto *p = g->add<BlockoutPiece>();
        p->room = true; p->wall = .2f; p->size = size;
        g->set_local_position(pos);
        return g;
      };
      auto *hall = room(owner,"Primary Hallway",{-.875f,-.25f,2.1980228f},{15.25f,2,1.25f});
      auto *small = room(group,"Room (4)",{4.425f,-.25f,3.4480228f},{1.25f,2,1.25f});
      auto *bath = room(group,"Bathroom",{5.2750006f,0,4.823023f},{2.9499998f,2.5f,2.5f});
      bath->get<BlockoutPiece>()->material[kClassFloor] = "Tiles.mat";
      std::string error;
      std::vector<std::string> details;
      CHECK(rebuild_blockout_preview(*owner,error));
      const auto before = surface_rows({owner});
      CHECK(!before.empty());
      std::vector<uint64_t> selected{bath->id};
      if (together) selected.push_back(small->id);
      auto *mesh = extract_blockout_pieces(scene,selected,true,false,details,error);
      CHECK(mesh && error.empty());
      if (!mesh) return;
      const auto pair = blockout_pair::resolve(scene,*mesh);
      CHECK(pair.source && pair.mesh == mesh && !bath->active_in_hierarchy());
      CHECK(!link_update::placement(*bath) && !link_update::visible(scene, bath->id));
      CHECK(hall->active_in_hierarchy() && small->active_in_hierarchy() != together);
      CHECK(mesh->get<ColliderComponent>() && mesh->get<ColliderComponent>()->shape == int(ColliderShape::Mesh));
      CHECK(!surface_rows({mesh}).empty() && surface_rows({owner,mesh}) == before);
      CHECK(mesh->mesh_renderer()->materials.size() == owner->mesh_renderer()->materials.size());
      CHECK(pair.source && link_update::visible(scene,pair.source->id) == mesh);
      SceneHit hit;
      CHECK(!scene_raycast(scene,{4.425f,0,3.25f},{0,0,1},1.4f,hit,[](const GameObject &){return false;}));
      CHECK(blockout_pair::show(scene,*mesh,true) && bath->active_in_hierarchy());
      CHECK(link_update::visible(scene, bath->id) == bath);
      CHECK(surface_rows({owner,mesh}) == before);
      CHECK(blockout_pair::show(scene,*mesh,false) && surface_rows({owner,mesh}) == before);
      GameObject *other = nullptr;
      if (!together) {
        other = extract_blockout_pieces(scene,{small->id},true,false,details,error);
        CHECK(other && surface_rows({owner,mesh,other}) == before);
      }
      Scene reopened;
      CHECK(load_scene_text(save_scene_text(scene,true),reopened,error));
      auto *restored = reopened.find(owner->id);
      CHECK(restored && rebuild_blockout_preview(*restored,error));
      CHECK(surface_rows({restored,reopened.find(mesh->id),other ? reopened.find(other->id) : nullptr}) == before);
    }
  });

  test("1554: repairing a detached join keeps the original group, piece handles and world positions", [] {
    Scene scene;
    auto *root = scene.create("Floor");
    auto *target = section_root(scene, "Basement", root);
    target->set_local_position({2, 1, 3});
    auto *first = wall(scene, target);
    auto *second = wall(scene, first);
    second->set_local_position({6, 0, 0});
    auto *neighbor = wall(scene, target);
    neighbor->set_local_position({20, 0, 0});
    const auto first_id = first->id, second_id = second->id, owner_id = target->id;
    std::string error, reason, notice;
    std::vector<std::string> details;
    auto plan = prepare_blockout_selection(scene, {first_id, second_id}, false, false, false, true);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 2);
    auto *joined = join_editable_sections(scene, plan.owners, "Joined Base", error);
    CHECK(joined && rebuild_blockout_preview(*joined, error));
    if (!joined || !error.empty()) return;
    CHECK(center_blockout_join(*joined, false, notice, error));
    CHECK(rebuild_blockout_preview(*target, error));
    CHECK(detached_join(*joined) && !detached_join(*target));
    auto *other = section_root(scene, "Another", root);
    other->set_local_position({30, 0, 0});
    const auto choices = repair_targets(scene, *joined, reason);
    CHECK(choices.size() == 2 && choices.front() == target->id && !reason.empty());
    const auto joined_id = joined->id;
    const auto before = save_scene_text(scene, true);
    Scene copy;
    CHECK(load_scene_text(before, copy, error));
    auto *source = copy.find(joined_id);
    auto *destination = copy.find(owner_id);
    CHECK(source && destination && detached_join(*source));
    if (!source || !destination) return;
    const auto a = copy.find(first_id)->world_matrix();
    const auto b = copy.find(second_id)->world_matrix();
    const auto center = source->world_matrix().point({});
    const auto original = source->mesh_filter()->mesh;
    auto *repaired = repair_join(copy, *source, *destination, details, error);
    if (!error.empty()) {
      fprintf(stderr, "1554 repair: %s\n", error.c_str());
      const auto *filter = source->mesh_filter();
      if (filter && filter->mesh && original) {
        const auto &m = *filter->mesh;
        const auto &n = *original;
        float drift = 0, uv = 0;
        for (size_t i = 0; i < std::min(m.positions.size(), n.positions.size()); ++i)
          drift = std::max(drift, length(m.positions[i]-n.positions[i]));
        for (size_t i = 0; i < std::min(m.uvs.size(), n.uvs.size()); ++i)
          uv = std::max(uv, length(m.uvs[i]-n.uvs[i]));
        fprintf(stderr, "1554 surface drift %.9g uv %.9g, equal offsets %d corners %d slots %d smooth %d seams %d sharp %d angles %.9g %.9g\n",
                drift, uv, m.face_offsets == n.face_offsets, m.corner_verts == n.corner_verts,
                m.face_material == n.face_material, m.face_smooth == n.face_smooth, m.seams == n.seams,
                m.sharp_edges == n.sharp_edges, m.smooth_angle, n.smooth_angle);
      }
    }
    CHECK(repaired == source);
    if (!error.empty()) return;
    CHECK(source->parent == destination && source->components.empty() && !detached_join(*source));
    CHECK(blockout_of_piece(*copy.find(first_id)) == destination && blockout_of_piece(*copy.find(second_id)) == destination);
    CHECK(length(source->world_matrix().point({}) - center) < .0001f);
    CHECK(length(copy.find(first_id)->world_matrix().point({}) - a.point({})) < .0001f);
    CHECK(length(copy.find(second_id)->world_matrix().point({}) - b.point({})) < .0001f);
    CHECK(copy.find(neighbor->id)->parent == destination && !details.empty());
    CHECK(save_scene_text(scene, true) == before);
    Scene reopened;
    CHECK(load_scene_text(save_scene_text(copy, true), reopened, error));
    auto *group = reopened.find(joined_id);
    CHECK(group && group->parent && group->parent->id == owner_id && !detached_join(*group));
    CHECK(blockout_of_piece(*reopened.find(second_id)) == reopened.find(owner_id));
  });

  test("1554: ambiguous parents need a choice and repair protects mesh edits and dependent objects", [] {
    Scene scene;
    auto *owner = section_root(scene, "Floor");
    auto *a = wall(scene, owner);
    auto *b = wall(scene, owner);
    b->set_local_position({6, 0, 0});
    auto *c = wall(scene, owner);
    c->set_local_position({20, 0, 0});
    auto plan = prepare_blockout_selection(scene, {a->id, b->id}, false, false, false, true);
    std::string error, reason;
    auto *source = join_editable_sections(scene, plan.owners, "Base", error);
    CHECK(source && rebuild_blockout_preview(*source, error));
    if (!source || !error.empty()) return;
    auto *other = section_root(scene, "Floor");
    auto choices = repair_targets(scene, *source, reason);
    CHECK(choices.size() == 2 && reason.empty());
    std::vector<std::string> details;
    CHECK(!repair_join(scene, *source, *source, details, error));
    CHECK(!error.empty() && source->get<Blockout>());
    // A saved paint layer does not affect the ordinary Blockout mesh hash.
    CHECK(rebuild_blockout_preview(*owner, error));
    for (auto *object : {source, owner}) {
      auto &paint = mesh_make_mutable(object->mesh_filter()->mesh);
      paint->color_attributes.push_back(paint->make_color("Paint", ColorAttribute::Domain::Point, {1,0,0,1}));
      paint->active_color = paint->render_color = 0;
      Scene reopened;
      CHECK(load_scene_text(save_scene_text(scene, true), reopened, error));
      auto *painted = reopened.find(object->id);
      CHECK(painted && painted->mesh_filter() && painted->mesh_filter()->mesh);
      if (!painted || !painted->mesh_filter() || !painted->mesh_filter()->mesh) return;
      CHECK(!blockout_repair::rebuild_original(*painted, error));
      CHECK(error.find("vertex paint") != std::string::npos);
      CHECK(!repair_join(reopened, *reopened.find(source->id), *reopened.find(owner->id), details, error));
      CHECK(painted->mesh_filter()->mesh->color_attributes.size() == 1);
      paint->color_attributes.clear();
      paint->active_color = paint->render_color = -1;
    }
    source->mesh_renderer()->show_in_renders = false;
    CHECK(!repair_join(scene, *source, *owner, details, error));
    CHECK(error.find("visibility") != std::string::npos && !source->mesh_renderer()->show_in_renders);
    source->mesh_renderer()->show_in_renders = true;
    auto *user = scene.create("Dependent");
    user->add<BooleanModifier>()->object = source->name;
    CHECK(!repair_join(scene, *source, *other, details, error));
    CHECK(error.find("Dependent") != std::string::npos && source->get<Blockout>());
    user->remove_component(user->get<BooleanModifier>());
    auto &m = mesh_make_mutable(source->mesh_filter()->mesh);
    m->positions[0].x += 1;
    m->touch();
    CHECK(!repair_join(scene, *source, *owner, details, error));
    CHECK(!error.empty() && detached_join(*source));
  });
}
