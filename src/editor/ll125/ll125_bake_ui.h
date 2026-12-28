// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ll125_routing.h"
#include <vector>

namespace bl::ui {
class Context;
struct Layout;
}

namespace bl::ll125 {

// One unique owner per selection. Change scope on project, session, selection,
// revision or native asset changes. Supply snapshots, never run workers on draw.
struct BakeUiRoom {
  std::string owner, scope, name, source, stale, skip;
  BakeRequest request;
  BakeJob job;
};

enum class BakeUiKind { None, Reveal, Start, Import, Cancel };
struct BakeUiAction {
  BakeUiKind kind = BakeUiKind::None;
  std::string owner, scope;
  uint64_t job = 0;
  bool replace = false;
  BakeRoute route = BakeRoute::Keep;
  BakeMode mode = BakeMode::Automatic;
};

struct BakeUiState {
  std::string owner, scope;
  BakeRoute route = BakeRoute::Keep;
  BakeMode mode = BakeMode::Automatic;
  uint64_t job = 0;
  BakeMode original = BakeMode::Automatic;
};

struct BakeUiView {
  std::vector<std::string> lines;
  BakeRoute route = BakeRoute::Keep;
  BakeMode mode = BakeMode::Automatic;
  bool enabled = false;
  bool confirming = false;
};

enum class BakeUiClick { Reveal, Begin, Confirm, Back, Cancel, Automatic, Blendity, Destination, Lights };
BakeUiView inspect_bake(const BakeUiRoom &room, const BakeUiState &state);
BakeUiAction bake_ui_click(const BakeUiRoom &room, BakeUiState &state, BakeUiClick click);

// Clear state on panel close. Revalidate returned actions against current scope,
// job, owner and plan before dispatch. Import is separate from BakeJob::start.
BakeUiAction draw_bake_ui(ui::Context &u, ui::Layout &lay, BakeUiState &state,
                          const std::vector<BakeUiRoom> &rooms);

}  // namespace bl::ll125
