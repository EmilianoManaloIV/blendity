// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_settings.h"
#include "../src/scene/blockout_intersections.h"
#include "../src/scene/blockout_object.h"

#include <cstdlib>
#include <filesystem>

using namespace bl;

namespace {

GameObject *add_shell(Scene &scene, const char *name, float x) {
  auto *owner = scene.create(name);
  owner->add<Blockout>();
  owner->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  owner->add<MeshRenderer>();
  auto *shell = scene.create("Shell", owner);
  shell->set_local_position({x, 1.5f, 0});
  auto *piece = shell->add<BlockoutPiece>();
  piece->room = true;
  piece->size = {4, 3, 4};
  return owner;
}

bool join_rooms(Scene &scene) {
  auto *west = add_shell(scene, "Connected West", 10);
  auto *east = add_shell(scene, "Connected East", 14.2f);
  std::string error;
  BlockoutJoinPreview preview;
  if (!blockout_preview_intersections(scene, {west->id, east->id}, preview, error) ||
      preview.walls.size() != 1 || !preview.walls.front().warning.empty()) return false;
  auto &wall = preview.walls.front();
  wall.choice = BlockoutJoinChoice::Doorway;
  wall.width = wall.span + 1;
  const auto before = save_scene_text(scene);
  if (blockout_smart_combine(scene, preview, error) || before != save_scene_text(scene)) return false;
  wall.width = 1.2f;
  wall.head = 2.1f;
  auto *group = blockout_smart_combine(scene, preview, error);
  if (!group || west->parent != group || east->parent != group) return false;
  for (auto *owner : {west, east}) {
    if (owner->children.size() != 2) return false;
    auto *door = owner->children.back()->get<BlockoutPiece>();
    if (!door || door->opening != 1 || door->width != wall.width || door->head != wall.head) return false;
  }
  return true;
}

bool export_stage(Scene &scene, const std::string &target) {
  if (!std::filesystem::create_directory(target)) return false;
  if (target == "standalone_vr" &&
      !std::filesystem::copy_file("desktop/Blendity.settings", fs::join(target, "Blendity.settings"))) return false;
  project_settings::Store settings, check;
  return settings.read(target) && settings.set("target_platform", target) && settings.write(target) &&
         check.read(target) && check.get("target_platform") == target &&
         save_scene(scene, fs::join(target, "room.scene"));
}

bool prepare_connected_room() {
  Scene scene;
  std::string error;
  if (!load_scene("source/room.scene", scene, error) || !join_rooms(scene)) return false;
  std::vector<MeshFilter *> walls;
  for (int id = 10; id <= 15; ++id) {
    auto *object = scene.find(id);
    auto *filter = object ? object->get<MeshFilter>() : nullptr;
    if (!filter || !filter->mesh || !filter->mesh->has_uvs()) return false;
    if (!walls.empty() && filter->mesh != walls.front()->mesh) return false;
    walls.push_back(filter);
  }
  if (!export_stage(scene, "desktop")) return false;
  // Edit the source once, retaining shared ownership across all six placements.
  auto &mesh = mesh_make_mutable(walls.front()->mesh);
  for (auto &v : mesh->positions) v.x *= 4.f / 3.f;
  mesh->touch();
  for (auto *wall : walls) wall->mesh = mesh;
  return export_stage(scene, "standalone_vr");
}

}  // namespace

void tests_connected_room127() {
  test("Connected room rejects an oversized door and cuts both shells", [] {
    Scene scene;
    CHECK(join_rooms(scene));
  });
  const char *enabled = std::getenv("BLENDITY_CONNECTED_ROOM127");
  if (enabled && std::string(enabled) == "1") {
    test("Connected room exports both platform stages", [] { CHECK(prepare_connected_room()); });
  }
}
