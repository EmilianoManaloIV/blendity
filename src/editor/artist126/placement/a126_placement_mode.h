// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string_view>

namespace bl::artist126::placement {

enum class Mode { Free, Blockout, Editor };

struct Choice {
  Mode id;
  const char *key;
  const char *label;
  const char *tip;
};

inline constexpr Choice choices[] = {
    {Mode::Free, "free", "Free", "Place without snapping."},
    {Mode::Blockout, "blockout", "Blockout", "Snap to walls, corners, openings and floors."},
    {Mode::Editor, "editor", "Editor", "Use the editor's snapping settings."},
};

constexpr Mode mode(std::string_view key) {
  for (const Choice &choice : choices)
    if (key == choice.key) return choice.id;
  return Mode::Blockout;
}

}  // namespace bl::artist126::placement
