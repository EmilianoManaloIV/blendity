// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <set>
#include <string>

namespace bl::ll125::presets {

struct Preset {
  bool valid() const;
  std::set<std::string> include, exclude;  // Empty include inherits all eligible categories.
  std::string scope = "scene";            // Scene, selected and visible use zero. Room, collection and cell use IDs.
  uint64_t scope_id = 0;
  std::string renderer = "auto", quality = "auto";
  int cpu_percent = 0, memory_mib = 0, bandwidth_kib_s = 0;  // Zero inherits each limit.

  bool allows(const std::string &category) const {
    return (include.empty() || include.count(category)) && !exclude.count(category);
  }
};

enum class Status { Inherit, Saved, Error };
// Use an existing UTF-8 project root and stable 1063 peer ID. Serialize access per project
// outside the frame loop. Only Saved supplies a preset. Inherit keeps the 1.2.4 sync path.
// Preferences cannot grant capabilities or override the receiver's own limits.
Status load(const std::string &root, const std::string &peer, Preset &out, std::string &error);
bool save(const std::string &root, const std::string &peer, const Preset &preset, std::string &error);

}  // namespace bl::ll125::presets
