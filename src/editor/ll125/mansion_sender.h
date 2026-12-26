// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../core/json.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace bl::mansion {
namespace disk = std::filesystem;
using Path = disk::path;

inline void require(bool ok, const char *reason) {
  if (!ok) throw std::runtime_error(reason);
}

inline bool nonce(const std::string &id) {
  return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

inline void check_root(const Path &project, const Path &root) {
  require(project.is_absolute() && root.is_absolute() && root == root.lexically_normal() &&
          disk::canonical(root).parent_path() == disk::canonical(project) &&
          disk::canonical(root.parent_path()) == disk::canonical(project) &&
          !disk::is_symlink(root), "capture outside scratch");
  for (auto tick : {"0", "66"}) {
    const Path shot = root / tick;
    require(disk::is_directory(shot) && !disk::is_symlink(shot) &&
            disk::canonical(shot) == disk::canonical(root) / tick && disk::is_empty(shot),
            "need fresh shot directories");
  }
}

// Trusted local scratch, one writer per name. A hard link publishes the whole
// sibling file atomically and cannot replace a prior receipt on POSIX or Windows.
inline void publish(const Path &file, const std::string &body) {
  Path temp = file;
  temp += ".pending";
  require(disk::symlink_status(temp).type() == disk::file_type::not_found, "stale temporary");
  std::ofstream out(temp, std::ios::binary);
  out << body;
  out.close();
  require(bool(out), "receipt write failed");
  disk::create_hard_link(temp, file);
  disk::remove(temp);
}

struct Boundary {
  std::string session, revision, state;
  uint64_t messages, applied;
  bool matches(const Boundary &other) const {
    return !session.empty() && messages && applied && session == other.session &&
           revision == other.revision && state == other.state &&
           messages == other.messages && applied == other.applied;
  }
  bool follows(const Boundary &first) const {
    return session == first.session && !session.empty() && revision != first.revision &&
           messages > first.messages && applied >= first.applied;
  }
};

// Inspect the renderer's completed snapshot, never the requested render settings.
inline Json check_render(const std::string &snapshot, const std::string &id, int tick) {
  const std::string text = snapshot + "}";
  JsonParser parser{text.data(), text.data() + text.size()};
  const Json j = parser.value();
  const Json &s = j["sampling"];
  require(parser.ok && parser.p == parser.e && nonce(id) && j["run"].str == id &&
          (tick == 0 || tick == 66) && j["animation_frame"].number(-1) == tick &&
          std::abs(j["play_time_s"].number(-1) - tick / 60.0) < 0.0000005 &&
          j["playing"].type == Json::Bool && !j["playing"].b &&
          j["camera"]["id"].str == "12" && j["eye"].str == "Mono" &&
          j["width"].number() == 1920 && j["height"].number() == 1080 &&
          j["filtered"].type == Json::Bool && !j["filtered"].b &&
          j["filters"].type == Json::Arr && !j["filters"].size() &&
          j["transparent"].type == Json::Bool && !j["transparent"].b &&
          j["exposure_ev"].number(-1) == 0 && j["view"].str == "Standard",
          "wrong camera, clock or display controls");
  require(s["engine"].str == "Path" && s["device"].str == "CPU" &&
          s["width"].number() == 1920 && s["height"].number() == 1080 &&
          s["samples"].number() == 1 && s["target"].number() == 1 &&
          s["seed"].number() == 1 && s["algorithm"].str == "path-center" &&
          s["jitter"].str == "center" && s["denoise"].str == "off" &&
          s["guiding_updates"].number(-1) == 0 && s["aperture_radius_m"].number(-1) == 0,
          "unsupported applied sampling");
  return j;
}
}  // namespace bl::mansion
