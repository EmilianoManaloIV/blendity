// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_install.h"

#include "hub_editors.h"
#include "net.h"
#include "releases.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#  include <windows.h>
#endif

namespace bl::hub_install {
namespace {
namespace disk = std::filesystem;

bool fail(std::string &error, const std::string &reason) {
  error = reason;
  return false;
}

disk::path local_path(const std::string &name) {
  auto path = disk::u8path(name);
  if (!path.is_absolute() || name.find('\0') != std::string::npos)
    throw std::runtime_error("Choose an absolute local path.");
  return path;
}

void check_entry(const disk::path &path) {
#ifdef _WIN32
  // Directory junctions are not necessarily reported as symlinks.
  if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
    throw std::runtime_error("Cannot copy a linked or unavailable file.");
#endif
  auto status = disk::symlink_status(path);
  if (!disk::is_directory(status) && !disk::is_regular_file(status))
    throw std::runtime_error("Cannot copy links or special files.");
}

// Include empty folders and file names. Enumeration order varies between volumes.
std::string fingerprint(const disk::path &root) {
  check_entry(root);
  check_entry(root / "Assets");
  if (!disk::is_directory(root / "Assets")) throw std::runtime_error("Choose a project with an Assets folder.");
  std::map<std::string, std::string> entries;
  for (const auto &entry : disk::recursive_directory_iterator(root)) {
    check_entry(entry.path());
    auto &value = entries[entry.path().lexically_relative(root).generic_u8string()];
    if (entry.is_directory()) continue;
    auto hash = net::sha256_file(entry.path().u8string());
    if (hash.empty()) throw std::runtime_error("Cannot read a project file.");
    value = std::to_string(entry.file_size()) + ":" + hash;
  }
  std::string list;
  for (const auto &entry : entries) list += entry.first + '\0' + entry.second + '\0';
  return net::sha256(list);
}

disk::path reserve_sibling(const disk::path &path, const std::string &suffix) {
  for (int i = 1; i <= 1000; ++i) {
    auto next = path;
    next += suffix + "-" + std::to_string(i);
    if (disk::create_directory(next)) return next;
  }
  throw std::runtime_error("No free recovery folder name.");
}

void copy_checked(const disk::path &source, const disk::path &dest, const std::string &expected) {
  disk::copy(source, dest, disk::copy_options::recursive | disk::copy_options::copy_symlinks);
  if (fingerprint(dest) != expected || fingerprint(source) != expected)
    throw std::runtime_error("Project changed during the copy. Close it and retry.");
}

std::string verified_hash(const Package &package) {
  const auto path = local_path(package.path);
  check_entry(path);
  if (!disk::is_regular_file(path) || !disk::file_size(path)) return {};
  const auto name = path.filename().u8string();
  releases::Release release;
  release.assets.push_back({name, {}, 0});
  if (!releases::installer(release, releases::platform())) return {};
  std::istringstream lines(package.sums);
  std::string line, expected;
  while (std::getline(lines, line)) {
    const auto hash = releases::sum_for(line, name);
    if (hash.empty()) continue;
    if (!expected.empty()) return {};
    expected = hash;
  }
  return !expected.empty() && net::sha256_file(package.path) == expected ? expected : "";
}
}  // namespace

bool prepare_upgrade(const std::string &project, Backup choice, std::string &backup, std::string &error) {
  error.clear();
  backup.clear();
  if (choice == Backup::Ask) return fail(error, "Back up this project before upgrading? Choose Copy, Skip or Cancel.");
  if (choice == Backup::Cancel) return false;
  try {
    const auto path = local_path(project);
    check_entry(path);
    const auto source = disk::canonical(path);
    if (source == source.root_path() || !disk::is_directory(source / "Assets"))
      return fail(error, "Choose a project folder.");
    if (choice == Backup::Skip) return true;
    const auto digest = fingerprint(source);
    const auto folder = reserve_sibling(source, ".backup");
    copy_checked(source, folder / "project", digest);
    // An interruption before the complete receipt leaves an unusable backup.
    std::ofstream receipt(folder / "sha256", std::ios::binary);
    receipt << digest;
    receipt.close();
    if (!receipt) return fail(error, "Could not finish the backup.");
    backup = folder.u8string();
    return true;
  } catch (const std::exception &e) {
    return fail(error, e.what());
  }
}

bool restore_backup(const std::string &backup, std::string &restored, std::string &error) {
  restored.clear();
  error.clear();
  try {
    const auto path = local_path(backup);
    check_entry(path);
    const auto folder = disk::canonical(path);
    check_entry(folder / "sha256");
    std::ifstream receipt(folder / "sha256", std::ios::binary);
    std::string digest(64, ' ');
    if (!receipt.read(digest.data(), 64) || receipt.peek() != std::char_traits<char>::eof() || fingerprint(folder / "project") != digest)
      return fail(error, "This backup is incomplete or has changed.");
    const auto copy = reserve_sibling(folder, ".restored");
    copy_checked(folder / "project", copy, digest);
    restored = copy.u8string();
    return true;
  } catch (const std::exception &e) {
    return fail(error, e.what());
  }
}

std::string install_stream(const std::string &preferences) { return "editors/" + preferences; }

static bool registered(const Package &package) {
  for (const auto &editor : hub_editors::discover(package.preferences))
    if (editor.version == package.version) return true;
  return false;
}

bool install(RevisionJournal &journal, const Package &package, const Installer &installer, std::string &error) {
  error.clear();
  try {
    local_path(package.preferences);
    const auto &version = package.version;
    if (!installer || version.size() > 96 || version.empty() || version.find_first_not_of("0123456789.") != std::string::npos ||
        version.front() == '.' || version.back() == '.' || version.find("..") != std::string::npos ||
        std::count(version.begin(), version.end(), '.') != 2)
      return fail(error, "Choose a stable editor version and installer.");
    const auto hash = verified_hash(package);
    if (hash.empty()) return fail(error, "Check the installer platform and SHA-256 checksum.");
    ChangeRecord change{install_stream(package.preferences), package.revision, version + "/" + hash};
    const auto result = journal.apply(change, [&](const RecoveryRecord &) {
      if (registered(package)) return fail(error, "This editor version is already installed.");
      std::string directory;
      if (!installer(package, directory, error)) return false;
      return hub_editors::register_editor(package.preferences, version, directory, error);
    });
    if (result == RevisionResult::Applied) return true;
    if (result == RevisionResult::Replay)
      return registered(package) || fail(error, "This editor is missing. Start a new installation.");
    if (error.empty()) error = "Installation was interrupted or superseded. Check installed versions.";
    return false;
  } catch (const std::exception &e) {
    return fail(error, e.what());
  }
}

}  // namespace bl::hub_install
