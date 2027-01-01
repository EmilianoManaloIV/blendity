// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/blockout_diagnostics.h"
#include "../src/scene/blockout_pair.h"
#include "../src/scene/colliders.h"
#include "../src/scene/link_update.h"

namespace {

void settle(Editor &ed) {
  ed.step_frame_headless();
  ed.step_frame_headless();
}

GameObject *new_source(Editor &ed) {
  ed.init_headless(900, 600);
  ed.command("blockout new");
  ed.command("blockout wait");
  settle(ed);
  auto *piece = ed.selected_object();
  return piece ? blockout_of_piece(*piece) : nullptr;
}

void check_pair(const Scene &scene, uint64_t original, uint64_t editable, bool show_source) {
  auto *source = scene.find(original);
  auto *mesh = scene.find(editable);
  CHECK(source && mesh);
  if (!source || !mesh) return;
  CHECK(source->blockout_peer == editable && mesh->blockout_peer == original);
  CHECK(blockout_pair::resolve(scene, *source).mesh == mesh);
  CHECK(blockout_pair::resolve(scene, *mesh).source == source);
  CHECK(source->active == show_source && mesh->active != show_source);
  CHECK(link_update::placement(*source) == (show_source ? original : 0));
  CHECK(link_update::placement(*mesh) == (show_source ? 0 : original));
  CHECK(link_update::visible(scene, original) == (show_source ? source : mesh));
  CHECK(blockout_pair::export_owner(scene, *source) == (show_source ? source : nullptr));
  CHECK(blockout_pair::export_owner(scene, *mesh) == (show_source ? nullptr : source));
}

}  // namespace

void tests_blockout_pair() {
  test("Blockout pair: immediate and queued whole-scene OBJ exports write only the edited surface", [] {
    Editor ed;
    ed.init_headless(900, 600);
    std::vector<GameObject *> roots;
    ed.scene().for_each([&](GameObject &g) { if (!g.parent) roots.push_back(&g); });
    ed.scene().destroy(roots);
    ed.clear_selection_for_test();
    ed.command("blockout new");
    ed.command("blockout convert");
    auto *mesh = ed.selected_object();
    auto *source = mesh ? blockout_pair::resolve(ed.scene(), *mesh).source : nullptr;
    CHECK(source && mesh && mesh != source);
    if (!source || !mesh || mesh == source) return;
    mesh->name = "EditedSurface";
    mesh->mesh_filter()->mesh = primitives::cylinder(0.5f, 2.0f, 12);
    const auto edited_vertices = mesh->mesh_filter()->mesh->vert_count();
    CHECK(edited_vertices != source->mesh_filter()->mesh->vert_count());
    source->active = true;
    for (bool queued : {false, true}) {
      const auto path = ed.resolve_asset_path_for_test(queued ? "Assets/Exports/pair_wait.obj" : "Assets/Exports/pair_now.obj");
      fs::remove_file(path);
      if (queued) {
        ed.select_for_test(source->id, false);
        mesh->active = false;
        ed.set_async_jobs_for_test(true);
        ed.command("blockout rebuild");
        CHECK(ed.blockout_jobs_running_for_test());
      }
      ed.command("export obj all " + path);
      if (queued) {
        CHECK(!fs::exists(path));
        // Both are active by the time the tray writes. Resolve visibility at collection time.
        mesh->active = true;
        ed.command("blockout wait");
        ed.set_async_jobs_for_test(false);
        settle(ed);
      }
      std::string text;
      CHECK(fs::read_file(path, text));
      std::istringstream stream(text);
      size_t objects = 0, vertices = 0, faces = 0;
      for (std::string line; std::getline(stream, line);) {
        if (line.rfind("o ", 0) == 0) ++objects;
        if (line.rfind("v ", 0) == 0) ++vertices;
        if (line.rfind("f ", 0) == 0) ++faces;
      }
      CHECK(objects == 1 && text.find("o EditedSurface") != std::string::npos);
      CHECK(vertices == edited_vertices && faces > 0);
      fs::remove_file(path);
    }
  });

  test("Blockout pair: the editable mesh keeps its own collider and timing after reopening", [] {
    Editor ed;
    auto *source = new_source(ed);
    CHECK(source);
    if (!source) return;
    auto *original = source->add<ColliderComponent>();
    original->shape = int(ColliderShape::Mesh);
    original->collision_timing = 2;
    auto *mesh = blockout_pair::convert(ed.scene(), *source);
    auto *copy = mesh ? mesh->get<ColliderComponent>() : nullptr;
    CHECK(copy && copy != original && copy->owner == mesh && copy->enabled);
    if (!copy) return;
    CHECK(copy->shape == int(ColliderShape::Mesh) && copy->collision_timing == 2);
    copy->collision_timing = 1;
    CHECK(original->owner == source && original->collision_timing == 2);
    Scene reopened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()), reopened, error));
    auto *saved = reopened.find(mesh->id);
    auto *restored = saved ? saved->get<ColliderComponent>() : nullptr;
    CHECK(restored && restored->owner == saved && restored->enabled);
    CHECK(restored && restored->shape == int(ColliderShape::Mesh) && restored->collision_timing == 1);
  });

  test("Blockout pair: convert from a piece, inspect either partner, switch and undo each step", [] {
    Editor ed;
    auto *source = new_source(ed);
    CHECK(source);
    if (!source) return;
    const auto original = source->id;
    ed.command("blockout convert");
    settle(ed);
    auto *mesh = ed.selected_object();
    CHECK(mesh && mesh->mesh_filter() && !mesh->get<Blockout>() && mesh->parent == source->parent);
    if (!mesh || !mesh->mesh_filter()) return;
    const auto editable = mesh->id;
    check_pair(ed.scene(), original, editable, false);
    ed.command("blockout properties source");
    CHECK(ed.selected_object() == source && !source->active);
    ed.command("blockout properties mesh");
    CHECK(ed.selected_object() == mesh && mesh->active);
    ed.command("blockout show source");
    settle(ed);
    check_pair(ed.scene(), original, editable, true);
    ed.command("blockout show mesh");
    settle(ed);
    check_pair(ed.scene(), original, editable, false);
    ed.command("undo");
    settle(ed);
    check_pair(ed.scene(), original, editable, true);
    ed.command("undo");
    settle(ed);
    check_pair(ed.scene(), original, editable, false);
    ed.command("undo");
    settle(ed);
    source = ed.scene().find(original);
    CHECK(source && source->active && !source->blockout_peer && source->get<Blockout>());
    CHECK(!ed.scene().find(editable));
    ed.command("redo");
    settle(ed);
    check_pair(ed.scene(), original, editable, false);
  });

  test("Blockout pair: edited vertices and independent properties survive a scene round trip", [] {
    Editor ed;
    auto *source = new_source(ed);
    CHECK(source);
    if (!source) return;
    ed.command("blockout convert");
    settle(ed);
    auto *mesh = blockout_pair::resolve(ed.scene(), *source).mesh;
    CHECK(mesh && mesh->mesh_renderer());
    if (!mesh || !mesh->mesh_renderer()) return;
    auto &data = mesh->mesh_filter()->mesh;
    CHECK(data && !data->positions.empty() && data != source->mesh_filter()->mesh);
    if (!data || data->positions.empty()) return;
    const float before = source->mesh_filter()->mesh->positions.front().x;
    mesh_make_mutable(data);
    data->positions.front().x += 0.125f;
    data->touch();
    mesh->mesh_renderer()->cast_shadows = false;
    CHECK(source->mesh_renderer()->cast_shadows);
    CHECK(source->mesh_filter()->mesh->positions.front().x == before);
    ed.commit_change("Edit paired mesh");
    ed.command("blockout properties source");
    ed.command("blockout set texscale 0.5");
    ed.command("blockout wait");
    ed.command("blockout convert");
    settle(ed);
    CHECK(source->blockout_peer == mesh->id);
    Scene opened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene(), true), opened, error));
    check_pair(opened, source->id, mesh->id, false);
    auto *saved = opened.find(source->id);
    auto *edited = opened.find(mesh->id);
    if (!saved || !edited) return;
    CHECK(saved->get<Blockout>() && saved->get<Blockout>()->texture_scale == 0.5f);
    CHECK(edited->mesh_renderer() && !edited->mesh_renderer()->cast_shadows);
    auto *filter = edited->mesh_filter();
    CHECK(filter && filter->mesh && !filter->mesh->positions.empty());
    if (filter && filter->mesh && !filter->mesh->positions.empty())
      CHECK_NEAR(filter->mesh->positions.front().x, before + 0.125f, 0.00001f);
    CHECK(blockout_pair::show(opened, *edited, true));
    check_pair(opened, source->id, mesh->id, true);
  });

  test("Blockout pair: refuse stale builds and broken links, keep one owner if both are enabled", [] {
    Editor ed;
    auto *source = new_source(ed);
    CHECK(source);
    if (!source) return;
    auto &scene = ed.scene();
    auto &state = source->get<Blockout>()->state;
    state.status.refusal = "failed rebuild";
    CHECK(!blockout_pair::convert(scene, *source));
    CHECK(!source->blockout_peer && source->active);
    state.status.refusal.clear();
    const auto version = state.faces_version;
    ++state.faces_version;
    CHECK(!blockout_pair::convert(scene, *source));
    state.faces_version = version;
    const auto generated = source->mesh_filter()->mesh;
    source->mesh_filter()->mesh.reset();
    CHECK(!blockout_pair::convert(scene, *source));
    source->mesh_filter()->mesh = generated;
    CHECK(!source->blockout_peer && source->active);
    auto *mesh = blockout_pair::convert(scene, *source);
    CHECK(mesh);
    if (!mesh) return;
    source->active = true;
    CHECK(!blockout_pair::export_owner(scene, *source));
    CHECK(!link_update::placement(*source) && link_update::placement(*mesh) == source->id);
    CHECK(link_update::visible(scene, source->id) == mesh);
    CHECK(blockout_pair::export_owner(scene, *mesh) == source);
    CHECK(!blockout_pair::convert(scene, *source));
    auto *copy = scene.duplicate(mesh);
    CHECK(copy && !copy->blockout_peer);
    if (!copy) return;
    mesh->blockout_peer = copy->id;
    CHECK(!blockout_pair::resolve(scene, *source).source);
    CHECK(!blockout_pair::show(scene, *source, true));
    CHECK(source->active && mesh->active);
    mesh->blockout_peer = source->id;
    scene.destroy(mesh);
    CHECK(!source->blockout_peer && !blockout_pair::show(scene, *source, false));
    CHECK(blockout_pair::export_owner(scene, *source) == source);
  });

  test("Blockout pair: ordinary objects keep the old record and source copies stay independent", [] {
    Scene plain;
    auto *ordinary = plain.create("Unpaired");
    const std::string record = "object " + std::to_string(ordinary->id) + " 0 \"Unpaired\" 1\n";
    CHECK(save_scene_text(plain, true).find(record) != std::string::npos);
    Editor ed;
    auto *source = new_source(ed);
    CHECK(source);
    if (!source) return;
    auto &scene = ed.scene();
    auto *mesh = blockout_pair::convert(scene, *source);
    CHECK(mesh);
    if (!mesh) return;
    CHECK(blockout_pair::show(scene, *mesh, true));
    auto *copy = scene.duplicate(source);
    CHECK(copy && copy->get<Blockout>() && !copy->blockout_peer);
    if (copy) scene.destroy(copy);
    check_pair(scene, source->id, mesh->id, true);
    CHECK(!blockout_pair::show(scene, *source, true));
    check_pair(scene, source->id, mesh->id, true);
  });

  test("Blockout pair: sync mode, generated surface and locks survive reload without approving a proposal", [] {
    Editor ed;
    auto *owner = new_source(ed);
    if (!owner) { CHECK(false); return; }
    ed.command("blockout convert");
    auto *peer = ed.selected_object();
    CHECK(peer && peer->mesh_filter());
    if (!peer || !peer->mesh_filter()) return;
    ed.command("blockout show sync manual");
    auto *p = peer->get<seam::Protection>();
    CHECK(p && p->mode == seam::Manual);
    if (!p) return;
    p->baseline = primitives::cube();
    p->locks = std::to_string(seam::face(*p->baseline,0));
    p->review.p = std::make_shared<seam::Review>();
    p->review.p->approved = true;
    Scene restored;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()),restored,error));
    auto *copy = restored.find(peer->id);
    auto *state = copy ? copy->get<seam::Protection>() : nullptr;
    CHECK(state && state->mode == seam::Manual && !state->review.p);
    CHECK(state && state->baseline && state->locks == p->locks && seam::preserves(*state->baseline,state->locks));
    ed.command("blockout show sync automatic");
    CHECK(p->mode == seam::Automatic);
    ed.command("blockout show seam unlock");
    CHECK(p->locks.empty());
  });

  test("Blockout pair: seam lock and manual sync hold the previous mesh and reject stale approval", [] {
    Scene scene;
    auto *group = scene.create("Bathroom");
    auto *peer = scene.create("Editable");
    auto *filter = peer->add<MeshFilter>();
    auto base = primitives::cube();
    std::string error;
    CHECK(seam::stage_partition(*group,*peer,base,{},true,error));
    filter->mesh = base;
    seam::accept_partition(*peer,base);
    auto &p = seam::settings(*peer);
    CHECK(p.mode == seam::Smart);
    p.locks = std::to_string(seam::face(*base,0));
    auto next = primitives::cube(2);
    CHECK(!seam::stage_partition(*group,*peer,next,{},false,error));
    CHECK(filter->mesh == base && p.review.p && p.review.p->proposal);
    if (!p.review.p) return;
    p.review.p->approved = true;
    auto later = primitives::cube(3);
    CHECK(!seam::stage_partition(*group,*peer,later,{},false,error));
    CHECK(filter->mesh == base);
    p.locks.clear();
    p.mode = seam::Manual;
    CHECK(!seam::stage_partition(*group,*peer,next,{},false,error));
    if (!p.review.p) return;
    p.review.p->approved = true;
    CHECK(seam::stage_partition(*group,*peer,next,{},false,error));
    filter->mesh = next;
    seam::accept_partition(*peer,next);
    CHECK(!p.review.p && p.baseline);
    auto edited = mesh_copy_bare(*next);
    edited->positions[0].x += 0.1f;
    edited->touch();
    filter->mesh = edited;
    p.mode = seam::Smart;
    CHECK(!seam::stage_partition(*group,*peer,later,{},false,error));
    CHECK(filter->mesh == edited);
    CHECK(seam::stage_partition(*group,*peer,next,{},false,error) && next == edited);
  });

  test("Blockout pair: seam scan measures both visible surfaces together", [] {
    Scene scene;
    auto *owner = scene.create("Basement");
    owner->add<Blockout>();
    owner->add<MeshFilter>()->mesh = primitives::cube();
    CHECK(seam::scan(*owner) == "0 open edges, 0 duplicate faces, 0 blocked opening centers");
    auto *peer = scene.create("Bathroom",owner);
    peer->blockout_peer = owner->id;
    peer->add<MeshFilter>()->mesh = primitives::cube();
    seam::settings(*peer);
    CHECK(seam::scan(*owner).find("6 duplicate faces") != std::string::npos);
    peer->active = false;
    CHECK(seam::scan(*owner).find("0 duplicate faces") != std::string::npos);
  });

  test("Blockout pair: cancel restores the approved neighboring dimensions after reopen", [] {
    Scene scene;
    auto *owner = scene.create("Basement");
    owner->add<Blockout>();
    auto *room = scene.create("Room (4)",owner);
    auto *part = room->add<BlockoutPiece>();
    part->size.x = 4.0f;
    auto *peer = scene.create("Bathroom",owner);
    peer->blockout_peer = room->id;
    room->blockout_peer = peer->id;
    auto m = primitives::cube();
    peer->add<MeshFilter>()->mesh = m;
    seam::accept_partition(*peer,m);
    CHECK(!seam::settings(*peer).approved_pieces.empty());
    part->size.x = 6.0f;
    auto edited = mesh_copy_bare(*m);
    edited->positions[0].x += 0.1f;
    edited->touch();
    peer->mesh_filter()->mesh = edited;
    Scene restored;
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene),restored,error));
    auto *basement = restored.find(owner->id);
    auto *neighbor = restored.find(room->id);
    auto *mesh = restored.find(peer->id);
    CHECK(basement && neighbor && mesh);
    if (!basement || !neighbor || !mesh) return;
    CHECK(seam::cancel_partition(*basement));
    CHECK(neighbor->get<BlockoutPiece>()->size.x == 4.0f);
    CHECK(neighbor->get<BlockoutPiece>()->owner == neighbor);
    CHECK(mesh->mesh_filter()->mesh->positions[0].x == edited->positions[0].x);
    neighbor->get<BlockoutPiece>()->size.x = 7.0f;
    restored.create("New Room",basement)->add<BlockoutPiece>();
    CHECK(!seam::cancel_partition(*basement));
    CHECK(neighbor->get<BlockoutPiece>()->size.x == 7.0f);
  });
  test("1596 Styled openings keep their leaf, frames and glass through conversion and reopening", [] {
    Editor ed;
    ed.init_headless(900, 600);
    for (const char *command : {"selectall", "delete", "select Main Camera", "blockout add room box 6 4 10",
                                "position 0 2 0",
                                "select Room", "blockout add door single 1.6 2.5", "position -3.1 0 -2",
                                "blockout set leaf on", "blockout set open 0.4", "select Room",
                                "blockout add window grid 1.6 2.5 0.9", "position -3.1 0 2",
                                "blockout set glass on", "blockout wait"}) ed.command(command);
    settle(ed);
    Scene &scene = ed.scene();
    auto *source = scene.find_by_name("Blockout");
    auto *leaf = scene.find_by_name("Leaf");
    auto *glass = scene.find_by_name("Glass");
    CHECK(source && leaf && glass);
    if (!source || !leaf || !glass) return;
    auto paint = std::make_shared<Material>();
    paint->name = "Painted door";
    leaf->mesh_renderer()->materials = {paint};
    leaf->add<ArrayModifier>()->count = 2;
    auto *box = leaf->add<ColliderComponent>();
    box->fit = false;
    box->size = {1, 2, 0.1f};
    auto *hidden = scene.create("Hidden pane", glass->parent);
    hidden->add<BlockoutLeaf>()->hidden = true;
    hidden->add<MeshFilter>()->mesh = glass->mesh_filter()->mesh;
    hidden->add<MeshRenderer>();
    hidden->active = false;
    auto *other = scene.create("Unrelated", glass->parent);
    other->add<MeshFilter>()->mesh = glass->mesh_filter()->mesh;
    other->add<MeshRenderer>();

    std::vector<GameObject *> originals;
    scene.for_each([&](GameObject &g) {
      if (g.get<BlockoutLeaf>() && g.active_in_hierarchy()) originals.push_back(&g);
    });
    CHECK(originals.size() == 4);
    auto *mesh = blockout_pair::convert(scene, *source);
    CHECK(mesh && !mesh->get<ColliderComponent>());
    if (!mesh) return;
    std::vector<GameObject *> copies;
    scene.for_each([&](GameObject &g) {
      if (&g != mesh && g.mesh_filter() && g.active_in_hierarchy()) copies.push_back(&g);
    });
    CHECK(copies.size() == originals.size());
    for (auto *original : originals) {
      CHECK(!original->active_in_hierarchy() && original->get<BlockoutLeaf>());
      GameObject *copy = nullptr;
      for (auto *candidate : copies)
        if (candidate->name == original->name &&
            length(candidate->world_position() - original->world_position()) < 0.0001f) copy = candidate;
      CHECK(copy && copy->mesh_renderer());
      if (!copy || !copy->mesh_renderer()) continue;
      CHECK(copy->parent && copy->parent->parent == mesh && !copy->parent->get<BlockoutPiece>());
      CHECK(!copy->get<BlockoutLeaf>() && !copy->get<BlockoutPiece>() && !copy->get<ArrayModifier>());
      CHECK(copy->mesh_renderer()->materials == original->mesh_renderer()->materials);
      const auto *evaluated = original->evaluated_mesh();
      const auto &data = copy->mesh_filter()->mesh;
      CHECK(data && evaluated && data.get() != evaluated);
      if (!data || !evaluated) continue;
      CHECK(data->positions == evaluated->positions && data->corner_verts == evaluated->corner_verts);
      if (original == leaf) CHECK(data->vert_count() > leaf->mesh_filter()->mesh->vert_count());
      CHECK(data->uvs.size() == evaluated->uvs.size());
      if (data->uvs.size() == evaluated->uvs.size())
        for (size_t i = 0; i < data->uvs.size(); ++i) CHECK(length(data->uvs[i] - evaluated->uvs[i]) < 0.0001f);
      for (Vec3 axis : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}})
        CHECK(length(copy->world_matrix().dir(axis) - original->world_matrix().dir(axis)) < 0.0001f);
      auto *collider = copy->get<ColliderComponent>();
      CHECK((collider != nullptr) == (original == leaf));
      if (collider) CHECK(!collider->fit && collider->size == box->size);
    }
    CHECK(leaf->get<ArrayModifier>() && leaf->get<BlockoutLeaf>());
    Scene reopened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene), reopened, error));
    auto *restored = reopened.find(mesh->id);
    CHECK(restored);
    if (!restored) return;
    for (bool show_source : {false, true, false}) {
      if (show_source == restored->active) CHECK(blockout_pair::show(reopened, *restored, show_source));
      check_pair(reopened, source->id, mesh->id, show_source);
      for (auto *part : originals) {
        auto *g = reopened.find(part->id);
        CHECK(g && g->active_in_hierarchy() == show_source && g->get<BlockoutLeaf>());
      }
      for (auto *part : copies) {
        auto *g = reopened.find(part->id);
        CHECK(g && g->active_in_hierarchy() != show_source && g->mesh_filter() && !g->get<BlockoutLeaf>());
      }
      CHECK(reopened.find(hidden->id) && !reopened.find(hidden->id)->active_in_hierarchy());
    }
  });
}
