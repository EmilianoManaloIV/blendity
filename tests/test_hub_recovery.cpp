// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_projects.h"
#include "../src/core/hub_recovery.h"
#include "../src/core/project_files.h"
#include "../src/editor/hub_open.h"

namespace {
namespace disk = std::filesystem;
using namespace bl::hub_recovery;

std::string scratch_recovery() {
  auto dir = disk::absolute(disk::u8path(test_dir())) / ("loose-" + std::to_string(test_run_stamp()));
  disk::create_directory(dir);
  return disk::canonical(dir).generic_u8string();
}

// Native fields shared with tools/verification/room127.py, including the inline material fallback.
const std::string room =
    "blendity_scene 1\nscene \"Loose room\"\nworld\nSource 2\nHDRI \"Assets/studio.hdr\" 1\nend\n"
    "material 0 \"Assets/Wall.mat\"\nBase_Map \"Assets/wall color.png\" 0\nend\n"
    "object 10 0 \"Wall\" 1\ncomponent MeshRenderer 1\nMaterials 1 0\nend\nend\n";

std::string contents_of(const std::string &path) {
  std::string bytes;
  CHECK(fs::read_file(path, bytes));
  return bytes;
}
}  // namespace

void test_hub_recovery() {
  using namespace bl::hub_recovery;
  test("Loose scenes show each matching project and wait for a choice", [] {
    const auto dir = scratch_recovery(), prefs = dir + "/prefs", loose = dir + "/room.scene";
    const auto a = dir + "/A", b = dir + "/B";
    std::string error;
    CHECK(fs::write_file(loose, room));
    for (const auto &root : {a, b}) {
      CHECK(project_files::create(root, error));
      CHECK(fs::write_file(root + "/Assets/Wall.mat", "blendity_material 1\nBase_Map \"Assets/wall color.png\" 0\n"));
      CHECK(hub_projects::remember(prefs, root));
    }
    const auto original = a + "/Assets/Scenes/renamed.scene";
    CHECK(fs::write_file(original, room));
    CHECK(project_files::remember(a, original, error));
    CHECK(fs::write_file(b + "/Assets/Scenes/room.scene", room + "\n"));
    CHECK(fs::write_file(b + "/Assets/wall color.png", "texture"));
    const auto report = inspect(loose, prefs);
    CHECK(report.error.empty() && report.matches.size() == 2);
    CHECK(report.assets.size() == 3 && report.missing == std::vector<std::string>{"Assets/studio.hdr"});
    if (report.matches.size() != 2) return;
    CHECK(report.matches[0].scene == original && report.matches[0].missing.size() == 2);
    CHECK(report.matches[1].scene.empty() && report.matches[1].found.size() == 2);
    CHECK(!recover(report, Action::Locate, "").error.empty());
    CHECK(recover(report, Action::Cancel, dir + "/unused").scene.empty());
    CHECK(!fs::exists(dir + "/unused"));
    CHECK(recover(report, Action::Locate, a).scene == original);
    CHECK(recover(report, Action::Locate, b).scene == loose);
    CHECK(contents_of(loose) == room && contents_of(original) == room);
    CHECK(contents_of(b + "/Assets/Scenes/room.scene") == room + "\n");
  });

  test("Import preserves existing scenes and assets and New Project reopens the loose scene", [] {
    const auto dir = scratch_recovery(), source = dir + "/source", target = dir + "/target";
    const auto fresh = dir + "/fresh", loose = source + "/room.scene";
    std::string error;
    CHECK(project_files::create(source, error));
    CHECK(project_files::create(target, error));
    CHECK(fs::write_file(loose, room));
    CHECK(fs::write_file(source + "/Assets/Wall.mat", "blendity_material 1\nBase_Map \"Assets/updated.png\" 0\n"));
    CHECK(fs::write_file(source + "/Assets/updated.png", "updated"));
    CHECK(fs::write_file(source + "/Assets/wall color.png", "source"));
    CHECK(fs::write_file(target + "/Assets/wall color.png", "keep"));
    const auto existing = target + "/Assets/Scenes/room.scene";
    CHECK(fs::write_file(existing, room + "\n"));
    CHECK(project_files::remember(target, existing, error));
    const auto report = inspect(loose, "");
    CHECK(report.matches.size() == 1 && report.matches.front().project == source);
    const auto imported = recover(report, Action::Import, target, source);
    CHECK(imported.error.empty() && imported.scene != existing && contents_of(imported.scene) == room);
    CHECK(imported.missing == std::vector<std::string>{"Assets/studio.hdr"});
    CHECK(contents_of(target + "/Assets/wall color.png") == "keep");
    CHECK(contents_of(existing) == room + "\n" && project_files::entry(target) == existing);
    CHECK(!recover(report, Action::NewProject, target).error.empty());
    const auto created = recover(report, Action::NewProject, fresh, source);
    CHECK(created.error.empty() && !created.scene.empty() && project_files::entry(fresh) == created.scene);
    Scene loaded;
    CHECK(load_scene(created.scene, loaded, error) && loaded.find(10));
    CHECK(contents_of(fresh + "/Assets/wall color.png") == "source");
    CHECK(contents_of(fresh + "/Assets/updated.png") == "updated");
    CHECK(contents_of(loose) == room);
  });

  test("Recovery rejects stale input and leaves escaping references unresolved", [] {
    const auto dir = scratch_recovery(), file = dir + "/bad.scene", target = dir + "/copy";
    std::string error;
    CHECK(project_files::create(dir + "/source", error));
    CHECK(fs::write_file(dir + "/source/outside.hdr", "private"));
    CHECK(fs::write_file(file, "blendity_scene 1\nworld\nSource 2\nHDRI \"Assets/../outside.hdr\" 1\nend\n"));
    const auto report = inspect(file, "");
    const auto result = recover(report, Action::NewProject, target, dir + "/source");
    CHECK(result.error.empty() && result.missing.size() == 1 && !fs::exists(target + "/outside.hdr"));
    CHECK(fs::write_file(file, "invalid"));
    CHECK(!recover(report, Action::NewProject, dir + "/stale").error.empty());
    CHECK(!fs::exists(dir + "/stale") && !inspect(file, "").error.empty());
    CHECK(!inspect(dir + "/missing.scene", "").error.empty());
    CHECK(fs::write_file(file, "blendity_scene 99\n"));
    CHECK(!inspect(file, "").error.empty());
  });

  test("Repeated imports without a selected source never copy a nearby project's maps", [] {
    const auto dir = scratch_recovery(), source = dir + "/nearby", target = dir + "/target";
    const auto loose = source + "/room.scene";
    std::string error;
    CHECK(project_files::create(source, error));
    CHECK(project_files::create(target, error));
    CHECK(fs::write_file(loose, room));
    CHECK(fs::write_file(source + "/Assets/studio.hdr", "nearby"));
    const auto report = inspect(loose, "");
    CHECK(report.error.empty() && report.matches.size() == 1);
    CHECK(!recover(report, Action::Import, "").error.empty());
    const auto first = recover(report, Action::Import, target);
    const auto second = recover(report, Action::Import, target);
    CHECK(first.error.empty() && second.error.empty() && first.scene != second.scene);
    CHECK(first.missing == report.assets && second.missing == report.assets);
    CHECK(!fs::exists(target + "/Assets/studio.hdr"));
    CHECK(contents_of(first.scene) == room && contents_of(second.scene) == room);
    CHECK(contents_of(loose) == room && contents_of(source + "/Assets/studio.hdr") == "nearby");
  });

  test("Locate and Import reject a damaged project before writing scenes or assets", [] {
    const auto dir = scratch_recovery(), source = dir + "/source", target = dir + "/target";
    const auto loose = source + "/room.scene", manifest = target + "/Blendity.project";
    const auto scenes = target + "/Assets/Scenes";
    std::string error;
    CHECK(project_files::create(source, error));
    CHECK(project_files::create(target, error));
    CHECK(fs::write_file(loose, room));
    CHECK(fs::write_file(source + "/Assets/studio.hdr", "source"));
    const auto report = inspect(loose, "");
    CHECK(report.error.empty() && !report.assets.empty());
    CHECK(fs::write_file(manifest, "damaged"));
    const auto rejected = startup::dispatch_installed({target, loose}, {}, nullptr, false);
    CHECK(rejected.result.action == startup::Action::Error && rejected.prompt == startup::Prompt::None);
    for (auto action : {Action::Locate, Action::Import}) {
      const auto result = recover(report, action, target, source);
      CHECK(!result.error.empty() && result.project.empty() && result.scene.empty());
      CHECK(disk::is_empty(disk::u8path(scenes)));
      CHECK(!fs::exists(target + "/Assets/studio.hdr"));
      CHECK(contents_of(manifest) == "damaged");
    }
    CHECK(contents_of(loose) == room && contents_of(source + "/Assets/studio.hdr") == "source");

    // A missing entry can be recovered. With no installed editors, startup should
    // reach the version picker rather than rejecting this project or requesting recovery.
    CHECK(fs::write_file(manifest, "Blendity Project 1\nAssets/Scenes/missing.scene\n"));
    const auto located = recover(report, Action::Locate, target);
    CHECK(located.error.empty() && located.scene == loose);
    const auto opened = startup::dispatch_installed({located.project, located.scene}, {}, nullptr, false);
    CHECK(opened.prompt == startup::Prompt::Installations);
    CHECK(fs::remove_file(manifest));
    const auto legacy = recover(report, Action::Import, target, source);
    CHECK(legacy.error.empty() && contents_of(legacy.scene) == room);
    CHECK(!fs::exists(manifest) && contents_of(target + "/Assets/studio.hdr") == "source");
  });
}
