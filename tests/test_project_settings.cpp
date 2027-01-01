// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_files.h"
#include "../src/core/project_settings.h"
#include "../src/editor/artist126/settings/a126_settings_store.h"

void test_project_settings() {
  using project_settings::Store;
  using artist126::settings::Scope;

  test("repeated legacy changes keep opaque records and explicit project defaults (1461)", [] {
    Store project;
    const std::string opaque = "|X:00ff:future:007c3aff";
    CHECK(project.load("a126-settings-v1|P" + opaque + "|!"));
    CHECK(project.set("history_budget_bytes", "0"));
    for (const char *mode : {"free", "editor", "blockout"}) {
      artist126::settings::Store editor;
      CHECK(editor.load(project.legacy_payload()));
      CHECK(editor.set(Scope::Project, "", "placement", mode));
      CHECK(project.replace_legacy(editor.save()));
      const auto saved = project.save();
      CHECK(project.load(saved));
      CHECK(project.get("placement") == mode);
      CHECK(project.has_override("history_budget_bytes"));
      CHECK(saved.find(opaque) != std::string::npos);
      CHECK(!project.replace_legacy(saved));
      CHECK(project.save() == saved);
    }
  });

  test("older projects open without writing settings and retain safe defaults", [] {
    const auto folder = test_run_dir(test_dir(), test_run_stamp(), 1461);
    std::string error, manifest, after;
    CHECK(project_files::create(folder, error));
    CHECK(fs::read_file(fs::join(folder, "Blendity.project"), manifest));
    Store first, second;
    CHECK(!first.write(folder));
    CHECK(first.read(folder));
    CHECK(second.read(folder));
    CHECK(!fs::exists(fs::join(folder, "Blendity.settings")));
    CHECK(first.get("deletion") == "protected");
    CHECK(first.get("history_budget_bytes") == "0");
    CHECK(first.get("history_storage") == "local");
    CHECK(first.get("backup_failure") == "retry");
    CHECK(first.get("import_mode") == "automatic");
    CHECK(first.get("reference_deletion") == "recover");
    CHECK(first.get("reference_retention_days") == "7");
    CHECK(first.get("texture_format").empty());
    CHECK(!first.has_override("import_mode"));
    CHECK(first.set("import_mode", "automatic"));
    CHECK(first.write(folder));
    CHECK(second.set("import_mode", "enforce"));
    CHECK(!second.write(folder));
    CHECK(first.set("preferred_version", "1.2.7"));
    CHECK(first.write(folder));
    CHECK(second.read(folder));
    CHECK(second.has_override("import_mode"));
    CHECK(second.get("import_mode") == "automatic");
    CHECK(second.get("preferred_version") == "1.2.7");
    CHECK(fs::read_file(fs::join(folder, "Blendity.project"), after));
    CHECK(after == manifest);
    CHECK(!fs::exists(fs::join(folder, "Blendity.local.settings")));
  });

  test("project and scoped settings survive edits from both generations of the editor store", [] {
    artist126::settings::Store previous;
    CHECK(previous.set(Scope::Object, "a|b", "lighting", "engine"));
    CHECK(previous.set(Scope::Project, "", "placement", "free"));
    CHECK(previous.set(Scope::Texture, "a", "compression", "0"));
    Store current;
    CHECK(current.load(previous.save()));
    CHECK(current.save() == previous.save());
    CHECK(current.get("placement") == "free");
    CHECK(current.get("backup_failure") == "retry");
    auto future = current.save();
    const std::string extra = "|P::future.key:00ff|T:61:later:7c|X:62:unknown:31";
    future.insert(future.size() - 2, extra);
    CHECK(current.load(future));
    CHECK(current.set("reference_collection", "room: | west"));
    CHECK(current.set("lightmap_resolution", "4096"));
    CHECK(current.set("texture_compression", "0"));
    CHECK(current.set("history_budget_bytes", "8589934592"));
    CHECK(previous.load(current.legacy_payload()));
    CHECK(previous.get(Scope::Object, "a|b", "lighting") == "engine");
    CHECK(previous.reset(Scope::Project, "", "placement"));
    CHECK(current.replace_legacy(previous.save()));
    Store reopened;
    CHECK(reopened.load(current.save()));
    CHECK(reopened.legacy_payload() == previous.save());
    CHECK(reopened.get("placement") == "blockout");
    CHECK(reopened.get("reference_collection") == "room: | west");
    CHECK(reopened.get("lightmap_resolution") == "4096");
    CHECK(reopened.get("texture_compression") == "0");
    CHECK(reopened.get("history_budget_bytes") == "8589934592");
    CHECK(reopened.reset("texture_compression"));
    CHECK(reopened.get("texture_compression").empty());
    for (auto marker : {"|P::future.key:00ff", "|T:61:later:7c", "|X:62:unknown:31"})
      CHECK(reopened.save().find(marker) != std::string::npos);
  });

  test("linked placements keep separate instance choices through project edits", [] {
    artist126::settings::Store editor;
    CHECK(editor.get(Scope::Object, "new", "instance_mode") == "follow");
    CHECK(editor.set(Scope::Object, "left", "instance_mode", "frozen"));
    CHECK(editor.set(Scope::Object, "right", "instance_mode", "unlinked"));
    Store project;
    CHECK(project.replace_legacy(editor.save()));
    CHECK(project.set("import_mode", "export_only"));
    Store reopened;
    CHECK(reopened.load(project.save()));
    artist126::settings::Store restored;
    CHECK(restored.load(reopened.legacy_payload()));
    CHECK(restored.get(Scope::Object, "left", "instance_mode") == "frozen");
    CHECK(restored.get(Scope::Object, "right", "instance_mode") == "unlinked");
    CHECK(restored.set(Scope::Object, "left", "instance_mode", "follow"));
    CHECK(reopened.replace_legacy(restored.save()));
    CHECK(reopened.legacy_payload() == restored.save());
    CHECK(reopened.get("import_mode") == "export_only");
    CHECK(!reopened.load("a126-settings-v1|P|O:31:instance_mode:31|!"));
    CHECK(reopened.legacy_payload() == restored.save());
  });

  test("invalid project settings cannot replace a valid choice or a damaged file", [] {
    Store store;
    CHECK(store.set("backup_failure", "pause"));
    const auto saved = store.save();
    CHECK(!store.set("backup_failure", "ignore"));
    CHECK(!store.set("history_budget_bytes", "-1"));
    CHECK(!store.set("texture_resolution", "0"));
    CHECK(!store.set("lightmap_compression", "101"));
    CHECK(!store.set("reference_retention_days", "7days"));
    CHECK(!store.replace_legacy(saved));
    for (auto bad : {"a126-settings-v1|L|!", "a126-settings-v2|P|!", "a126-settings-v1|P|P::a:7|!",
                     "a126-settings-v1|P|P::a:00|P::a:ff|!", "a126-settings-v1|P|P::import_mode:31|!",
                     "a126-settings-v1|P|O:31:lighting:31|!", "a126-settings-v1|P|W:31:mode:31|!"}) {
      CHECK(!store.load(bad));
      CHECK(store.save() == saved);
    }
    const auto folder = test_run_dir(test_dir(), test_run_stamp(), 1462);
    std::string error, raw;
    CHECK(project_files::create(folder, error));
    CHECK(store.read(folder));
    CHECK(project_files::save_artist_settings(folder, "", "damaged"));
    CHECK(!store.read(folder));
    CHECK(!store.write(folder));
    CHECK(project_files::read_artist_settings(folder, raw));
    CHECK(raw == "damaged");
  });
}
