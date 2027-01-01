// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/revision_journal.h"
#include "ll125/ll125_atlas.h"
#include <map>

namespace bl::bake_revision {

using Records = std::map<uint64_t, std::vector<uint8_t>>;
using Owners = std::map<uint64_t, ll125::AtlasBinding>;

// Borrow the immutable, reassembled ll125_atlas body for this call only.
// Reject duplicate keys, wrong sessions and trailing bytes before constructing the view.
struct Snapshot {
  const Records &pages, &bindings, &corners;
  const std::vector<uint64_t> &clears, &direct_lights;
};

std::string content_id(const Snapshot &snapshot);

// One C4 journal per peer/scene/session. Supply the complete trusted owner manifest.
// The transaction checks native triangle identity, permissions, lights and clears again
// and swaps the staged resources and checkpoint together, or leaves both unchanged.
RevisionResult apply(RevisionJournal &journal, const ChangeRecord &change,
                     const Snapshot &snapshot, const Owners &expected,
                     const RevisionJournal::Transaction &commit);
}  // namespace bl::bake_revision
