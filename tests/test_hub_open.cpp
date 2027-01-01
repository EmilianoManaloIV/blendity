// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/hub_open.h"
#include "../src/editor/history_delivery.h"
#include "../src/core/hub_projects.h"
#include "../src/core/hub_install.h"
#include "../src/core/hub_versions.h"
#include "../src/core/project_files.h"
#include "../src/core/project_settings.h"

namespace {
namespace disk = std::filesystem;
using namespace bl::startup;

std::vector<std::vector<std::string>> launches;
bool record_launch(const std::vector<std::string> &args) {
  launches.push_back(args);
  return true;
}

struct OpenFixture {
  std::string base = test_run_dir(test_dir(), test_run_stamp(), 1474);
  std::string root = fs::join(base, "Room & Studio");
  std::string scene = fs::join(root, "Assets/Scenes/Test Room.SCENE");
  std::string manifest = fs::join(root, "Blendity.project");
  std::vector<hub_editors::Editor> editors;

  OpenFixture() {
    launches.clear();
    std::string error;
    CHECK(project_files::create(root, error));
    CHECK(fs::write_file(scene, "blendity_scene 1\nscene \"Test Room\"\n"));
    add("1.2.7", true);
  }

  hub_editors::Editor installation(const std::string &version, bool current) const {
    auto exe = disk::absolute(disk::u8path(base) / ("Blendity " + version)).generic_u8string();
    CHECK(fs::write_file(exe, "fixture"));
    return {version, exe, {}, {}, current};
  }

  void add(const std::string &version, bool current) {
    editors.push_back(installation(version, current));
  }

  void prefer(const std::string &version) {
    // Remember a real choice without keeping the old editor in the runtime inventory.
    // An inline preference would itself make the project unreadable by 1.2.6.
    auto initial = editors;
    initial.push_back(installation(version, false));
    auto plan = hub_versions::resolve(root, initial);
    CHECK(plan.select(initial.back().executable));
    CHECK(plan.remember());
    project_settings::Store choice;
    CHECK(choice.read(fs::join(root, ".blendity-hub")) && choice.get("preferred_version") == version);
  }

  Dispatch open(const Request &request, bool handed_off = false) const {
    return dispatch_installed(request, editors, record_launch, handed_off);
  }
};

bool same_path(const std::string &a, const std::string &b) {
  std::error_code ec;
  return disk::equivalent(disk::u8path(a), disk::u8path(b), ec);
}
}  // namespace

void test_hub_open() {
  using namespace bl::startup;
  test("Mesh recovery refuses an external editor before launch and leaves ordinary opens alone", [] {
    OpenFixture f;
    const auto project = disk::canonical(disk::u8path(f.root)).u8string();
    const auto scene = disk::canonical(disk::u8path(f.scene)).u8string();
    const auto cache = history_session::cache(hub_projects::preferences(), project);
    const auto digest = net::sha256("data");
    LinkHistoryEntry entry{{"wall", 3, digest}, digest, 4, 0};
    Request request{project, scene};
    request.review = std::make_shared<const hub::MeshReview>(
        hub::MeshReview{project, scene, cache, entry, RestoreChoice::Both, net::sha256_file(scene)});
    CHECK(f.open(request).result.action == Action::Open);
    auto stale = request;
    stale.scene = fs::join(project, "Assets/Scenes/Other.scene");
    CHECK(fs::write_file(stale.scene, "blendity_scene 1\n"));
    CHECK(f.open(stale).result.action == Action::Error);
    f.prefer("1.2.6");
    CHECK(f.open(request).result.action == Action::Error && launches.empty());
    f.add("1.2.6", false);
    const auto refused = f.open(request);
    CHECK(refused.result.action == Action::Error && refused.error.find("1.2.6") != std::string::npos);
    CHECK(launches.empty());
    hub::Shell shell;
    shell.target = request;
    shell.resolve(refused);
    CHECK(!shell.target && !shell.result && !shell.error.empty() && !hub::mesh_review);
    CHECK(f.open({project, scene}).result.action == Action::Handled && launches.size() == 1);
    CHECK(history_session::matches_saved_scene(scene, request.review->scene_digest));
    CHECK(fs::write_file(scene, "blendity_scene 1\nscene \"Changed\"\n"));
    CHECK(!history_session::matches_saved_scene(scene, request.review->scene_digest));
  });

  test("Normal launch can dismiss Projects without opening an editor", [] {
    std::vector<std::string> args;
    const auto projects = [](const Request &r) {
      CHECK(r.project.empty() && r.scene.empty());
      return Result{};
    };
    const auto unexpected = [](const Request &) { CHECK(false); return Result{}; };
    CHECK(route({"Blendity"}, projects, unexpected, args) == Action::Cancel);
    CHECK(args.empty());
  });

  test("A project folder, manifest and double-clicked scene select the same project", [] {
    OpenFixture f;
    for (const Request &request : std::vector<Request>{{f.root, {}}, {f.manifest, {}}, {{}, f.scene}}) {
      const auto opened = f.open(request);
      CHECK(opened.result.action == Action::Open && opened.prompt == Prompt::None);
      CHECK(same_path(opened.result.project, f.root));
      CHECK(request.scene.empty() ? opened.result.scene.empty() : same_path(opened.result.scene, f.scene));
    }
    std::string error;
    CHECK(project_files::remember(f.root, f.scene, error));
    CHECK(f.open({f.manifest, {}}).result.action == Action::Open);
    CHECK(fs::remove_file(f.manifest));
    CHECK(f.open({{}, f.scene}).result.action == Action::Open);
    CHECK(!fs::exists(f.manifest));
    CHECK(launches.empty());
  });

  test("Offline loose scenes go to Recovery until the artist locates a project", [] {
    OpenFixture f;
    const auto loose = fs::join(f.base, "Loose.scene");
    const std::string bytes = "blendity_scene 1\nscene \"Loose\"\n";
    CHECK(fs::write_file(loose, bytes));
    const auto recovery = f.open({{}, loose});
    CHECK(recovery.prompt == Prompt::Recovery && recovery.result.action == Action::Cancel);
    CHECK(recovery.result.project.empty() && same_path(recovery.result.scene, loose));
    CHECK(f.open({f.root, loose}).result.action == Action::Open);
    std::string after;
    CHECK(fs::read_file(loose, after) && after == bytes);
    CHECK(!fs::exists(fs::join(f.base, "Assets")) && launches.empty());
  });

  test("Missing preferred editor offers Installations without silently changing a project or scene", [] {
    OpenFixture f;
    f.prefer("1.2.6");
    const auto sidecar = fs::join(f.root, ".blendity-hub");
    std::string saved, reopened;
    CHECK(project_files::read_artist_settings(sidecar, saved) && !saved.empty());
    const auto missing = hub_versions::resolve(f.root, f.editors);
    CHECK(missing.status == hub_versions::Status::Choose && !missing.incompatible_original);
    std::string before, after;
    CHECK(project_files::read_artist_settings(f.root, before));
    for (const Request &request : std::vector<Request>{{f.root, {}}, {{}, f.scene}}) {
      const auto choice = f.open(request);
      CHECK(choice.prompt == Prompt::Installations && choice.result.action == Action::Cancel);
      CHECK(same_path(choice.result.project, f.root));
      CHECK(request.scene.empty() || same_path(choice.result.scene, f.scene));
    }
    CHECK(project_files::read_artist_settings(f.root, after) && before == after);
    CHECK(project_files::read_artist_settings(sidecar, reopened) && saved == reopened);
    CHECK(launches.empty());
  });

  test("Extended settings block 1.2.6 and reopen in 1.2.7 after a confirmed upgrade", [] {
    for (const bool inline_choice : {false, true}) {
      OpenFixture f;
      // Either the project gained new settings after a legacy choice, or the choice was inline.
      if (!inline_choice) f.prefer("1.2.6");
      f.add("1.2.6", false);
      project_settings::Store settings;
      CHECK(settings.read(f.root));
      CHECK(settings.set("template", "Studio"));
      if (inline_choice) CHECK(settings.set("preferred_version", "1.2.6"));
      CHECK(settings.write(f.root));
      std::string before, after;
      CHECK(project_files::read_artist_settings(f.root, before));
      const auto blocked = f.open({{}, f.scene});
      CHECK(blocked.prompt == Prompt::Installations && blocked.result.action == Action::Cancel);
      CHECK(same_path(blocked.result.project, f.root) && same_path(blocked.result.scene, f.scene));
      auto plan = hub_versions::resolve(f.root, f.editors);
      CHECK(plan.incompatible_original && !plan.install_original && !plan.selected());
      CHECK(!plan.select(f.editors.back().executable));
      CHECK(plan.select(f.editors.front().executable) && plan.requires_backup_offer());
      CHECK(project_files::read_artist_settings(f.root, after) && after == before);
      CHECK(launches.empty());

      // Follow the Installations page's backup, remember and reopen sequence.
      std::string backup, error;
      CHECK(hub_install::prepare_upgrade(blocked.result.project, hub_install::Backup::Copy, backup, error));
      if (backup.empty()) return;
      CHECK(plan.remember());
      const auto opened = f.open({blocked.result.project, blocked.result.scene});
      CHECK(opened.result.action == Action::Open && opened.prompt == Prompt::None);
      CHECK(same_path(opened.result.scene, f.scene) && launches.empty());
      CHECK(hub_versions::resolve(f.root, f.editors).preferred == "1.2.7");
      CHECK(settings.read(f.root) && settings.get("template") == "Studio");
      std::string restored;
      CHECK(hub_install::restore_backup(backup, restored, error));
      if (restored.empty()) return;
      CHECK(hub_versions::resolve(restored, f.editors).preferred == "1.2.6");
      CHECK(project_files::read_artist_settings(restored, after) && after == before);
      if (inline_choice) {
        CHECK(settings.get("preferred_version") == "1.2.7");
        CHECK(!fs::exists(fs::join(f.root, ".blendity-hub")));
      } else {
        CHECK(project_files::read_artist_settings(f.root, after) && after == before);
      }
    }
  });

  test("Another installation receives one literal project and scene without a second editor", [] {
    OpenFixture f;
    f.prefer("1.2.6");
    f.add("1.2.6", false);
    CHECK(f.open({{}, f.scene}).result.action == Action::Handled);
    CHECK(launches.size() == 1);
    if (launches.empty()) return;
    const auto &args = launches.front();
    CHECK(args.size() == 6);
    if (args.size() != 6) return;
    CHECK(args[0] == f.editors.back().executable && args[1] == "--editor-handoff");
    CHECK(args[2] == "--project" && same_path(args[3], f.root));
    CHECK(args[4] == "--scene" && same_path(args[5], f.scene));
    // Replay the actual child arguments through H1. The guard belongs to launch, never Editor.
    std::vector<std::string> child;
    const auto unexpected = [](const Request &) { CHECK(false); return Result{}; };
    const auto accept = [](const Request &r) { return Result{Action::Open, r.project, r.scene}; };
    CHECK(route(args, unexpected, accept, child) == Action::Open);
    CHECK(std::find(child.begin(), child.end(), "--editor-handoff") == child.end());
    CHECK(f.open({args[3], args[5]}, true).result.action == Action::Error);
    CHECK(launches.size() == 1);
    const auto fail = [](const std::vector<std::string> &) { return false; };
    CHECK(dispatch_installed({f.root, {}}, f.editors, fail, false).result.action == Action::Error);
    f.editors.back().current = true;
    CHECK(f.open({f.root, f.scene}, true).result.action == Action::Open);
    CHECK(launches.size() == 1);
  });

  test("1467: the preferred editor receives both the workspace layout and UI scale", [] {
    OpenFixture f;
    f.prefer("1.2.6");
    f.add("1.2.6", false);
    CHECK(f.open({f.root, f.scene, 1.5f, "Learning"}).result.action == Action::Handled);
    CHECK(launches.size() == 1);
    if (launches.size() != 1) return;
    const auto &args = launches.front();
    CHECK(args.size() == 10);
    if (args.size() != 10) return;
    CHECK(args[6] == "--layout" && args[7] == "Learning");
    CHECK(args[8] == "--scale" && std::atof(args[9].c_str()) == 1.5);
    const auto unexpected = [](const Request &) { CHECK(false); return Result{}; };
    const auto accept = [](const Request &r) {
      CHECK(r.layout == "Learning" && r.scale == 1.5f);
      return Result{Action::Open, r.project, r.scene};
    };
    std::vector<std::string> child;
    CHECK(route(args, unexpected, accept, child) == Action::Open);
    CHECK(child == std::vector<std::string>({args[0], "--layout", "Learning", "--scale", args[9],
                                             "--project", args[3], "--scene", args[5]}));
  });

  test("Malformed paths, scenes and manifests leave the artist's files alone", [] {
    OpenFixture f;
    CHECK(f.open({}).result.action == Action::Error);
    CHECK(f.open({f.base, {}}).result.action == Action::Error);
    CHECK(f.open({f.root + '\0' + "tail", {}}).result.action == Action::Error);
    CHECK(f.open({{}, f.scene + ".missing"}).result.action == Action::Error);
    CHECK(f.open({{}, f.manifest}).result.action == Action::Error);
    CHECK(fs::write_file(f.scene, "not a scene"));
    CHECK(f.open({{}, f.scene}).result.action == Action::Error);
    for (const std::string bytes : {"foreign", "Blendity Project 1\nAssets/../escape.scene\n"}) {
      CHECK(fs::write_file(f.manifest, bytes));
      CHECK(f.open({f.manifest, {}}).result.action == Action::Error);
      CHECK(f.open({f.root, {}}).result.action == Action::Error);
      std::string after;
      CHECK(fs::read_file(f.manifest, after) && after == bytes);
    }
    CHECK(launches.empty());
  });

  test("A truncated compressed scene or broken CRLF header cannot launch another editor", [] {
    OpenFixture f;
    f.prefer("1.2.6");
    f.add("1.2.6", false);
    for (const std::string bytes : {"\x28\xb5\x2f\xfd\x20", "blendity_scene 1\rjunk\n"}) {
      CHECK(fs::write_file(f.scene, bytes));
      const auto result = f.open({{}, f.scene});
      CHECK(result.result.action == Action::Error && result.prompt == Prompt::None);
      CHECK(launches.empty());
      std::string after;
      CHECK(fs::read_file(f.scene, after) && after == bytes);
    }
  });

  test("Complete CRLF and compressed scene headers open while a short first block stays closed", [] {
    OpenFixture f;
    const std::string text = "blendity_scene 1\r\nscene \"Room\"\r\n";
    CHECK(fs::write_file(f.scene, text));
    CHECK(f.open({{}, f.scene}).result.action == Action::Open);
    // Single segment with known length and a final uncompressed block.
    std::string frame = "\x28\xb5\x2f\xfd\x20";
    frame.push_back(static_cast<char>(text.size()));
    const auto block = (text.size() << 3) | 1;
    frame.push_back(static_cast<char>(block & 255));
    frame.push_back(static_cast<char>(block >> 8));
    frame.push_back('\0');
    frame += text;
    CHECK(fs::write_file(f.scene, frame));
    CHECK(f.open({{}, f.scene}).result.action == Action::Open);
    frame.pop_back();
    CHECK(fs::write_file(f.scene, frame));
    CHECK(f.open({{}, f.scene}).result.action == Action::Error);
    CHECK(launches.empty());
  });
}
