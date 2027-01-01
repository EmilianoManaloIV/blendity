// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_editors.h"
#include "../src/core/hub_versions.h"
#include "../src/core/project_files.h"
#include "../src/editor/hub_open.h"

#include <filesystem>

namespace {
#ifdef _WIN32
constexpr auto launcher = "Blendity.exe";
#else
constexpr auto launcher = "Blendity";
#endif

struct Installations {
  std::string root;
  Installations() {
    const auto path = fs::join(fs::temp_dir(), "blendity-editors-" + std::to_string(std::random_device{}()));
    std::error_code ec;
    if (std::filesystem::create_directory(std::filesystem::u8path(path), ec)) root = path;
  }
  ~Installations() {
    std::error_code ec;
    if (!root.empty()) std::filesystem::remove_all(std::filesystem::u8path(root), ec);
  }
  std::string install(const std::string &name, const std::string &program, const std::string &bytes) {
    const auto dir = fs::join(root, name);
    CHECK(fs::make_dirs(dir));
    CHECK(fs::write_file(fs::join(dir, program), bytes));
    return dir;
  }
};
}  // namespace

void test_hub_editors() {
  test("Hub editors: two versions coexist with stable and list their own optional libraries", [] {
    Installations scratch;
    CHECK(!scratch.root.empty());
    if (scratch.root.empty()) return;
    const auto prefs = fs::join(scratch.root, "preferences");
    const auto stable = scratch.install("Stable", launcher, "original");
    const auto full = launch::full_program_name();
    scratch.install("Stable", full, "stable libraries");
    const auto first = scratch.install("Editor A", launcher, "first");
    const auto second = scratch.install("Editor B", launcher, "second");
    const auto cache = scratch.install("preferences/libs/v1.2.8", full, "download");
    std::string error, bytes;
    CHECK(hub_editors::register_editor(prefs, "1.2.6", stable, error));
    CHECK(hub_editors::register_editor(prefs, "1.2.7", first, error));
    CHECK(hub_editors::register_editor(prefs, "1.2.8", second, error));
    CHECK(hub_editors::register_editor(prefs, "1.2.8", second, error));
    CHECK(error.empty());
    CHECK(!hub_editors::register_editor(prefs, "1.2.6", second, error));
    CHECK(!hub_editors::register_editor(prefs, "1.2.9", stable, error));
    const auto editors = hub_editors::discover(prefs);
    CHECK(editors.size() == 3);
    if (editors.size() != 3) return;
    CHECK(editors[0].version == "1.2.6" && editors[0].executable == fs::join(stable, launcher));
    CHECK(editors[0].bundled_full == fs::join(stable, full) && editors[0].downloaded_full.empty());
    CHECK(editors[1].version == "1.2.7" && editors[1].executable == fs::join(first, launcher));
    CHECK(editors[1].bundled_full.empty() && editors[1].downloaded_full.empty());
    CHECK(editors[2].version == "1.2.8" && editors[2].executable == fs::join(second, launcher));
    CHECK(editors[2].bundled_full.empty() && editors[2].downloaded_full == fs::join(cache, full));
    CHECK(fs::read_file(fs::join(stable, launcher), bytes) && bytes == "original");
    CHECK(fs::read_file(fs::join(stable, full), bytes) && bytes == "stable libraries");
    CHECK(fs::list(stable).size() == 2);
    CHECK(fs::remove_file(fs::join(first, launcher)));
    CHECK(hub_editors::discover(prefs).size() == 2);
  });

  test("Hub editors: missing, conflicting and interrupted registrations leave existing choices alone", [] {
    Installations scratch;
    CHECK(!scratch.root.empty());
    if (scratch.root.empty()) return;
    const auto prefs = fs::join(scratch.root, "preferences");
    const auto original = scratch.install("A", launcher, "original");
    const auto other = scratch.install("B", launcher, "other");
    std::string error;
    CHECK(hub_editors::discover(prefs).empty() && !fs::exists(prefs));
    CHECK(!hub_editors::register_editor(prefs, "../1.2.7", original, error));
    CHECK(!hub_editors::register_editor(prefs, "1.2.7", scratch.root, error));
    CHECK(!hub_editors::register_editor(prefs, "1.2.7", "A", error));
    CHECK(!fs::exists(prefs));
    CHECK(hub_editors::register_editor(prefs, "1.2.7", original, error));
    CHECK(!hub_editors::register_editor(prefs, "1.2.7", other, error));
    CHECK(!error.empty());
    CHECK(fs::write_file(fs::join(prefs, "editors/1.2.8.editor"), other));
    const auto editors = hub_editors::discover(prefs);
    CHECK(editors.size() == 1 && editors.front().executable == fs::join(original, launcher));
  });

  test("Hub editors: registrations stay outside the selected installation", [] {
    Installations scratch;
    CHECK(!scratch.root.empty());
    if (scratch.root.empty()) return;
    const auto stable = scratch.install("Stable", launcher, "original");
    const auto prefs = fs::join(stable, "preferences");
    std::string error, bytes;
    CHECK(!hub_editors::register_editor(prefs, "1.2.6", stable, error));
    CHECK(!error.empty() && !fs::exists(prefs));
    CHECK(fs::read_file(fs::join(stable, launcher), bytes) && bytes == "original");
  });

  test("Hub editors: resolved registry aliases cannot write into an installation", [] {
    Installations scratch;
    CHECK(!scratch.root.empty());
    if (scratch.root.empty()) return;
    const auto stable = scratch.install("Stable", launcher, "original");
    std::string error;
    CHECK(!hub_editors::register_editor(stable, "1.2.6", stable, error));
    CHECK(!hub_editors::register_editor(fs::join(stable, "./nested"), "1.2.6", stable, error));
    const auto prefs = fs::join(scratch.root, "preferences");
    CHECK(fs::make_dirs(prefs));
    const auto alias = fs::join(prefs, "editors");
    std::error_code ec;
    std::filesystem::create_directory_symlink(std::filesystem::u8path(stable),
                                               std::filesystem::u8path(alias), ec);
    // Windows may deny symlink creation to an unprivileged test process.
    if (!ec) {
      CHECK(!hub_editors::register_editor(prefs, "1.2.6", stable, error));
      CHECK(!hub_editors::register_editor(fs::join(alias, "nested"), "1.2.6", stable, error));
    }
    CHECK(fs::list(stable).size() == 1);
  });

  test("Hub editors: downloaded Full opens unset and exact preferences without a second handoff", [] {
    Installations scratch;
    CHECK(!scratch.root.empty());
    if (scratch.root.empty()) return;
    const auto prefs = fs::join(scratch.root, "preferences");
    const auto lite = scratch.install("Original Editor", launcher, "lite");
    const auto cache = scratch.install("preferences/libs/build", launch::full_program_name(), "full");
    const auto project = fs::join(scratch.root, "Room");
    std::string error;
    CHECK(project_files::create(project, error));
    CHECK(hub_editors::register_editor(prefs, releases::version(), lite, error));
    std::string exe = fs::join(cache, launch::full_program_name());
    std::string guard = "--editor-handoff", marker = "--blendity-launcher-dir=" + lite;
    char *args[] = {exe.data(), guard.data(), marker.data()};
    int count = 3;
    const auto origin = launch::take_launcher_dir(count, args);
    CHECK(origin == lite && count == 2 && args[1] == guard);
    const auto installed = hub_editors::discover_running(prefs, cache, true, origin, cache);
    CHECK(installed.size() == 1);
    if (installed.size() != 1) return;
    const auto &current = installed.front();
    CHECK(current.current && current.executable == fs::join(lite, launcher));
    CHECK(current.bundled_full.empty() && current.downloaded_full == exe);
    const startup::Request request{project, {}};
    CHECK(startup::dispatch_installed(request, installed, nullptr, false).result.action == startup::Action::Open);
    auto plan = hub_versions::resolve(project, installed);
    CHECK(plan.preferred.empty() && plan.select(current.executable) && plan.remember());
    CHECK(hub_versions::resolve(project, installed).preferred == releases::version());
    CHECK(startup::dispatch_installed(request, installed, nullptr, true).result.action == startup::Action::Open);

    const auto direct = hub_editors::discover_running(prefs, cache, true, {}, cache);
    CHECK(!direct.empty() && direct.front().current && direct.front().executable == exe);
    const auto plain = hub_editors::discover_running(prefs, lite, false, {}, cache);
    CHECK(plain.size() == 1 && plain.front().current && plain.front().executable == current.executable);
    scratch.install("Original Editor", launch::full_program_name(), "bundled");
    const auto bundled = hub_editors::discover_running(prefs, lite, true, lite, cache);
    CHECK(bundled.size() == 1 && bundled.front().current && bundled.front().executable == current.executable);
    CHECK(!bundled.empty() && bundled.front().bundled_full == fs::join(lite, launch::full_program_name()));
  });
}
