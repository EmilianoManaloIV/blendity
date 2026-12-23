// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_presets.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <locale>
#include <map>
#include <sstream>
#include <utility>

namespace bl::ll125::presets {
namespace {
namespace disk = std::filesystem;
using Profiles = std::map<std::string, Preset>;
constexpr size_t max_bytes = 1024 * 1024;
constexpr char filename[] = ".blendity-transfer-v1";

bool token(const std::string &s) {
  return !s.empty() && s.size() <= 64 &&
         s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._:-") == std::string::npos;
}

bool valid_fields(const Preset &p) {
  if (!token(p.renderer) || !token(p.quality) || p.cpu_percent < 0 || p.cpu_percent > 100 ||
      p.memory_mib < 0 || p.bandwidth_kib_s < 0 || p.include.size() + p.exclude.size() > 256)
    return false;
  for (const auto &key : p.include)
    if (!token(key) || p.exclude.count(key)) return false;
  for (const auto &key : p.exclude)
    if (!token(key)) return false;
  if (p.scope == "scene" || p.scope == "selected" || p.scope == "visible") return p.scope_id == 0;
  return p.scope_id && (p.scope == "room" || p.scope == "cell" || p.scope == "collection");
}

// Count and terminator distinguish a missing peer from a truncated file. No paths or
// display names here, only stable tokens and decimal integers (including full-width IDs).
std::string encode(const Profiles &profiles) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << "transfer-v1 " << profiles.size() << '\n';
  for (const auto &[peer, p] : profiles) {
    out << peer << ' ' << p.scope << ' ' << p.scope_id << ' ' << p.renderer << ' ' << p.quality
        << ' ' << p.cpu_percent << ' ' << p.memory_mib << ' ' << p.bandwidth_kib_s;
    for (const auto &key : p.include) out << " +" << key;
    for (const auto &key : p.exclude) out << " -" << key;
    out << '\n';
  }
  return out.str() + "end\n";
}

bool decode(const std::string &data, Profiles &profiles) {
  std::istringstream input(data);
  std::string line;
  if (!std::getline(input, line) || line.find("transfer-v1 ") != 0) return false;
  while (std::getline(input, line)) {
    // Canonical round trip rejects duplicate keys, signed unsigned IDs and trailing data.
    if (line == "end") return encode(profiles) == data;
    std::istringstream row(line);
    row.imbue(std::locale::classic());
    Preset p;
    std::string peer, field;
    if (!(row >> peer >> p.scope >> p.scope_id >> p.renderer >> p.quality >>
          p.cpu_percent >> p.memory_mib >> p.bandwidth_kib_s) || !token(peer))
      return false;
    while (row >> field) {
      if (field.size() < 2 || field.size() > 65 || (field[0] != '+' && field[0] != '-')) return false;
      auto &keys = field[0] == '+' ? p.include : p.exclude;
      if (!keys.insert(field.substr(1)).second || keys.size() > 256) return false;
    }
    if (!p.valid() || !profiles.emplace(peer, std::move(p)).second) return false;
  }
  return false;
}

bool locate(const std::string &root, const std::string &peer, disk::path &path, std::string &error) {
  error = "Invalid project or destination ID";
  if (root.empty() || root.find('\0') != std::string::npos || !token(peer)) return false;
  std::error_code ec;
  try {
    path = disk::u8path(root) / filename;
  }
  catch (const disk::filesystem_error &) {
    return false;
  }
  return disk::is_directory(path.parent_path(), ec);
}

bool read_profiles(const disk::path &path, Profiles &profiles, std::string &error) {
  std::error_code ec;
  error = "Cannot read transfer presets";
  const auto status = disk::symlink_status(path, ec);
  if (status.type() == disk::file_type::not_found) return true;
  if (ec || !disk::is_regular_file(status)) return false;
  const auto size = disk::file_size(path, ec);
  if (ec || size > max_bytes) return false;
  std::ifstream file(path, std::ios::binary);
  std::string data(static_cast<size_t>(size), '\0');
  if (!file.read(data.data(), static_cast<std::streamsize>(size)) || file.peek() != EOF || file.bad())
    return false;
  error = "Damaged or unsupported transfer presets";
  return decode(data, profiles);
}
}  // namespace

bool Preset::valid() const { return valid_fields(*this); }

Status load(const std::string &root, const std::string &peer, Preset &out, std::string &error) {
  out = {};
  Profiles profiles;
  disk::path path;
  if (!locate(root, peer, path, error) || !read_profiles(path, profiles, error)) return Status::Error;
  error.clear();
  const auto found = profiles.find(peer);
  if (found == profiles.end()) return Status::Inherit;
  out = std::move(found->second);
  return Status::Saved;
}

bool save(const std::string &root, const std::string &peer, const Preset &preset, std::string &error) {
  error = "Invalid transfer categories, scope, renderer, quality or budget";
  if (!preset.valid()) return false;
  Profiles profiles;
  disk::path path;
  if (!locate(root, peer, path, error)) return false;
  // A crash can leave an abandoned directory. Use a fresh name and never reuse or
  // remove a previous writer's files. The caller serializes writes per project.
  auto stage = path;
  stage += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  std::error_code ec;
  error = "Cannot create transfer preset staging directory";
  if (!disk::create_directory(stage, ec)) return false;
  struct Cleanup {
    disk::path dir;
    ~Cleanup() {
      std::error_code ignored;
      disk::remove(dir, ignored);
    }
  } cleanup{stage};
  if (!read_profiles(path, profiles, error)) return false;
  profiles[peer] = preset;
  const auto data = encode(profiles);
  error = "Transfer presets exceed 1 MiB";
  if (data.size() > max_bytes) return false;

  const auto tmp = stage / filename;
  std::ofstream file(tmp, std::ios::binary);
  file << data;
  file.close();
  if (file) disk::rename(tmp, path, ec);
  const bool saved = file && !ec;
  if (!saved) disk::remove(tmp, ec);
  error = saved ? "" : "Cannot replace transfer presets";
  return saved;
}

}  // namespace bl::ll125::presets
