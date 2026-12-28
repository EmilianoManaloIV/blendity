// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ll125_presets.h"
#include "ll125_compare_ui.h"
#include "ll125_session.h"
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
  std::string path, project, token, notice;
  uint64_t generation = 0;
  bool confirm_bake = false;
  std::shared_ptr<CaptureLoad> loading;
  std::string capture_notice;
  std::string preset_session, preset_peer;
  int cell_x = 0, cell_z = 0;
  bool reselect_root = false;  // Saved object IDs are local to a scene.
  bool editing(const SessionStatus &peer) const;
  std::string preset_blocker(const SessionStatus &peer, const Scene &scene) const;
  bool apply_preset(Sessions &sessions, const SessionStatus &peer, const Scene &scene);
  presets::Preset draft;
  void scope(const std::string &root, const std::string &file, uint64_t id);
  bool enable_identity();
  bool preset(const SessionStatus &peer, bool save);
  bool transfer(Sessions &sessions, const SessionStatus &peer, bool pause) const;
  bool select(const std::string &key);
  static std::array<WorkspaceCard, 4> cards(const std::vector<std::string> &names, size_t queued_bytes,
                                            const std::string &listener_error);
};

}  // namespace bl::ll125
