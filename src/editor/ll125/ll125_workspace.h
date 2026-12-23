// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace bl::ll125 {

// Presentation only. Application names are never session IDs or authorization.
struct WorkspaceCard {
  std::string app;
  std::vector<std::string> clients;
  std::string pending;
  std::string error;
};

struct Workspace {
  inline static constexpr std::array<const char *, 4> apps = {"Unity", "Unreal", "Godot", "Blender"};
  size_t active = 0;
  bool select(const std::string &key);
  static std::array<WorkspaceCard, 4> cards(const std::vector<std::string> &names, size_t queued_bytes,
                                            const std::string &listener_error);
};

}  // namespace bl::ll125
