// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/visualgit/a126_visualgit_changes.h"
#include "../../../src/editor/artist126/visualgit/a126_visualgit_panel.h"

namespace {

namespace visual = bl::artist126::visualgit;
namespace git = bl::artist126::git;

constexpr size_t thumbnail_pixels = visual::preview_edge * visual::preview_edge;

void has_thumbnail(const visual::Preview &item) {
  CHECK(!item.label.empty());
  CHECK(item.pixels.size() == thumbnail_pixels);
}

void unavailable(const visual::Preview &item) {
  CHECK(!item.label.empty());
  CHECK(item.pixels.empty());
}

std::string single_pixel_bmp(char red, char green, char blue) {
  // BMP file and info headers, then one BGR pixel and the row padding byte.
  std::string bmp(58, '\0');
  bmp[0] = 'B';
  bmp[1] = 'M';
  bmp[2] = 58;
  bmp[10] = 54;
  bmp[14] = 40;
  bmp[18] = bmp[22] = bmp[26] = 1;
  bmp[28] = 24;
  bmp[54] = blue;
  bmp[55] = green;
  bmp[56] = red;
  return bmp;
}

std::string scene_with_prop(const char *x) {
  return std::string("blendity_scene 1\n"
                     "object 1 0 \"Floor\" 1\n"
                     "transform 0 0 0 0 0 0 1 1 1 1 0 0 0\n"
                     "end\n"
                     "object 2 0 \"Prop\" 1\n"
                     "transform ") + x + " 0 1 0 0 0 1 1 1 1 0 0 0\nend\n";
}

project_git::Result changed_project() {
  project_git::Result status;
  status.ok = status.has_repository = true;
  status.snapshot = "reviewed";
  status.entries = {
      {' ', 'M', "Game/scenes/Hall.scene", {}},
      {'?', '?', "Game/materials/Brass.mat", {}},
      {' ', 'M', "Shared/Sign.obj", {}},
      {'!', '!', "Game/Temp/Draft.png", {}},
      {' ', 'M', "Game/model/Window.OBJ", {}},
      {' ', 'M', "Game/lighting/lightmap-hall.png", {}},
      {' ', 'M', "README", {}},
      {'?', '?', "Game/model/Frame.obj", {}},
  };
  return status;
}

}  // namespace

void test_a126_visualgit() {
  test("Visual Git: changed asset versions have different, repeatable thumbnails", [] {
    const std::string vertices = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n";
    std::string old_model = vertices + "f 1 2 3\n";
    const std::string new_model = vertices + "f 1 2 3 4\n";
    const auto before = visual::preview("Room.OBJ", old_model);
    const auto after = visual::preview("Room.OBJ", new_model);
    has_thumbnail(before);
    has_thumbnail(after);
    CHECK(before.pixels != after.pixels);
    CHECK(old_model == vertices + "f 1 2 3\n");
    CHECK(visual::preview("Room.OBJ", old_model).pixels == before.pixels);

    const auto brass = visual::preview("Brass.mat", "blendity_material 1\nBase_Color 1 0 0\n");
    const auto glass = visual::preview("Glass.mtl", "newmtl Glass\nKd 0 0 1\nd 0.5\n");
    has_thumbnail(brass);
    has_thumbnail(glass);
    CHECK(std::all_of(brass.pixels.begin(), brass.pixels.end(), [](uint32_t px) { return px == 0xffff0000; }));
    CHECK(std::all_of(glass.pixels.begin(), glass.pixels.end(), [](uint32_t px) { return px == 0x800000ff; }));

    std::string image = single_pixel_bmp(0, 0, char(255));
    const auto blue = visual::preview("Tile.bmp", image);
    const auto green = visual::preview("Tile.bmp", single_pixel_bmp(0, char(255), 0));
    has_thumbnail(blue);
    has_thumbnail(green);
    CHECK(std::all_of(blue.pixels.begin(), blue.pixels.end(), [](uint32_t px) { return px == 0xff0000ff; }));
    CHECK(std::all_of(green.pixels.begin(), green.pixels.end(), [](uint32_t px) { return px == 0xff00ff00; }));
    CHECK(image == single_pixel_bmp(0, 0, char(255)));

    const auto original_scene = visual::preview("Room.scene", scene_with_prop("0"));
    const auto moved_prop = visual::preview("Room.scene", scene_with_prop("3"));
    has_thumbnail(original_scene);
    has_thumbnail(moved_prop);
    CHECK(original_scene.pixels != moved_prop.pixels);
  });

  test("Visual Git: missing, malformed and oversized versions report unavailable previews", [] {
    unavailable(visual::preview("Missing.bmp", {}));
    unavailable(visual::preview("Binary.blend", "unsupported asset"));
    unavailable(visual::preview("Broken.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nf 1 2 4\n"));
    unavailable(visual::preview("Broken.scene", scene_with_prop("NaN")));
    unavailable(visual::preview("Broken.bmp", single_pixel_bmp(0, 0, 0).substr(0, 56)));
    unavailable(visual::preview("TooLarge.obj", std::string(visual::preview_max_bytes + 1, ' ')));
    has_thumbnail(visual::preview("Good.bmp", single_pixel_bmp(char(255), 0, 0)));
  });

  test("Visual Git: artist changes are grouped, with excluded and ignored rows still visible", [] {
    const auto status = changed_project();
    const auto panel = visual::changes(status, {"Game/materials/Brass.mat"});
    const std::vector<size_t> grouped = {2, 4, 7, 1, 3, 5, 0, 6};
    const std::vector<std::string> selected = {
        "Game/scenes/Hall.scene", "Shared/Sign.obj", "Game/model/Window.OBJ",
        "Game/lighting/lightmap-hall.png", "README", "Game/model/Frame.obj"};
    CHECK(panel.error.empty());
    CHECK(!panel.manual);
    CHECK(panel.paths == selected);
    CHECK(panel.grouped == grouped);
    CHECK(visual::group_label(status.entries[4].path) == "Modeling");
    CHECK(visual::group_label(status.entries[1].path) == "Materials");
    CHECK(visual::group_label(status.entries[5].path) == "Lighting");
    CHECK(visual::group_label(status.entries[0].path) == "Scenes");
    CHECK(visual::group_label(status.entries[6].path) == "Other");

    std::vector<std::string> exclude_all;
    for (const auto &entry : status.entries) exclude_all.push_back(entry.path);
    const auto empty = visual::changes(status, exclude_all);
    CHECK(empty.error.empty());
    CHECK(empty.paths.empty());
    CHECK(empty.grouped == grouped);
  });

  test("Visual Git: commit scope narrows working files and preserves partial staging", [] {
    auto status = changed_project();
    git::ScopeRequest scope;
    scope.scope = git::Scope::Project;
    scope.project_prefix = "Game";
    const std::vector<std::string> project_paths = {
        "Game/scenes/Hall.scene", "Game/model/Window.OBJ", "Game/lighting/lightmap-hall.png",
        "Game/model/Frame.obj"};
    const auto project = visual::changes(status, {"Game/materials/Brass.mat"}, scope);
    CHECK(project.error.empty());
    CHECK(!project.manual);
    CHECK(project.paths == project_paths);

    scope.scope = git::Scope::Feature;
    scope.feature = "modeling";
    const auto modeling = visual::changes(status, {"Game/model/Frame.obj"}, scope);
    CHECK(modeling.error.empty());
    CHECK(!modeling.manual);
    CHECK((modeling.paths == std::vector<std::string>{"Game/model/Window.OBJ"}));

    status.entries[2].index = 'M';  // Shared file has separate staged and working versions.
    const auto staged = visual::changes(status, {}, scope);
    CHECK(staged.error.empty());
    CHECK(staged.manual);
    CHECK((staged.paths == std::vector<std::string>{"Shared/Sign.obj"}));
    CHECK(status.entries[2].index == 'M' && status.entries[2].working_tree == 'M');
    const auto omit_staged = visual::changes(status, {"Shared/Sign.obj"}, scope);
    CHECK(omit_staged.manual);
    CHECK(omit_staged.error.empty());
    CHECK(omit_staged.paths.empty());
  });

  test("Visual Git: ignored inventory requires manual staging for an ignored tracked file", [] {
    project_git::Result status;
    status.ok = status.has_repository = true;
    status.snapshot = "clean-inventory";
    const std::string tracked_ignored = "Game/materials/Generated.png";
    status.ignored_paths = {"Game/Temp/cache.tmp", tracked_ignored};

    const auto clean = visual::changes(status, {});
    CHECK(clean.error.empty());
    CHECK(!clean.manual);
    CHECK(clean.paths.empty());
    CHECK(clean.grouped.empty());

    status.snapshot = "working-inventory";
    status.entries = {{' ', 'M', tracked_ignored, {}}, {'?', '?', "Game/materials/Brass.mat", {}}};
    const auto working = visual::changes(status, {});
    CHECK(working.error.empty());
    CHECK(!working.manual);
    CHECK((working.paths == std::vector<std::string>{"Game/materials/Brass.mat"}));
    CHECK((working.grouped == std::vector<size_t>{0, 1}));

    status.snapshot = "staged-inventory";
    status.entries[0].index = 'M';
    const auto staged = visual::changes(status, {});
    CHECK(staged.error.empty());
    CHECK(staged.manual);
    CHECK((staged.paths == std::vector<std::string>{tracked_ignored}));
    CHECK(staged.grouped == working.grouped);
  });

  test("Visual Git: a PNG lightmap is selected by Lighting feature scope", [] {
    const auto status = changed_project();
    git::ScopeRequest scope;
    scope.scope = git::Scope::Feature;
    scope.project_prefix = "Game";
    scope.feature = "lighting";
    const auto lighting = visual::changes(status, {}, scope);
    CHECK(lighting.error.empty());
    CHECK((lighting.paths == std::vector<std::string>{"Game/lighting/lightmap-hall.png"}));

    scope.feature = "materials";
    const auto materials = visual::changes(status, {}, scope);
    CHECK(materials.error.empty());
    CHECK((materials.paths == std::vector<std::string>{"Game/materials/Brass.mat"}));
    CHECK(materials.grouped == lighting.grouped);
  });

  test("Visual Git: changed lightmap sidecars follow the unchanged asset", [] {
    auto status = changed_project();
    status.entries = {{' ', 'M', "Game/lightmap-room.png.meta", {}},
                      {' ', 'M', "Game/lightmap-room.png.import", {}}};
    git::ScopeRequest scope;
    scope.scope = git::Scope::Feature;
    scope.feature = "lighting";
    const auto lighting = visual::changes(status, {}, scope);
    CHECK(lighting.paths.size() == 2);
    CHECK(visual::group_label(status.entries.front().path) == "Lighting");
    scope.feature = "materials";
    CHECK(visual::changes(status, {}, scope).paths.empty());
  });

  test("Visual Git: conflicted paths stay visible and block commit selection", [] {
    auto status = changed_project();
    status.entries[0].index = status.entries[0].working_tree = 'U';
    const auto panel = visual::changes(status, {"Game/scenes/Hall.scene"});
    CHECK(!panel.error.empty());
    CHECK(panel.paths.empty());
    CHECK(panel.grouped.size() == status.entries.size());
    CHECK(std::find(panel.grouped.begin(), panel.grouped.end(), 0) != panel.grouped.end());

    status.ok = false;
    status.error = "Could not read the status";
    const auto unavailable_status = visual::changes(status, {});
    CHECK(unavailable_status.error == status.error);
    CHECK(unavailable_status.paths.empty());
    CHECK(unavailable_status.grouped.empty());
  });

  test("Visual Git: conflict choices apply only to the reviewed path and current snapshot", [] {
    const std::string path = "Game/scenes/Hall.scene";
    const std::string snapshot = "merge-status";
    visual::Panel comparison;
    CHECK(!comparison.reviewed_conflict(path, snapshot));

    comparison.path = path;
    CHECK(!comparison.reviewed_conflict(path, {}));  // A regular diff has no conflict snapshot.
    comparison.conflict_snapshot = snapshot;
    CHECK(comparison.reviewed_conflict(path, snapshot));
    CHECK(!comparison.reviewed_conflict("Game/scenes/Other.scene", snapshot));
    CHECK(!comparison.reviewed_conflict(path, "new-status"));
    CHECK(!comparison.reviewed_conflict(path, {}));
    CHECK(!comparison.reviewed_conflict({}, snapshot));

    comparison = {};  // A canceled comparison leaves no review to act on.
    CHECK(!comparison.reviewed_conflict(path, snapshot));
  });
}
