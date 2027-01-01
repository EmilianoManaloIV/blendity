// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include <stdexcept>
#include "../src/core/hub_install.h"
#include "../src/core/hub_editors.h"

namespace {
namespace disk = std::filesystem;
using namespace bl::hub_install;

disk::path workspace() {
  auto root = disk::absolute(disk::u8path(test_dir())) / ("install-" + std::to_string(std::random_device{}()));
  if (!disk::create_directory(root)) throw std::runtime_error("Cannot reserve install scratch");
  return root;
}

void recover_project() {
  const auto root = workspace();
  const auto project = root / "Room";
  disk::create_directories(project / "Assets" / "Empty");
  const auto scene = project / "Assets" / "room.scene";
  std::ofstream(scene) << "before";
  std::ofstream(project / ".settings") << "old";
  std::string backup, error, restored;
  CHECK(!prepare_upgrade(project.u8string(), Backup::Ask, backup, error));
  CHECK(!error.empty());
  CHECK(!prepare_upgrade(project.u8string(), Backup::Cancel, backup, error));
  CHECK(prepare_upgrade(project.u8string(), Backup::Skip, backup, error));
  CHECK(backup.empty());
  CHECK(!prepare_upgrade((root / "Missing").u8string(), Backup::Copy, backup, error));
  CHECK(prepare_upgrade(project.u8string(), Backup::Copy, backup, error));
  if (backup.empty()) return;
  // Simulate a migration interrupted after writing the scene but before settings.
  std::ofstream(scene) << "partial";
  CHECK(restore_backup(backup, restored, error));
  if (restored.empty()) return;
  const auto copy = disk::u8path(restored);
  CHECK(net::sha256_file((copy / "Assets" / "room.scene").u8string()) == net::sha256("before"));
  CHECK(net::sha256_file((copy / ".settings").u8string()) == net::sha256("old"));
  CHECK(disk::is_directory(copy / "Assets" / "Empty"));
  CHECK(net::sha256_file(scene.u8string()) == net::sha256("partial"));
  CHECK(restore_backup(backup, restored, error));
  CHECK(disk::u8path(restored) != copy);
  std::ofstream(disk::u8path(backup) / "project" / ".settings") << "bad";
  CHECK(!restore_backup(backup, restored, error));
  CHECK(restored.empty());
  disk::remove(disk::u8path(backup) / "sha256");
  CHECK(!restore_backup(backup, restored, error));
}

void interrupt_install() {
  const auto root = workspace();
  const std::string platform = releases::platform();
  const std::string file = platform == "windows" ? "Blendity-Setup-Windows.exe" :
                           platform == "macos" ? "Blendity-macos.dmg" : "Blendity-linux-x86_64.AppImage";
  const auto launcher = platform == "windows" ? "Blendity.exe" : "Blendity";
  const auto prefs = (root / "preferences").u8string();
  RevisionJournal journal(install_stream(prefs));
  Package package{prefs, "1.2.6", (root / file).u8string(), net::sha256("old") + "  " + file, 1};
  std::string error;
  int calls = 0;
  bool interrupt = false;
  Installer adapter = [&](const Package &p, std::string &directory, std::string &) {
    ++calls;
    const auto dest = root / p.version;
    disk::create_directory(dest);
    std::ofstream(dest / launcher) << (interrupt ? "partial" : p.version);
    directory = dest.u8string();
    return !interrupt;
  };
  CHECK(!install(journal, package, adapter, error));
  std::ofstream(root / file) << "bad";
  CHECK(!install(journal, package, adapter, error));
  CHECK(calls == 0);
  std::ofstream(root / file) << "old";
  CHECK(install(journal, package, adapter, error));
  CHECK(install(journal, package, adapter, error));
  CHECK(calls == 1);
  package.version = "1.2.7";
  package.sums = net::sha256("new") + " *" + file + "\r\n";
  std::ofstream(root / file) << "new";
  CHECK(!install(journal, package, adapter, error));  // Conflicting revision.
  CHECK(calls == 1);
  package.revision = 2;
  interrupt = true;
  CHECK(!install(journal, package, adapter, error));
  CHECK(journal.record() && journal.record()->confirmed.revision == 1);
  CHECK(hub_editors::discover(prefs).size() == 1);
  CHECK(net::sha256_file((root / "1.2.6" / launcher).u8string()) == net::sha256("1.2.6"));
  interrupt = false;
  CHECK(install(journal, package, adapter, error));
  CHECK(hub_editors::discover(prefs).size() == 2);
  CHECK(journal.record() && journal.record()->previous && journal.record()->previous->revision == 1);
  disk::remove(root / "1.2.7" / launcher);
  CHECK(!install(journal, package, adapter, error));  // A removed editor is not a successful replay.
  package.revision = 1;
  CHECK(!install(journal, package, adapter, error));
  CHECK(calls == 3);
}
}  // namespace

void test_hub_install() {
  test("Upgrade restores a verified prior project without overwriting interrupted edits", recover_project);
  test("Only a verified completed installer adds a version beside the previous editor", interrupt_install);

  test("An interrupted backup receipt cannot restore even an intact project", [] {
    const auto root = workspace();
    const auto project = root / "Room";
    disk::create_directories(project / "Assets");
    std::ofstream(project / "Assets" / "scene") << "intact";
    std::string backup, restored, error;
    CHECK(prepare_upgrade(project.u8string(), Backup::Copy, backup, error));
    if (backup.empty()) return;
    disk::resize_file(disk::u8path(backup) / "sha256", 63);
    CHECK(!restore_backup(backup, restored, error));
    CHECK(restored.empty() && !error.empty());
    CHECK(net::sha256_file((project / "Assets" / "scene").u8string()) == net::sha256("intact"));
  });
}
