// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_cells.h"
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace bl::ll125::streaming {

using cells::Id;
using cells::Ref;

// World XZ coordinates divided by 32 and rounded down. Zero is invalid.
Id cell_id(int x, int z);
bool cell_coordinates(Id id, int &x, int &z);

enum class Mode { Selected, Visible, Collection, Room, Cells };
struct Request {
  Mode mode;
  std::vector<Id> ids;
};

struct Node {
  Id revision = 0; // Increase for any content or prerequisite change.
  std::vector<Ref> prerequisites;
};

// Immutable snapshot for one project. Only the requested neighborhood is visited.
struct Catalog {
  std::map<Ref, Node> nodes;
  std::map<cells::Scope, std::vector<Ref>> members;
  std::map<Id, std::vector<Id>> neighbors;
};

struct Plan {
  Id serial = 0;
  std::vector<Ref> upsert, retire;
  std::set<Id> cells;
};

// One serialized worker per negotiated peer and project. Recreate on reconnect.
// Keep the snapshot through delivery. Apply upserts first, then retire only
// sender-owned refs in the same atomic batch. Cancel on delivery failure.
class Scheduler {
 public:
  bool stage(const Catalog &catalog, const Request &request, Id serial);
  const Plan *pending() const { return next_ ? &next_->plan : nullptr; }
  bool commit(Id serial);
  bool cancel(Id serial);
  std::size_t resident() const { return current_.versions.size(); }

 private:
  struct View {
    std::set<Id> cells;
    std::map<Ref, Id> versions;
    std::vector<Ref> order;
  };
  struct Batch {
    Plan plan;
    View view;
  };
  View current_;
  std::optional<Batch> next_;
  Id last_ = 0;
};

} // namespace bl::ll125::streaming
