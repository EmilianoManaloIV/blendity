// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/commands.h"
#include "../../src/scene/vg124/save.h"
#include "../../src/scene/vg124/runtime.h"

namespace {
using namespace bl::vg124;

size_t solid_faces(const Scene &scene, OwnerId id) {
  auto *owner = scene.find(id);
  auto *solid = owner ? owner->get<ColliderComponent>() : nullptr;
  auto *filter = owner ? owner->get<MeshFilter>() : nullptr;
  CHECK(solid && solid->enabled && solid->shape == 4);
  CHECK(filter && filter->mesh && filter->mesh->face_count() > 0);
  return filter && filter->mesh ? filter->mesh->face_count() : 0;
}

void check_room(const Scene &scene, GroupId id, const std::vector<MemberId> &members,
                const char *purpose, const char *key) {
  auto *group = find_group(scene.volume_groups, id);
  CHECK(group && group->enabled);
  if (!group) return;
  CHECK(group->members == members);
  CHECK(group->profile_keys == std::vector<std::string>{std::to_string(id + 200)});
  for (auto member_id : members) {
    auto *member = find_member(scene.volume_groups, member_id);
    CHECK(member && member->enabled && member->shape == Shape::Box);
    CHECK(member && member->owner == (member_id == 4 ? 11u : 10u));
  }
  const auto &profiles = scene.volume_profiles.profiles;
  auto profile = std::find_if(profiles.begin(), profiles.end(),
                              [id](const Profile &p) { return p.id == id + 200; });
  CHECK(profile != profiles.end() && profile->purpose == purpose);
  if (key) CHECK(profile != profiles.end() && profile->key == key);
}

void check_example(const char *name, const std::vector<MemberId> &first, MemberId second,
                   const char *purpose, const char *other) {
  Scene scene;
  std::string error;
  const auto path = std::string("examples/vg124/") + name + ".scene";
  const bool loaded = load_scene(path, scene, error);
  CHECK(loaded);
  if (!loaded) {
    std::printf("%s: %s\n", path.c_str(), error.c_str());
    return;
  }
  CHECK(valid_model(scene.volume_groups));
  CHECK(valid_catalog(scene.volume_profiles));
  CHECK(scene.volume_groups.groups.size() == 2);
  CHECK(scene.volume_groups.members.size() == first.size() + 1);
  const bool checkpoints = std::string(purpose) == "checkpoint";
  check_room(scene, 100, first, purpose, checkpoints ? "gate.west" : nullptr);
  check_room(scene, 101, {second}, other, checkpoints ? "gate.east" : nullptr);
  const auto faces = solid_faces(scene, 10);
  const bool mansion = std::string(name) == "mansion";
  const auto annex = mansion ? solid_faces(scene, 11) : 0;

  Scene reopened;
  CHECK(load_scene_text(save_scene_text(scene), reopened, error));
  CHECK(save_volumes(reopened) == save_volumes(scene));
  GroupCommand remove;
  remove.op = GroupOp::Delete;
  remove.group = 100;
  CHECK(apply_group_command(reopened.volume_groups, reopened.volume_profiles, remove).changed);
  CHECK(load_scene_text(save_scene_text(reopened), scene, error));
  CHECK(scene.volume_groups.groups.size() == 1 && !find_group(scene.volume_groups, 100));
  check_room(scene, 101, {second}, other, checkpoints ? "gate.east" : nullptr);
  CHECK(solid_faces(scene, 10) == faces);
  if (mansion) CHECK(solid_faces(scene, 11) == annex);
}
} // namespace

void run_vg124_1052_tests() {
  test("Mansion keeps both baked solids when the three-room group is removed", [] {
    check_example("mansion", {1, 3, 4}, 2, "trigger", "trigger");
  });
  test("Underwater room keeps water when the adjoining trigger boxes are ungrouped", [] {
    check_example("underwater", {1, 2}, 3, "trigger", "water");
  });
  test("Removing the west checkpoint preserves the east checkpoint binding", [] {
    check_example("checkpoints", {1}, 2, "checkpoint", "checkpoint");
  });
  test("The Lobby probe holds full weight at the seam while Pool overlaps", [] {
    Scene scene;
    std::string error;
    CHECK(load_scene("examples/vg124/underwater.scene", scene, error));
    int enters = 0, exits = 0;
    for (float x : {-1.f, 0.5f, 3.75f, 4.f, 4.25f, 7.5f, 9.f}) {
      sample_volumes(scene, {{200, {x, 2, 2}}}, 1.f / 60);
      for (const auto &event : volume_events(scene)) {
        if (event.group != 100) continue;
        enters += event.kind == EventKind::Enter;
        exits += event.kind == EventKind::Exit;
      }
      double lobby = 0;
      bool pool = false;
      for (const auto &w : volume_runtime(scene).weights) {
        if (w.group == 100) lobby = w.weight;
        if (w.group == 101) pool = true;
      }
      const bool seam = x >= 3.75f && x <= 4.25f;
      CHECK(pool == seam);
      CHECK(lobby == (seam ? 1.0 : (x < 0 || x > 8 ? 0.0 : 0.5)));
    }
    CHECK(enters == 1 && exits == 1);
  });
  test("A damaged group record leaves the scene intact and legacy scenes load without groups", [] {
    Scene scene;
    std::string error;
    CHECK(load_scene("examples/vg124/checkpoints.scene", scene, error));
    const auto original = save_volumes(scene);
    const auto faces = solid_faces(scene, 10);
    CHECK(!load_scene_text("blendity_scene 1\nvolume_groups vg1\n", scene, error));
    CHECK(!error.empty() && save_volumes(scene) == original);
    CHECK(solid_faces(scene, 10) == faces);

    auto legacy = save_scene_text(scene);
    const auto start = legacy.find("\nvolume_groups ");
    CHECK(start != std::string::npos);
    if (start == std::string::npos) return;
    legacy.erase(start, legacy.find('\n', start + 1) - start);
    CHECK(load_scene_text(legacy, scene, error));
    CHECK(scene.volume_groups.groups.empty() && scene.volume_groups.members.empty());
    CHECK(scene.volume_profiles.profiles.empty() && scene.volume_profiles.bindings.empty());
    CHECK(solid_faces(scene, 10) == faces);
  });
}
