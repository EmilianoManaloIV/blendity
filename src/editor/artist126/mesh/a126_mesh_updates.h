// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_mesh_changes.h"
#include "a126_mesh_identity.h"

namespace bl::artist126::mesh {

enum class Event { Edit, Release, Cancel, Undo, Redo, Reconnect, Saved };
enum class Update { Invalid, None, Positions, Full };

/* One state per sent object. Reset it when the object is removed or the sender
 * drops its baseline. Geometry comparison never edits the evaluated mesh. */
class State {
  friend Update update(State &, uint64_t, const Mesh &, const Mat4 &, Event, const std::vector<Vec2> *);
  friend bool matches_revision(const State &, uint64_t, const Mesh &, const Mat4 &);

  Revision revision_;
  uint64_t topology_ = 0;
  Layout layout_;
  std::vector<Vec3> positions_;
  std::vector<Vec2> uv1_;
};

void invalidate(State &state);

/* Stamp-based idle fast path. Only use when the source respects Mesh's dirty
 * counters and the caller has also checked its external UV1 / binding state. */
bool matches_revision(const State &state, uint64_t object, const Mesh &mesh, const Mat4 &world);

/* Compare actual input, including same-size edits. Invalid input leaves the
 * last valid baseline intact. Except for Saved, non-edit events observe the committed or restored
 * mesh and require a full snapshot, even when its stamps agree. */
Update update(State &state, uint64_t object, const Mesh &mesh, const Mat4 &world, Event event,
              const std::vector<Vec2> *uv1 = nullptr);

}  // namespace bl::artist126::mesh
