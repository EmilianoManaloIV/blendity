// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/scene/blockout_object.h"

namespace {
constexpr const char *room_root = "examples/artist126/room";

void check_room(const Scene &scene) {
  GameObject *editable = scene.find_by_name("Editable Room");
  GameObject *baked = scene.find_by_name("Baked Room");
  CHECK(editable && editable->get<Blockout>());
  CHECK(baked && baked->get<BlockoutBaked>());
  if (!editable || !baked) return;
  const GameObject *holder = blockout_pieces_holder(*baked);
  CHECK(holder && !holder->active);
  GameObject *stairs = scene.find_by_name("Staircase");
  CHECK(stairs && stairs->get<BlockoutPiece>() && stairs->active_in_hierarchy());
  GameObject *ramp = scene.find_by_name("Handmade Ramp");
  CHECK(ramp && ramp->get<MeshFilter>() && ramp->get<MeshFilter>()->mesh && !ramp->get<Blockout>());
  for (GameObject *room : {editable, baked}) {
    auto *filter = room->get<MeshFilter>();
    auto *renderer = room->get<MeshRenderer>();
    CHECK(filter && filter->mesh && renderer);
    if (!filter || !filter->mesh || !renderer) continue;
    const Mesh &mesh = *filter->mesh;
    if (auto *snapshot = room->get<BlockoutBaked>()) {
      CHECK(snapshot->mesh_hash == std::to_string(blockout_mesh_hash(mesh)));
    }
    CHECK(mesh.uvs.size() == mesh.corner_verts.size());
    CHECK(mesh.face_material.size() == mesh.face_count());
    CHECK(mesh.face_material.size() > 12);
    for (size_t i = 0; i < mesh.face_material.size(); ++i) {
      const int expected = i < 6 ? 3 : i == 6 ? 0 : i == 7 ? 2 : i < 12 ? 1 : 4;
      CHECK(mesh.face_material[i] == expected);
    }
    const auto &slots = renderer->materials;
    CHECK(slots.size() == 6);
    if (slots.size() != 6) continue;
    CHECK(!slots[5]);
    CHECK(slots[1] && slots[2]);
    if (!slots[1] || !slots[2]) continue;
    CHECK(slots[1]->name == (room == editable ? "Room Walls" : "Room Walls Copy"));
    CHECK(slots[1]->base_map.path == "Assets/room/wall/albedo.png");
    CHECK(slots[1]->normal_map.path == "Assets/room/wall/normal.png");
    CHECK(slots[1]->roughness_map.path == "Assets/room/wall/roughness.png");
    CHECK(slots[2]->name == "Office Ceiling");
    CHECK(slots[2]->base_map.path == "Assets/room/ceiling/albedo.png");
  }
}
}  // namespace

void test_a126_room() {
  test("Office Ceiling material opens with the patterned map instead of the wall map", [] {
    Material ceiling;
    std::string text, error;
    CHECK(fs::read_file(fs::join(room_root, "Assets/room/materials/Office Ceiling.mat"), text));
    CHECK(load_material_text(text, ceiling));
    CHECK(ceiling.base_map.path == "Assets/room/ceiling/albedo.png");
    Bitmap image;
    CHECK(load_image(fs::join(room_root, "Assets/room/ceiling/albedo.png"), image, error));
    CHECK(image.width == 4 && image.height == 4 && image.rgba8.size() == 64);
    if (image.rgba8.size() != 64) return;
    const auto &p = image.rgba8;
    CHECK(p[0] == 240 && p[1] == 30 && p[2] == 22 && p[3] == 255);
    CHECK(p[60] == 242 && p[61] == 211 && p[62] == 25 && p[63] == 255);
  });
  test("Room ceiling, shared wall maps and blank slot survive a native scene round trip", [] {
    Scene scene, reopened;
    std::string error;
    const bool loaded = load_scene(fs::join(room_root, "room.scene"), scene, error);
    CHECK(loaded);
    if (!loaded) return;
    check_room(scene);
    const bool restored = load_scene_text(save_scene_text(scene), reopened, error);
    CHECK(restored);
    if (restored) check_room(reopened);
  });
}
