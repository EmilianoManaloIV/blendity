// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_visualgit_preview.h"

namespace bl::artist126::visualgit {

struct ConflictSide {
  bool present = false;
  bool metadata_only = false;
};

struct Panel {
  Preview left, right;
  std::string path;
  std::string conflict_snapshot;
  ConflictSide base, local, incoming;

  bool reviewed_conflict(const std::string &selected, const std::string &snapshot) const {
    return !path.empty() && path == selected && !conflict_snapshot.empty() && conflict_snapshot == snapshot;
  }
};

}  // namespace bl::artist126::visualgit
