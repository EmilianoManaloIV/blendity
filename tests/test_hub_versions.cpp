// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_versions.h"
#include "../src/core/project_files.h"
#include "../src/editor/artist126/settings/a126_settings_store.h"

namespace {

std::string version_folder() {
  const auto dir = fs::join(test_dir(), "versions-" + std::to_string(std::random_device{}()));
  CHECK(fs::make_dirs(dir));
  return dir;
}

hub_editors::Editor installed_editor(const std::string &version, bool current = false) {
  const auto path = fs::join(version_folder(), "Blendity.exe");
  CHECK(fs::write_file(path, "fixture"));
  return {version, path, {}, {}, current};
}

void prefer_version(const std::string &dir, const std::string &version) {
  project_settings::Store settings;
  CHECK(settings.read(dir));
  CHECK(settings.set("preferred_version", version));
  CHECK(settings.write(dir));
}

}  // namespace

void test_hub_versions() {
  using namespace hub_versions;
  test("Opening a project only remembers an editor after explicit confirmation", [] {
    const auto first = version_folder(), second = version_folder();
    const auto current = installed_editor("1.2.7", true), other = installed_editor("1.2.6");
    auto plan = resolve(first, {other, current});
    CHECK(plan.status == Status::Ready);
    CHECK(plan.selected() && plan.selected()->current);
    CHECK(!plan.remember());
    CHECK(plan.select(other.executable));
    CHECK(!fs::exists(fs::join(first, "Blendity.settings")));
    CHECK(plan.remember());
    auto reopened = resolve(first, {current, other});
    CHECK(reopened.preferred == "1.2.6");
    CHECK(reopened.selected() && reopened.selected()->executable == other.executable);
    CHECK(!reopened.requires_backup_offer());
    CHECK(resolve(second, {current, other}).preferred.empty());
  });

  test("Missing preferred editor offers the original and compatible patches without migrating on cancel", [] {
    const auto project = version_folder();
    prefer_version(project, "1.2.9");
    std::string before, after;
    CHECK(project_files::read_artist_settings(project, before));
    const auto patch = installed_editor("1.2.10", true);
    const auto older = installed_editor("1.2.8");
    const std::vector<hub_editors::Editor> editors = {
        older, installed_editor("1.3.0"), installed_editor("1.2.11-rc"), patch};
    auto offline = resolve(project, editors);
    CHECK(offline.status == Status::Choose && !offline.install_original && !offline.selected());
    CHECK(offline.options.size() == 1);
    CHECK(!offline.select(older.executable));
    CHECK(!offline.remember());

    releases::Release original;
    original.tag = "v1.2.9";
    original.assets = {{"Blendity-Setup-1.2.9.exe", "win"}, {"Blendity.AppImage", "linux"},
                       {"Blendity.dmg", "mac"}};
    CHECK(!resolve(project, editors, {original}).install_original);
    original.assets.push_back({"SHA256SUMS.txt", "sums"});
    auto choice = resolve(project, editors, {original});
    CHECK(choice.install_original && !choice.selected());
    CHECK(choice.select(patch.executable));
    CHECK(choice.requires_backup_offer());
    CHECK(project_files::read_artist_settings(project, after) && after == before);
    CHECK(resolve(project, editors).status == Status::Choose);
    CHECK(choice.remember());
    CHECK(resolve(project, editors).preferred == "1.2.10");
  });

  test("An outdated choice cannot overwrite another editor's preference or save a vanished editor", [] {
    const auto project = version_folder();
    const auto patch = installed_editor("1.2.8", true);
    prefer_version(project, "1.2.6");
    auto stale = resolve(project, {patch});
    CHECK(stale.select(patch.executable));
    prefer_version(project, "1.2.7");
    CHECK(!stale.remember());
    auto fresh = resolve(project, {patch});
    CHECK(fresh.preferred == "1.2.7");
    CHECK(fresh.select(patch.executable));
    CHECK(fs::remove_file(patch.executable));
    CHECK(!fresh.remember());
    CHECK(resolve(project, {patch}).options.empty());
    CHECK(fs::write_file(patch.executable, ""));
    CHECK(resolve(project, {patch}).options.empty());
    CHECK(resolve(project, {}).preferred == "1.2.7");
    CHECK(fs::write_file(fs::join(project, "Blendity.settings"), "damaged"));
    CHECK(resolve(project, {}).status == Status::Error);
    CHECK(resolve(fs::join(project, "missing"), {}).status == Status::Error);
  });

  test("Cancelling a first editor switch leaves the project on the current default", [] {
    const auto project = version_folder();
    const auto current = installed_editor("1.2.7", true), other = installed_editor("1.2.8");
    {
      auto plan = resolve(project, {current, other});
      CHECK(!plan.requires_backup_offer());
      CHECK(plan.select(other.executable) && plan.requires_backup_offer());
    }  // Cancel discards the plan before remember.
    CHECK(!fs::exists(fs::join(project, "Blendity.settings")));
    auto reopened = resolve(project, {other, current});
    CHECK(reopened.selected() && reopened.selected()->current && reopened.preferred.empty());
  });

  test("Remembering 1.2.6 leaves its lighting readable and preserves edits made by the old editor", [] {
    using artist126::settings::Scope;
    const auto project = version_folder();
    const auto old = installed_editor("1.2.6"), current = installed_editor("1.2.7", true);
    artist126::settings::Store original;
    CHECK(original.set(Scope::Project, "", "lighting", "engine"));
    CHECK(project_files::save_artist_settings(project, "", original.save()));
    auto choice = resolve(project, {current, old});
    auto competing = choice;
    CHECK(choice.select(old.executable));
    CHECK(!fs::exists(fs::join(project, ".blendity-hub")));
    CHECK(choice.remember());
    CHECK(competing.select(current.executable) && !competing.remember());
    std::string bytes;
    CHECK(project_files::read_artist_settings(project, bytes) && bytes == original.save());
    artist126::settings::Store reader;
    CHECK(reader.load(bytes));
    CHECK(reader.get(Scope::Project, "", "lighting") == "engine");
    CHECK(reader.set(Scope::Project, "", "lighting", "blendity"));
    CHECK(project_files::save_artist_settings(project, bytes, reader.save()));
    auto reopened = resolve(project, {current, old});
    CHECK(reopened.selected() && reopened.selected()->version == "1.2.6");
    CHECK(reopened.select(current.executable) && reopened.requires_backup_offer());
    CHECK(reopened.remember());
    CHECK(resolve(project, {current, old}).preferred == "1.2.7");
    CHECK(project_files::read_artist_settings(project, bytes) && bytes == reader.save());
  });

  test("A template or inline version unknown to 1.2.6 requires a compatible editor", [] {
    const auto project = version_folder();
    const auto old = installed_editor("1.2.6"), current = installed_editor("1.2.7", true);
    project_settings::Store settings;
    CHECK(settings.read(project) && settings.set("template", "Studio") && settings.write(project));
    auto plan = resolve(project, {old, current});
    CHECK(plan.selected() && plan.selected()->current);
    CHECK(!plan.select(old.executable) && !plan.remember());
    prefer_version(project, old.version);
    releases::Release release;
    release.tag = "v1.2.6";
    release.assets = {{"Blendity-Setup-1.2.6.exe", "win"}, {"Blendity.AppImage", "linux"},
                      {"Blendity.dmg", "mac"}, {"SHA256SUMS.txt", "sums"}};
    plan = resolve(project, {old, current}, {release});
    CHECK(plan.incompatible_original && !plan.install_original);
    CHECK(plan.status == Status::Choose && !plan.selected() && plan.options.size() == 1);
    CHECK(plan.select(current.executable) && plan.requires_backup_offer());
    CHECK(plan.remember());
    CHECK(settings.read(project) && settings.get("template") == "Studio");
  });
}
