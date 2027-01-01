// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/artist126/settings/a126_settings_store.h"
#include "../src/scene/blockout_compound.h"
#include "../src/scene/blockout_extract.h"
#include "../src/scene/blockout_object.h"
#include "../src/scene/blockout_pair.h"
#include "../src/scene/blockout_selection.h"
#include "../src/scene/colliders.h"
#include "../src/scene/link_update.h"

using namespace bl;

namespace {
link_update::Routes routes_for(const Scene &scene, const link_update::Routes &previous = {}) {
  artist126::settings::Store settings;
  const link_identity::Scope scope{"project", "branch", "scene"};
  return link_update::routes(scene, settings, scope, previous);
}

void check_transfer(const Scene &scene, uint64_t owner, uint64_t member, const std::vector<Vec2> &uvs) {
  auto *mesh = scene.find(member);
  auto *source = scene.find(owner);
  CHECK(mesh && source);
  if (!mesh || !source) return;
  CHECK(link_update::visible(scene, owner) == mesh);
  CHECK(blockout_pair::export_owner(scene, *mesh) == source);
  CHECK(!blockout_pair::export_owner(scene, *source));
  const auto routes = routes_for(scene);
  CHECK(!routes.count(member) && routes.count(owner));
  if (routes.count(owner)) {
    const auto &route = routes.at(owner);
    CHECK(route.member == member && route.owners[0] == owner);
    const auto frame = link_update::frame(R"({"t":"mesh"})", route, 0);
    CHECK(frame.find("\"meshSource\":\"mesh_" + std::to_string(owner) + "\"") != std::string::npos);
  }
  auto *c = mesh->get<ColliderComponent>();
  CHECK(c && c->enabled && c->shape == int(ColliderShape::Mesh) && c != source->get<ColliderComponent>());
  auto *renderer = mesh->mesh_renderer();
  CHECK(renderer && !renderer->materials.empty() && renderer->materials.front() &&
        renderer->materials.front()->name == "Ochre");
  const auto *surface = mesh->evaluated_mesh();
  CHECK(surface && link_update::valid_geometry(*surface) && surface->has_uvs());
  CHECK(surface && !uvs.empty() && surface->uvs.size() == uvs.size());
  if (!surface || surface->uvs.size() != uvs.size()) return;
  for (size_t i = 0; i < uvs.size(); ++i) {
    CHECK(std::abs(surface->uvs[i].x - uvs[i].x) < 1e-5f);
    CHECK(std::abs(surface->uvs[i].y - uvs[i].y) < 1e-5f);
  }
}
}  // namespace

void tests_blockout_transfer() {
  test("Joining Blockouts and converting one replaces its Live Link mesh without changing its sibling", [] {
    Scene scene;
    auto *a = scene.create("Wall");
    auto *b = scene.create("Floor");
    a->add<Blockout>();
    b->add<Blockout>();
    scene.create("Panel", a)->add<BlockoutPiece>()->size = {2, 3, 1};
    scene.create("Slab", b)->add<BlockoutPiece>()->size = {4, 1, 4};
    b->set_world_position({0, -2, 0});
    auto *collider = a->add<ColliderComponent>();
    collider->shape = int(ColliderShape::Mesh);
    collider->fit = false;
    std::string error;
    CHECK(rebuild_blockout_preview(*a, error) && rebuild_blockout_preview(*b, error));
    if (!a->evaluated_mesh() || !a->mesh_renderer()) return;
    a->mesh_renderer()->main_material().name = "Ochre";
    const auto uvs = a->evaluated_mesh()->uvs;
    const auto before = routes_for(scene);
    CHECK(before.size() == 2 && before.count(a->id) && before.count(b->id));
    auto plan = prepare_blockout_selection(scene, {a->id, b->id}, false, false, false);
    CHECK(plan.conflicts.empty() && plan.owners.size() == 2);
    auto *group = blockout_compound(scene, plan.owners, "Section", error);
    CHECK(group && routes_for(scene, before) == before);
    std::vector<std::string> details;
    auto *mesh = extract_blockout_pieces(scene, {a->id}, true, false, details, error);
    CHECK(mesh);
    if (!mesh) return;
    const auto after = routes_for(scene, before);
    CHECK(after.size() == 2 && after.count(b->id) && before.count(b->id) && after.at(b->id) == before.at(b->id));
    check_transfer(scene, a->id, mesh->id, uvs);
    Scene back;
    CHECK(load_scene_text(save_scene_text(scene), back, error));
    check_transfer(back, a->id, mesh->id, uvs);
    CHECK(blockout_pair::show(scene, *mesh, true));
    CHECK(routes_for(scene, after) == before);
    CHECK(blockout_pair::show(scene, *mesh, false));
    scene.destroy(group);
    CHECK(routes_for(scene, after).empty());
  });

  test("Extracting a piece keeps the host on Live Link and leaves unrelated lighting alone", [] {
    Scene scene;
    auto *host = scene.create("Hall");
    host->add<Blockout>();
    auto *piece = scene.create("Panel", host);
    piece->add<BlockoutPiece>();
    auto *lamp = scene.create("Lamp", piece);
    lamp->add<Light>()->intensity = 7;
    auto *hidden = scene.create("Unlit", piece);
    hidden->add<Light>();
    hidden->active = false;
    auto *other = scene.create("Lintel", host);
    other->add<BlockoutPiece>();
    other->set_world_position({3, 0, 0});
    std::string error;
    CHECK(rebuild_blockout_preview(*host, error));
    const auto before = routes_for(scene);
    CHECK(before.size() == 1 && before.count(host->id));
    std::vector<std::string> details;
    auto *mesh = extract_blockout_pieces(scene, {piece->id}, false, false, details, error);
    CHECK(mesh);
    if (!mesh) return;
    const auto after = routes_for(scene, before);
    CHECK(after.size() == 2 && after.count(host->id) && after.count(piece->id) && !after.count(mesh->id));
    CHECK(link_update::visible(scene, piece->id) == mesh);
    CHECK(lamp->active_in_hierarchy() && lamp->parent == piece && lamp->get<Light>() && lamp->get<Light>()->intensity == 7);
    CHECK(hidden->parent == piece && !hidden->active && hidden->get<Light>());
    CHECK(blockout_pair::show(scene, *mesh, true));
    CHECK(rebuild_blockout_preview(*host, error));
    CHECK(routes_for(scene, after) == before);
  });

  test("Ctrl+J cannot consume a linked Blockout mesh in either selection order", [] {
    Editor ed;
    ed.init_headless(1280,840);
    auto &scene = ed.scene();
    auto *source = scene.create("Room");
    source->add<Blockout>();
    scene.create("Panel",source)->add<BlockoutPiece>();
    std::string error;
    CHECK(rebuild_blockout_preview(*source,error));
    auto *peer = blockout_pair::convert(scene,*source);
    CHECK(peer);
    if (!peer) return;
    CHECK(!link_update::visible(scene, source->children.front()->id));
    auto *lamp = scene.create("Lamp", source->children.front());
    lamp->add<Light>();
    CHECK(link_update::visible(scene, lamp->id) == lamp && !lamp->active_in_hierarchy());
    auto *plain = scene.create("Plain");
    plain->add<MeshFilter>()->mesh = mesh_copy_bare(*peer->mesh_filter()->mesh);
    plain->add<MeshRenderer>();
    const auto a = source->id, b = peer->id, c = plain->id;
    const auto count = plain->mesh_filter()->mesh->face_count();
    ed.mark_changed_for_test("Linked room");
    for (bool reversed : {false,true}) {
      ed.select_object(reversed ? c : b);
      ed.select_object_add(reversed ? b : c);
      ed.step_frame_headless();
      platform::Event key;
      key.key = platform::KEY_J;
      key.mods = platform::MOD_CTRL;
      key.x = key.y = 500;
      key.type = platform::EventType::KeyDown;
      ed.step_frame_headless({key});
      key.type = platform::EventType::KeyUp;
      ed.step_frame_headless({key});
      CHECK(scene.find(b) && scene.find(c));
      if (!scene.find(b) || !scene.find(c)) return;
      CHECK(scene.find(b)->mesh_filter()->mesh->face_count() == count);
      CHECK(scene.find(c)->mesh_filter()->mesh->face_count() == count);
      CHECK(link_update::visible(scene,a) == scene.find(b));
    }
  });

  test("Delete preserves the last linked input until both sides are selected", [] {
    Editor ed;
    ed.init_headless(1280,840);
    auto &scene = ed.scene();
    auto *host = scene.create("Hall");
    host->add<Blockout>();
    auto *piece = scene.create("Panel", host);
    piece->add<BlockoutPiece>();
    auto *other = scene.create("Column", host);
    other->add<BlockoutPiece>();
    other->set_local_position({4,0,0});
    std::string error;
    std::vector<std::string> details;
    auto *mesh = extract_blockout_pieces(scene,{piece->id},true,false,details,error);
    CHECK(mesh);
    if (!mesh) return;
    const auto source = mesh->blockout_peer, peer = mesh->id, id = piece->id;
    ed.mark_changed_for_test("Linked panel");
    for (bool show : {false,true}) {
      if (show) CHECK(blockout_pair::show(scene,*mesh,true));
      ed.select_object(id);
      ed.command("delete");
      CHECK(scene.find(id) && scene.find(source) && scene.find(peer));
      if (!scene.find(id)) return;
    }
    ed.select_object(source);
    ed.select_object_add(peer);
    ed.command("delete");
    CHECK(!scene.find(id) && !scene.find(source) && !scene.find(peer));
    CHECK(scene.find(other->id) == other);
  });

  test("Showing a shared Blockout source does not allow converting a nested piece twice", [] {
    Scene scene;
    auto *host = scene.create("Hall");
    host->add<Blockout>();
    auto *piece = scene.create("Panel",host);
    piece->add<BlockoutPiece>();
    auto *other = scene.create("Column",host);
    other->add<BlockoutPiece>();
    other->set_local_position({4,0,0});
    std::string error;
    std::vector<std::string> details;
    auto *mesh = extract_blockout_pieces(scene,{piece->id},true,false,details,error);
    CHECK(mesh && blockout_pair::show(scene,*mesh,true));
    if (!mesh) return;
    const auto before = save_scene_text(scene,true);
    for (bool finished : {false,true}) {
      CHECK(!extract_blockout_pieces(scene,{piece->id},finished,false,details,error));
      CHECK(error.find("already belongs") != std::string::npos);
      CHECK(save_scene_text(scene,true) == before);
    }
    CHECK(blockout_pair::show(scene,*mesh,false));
    CHECK(link_update::visible(scene,mesh->blockout_peer) == mesh);
  });
}
