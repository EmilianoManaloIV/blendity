// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/core/project_files.h"

void test_a126_quality_policy();

namespace {

void check_legacy_plane(const Scene &scene, float height) {
  CHECK(scene.name == "Legacy");
  CHECK(scene.objects().size() == 1);
  const GameObject *plane = scene.find(1);
  CHECK(plane != nullptr);
  if (!plane) return;
  CHECK(plane->name == "Plane");
  CHECK(plane->active && plane->parent == nullptr);
  CHECK_NEAR(plane->local().position.y, height, 1e-6f);
  const MeshFilter *filter = plane->mesh_filter();
  CHECK(filter && filter->mesh);
  if (!filter || !filter->mesh) return;
  CHECK(filter->mesh->positions.size() == 121);
  CHECK(filter->mesh->face_count() == 100);
  CHECK(filter->mesh->uvs.size() == 400);
}

}  // namespace

void test_a126_quality() {
  test_a126_quality_policy();
  test("artist126 compatibility: an older scene opens, saves and recovers under a Unicode project path", [] {
    const auto run = test_run_dir(test_dir(), test_run_stamp(), std::random_device{}());
    const std::string project = fs::join(run, u8"1251 scene \u65e7\u7248");
    const std::string fixture = "tests/fixtures/sky_sun_bakes/gradient/Legacy.scene";
    std::string copy, error, original;
    const bool ready = project_files::create(project, error)
        && project_files::reserve_scene(project, u8"Legacy \u65e7\u7248", copy, error)
        && fs::read_file(fixture, original)
        && fs::copy_file(fixture, copy);
    CHECK(ready);
    if (!ready) return;

    constexpr float original_height = 0.5f;
    constexpr float edited_height = 1.25f;
    Scene scene;
    const bool opened = load_scene(copy, scene, error);
    CHECK(opened);
    if (!opened) return;
    check_legacy_plane(scene, original_height);
    GameObject *plane = scene.find(1);
    if (!plane) return;

    CHECK(project_files::checkpoint(project, "Legacy", original, error));
    const auto history = project_files::history(project);
    CHECK(history.size() == 1);
    if (history.size() != 1) return;
    CHECK(project_files::recovery_path(project, history.front()));

    Transform moved = plane->local();
    moved.position.y = edited_height;
    plane->set_local(moved);
    const auto migrated = scene_file_bytes(scene);
    CHECK(project_files::replace_scene(copy, migrated));
    Scene reopened;
    CHECK(load_scene(copy, reopened, error));
    check_legacy_plane(reopened, edited_height);

    CHECK(!project_files::replace_scene(copy, {}));
    std::string retained;
    CHECK(fs::read_file(copy, retained) && retained == migrated);

    // Stop inside the signature, which the scene reader requires even for older files.
    CHECK(fs::write_file(copy, migrated.substr(0, 8)));
    CHECK(!load_scene(copy, reopened, error));
    CHECK(!error.empty());
    check_legacy_plane(reopened, edited_height);

    std::string backup, restored, fixture_bytes;
    CHECK(fs::read_file(history.front(), backup) && backup == original);
    CHECK(project_files::replace_scene(copy, backup));
    CHECK(fs::read_file(copy, restored) && restored == original);
    CHECK(fs::read_file(fixture, fixture_bytes) && fixture_bytes == original);
    Scene recovered;
    CHECK(load_scene(copy, recovered, error));
    check_legacy_plane(recovered, original_height);
  });
}
