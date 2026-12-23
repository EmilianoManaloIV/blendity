// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/blockout_object.h"
#include "../../src/scene/vg124/baked.h"

namespace {
using bl::vg124::recover_baked_rooms;

struct MansionBake {
  std::unique_ptr<Scene> scene = std::make_unique<Scene>();
  GameObject *root = scene->create("Parent");
  GameObject *owner = scene->create("Mansion", root);
  GameObject *holder = scene->create("Archived sources", owner);
  GameObject *rooms[3]{};
  MeshFilter *filter = owner->add<MeshFilter>();
  BlockoutBaked *bake = nullptr;

  MansionBake() {
    // A/B/C air bounds in fixtures/vg124/mansion.json. Nest B to exercise transform composition.
    auto *live = owner->add<Blockout>();
    for (int i = 0; i < 3; ++i) {
      auto *parent = holder;
      if (i == 1) {
        parent = scene->create("Wing", holder);
        parent->set_local_position({4.25f, 0, 0});
      }
      rooms[i] = scene->create(std::string(1, char('A' + i)), parent);
      rooms[i]->set_local_position({i == 2 ? 10.5f : 2.f, 2, 2});
      auto *piece = rooms[i]->add<BlockoutPiece>();
      piece->room = true;
      piece->size = {4, 4, 4};
    }
    std::vector<blockout::Piece> pieces;
    blockout::Settings settings;
    blockout_snapshot(*owner, pieces, settings);
    filter->mesh = std::make_shared<Mesh>();
    CHECK(blockout::build(pieces, settings, *filter->mesh));
    auto &mesh = *filter->mesh;
    mesh.uvs.assign(mesh.corner_verts.size(), Vec2{0.25f, 0.75f});
    mesh.touch();
    owner->remove_component(live);
    holder->active = false;
    bake = owner->add<BlockoutBaked>();
    bake->pieces_id = std::to_string(holder->id);
    bake->mesh_hash = std::to_string(blockout_mesh_hash(mesh));
    root->set_local_scale({-2, 1, 3});
    owner->set_local_position({7, -3, 1});
  }

  void expect_refusal() const {
    const auto result = recover_baked_rooms(*owner);
    CHECK(!result.error.empty() && result.rooms.empty());
  }
};
}  // namespace

void run_vg124_1030_tests() {
  test("Baked rooms keep distinct A/B/C interiors under a mirrored parent without unbaking", [] {
    MansionBake f;
    auto *renderer = f.owner->add<MeshRenderer>();
    const auto material = std::make_shared<Material>();
    renderer->materials = {material};
    auto *collider = f.owner->add<ColliderComponent>();
    collider->fit = false;
    collider->size = {13, 5, 5};
    const auto mesh = f.filter->mesh;
    const auto hash = blockout_mesh_hash(*mesh);
    for (int pass = 0; pass < 2; ++pass) {
      const auto result = recover_baked_rooms(*f.owner);
      CHECK(result.error.empty() && result.rooms.size() == 3 && result.revision == hash);
      for (int i = 0; i < 3; ++i) {
        const auto it = std::find_if(result.rooms.begin(), result.rooms.end(),
                                     [&](const auto &r) { return r.source == f.rooms[i]->id; });
        CHECK(it != result.rooms.end());
        if (it == result.rooms.end()) continue;
        CHECK(it->owner == f.owner->id && it->label == f.rooms[i]->name);
        const float x = 4.25f * i;
        CHECK(length(it->local.point(-it->half_extents) - Vec3{x, 0, 0}) < 1e-5f);
        CHECK(length(it->local.point(it->half_extents) - Vec3{x + 4, 4, 4}) < 1e-5f);
        CHECK(!f.rooms[i]->active_in_hierarchy() && f.rooms[i]->active);
      }
      CHECK(!f.holder->active && f.owner->get<BlockoutBaked>() == f.bake && !f.owner->get<Blockout>());
      CHECK(f.filter->mesh == mesh && mesh->has_uvs() && blockout_mesh_hash(*mesh) == hash);
      CHECK(renderer->materials.size() == 1 && renderer->materials.front() == material);
      CHECK(f.owner->get<ColliderComponent>() == collider && !collider->fit && collider->size.x == 13);
      std::reverse(f.holder->children.begin(), f.holder->children.end());
      f.holder->name = "Renamed";
      f.rooms[1]->name = "A";
    }
  });

  test("Baked rooms stop resolving after a mesh edit or an evaluated array", [] {
    MansionBake f;
    const auto saved = f.filter->mesh;
    if (saved->positions.empty()) return;
    auto &edited = *mesh_make_mutable(f.filter->mesh);
    edited.positions.front().x += 1;
    edited.touch();
    f.expect_refusal();
    f.filter->mesh = saved;
    CHECK(recover_baked_rooms(*f.owner).rooms.size() == 3);
    auto *array = f.owner->add<ArrayModifier>();
    array->count = 2;
    f.expect_refusal();
    array->enabled = false;
    CHECK(recover_baked_rooms(*f.owner).rooms.size() == 3);
  });

  test("Incomplete older bakes and duplicate room IDs never yield a partial selection", [] {
    MansionBake f;
    const auto hash = f.bake->mesh_hash;
    f.bake->mesh_hash.clear();
    f.expect_refusal();
    f.bake->mesh_hash = hash;
    f.holder->name = kBlockoutPiecesName;
    f.bake->pieces_id.clear();
    f.expect_refusal();
    f.bake->pieces_id = std::to_string(f.holder->id);
    f.holder->active = true;
    f.expect_refusal();
    f.holder->active = false;
    const auto id = f.rooms[2]->id;
    f.rooms[2]->id = f.rooms[0]->id;
    f.expect_refusal();
    f.rooms[2]->id = 0;
    f.expect_refusal();
    f.rooms[2]->id = id;
    CHECK(recover_baked_rooms(*f.owner).rooms.size() == 3);
    f.owner->remove_component(f.bake);
    f.expect_refusal();
  });

  test("Moving retained C outside the baked mesh prevents recovery until restored", [] {
    MansionBake f;
    auto *c = f.rooms[2];
    const Vec3 original = c->local().position;
    CHECK(recover_baked_rooms(*f.owner).rooms.size() == 3);
    c->set_local_position({10000, original.y, original.z});
    f.expect_refusal();
    c->set_local_position(original);
    const auto restored = recover_baked_rooms(*f.owner);
    CHECK(restored.error.empty() && restored.rooms.size() == 3);
    CHECK(std::any_of(restored.rooms.begin(), restored.rooms.end(), [&](const auto &room) {
      return room.source == c->id && length(room.local.translation() - original) < 1e-5f;
    }));
  });

  test("Baked rooms reject displaced holders, collapsed transforms and invalid source dimensions", [] {
    MansionBake f;
    f.holder->set_local_position({1, 0, 0});
    f.expect_refusal();
    f.holder->set_local_position({});
    f.root->set_local_scale({0, 1, 1});
    f.expect_refusal();
    f.root->set_local_scale({1, 1, 1});
    f.rooms[2]->set_local_scale({1, 0, 1});
    f.expect_refusal();
    f.rooms[2]->set_local_scale({1, 1, 1});
    auto *piece = f.rooms[2]->get<BlockoutPiece>();
    piece->size.y = 0;
    f.expect_refusal();
    piece->size.y = std::numeric_limits<float>::quiet_NaN();
    f.expect_refusal();
  });

  test("Disabled pieces and curved rooms contribute no substitute boxes", [] {
    MansionBake f;
    f.rooms[0]->get<BlockoutPiece>()->enabled = false;
    f.rooms[1]->get<BlockoutPiece>()->shape = static_cast<int>(blockout::Shape::Cylinder);
    const auto result = recover_baked_rooms(*f.owner);
    CHECK(result.error.empty() && result.skipped == 1);
    CHECK(result.rooms.size() == 1 && result.rooms.front().source == f.rooms[2]->id);
    f.rooms[2]->active = false;
    f.expect_refusal();
  });
}
