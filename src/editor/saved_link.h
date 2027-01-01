// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../core/core.h"
#include "../core/project_files.h"
#include "../core/net.h"
#include "../scene/scene.h"

namespace bl::saved_link {
inline std::string directory(const std::string &root) { return fs::join(root, ".blendity-live-save"); }
inline bool include_auto(const std::string &root) {
  std::string bytes;
  return !root.empty() && project_files::read_artist_settings(directory(root),bytes) && bytes == "include-autosaves";
}
inline bool configure(const std::string &root, bool enabled) {
  std::string old;
  if (root.empty() || !fs::make_dirs(directory(root)) || !project_files::read_artist_settings(directory(root),old)) return false;
  return project_files::save_artist_settings(directory(root), old, enabled ? "include-autosaves" : "manual");
}
inline std::string marker(const std::string &root, const std::string &path) {
  return fs::join(directory(root), net::sha256(path) + ".excluded");
}
// A local exit write replaces the primary file. Retain the last eligible
// revision across restarts, including a second exit before the next Save.
inline std::string eligible(const std::string &root, const std::string &path) {
  if (root.empty() || path.empty() || !fs::exists(path)) return {};
  const auto key = marker(root, path);
  if (!fs::exists(key)) return path;
  std::string record, file;
  if (!fs::read_file(key,record) || !fs::read_file(path,file) || record.size()<65) return {};
  if (record.substr(0,64) != net::sha256(file)) return path;
  const auto digest = record.substr(65);
  if (digest.size()!=64 || digest.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return {};
  auto prev = fs::join(directory(root),digest+".saved");
  return fs::read_file(prev,file) && net::sha256(file)==digest ? prev : std::string{};
}
inline void manual(const std::string &root, const std::string &path) {
  if (!root.empty() && !path.empty() && fs::exists(marker(root,path))) fs::remove_file(marker(root,path));
}
inline bool save_exit(const std::string &root, const std::string &path, const Scene &scene) {
  if (root.empty() || include_auto(root)) {
    if (!save_scene(scene,path)) return false;
    manual(root,path);
    return true;
  }
  const auto previous = eligible(root,path);
  const auto bytes = scene_file_bytes(scene);
  if (bytes.empty()) return false;
  std::string old;
  if (!previous.empty() && !fs::read_file(previous,old)) return false;
  if (old==bytes) return save_scene(scene,path);
  const auto dir = directory(root);
  const auto key = marker(root,path);
  const auto digest = old.empty() ? std::string{} : net::sha256(old);
  const auto file = fs::join(dir,digest+".saved");
  if (!fs::make_dirs(dir)) return false;
  if (!old.empty() && !fs::exists(file) && !fs::write_file(file,old)) return false;
  std::string prior;
  const bool had = fs::exists(key);
  if (had && !fs::read_file(key,prior)) return false;
  const auto record = net::sha256(bytes)+" "+digest;
  if (!(had ? project_files::replace_scene(key,record) : fs::write_file(key,record))) return false;
  if (fs::exists(path) ? project_files::replace_scene(path,bytes) : fs::write_file(path,bytes)) return true;
  if (had) project_files::replace_scene(key,prior);
  else fs::remove_file(key);
  return false;
}
} // namespace bl::saved_link
