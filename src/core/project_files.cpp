// SPDX-License-Identifier: GPL-2.0-or-later
#include "project_files.h"
#include "core.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <ctime>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace bl::project_files {
namespace {
namespace disk = std::filesystem;
using Path = disk::path;
constexpr char manifest[] = "Blendity.project";
constexpr char signature[] = "Blendity Project 1\n";
constexpr char recovery[] = ".blendity-recovery";
constexpr size_t max_settings_bytes = 4 * 1024 * 1024;

Path artist_settings_path(const std::string &dir, bool local) {
  return disk::u8path(dir) / (local ? "Blendity.local.settings" : "Blendity.settings");
}

bool safe_relative(const Path &path) {
  if (path.empty() || path.has_root_path()) return false;
  for (const auto &part : path)
    if (part == ".." || part == "." || part.empty() || part.u8string().find_first_of(":\\\r\n") != std::string::npos) return false;
  return true;
}

bool real_dir(const Path &dir) {
  return disk::is_directory(disk::symlink_status(dir)) && disk::canonical(dir) == disk::canonical(dir.parent_path()) / dir.filename();
}

void sync_dir(const Path &dir) {
#ifndef _WIN32
  int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY);
  if (fd < 0) throw std::runtime_error("Cannot open project folder for synchronization");
  int result = fsync(fd);
  ::close(fd);
  if (result) throw std::runtime_error("Cannot synchronize project folder");
#else
  (void)dir;
#endif
}

// Same-directory publication. A partial file is never listed as a recovery point.
void publish(const Path &path, const std::string &bytes) {
  static std::atomic<unsigned> serial{0};
  const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(serial++);
  Path tmp = path.parent_path() / (".pending-" + suffix);
#ifdef _WIN32
  FILE *fp = _wfopen(tmp.c_str(), L"wbx");
#else
  mode_t mode = 0600;
  struct stat st{};
  if (::lstat(path.c_str(), &st) == 0) {
    if (!S_ISREG(st.st_mode) || !(st.st_mode & 0222) || ::access(path.c_str(), W_OK))
      throw std::runtime_error("Cannot replace a protected project file");
    mode = st.st_mode & 0777;
  } else if (errno != ENOENT) throw std::runtime_error("Cannot inspect project file");
  int fd = ::open(tmp.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
  FILE *fp = fd < 0 ? nullptr : ::fdopen(fd, "wb");
  if (!fp && fd >= 0) { ::close(fd); ::unlink(tmp.c_str()); }
#endif
  if (!fp) throw std::runtime_error("Cannot create temporary project file");
  bool ok = fwrite(bytes.data(), 1, bytes.size(), fp) == bytes.size() && fflush(fp) == 0;
#ifdef _WIN32
  ok = ok && _commit(_fileno(fp)) == 0;
#else
  ok = ok && ::fchmod(fileno(fp), mode) == 0 && fsync(fileno(fp)) == 0;
#endif
  ok = fclose(fp) == 0 && ok;
#ifdef _WIN32
  ok = ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
  ok = ok && ::rename(tmp.c_str(), path.c_str()) == 0;
#endif
  if (!ok) {
    disk::remove(tmp);
    throw std::runtime_error("Could not finish project file");
  }
  sync_dir(path.parent_path());
}

std::string relative_scene(const Path &root, const Path &scene) {
  const auto file = disk::absolute(scene).lexically_normal();
  if (to_lower(file.extension().u8string()) != ".scene") return {};
  // The editor resolves the project root, but a picker may retain its alias
  // (e.g. /var on macOS). Keep the path below the root literal to detect links.
  const auto project = disk::canonical(root);
  for (auto dir = file.parent_path(); dir.has_relative_path(); dir = dir.parent_path()) {
    if (dir.filename() != "Assets" || disk::canonical(dir.parent_path()) != project) continue;
    const auto rel = file.lexically_relative(dir.parent_path());
    if (!safe_relative(rel) || !disk::is_regular_file(file) || disk::canonical(scene) != project / rel) return {};
    return rel.generic_u8string();
  }
  return {};
}

bool valid_snapshot(const disk::directory_entry &entry) {
  const auto &path = entry.path();
  auto name = path.filename().u8string();
  if (name.size() < 26 || name.compare(0, 5, "auto-") || path.extension() != ".scene") return false;
  if (name.find_first_not_of("0123456789", 5) != 19 || name[19] != '-') return false;
  auto end = name.find_first_not_of("0123456789", 20);
  if (end == name.npos || end < 35 || end > 39 || name[end] != '-' || name.size() > end + 55 ||
      name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", end + 1) != name.size() - 6) return false;
  // A disappearing or empty entry must not displace a finished checkpoint.
  std::error_code ec;
  return disk::is_regular_file(entry.symlink_status(ec)) && !ec && entry.file_size(ec) > 0 && !ec;
}

bool matches_checkpoint(const Path &path, const std::string &bytes) {
  std::error_code ec;
  if (disk::file_size(path, ec) != bytes.size() || ec) return false;
  std::ifstream in(path, std::ios::binary);
  char block[64 * 1024];
  for (size_t offset = 0; offset < bytes.size();) {
    const auto count = std::min(sizeof(block), bytes.size() - offset);
    if (!in.read(block, static_cast<std::streamsize>(count)) ||
        std::memcmp(block, bytes.data() + offset, count) != 0) return false;
    offset += count;
  }
  // The file may have grown since the size check.
  return in.peek() == std::char_traits<char>::eof() && in.eof() && !in.bad();
}

std::string header(const Path &p) {
  std::string text;
  if (!disk::is_regular_file(disk::symlink_status(p)) || disk::file_size(p) > 4096 ||
      !fs::read_file(p.u8string(), text) || text.find('\0') != text.npos) return {};
  normalize_manifest_lines(text);
  if (text.compare(0, sizeof(signature)-1, signature)) return {};
  return text;
}

// Hold the OS guard from the byte comparison through publication.
class ArtistSettingsWriter {
 public:
  explicit ArtistSettingsWriter(const Path &path) {
#ifdef _WIN32
    Path lock = path;
    lock += ".lock";
    handle_ = CreateFileW(lock.c_str(), DELETE, 0, nullptr, CREATE_NEW,
                          FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (handle_ == INVALID_HANDLE_VALUE) throw std::runtime_error("Settings file busy or inaccessible");
#else
    fd_ = ::open(path.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd_ < 0) throw std::runtime_error("Cannot open settings directory");
    if (flock(fd_, LOCK_EX | LOCK_NB) != 0) {
      ::close(fd_);
      throw std::runtime_error("Settings directory busy or inaccessible");
    }
#endif
  }

  ~ArtistSettingsWriter() {
#ifdef _WIN32
    CloseHandle(handle_);
#else
    ::close(fd_);
#endif
  }

  ArtistSettingsWriter(const ArtistSettingsWriter &) = delete;
  ArtistSettingsWriter &operator=(const ArtistSettingsWriter &) = delete;

 private:
#ifdef _WIN32
  HANDLE handle_;
#else
  int fd_;
#endif
};

bool read_artist_settings_file(const Path &path, std::string &bytes) {
  const auto status = disk::symlink_status(path);
  if (!disk::exists(status)) { bytes.clear(); return true; }
  if (!disk::is_regular_file(status)) return false;
  const auto n = disk::file_size(path);
  if (!n || n > max_settings_bytes) return false;
  std::ifstream input(path, std::ios::binary);
  std::string data(static_cast<size_t>(n), '\0');
  if (!input.read(&data[0], static_cast<std::streamsize>(n)) ||
      input.peek() != std::char_traits<char>::eof() || input.bad()) return false;
  bytes.swap(data);
  return true;
}
}  // namespace

bool read_artist_settings(const std::string &dir, std::string &bytes, bool local) try {
  if (dir.empty() || !disk::is_directory(disk::u8path(dir))) return false;
  return read_artist_settings_file(artist_settings_path(dir, local), bytes);
} catch (...) { return false; }

bool save_artist_settings(const std::string &dir, const std::string &expected, const std::string &bytes, bool local) try {
  if (dir.empty() || bytes.empty() || bytes.size() > max_settings_bytes) return false;
  const auto path = artist_settings_path(dir, local);
  const ArtistSettingsWriter writer(path);
  std::string current;
  if (!read_artist_settings_file(path, current) || current != expected) return false;
  publish(path, bytes);
  return true;
} catch (...) { return false; }

bool create(const std::string &folder, std::string &error) try {
  if (folder.empty()) return error = "Choose an empty project folder.", false;
  Path root = disk::absolute(disk::u8path(folder)).lexically_normal();
  disk::create_directories(root);
  if (!disk::is_directory(root) || !disk::is_empty(root)) return error = "Use an empty folder for a new project.", false;
  disk::create_directories(root / "Assets" / "Scenes");
  publish(root / manifest, signature);
  return true;
} catch (const std::exception &e) { error = e.what(); return false; }

bool inside_assets(const std::string &folder, const std::string &scene) try {
  return !scene.empty() && !relative_scene(disk::absolute(disk::u8path(folder)).lexically_normal(), disk::u8path(scene)).empty();
} catch (...) { return false; }

bool reserve_scene(const std::string &folder, const std::string &name, std::string &path, std::string &error) try {
  auto root = disk::canonical(disk::u8path(folder));
  auto dir = root / "Assets";
  if (!real_dir(dir) || !safe_relative(disk::u8path(name)) || name.find('/') != name.npos)
    return error = "Choose a local project Assets folder and a simple scene name.", false;
  dir /= "Scenes";
  disk::create_directory(dir);
  if (!real_dir(dir)) return error = "Cannot save through a linked Scenes folder.", false;
  for (int i = 0; i < 10000; ++i) {
    auto dest = dir / disk::u8path(name + (i ? "-" + std::to_string(i) : "") + ".scene");
#ifdef _WIN32
    auto fp = _wfopen(dest.c_str(), L"wbx");
#else
    int fd = ::open(dest.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
    auto fp = fd < 0 ? nullptr : ::fdopen(fd, "wb");
    if (!fp && fd >= 0) { ::close(fd); ::unlink(dest.c_str()); }
#endif
    if (fp) {
      fclose(fp);
      path = (disk::absolute(disk::u8path(folder)) / "Assets" / "Scenes" / dest.filename()).generic_u8string();
      return true;
    }
    if (errno != EEXIST) break;
  }
  return error = "Cannot create a new file under Assets/Scenes.", false;
} catch (const std::exception &e) { error = e.what(); return false; }

bool remember_bookmark(const std::string &file, const std::string &root) try {
  if (root.size() > 32768 || !disk::u8path(root).is_absolute()) return false;
  const auto path = disk::absolute(disk::u8path(file));
  const auto status = disk::symlink_status(path);
  if (disk::exists(status)) {
    if (!disk::is_regular_file(status)) return false;
    std::string previous;
    if (!fs::read_prefix(file, root.size() + 1, previous)) return false;
    if (previous == root) {
      disk::last_write_time(path, disk::file_time_type::clock::now());
      return true;
    }
  }
  publish(path, root);
  return true;
} catch (...) { return false; }

bool replace_scene(const std::string &path, const std::string &bytes) try {
  auto file = disk::absolute(disk::u8path(path));
  if (bytes.empty() || !disk::is_regular_file(disk::symlink_status(file))) return false;
  publish(file, bytes);
  return true;
} catch (...) { return false; }

bool remember(const std::string &folder, const std::string &scene, std::string &error) try {
  auto root = disk::absolute(disk::u8path(folder)).lexically_normal();
  auto rel = relative_scene(root, disk::u8path(scene));
  if (rel.empty() || rel.size() > 4000) return error = "Save a scene under this project's Assets folder first.", false;
  auto file = root / manifest;
  auto data = header(file);
  if (data.empty() && disk::exists(disk::symlink_status(file))) return error = "Unknown Blendity.project file. Left it unchanged.", false;
  if (!data.empty() && data != signature) {
    // A missing scene can be replaced, but never overwrite a malformed marker.
    const auto previous = data.substr(sizeof(signature) - 1, data.size() - sizeof(signature));
    if (previous.find_first_of(":\\\r\n") != previous.npos)
      return error = "Invalid entry in Blendity.project. Left it unchanged.", false;
    const auto path = disk::u8path(previous);
    if (data.back() != '\n' || previous.rfind("Assets/", 0) != 0 ||
        !safe_relative(path) || to_lower(path.extension().u8string()) != ".scene")
      return error = "Invalid entry in Blendity.project. Left it unchanged.", false;
  }
  std::string next = signature + rel + "\n";
  if (next != data) publish(file, next);
  return true;
} catch (const std::exception &e) { error = e.what(); return false; }

std::string entry(const std::string &folder, std::string *unavailable) try {
  if (unavailable) unavailable->clear();
  auto root = disk::absolute(disk::u8path(folder)).lexically_normal();
  auto data = header(root / manifest);
  if (unavailable && !data.empty() && data != signature) *unavailable = "Invalid entry in Blendity.project";
  if (data.size() <= sizeof(signature) || data.back() != '\n') return {};
  const auto raw = data.substr(sizeof(signature)-1, data.size()-sizeof(signature));
  if (raw.rfind("Assets/", 0) || raw.find_first_of(":\\\r\n") != raw.npos) return {};
  Path rel = disk::u8path(raw);
  if (!safe_relative(rel)) return {};
  if (unavailable) *unavailable = rel.generic_u8string();
  if (relative_scene(root, root / rel) != rel.generic_u8string()) return {};
  if (unavailable) unavailable->clear();
  return (root / rel).generic_u8string();
} catch (...) { return {}; }

bool recovery_path(const std::string &folder, const std::string &path) try {
  auto p = disk::absolute(disk::u8path(path));
  const auto dir = p.parent_path().lexically_normal();
  return dir.filename() == recovery && real_dir(dir) &&
         disk::canonical(p.parent_path()) == disk::canonical(disk::u8path(folder)) / recovery &&
         valid_snapshot(disk::directory_entry(p));
} catch (...) { return false; }

std::vector<std::string> history(const std::string &folder) try {
  std::vector<std::string> out;
  auto dir = disk::absolute(disk::u8path(folder)) / recovery;
  if (!real_dir(dir)) return {};
  for (const auto &e : disk::directory_iterator(dir))
    if (valid_snapshot(e)) out.push_back(e.path().generic_u8string());
  std::sort(out.rbegin(), out.rend());
  return out;
} catch (...) { return {}; }

bool checkpoint(const std::string &folder, const std::string &label, const std::string &bytes, std::string &error) try {
  if (bytes.empty() || folder.empty()) return error = "Missing project or snapshot.", false;
  auto root = disk::absolute(disk::u8path(folder));
  auto dir = root / recovery;
  if (disk::create_directory(dir)) sync_dir(root);
  if (!real_dir(dir)) return error = "Recovery requires a local folder inside the project.", false;
  auto previous = history(folder);
  if (!previous.empty() && matches_checkpoint(disk::u8path(previous.front()), bytes)) return true;
  std::string name;
  for (unsigned char c : label) {
    if (name.size() >= 48) break;
    name += ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) ? char(c) : '_';
  }
  auto now = std::chrono::system_clock::now();
  auto stamp = std::chrono::system_clock::to_time_t(now);
  std::tm utc{};
#ifdef _WIN32
  gmtime_s(&utc, &stamp);
#else
  gmtime_r(&stamp, &utc);
#endif
  char date[24]{};
  std::strftime(date, sizeof(date), "%Y%m%d%H%M%S", &utc);
  auto us = std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count();
  auto dst = dir / ("auto-" + std::string(date) + "-" + std::to_string(us) + "-" + name + ".scene");
  publish(dst, bytes);
  for (size_t i = retained - 1; i < previous.size(); ++i) {
    auto old = disk::u8path(previous[i]);
    std::error_code ec;
    const disk::directory_entry candidate(old, ec);
    if (!ec && valid_snapshot(candidate)) disk::remove(old);
  }
  return true;
} catch (const std::exception &e) { error = e.what(); return false; }
}  // namespace bl::project_files
