// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_editors.h"

#include "core.h"
#include "launch.h"
#include "releases.h"

#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <exception>

#ifdef _WIN32
#  include <windows.h>
#  ifdef _MSC_VER
#    pragma comment(lib, "advapi32.lib")
#  endif
#endif

namespace bl::hub_editors {
namespace {
namespace disk = std::filesystem;
#ifdef _WIN32
constexpr auto launcher = "Blendity.exe";
#else
constexpr auto launcher = "Blendity";
#endif

// Versions become file names and build tags. Accept release numbers and preview suffixes.
bool valid_version(const std::string &version) {
  if (version.empty() || version.size() > 96) return false;
  size_t pos = 0;
  for (int part = 0; part < 3; ++part) {
    if (part && (pos == version.size() || version[pos++] != '.')) return false;
    const size_t start = pos;
    while (pos < version.size() && version[pos] >= '0' && version[pos] <= '9') ++pos;
    if (pos == start) return false;
  }
  if (pos == version.size()) return true;
  return version[pos] == '-' && pos + 1 < version.size() && version.back() != '.' &&
         version.find("..") == std::string::npos &&
         version.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-", pos) ==
             std::string::npos;
}

bool absolute(const std::string &path) {
  if (path.empty() || path.find_first_of("\r\n\0", 0, 3) != std::string::npos) return false;
  try {
    return disk::u8path(path).is_absolute();
  } catch (const std::exception &) {
    return false;  // Damaged UTF-8 in a registration.
  }
}

std::string program(const std::string &dir, const std::string &name) {
  if (!absolute(dir)) return {};
  std::error_code ec;
  const auto file = disk::u8path(dir) / name;
  if (!disk::is_regular_file(file, ec) || disk::file_size(file, ec) == 0 || ec) return {};
  return file.generic_u8string();
}

bool same_file(const std::string &a, const std::string &b) {
  std::error_code ec;
  return disk::equivalent(disk::u8path(a), disk::u8path(b), ec);
}

void add(std::vector<Editor> &out, const std::string &prefs, const std::string &version,
         const std::string &dir) {
  if (!valid_version(version)) return;
  const auto exe = program(dir, launcher);
  if (exe.empty()) return;
  for (const auto &other : out)
    if (same_file(other.executable, exe)) return;
  const auto libs = fs::join(fs::join(prefs, "libs"), "v" + version);
  const auto full = launch::full_program_name();
  out.push_back({version, exe, program(dir, full), program(libs, full), false});
}

constexpr size_t max_directory = 131072;

void registrations(std::vector<Editor> &out, const std::string &prefs) {
  if (!absolute(prefs)) return;
  const auto folder = fs::join(prefs, "editors");
  for (const auto &entry : fs::list(folder)) {
    if (entry.is_dir || fs::extension(entry.name) != ".editor") continue;
    const auto path = fs::join(folder, entry.name);
    std::error_code ec;
    if (!disk::is_regular_file(disk::symlink_status(disk::u8path(path), ec))) continue;
    std::string dir;
    // A trailing newline marks a complete registration, including after an interrupted write.
    if (!fs::read_prefix(path, max_directory + 2, dir) || dir.empty() ||
        dir.size() > max_directory + 1 || dir.back() != '\n') continue;
    dir.pop_back();
    add(out, prefs, fs::stem(entry.name), dir);
  }
}

#ifdef _WIN32
// packaging/windows/blendity.iss installs in 64-bit mode, per-user or for all users.
std::string installed_value(HKEY uninstall, const wchar_t *key, const wchar_t *name) {
  std::vector<wchar_t> value(32768);
  DWORD bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
  if (RegGetValueW(uninstall, key, name, RRF_RT_REG_SZ, nullptr, value.data(), &bytes) != ERROR_SUCCESS)
    return {};
  return disk::path(value.data()).u8string();
}

void installed_editors(std::vector<Editor> &out, const std::string &prefs, HKEY hive) {
  constexpr auto path = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
  constexpr auto legacy = L"{6B0E3C1A-7D2F-4B8E-9C61-B1E2D0A5F347}_is1";
  HKEY uninstall;
  if (RegOpenKeyExW(hive, path, 0, KEY_READ | KEY_WOW64_64KEY, &uninstall) != ERROR_SUCCESS) return;
  for (DWORD index = 0; ; ++index) {
    wchar_t key[256];
    DWORD length = 256;
    if (RegEnumKeyExW(uninstall, index, key, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
      break;
    const std::wstring id(key, length);
    if (id != legacy && id.rfind(L"Blendity-", 0) != 0) continue;
    const auto version = installed_value(uninstall, key, L"DisplayVersion");
    if (id != legacy && (!valid_version(version) ||
        id != L"Blendity-" + std::wstring(version.begin(), version.end()) + L"_is1")) continue;
    add(out, prefs, version, installed_value(uninstall, key, L"InstallLocation"));
  }
  RegCloseKey(uninstall);
}
#endif
}  // namespace

std::vector<Editor> discover(const std::string &preferences) {
  std::vector<Editor> out;
  registrations(out, preferences);
  return out;
}

static std::vector<Editor> running_editor(const std::string &running_dir, bool full,
                                          const std::string &launcher_dir, const std::string &cache) {
  std::vector<Editor> out;
  const auto name = launch::full_program_name();
  auto running = program(running_dir, full ? name : launcher);
  // Local library-enabled builds may use the plain Blendity filename.
  if (full && running.empty()) running = program(running_dir, launcher);
  if (!running.empty()) {
    const auto downloaded = program(cache, name);
    const bool cached = full && !downloaded.empty() && same_file(running, downloaded);
    // A downloaded Full archive has no Lite sibling. Keep the originating installation
    // selectable, or use the running Full itself on direct launch or after Lite removal.
    const auto dir = cached ? launcher_dir : running_dir;
    const auto lite = program(dir, launcher);
    out.push_back({releases::version(), lite.empty() ? running : lite, program(dir, name), downloaded, true});
  }
  return out;
}

std::vector<Editor> discover_running(const std::string &preferences, const std::string &running_dir,
                                     bool full, const std::string &launcher_dir, const std::string &cache) {
  auto out = running_editor(running_dir, full, launcher_dir, cache);
  registrations(out, preferences);
  return out;
}

std::vector<Editor> discover() {
  const auto *override_dir = std::getenv("BLENDITY_PREFS_DIR");
  std::string prefs = override_dir ? std::string(override_dir) : fs::join(fs::home_dir(), ".blendity");
  // Match hub_projects::preferences() when the Hub checks the exact library path.
  if (override_dir && absolute(prefs)) prefs = fs::normalize(prefs);
  const auto &status = launch::status();
  auto out = running_editor(fs::executable_dir(), status.full, status.launcher_dir, launch::user_libs_dir());
#ifdef _WIN32
  for (HKEY hive : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
    installed_editors(out, prefs, hive);
#endif
  registrations(out, prefs);
  return out;
}

// Resolve existing links before walking ancestors. File identity also covers case aliases
// and short names on Windows. Never create a missing component just to resolve it.
static bool outside_install(const std::string &folder, const std::string &directory) {
  std::error_code ec;
  const auto install = disk::canonical(disk::u8path(directory), ec);
  if (ec) return false;
  const auto path = disk::u8path(folder);
  for (const auto &part : path)
    if (part == "..") return false;
  auto ancestor = disk::weakly_canonical(path, ec);
  if (ec || ancestor.empty()) return false;
  for (;;) {
    if (disk::exists(ancestor, ec) && disk::equivalent(ancestor, install, ec)) return false;
    if (ec) return false;
    if (ancestor == ancestor.root_path()) return true;
    ancestor = ancestor.parent_path();
  }
}

bool register_editor(const std::string &preferences, const std::string &version,
                     const std::string &directory, std::string &error) {
  error.clear();
  if (!absolute(preferences) || !valid_version(version) || directory.size() > max_directory) {
    error = "Choose a valid editor version and local preferences folder.";
    return false;
  }
  const auto exe = program(directory, launcher);
  if (exe.empty()) {
    error = "The selected folder has no Blendity launcher.";
    return false;
  }
  const auto folder = fs::join(preferences, "editors");
  if (!outside_install(preferences, directory) || !outside_install(folder, directory)) {
    error = "Choose a preferences folder outside the editor installation.";
    return false;
  }
  for (const auto &editor : discover(preferences)) {
    if (!same_file(editor.executable, exe)) continue;
    if (editor.version == version) return true;
    error = "This editor is already registered as " + editor.version + ".";
    return false;
  }
  const auto path = disk::u8path(folder) / (version + ".editor");
  fs::make_dirs(folder);
  // Create exclusively so another Hub cannot overwrite an existing version.
#ifdef _WIN32
  auto *file = _wfopen(path.c_str(), L"wbx");
#else
  auto *file = std::fopen(path.c_str(), "wbx");
#endif
  if (!file) {
    error = "Cannot register this version. Check permissions and existing registrations.";
    return false;
  }
  const auto bytes = directory + "\n";
  const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
  if (std::fclose(file) == 0 && written) return true;
  fs::remove_file(path.u8string());
  error = "Could not finish saving the editor registration.";
  return false;
}

}  // namespace bl::hub_editors
