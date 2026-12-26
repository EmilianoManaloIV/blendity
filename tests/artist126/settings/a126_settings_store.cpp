// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/core/project_files.h"
#include "../../../src/editor/artist126/settings/a126_settings_store.h"

using bl::artist126::settings::Scope;
using bl::artist126::settings::Store;

void test_a126_settings()
{
  test("artist settings restore defaults and keep explicit lighting choices", [] {
    Store project;
    CHECK(project.get(Scope::Project, "", "deletion") == "protected");
    CHECK(project.get(Scope::Project, "", "retention_days") == "7");
    CHECK(project.get(Scope::Object, "ceiling", "lighting") == "hybrid");
    CHECK(project.get(Scope::Material, "ceiling", "unsupported") == "automatic");
    CHECK(project.get(Scope::Texture, "ceiling", "resolution") == "auto");

    CHECK(!project.has_override(Scope::Object, "ceiling", "lighting"));
    CHECK(project.set(Scope::Object, "ceiling", "lighting", "hybrid"));
    CHECK(project.has_override(Scope::Object, "ceiling", "lighting"));
    CHECK(project.set(Scope::Object, "stairs", "preview", "last"));
    CHECK(project.set(Scope::Material, "ceiling", "unsupported", "ask"));
    CHECK(project.set(Scope::Project, "", "lighting", "engine"));
    CHECK(project.set(Scope::Texture, "ceiling", "resolution", "original"));
    CHECK(project.set(Scope::Texture, "ceiling", "format", "exr"));

    Store reopened;
    CHECK(reopened.load(project.save()));
    CHECK(reopened.get(Scope::Object, "ceiling", "lighting") == "hybrid");
    CHECK(reopened.get(Scope::Object, "stairs", "lighting") == "engine");
    CHECK(reopened.get(Scope::Object, "stairs", "preview") == "last");
    CHECK(reopened.get(Scope::Material, "ceiling", "unsupported") == "ask");
    CHECK(reopened.get(Scope::Texture, "ceiling", "format") == "exr");
    CHECK(reopened.get(Scope::Texture, "ceiling", "resolution") == "original");
    CHECK(reopened.has_override(Scope::Object, "ceiling", "lighting"));

    Store draft = reopened;
    CHECK(draft.reset(Scope::Object, "ceiling", "lighting"));
    CHECK(!draft.has_override(Scope::Object, "ceiling", "lighting"));
    CHECK(draft.get(Scope::Object, "ceiling", "lighting") == "engine");
    CHECK(draft.get(Scope::Object, "stairs", "preview") == "last");
    CHECK(draft.get(Scope::Material, "ceiling", "unsupported") == "ask");
    CHECK(draft.get(Scope::Texture, "ceiling", "format") == "exr");
    CHECK(reopened.get(Scope::Object, "ceiling", "lighting") == "hybrid");
    CHECK(reopened.load(""));
    CHECK(reopened.get(Scope::Project, "", "lighting") == "hybrid");
    CHECK(reopened.get(Scope::Object, "stairs", "preview") == "simplified");
  });

  test("artist settings keep repository and workspace choices local", [] {
    const std::string layout = "left=tools\r\nright:inspector|";
    Store local(true);
    CHECK(local.get(Scope::Repository, "same-id", "commit") == "all");
    CHECK(local.get(Scope::Workspace, "same-id", "mode") == "simple");
    CHECK(local.set(Scope::Repository, "same-id", "commit", "feature"));
    CHECK(local.set(Scope::Repository, "same-id", "account", "opaque-account-4"));
    CHECK(local.set(Scope::Workspace, "same-id", "mode", "advanced"));
    CHECK(local.set(Scope::Workspace, "same-id", "layout", layout));
    CHECK(!local.set(Scope::Project, "", "lighting", "engine"));

    auto payload = local.save();
    CHECK(payload.find_first_of("=\r\n") == std::string::npos);
    Store reopened(true);
    CHECK(reopened.load(payload));
    CHECK(reopened.get(Scope::Workspace, "same-id", "layout") == layout);
    CHECK(reopened.get(Scope::Workspace, "same-id", "mode") == "advanced");
    CHECK(reopened.get(Scope::Repository, "same-id", "account") == "opaque-account-4");
    CHECK(reopened.get(Scope::Repository, "other-id", "account").empty());
    CHECK(!reopened.reset(Scope::Workspace, "", "mode"));
    CHECK(reopened.reset(Scope::Workspace, "same-id", "mode"));
    CHECK(reopened.get(Scope::Workspace, "same-id", "mode") == "simple");
    CHECK(reopened.get(Scope::Repository, "same-id", "commit") == "feature");

    Store project;
    CHECK(!project.set(Scope::Repository, "same-id", "commit", "all"));
    CHECK(!project.load(payload));
    CHECK(!local.load(project.save()));
    CHECK(local.save() == payload);
  });

  test("artist settings reload deterministically and reject damaged records together", [] {
    Store project, same;
    CHECK(project.set(Scope::Texture, "ceiling", "compression", "100"));
    CHECK(project.set(Scope::Object, "wall|:=\r\n", "lighting", "blendity"));
    CHECK(same.set(Scope::Object, "wall|:=\r\n", "lighting", "blendity"));
    CHECK(same.set(Scope::Texture, "ceiling", "compression", "100"));
    const auto payload = project.save();
    CHECK(payload == same.save());
    CHECK(same.load(payload));
    CHECK(same.get(Scope::Object, "wall|:=\r\n", "lighting") == "blendity");
    CHECK(!project.set(Scope::Texture, "ceiling", "compression", "101"));
    CHECK(!project.set(Scope::Texture, "ceiling", "resolution", "0"));
    CHECK(!project.set(Scope::Project, "nonempty", "lighting", "hybrid"));
    CHECK(!project.set(Scope::Object, "ceiling", "lighting", "unsupported"));
    CHECK(!project.load(payload.substr(0, payload.size() - 2)));

    for (const auto bad : {
           "a126-settings-v2|P|!",
           "a126-settings-v1|P|P::lighting:656e67696e65|P::lighting:hy|!",
           "a126-settings-v1|P|P::lighting:656e67696e65|P::lighting:687962726964|!",
           "a126-settings-v1|P|P::lighting:656e67696e65|W:31:mode:73696d706c65|!",
           "a126-settings-v1|P|P::lighting:656e67696e65|P::new_setting:31|!",
         }) {
      CHECK(!project.load(bad));
      CHECK(project.save() == payload);
    }
  });


  test("artist settings preserve the last valid choice after empty or unknown input", [] {
    Store project;
    CHECK(project.set(Scope::Project, "", "deletion", "two_way"));
    CHECK(project.set(Scope::Object, "stairs", "stairs", "mesh"));
    const auto saved = project.save();
    CHECK(!project.set(Scope::Project, "", "deletion", ""));
    CHECK(!project.set(Scope::Project, "", "deletion", "mesh"));
    CHECK(!project.set(Scope::Object, "stairs", "stairs", "two_way"));
    CHECK(project.save() == saved);
    Store reopened;
    CHECK(reopened.load(saved));
    CHECK(reopened.get(Scope::Project, "", "deletion") == "two_way");
    CHECK(reopened.get(Scope::Object, "stairs", "stairs") == "mesh");
  });

  test("artist settings resolve defaults and round-trip choices for every scope", [] {
    struct SettingChoice {
      Scope scope;
      const char *id;
      const char *key;
      const char *default_value;
      const char *changed_value;
    };
    const SettingChoice choices[] = {
      {Scope::Project, "", "deletion", "protected", "restore"},
      {Scope::Project, "", "retention_days", "7", "0"},
      {Scope::Project, "", "lighting", "hybrid", "engine"},
      {Scope::Project, "", "bake_timing", "smart", "manual"},
      {Scope::Project, "", "performance", "balanced", "custom"},
      {Scope::Project, "", "placement", "blockout", "editor"},
      {Scope::Object, "room", "lighting", "hybrid", "blendity"},
      {Scope::Object, "room", "preview", "simplified", "full"},
      {Scope::Object, "room", "stairs", "automatic", "mesh"},
      {Scope::Object, "room", "collision", "adaptive", "manual"},
      {Scope::Material, "room", "unsupported", "automatic", "editable"},
      {Scope::Texture, "room", "resolution", "auto", "2048"},
      {Scope::Texture, "room", "format", "auto", "png"},
      {Scope::Texture, "room", "compression", "auto", "0"},
      {Scope::Repository, "room", "commit", "all", "project"},
      {Scope::Repository, "room", "account", "", "opaque-id"},
      {Scope::Workspace, "room", "mode", "simple", "advanced"},
      {Scope::Workspace, "room", "layout", "", "panel=inspector"},
    };

    Store project, local(true);
    for (const auto &choice : choices) {
      const bool is_local = choice.scope == Scope::Repository || choice.scope == Scope::Workspace;
      const Store &store = is_local ? local : project;
      if (store.get(choice.scope, choice.id, choice.key) != choice.default_value) {
        std::printf("  unexpected default for %c/%s\n", static_cast<char>(choice.scope), choice.key);
      }
      CHECK(store.get(choice.scope, choice.id, choice.key) == choice.default_value);
      CHECK(!store.has_override(choice.scope, choice.id, choice.key));
    }
    for (const auto &choice : choices) {
      const bool is_local = choice.scope == Scope::Repository || choice.scope == Scope::Workspace;
      Store &store = is_local ? local : project;
      CHECK(store.set(choice.scope, choice.id, choice.key, choice.changed_value));
    }

    Store reopened_project, reopened_local(true);
    CHECK(reopened_project.load(project.save()));
    CHECK(reopened_local.load(local.save()));
    for (const auto &choice : choices) {
      const bool is_local = choice.scope == Scope::Repository || choice.scope == Scope::Workspace;
      const Store &store = is_local ? reopened_local : reopened_project;
      CHECK(store.get(choice.scope, choice.id, choice.key) == choice.changed_value);
      if (*choice.id != '\0') {
        const std::string_view expected = choice.scope == Scope::Object && std::string_view(choice.key) == "lighting"
                                              ? "engine"
                                              : choice.default_value;
        CHECK(store.get(choice.scope, "other-room", choice.key) == expected);
      }
    }
  });

  test("artist settings reopen from disk, leaving older projects and local choices independent", [] {
    const auto root = test_run_dir(test_dir(), test_run_stamp(), 1161);
    const auto project = fs::join(root, "one/Studio");
    const auto older = fs::join(root, "two/Studio");
    const auto prefs = fs::join(root, "prefs");
    std::string error;
    CHECK(project_files::create(project, error));
    CHECK(project_files::create(older, error));
    CHECK(fs::make_dirs(prefs));

    const auto manifest = fs::join(older, "Blendity.project");
    const auto scene = fs::join(older, "Assets/Scenes/Room.scene");
    const std::string scene_bytes = "existing scene bytes\n";
    CHECK(fs::write_file(scene, scene_bytes));
    CHECK(project_files::remember(older, scene, error));
    std::string manifest_before;
    CHECK(fs::read_file(manifest, manifest_before));
    const auto manifest_path = std::filesystem::u8path(manifest);
    std::error_code stamp_error;
    const auto manifest_stamp = std::filesystem::last_write_time(manifest_path, stamp_error);
    CHECK(!stamp_error);

    Store original, local(true);
    CHECK(original.set(Scope::Object, "wall", "lighting", "hybrid"));
    CHECK(original.set(Scope::Project, "", "lighting", "engine"));
    CHECK(original.set(Scope::Object, "wall", "preview", "full"));
    CHECK(original.set(Scope::Material, "wall", "unsupported", "ask"));
    CHECK(local.set(Scope::Workspace, "wall", "mode", "advanced"));
    CHECK(local.set(Scope::Repository, "wall", "account", "opaque-room-id"));
    CHECK(project_files::save_artist_settings(project, "", original.save()));
    CHECK(project_files::save_artist_settings(prefs, "", local.save(), true));

    std::string raw;
    Store reopened, reopened_local(true);
    CHECK(project_files::read_artist_settings(project, raw));
    CHECK(raw == original.save());
    CHECK(reopened.load(raw));
    CHECK(reopened.has_override(Scope::Object, "wall", "lighting"));
    CHECK(reopened.get(Scope::Object, "wall", "lighting") == "hybrid");
    CHECK(reopened.get(Scope::Object, "another-wall", "lighting") == "engine");
    CHECK(reopened.reset(Scope::Object, "wall", "lighting"));
    CHECK(project_files::save_artist_settings(project, raw, reopened.save()));

    Store final_project;
    CHECK(project_files::read_artist_settings(project, raw));
    CHECK(final_project.load(raw));
    CHECK(!final_project.has_override(Scope::Object, "wall", "lighting"));
    CHECK(final_project.get(Scope::Object, "wall", "lighting") == "engine");
    CHECK(final_project.get(Scope::Object, "wall", "preview") == "full");
    CHECK(final_project.get(Scope::Material, "wall", "unsupported") == "ask");
    CHECK(project_files::read_artist_settings(prefs, raw, true));
    CHECK(raw == local.save());
    CHECK(reopened_local.load(raw));
    CHECK(reopened_local.get(Scope::Workspace, "wall", "mode") == "advanced");
    CHECK(reopened_local.get(Scope::Repository, "wall", "account") == "opaque-room-id");
    CHECK(reopened_local.get(Scope::Repository, "another-wall", "account").empty());

    Store legacy = final_project;
    CHECK(project_files::read_artist_settings(older, raw));
    CHECK(raw.empty());
    CHECK(legacy.load(raw));
    CHECK(legacy.get(Scope::Object, "wall", "lighting") == "hybrid");
    CHECK(legacy.get(Scope::Object, "wall", "preview") == "simplified");
    CHECK(!fs::exists(fs::join(older, "Blendity.settings")));
    CHECK(project_files::entry(older) == scene);
    CHECK(fs::read_file(scene, raw));
    CHECK(raw == scene_bytes);
    CHECK(fs::read_file(manifest, raw));
    CHECK(raw == manifest_before);
    CHECK(std::filesystem::last_write_time(manifest_path, stamp_error) == manifest_stamp);
    CHECK(!stamp_error);
  });

  test("artist settings on disk protect newer edits and retain unreadable sidecars", [] {
    const auto project = test_run_dir(test_dir(), test_run_stamp(), 1162);
    const auto sidecar = fs::join(project, "Blendity.settings");
    std::string error;
    CHECK(project_files::create(project, error));

    Store current;
    CHECK(project_files::save_artist_settings(project, "", current.save()));
    std::string previous;
    CHECK(project_files::read_artist_settings(project, previous));
    CHECK(current.set(Scope::Project, "", "lighting", "engine"));
    CHECK(project_files::save_artist_settings(project, previous, current.save()));
    CHECK(!project_files::save_artist_settings(project, previous, previous));
    CHECK(!project_files::save_artist_settings(project, "", previous));

    std::string raw;
    CHECK(project_files::read_artist_settings(project, raw));
    const auto known_good = current.save();
    CHECK(raw == known_good);
    const std::string oversized(4 * 1024 * 1024 + 1, 'x');
    CHECK(!project_files::save_artist_settings(project, known_good, oversized));
    CHECK(project_files::read_artist_settings(project, raw));
    CHECK(raw == known_good);

    // Disk reads retain unrecognized bytes so a future or damaged format can be recovered.
    const std::string rejected[] = {
      "a126-settings-v0|P|!",
      "a126-settings-v2|P|!",
      known_good.substr(0, known_good.size() - 1),
      std::string("corrupt\0sidecar", 15),
    };
    for (const auto &bad : rejected) {
      CHECK(fs::write_file(sidecar, bad));
      CHECK(project_files::read_artist_settings(project, raw));
      CHECK(raw == bad);
      CHECK(!current.load(raw));
      CHECK(current.save() == known_good);
      CHECK(!project_files::save_artist_settings(project, known_good, previous));
      CHECK(fs::read_file(sidecar, raw));
      CHECK(raw == bad);
    }

    CHECK(fs::write_file(sidecar, oversized));
    raw = known_good;
    CHECK(!project_files::read_artist_settings(project, raw));
    CHECK(raw == known_good);
    CHECK(!project_files::save_artist_settings(project, "", previous));
    CHECK(fs::read_file(sidecar, raw));
    CHECK(raw == oversized);
  });


  test("artist settings keep both sidecars independent when project and preferences share a folder", [] {
    const auto folder = test_run_dir(test_dir(), test_run_stamp(), 1163);
    std::string error;
    CHECK(project_files::create(folder, error));

    Store project, local(true);
    CHECK(project.set(Scope::Project, "", "placement", "free"));
    CHECK(local.set(Scope::Workspace, "room", "mode", "advanced"));
    const auto project_bytes = project.save();
    const auto local_bytes = local.save();

    CHECK(project_files::save_artist_settings(folder, "", local_bytes, true));
    std::string raw = "previous project bytes";
    CHECK(project_files::read_artist_settings(folder, raw));
    CHECK(raw.empty());
    CHECK(project_files::save_artist_settings(folder, "", project_bytes));
    CHECK(fs::read_file(fs::join(folder, "Blendity.settings"), raw));
    CHECK(raw == project_bytes);
    CHECK(fs::read_file(fs::join(folder, "Blendity.local.settings"), raw));
    CHECK(raw == local_bytes);

    CHECK(project.reset(Scope::Project, "", "placement"));
    CHECK(project_files::save_artist_settings(folder, project_bytes, project.save()));
    CHECK(project_files::read_artist_settings(folder, raw, true));
    CHECK(raw == local_bytes);
    CHECK(local.reset(Scope::Workspace, "room", "mode"));
    CHECK(project_files::save_artist_settings(folder, local_bytes, local.save(), true));
    CHECK(project_files::read_artist_settings(folder, raw));
    CHECK(raw == project.save());
    CHECK(project_files::read_artist_settings(folder, raw, true));
    CHECK(raw == local.save());
  });

  test("artist settings keep the winning edit when two editors save from the same version", [] {
    const auto project = test_run_dir(test_dir(), test_run_stamp(), 1164);
    std::string error;
    CHECK(project_files::create(project, error));

    Store baseline, first_edit, second_edit;
    CHECK(first_edit.set(Scope::Project, "", "lighting", "engine"));
    CHECK(second_edit.set(Scope::Project, "", "lighting", "blendity"));
    const auto original = baseline.save();
    const auto first_bytes = first_edit.save();
    const auto second_bytes = second_edit.save();
    CHECK(project_files::save_artist_settings(project, "", original));

    for (int attempt = 0; attempt < 8; ++attempt) {
      std::atomic<int> ready{0};
      std::atomic<bool> start{false};
      bool first_saved = false, second_saved = false;
      const auto write = [&](const std::string &bytes, bool &saved) {
        ++ready;
        while (!start.load()) std::this_thread::yield();
        saved = project_files::save_artist_settings(project, original, bytes);
      };

      std::thread first(write, std::cref(first_bytes), std::ref(first_saved));
      std::thread second(write, std::cref(second_bytes), std::ref(second_saved));
      while (ready.load() != 2) std::this_thread::yield();
      start = true;
      first.join();
      second.join();

      CHECK(first_saved != second_saved);
      std::string raw;
      CHECK(project_files::read_artist_settings(project, raw));
      CHECK(raw == (first_saved ? first_bytes : second_bytes));
      Store reopened;
      CHECK(reopened.load(raw));
      CHECK(reopened.get(Scope::Project, "", "lighting") == (first_saved ? "engine" : "blendity"));
      CHECK(project_files::save_artist_settings(project, raw, original));
    }
  });
}
