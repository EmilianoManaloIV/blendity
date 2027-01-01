// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_updates.h"

#include "a126_mesh_channels.h"

namespace bl::artist126::mesh {

void invalidate(State &state) { state = State{}; }

bool matches_revision(const State &state, uint64_t object, const Mesh &m, const Mat4 &world) {
  return state.revision_.object != 0 && same_revision(state.revision_, revision_of(object, m, world));
}

Update update(State &state, uint64_t object, const Mesh &m, const Mat4 &world, Event event,
              const std::vector<Vec2> *uv1) {
  const Revision now = revision_of(object, m, world);
  if (!object || now.parity == Parity::Invalid || !valid_geometry(m) || !valid_corner_uv(m, uv1))
    return Update::Invalid;

  const uint64_t topology = m.topology_serial();
  const Revision &before = state.revision_;
  const bool uv1_changed = uv1 ? !same_data(state.uv1_, *uv1) : !state.uv1_.empty();
  // A new scene clone may have fresh mesh IDs and revision counters.
  // Compare every exported channel before forcing another final GLB.
  if (event == Event::Saved && before.object == object && before.parity == now.parity &&
      !uv1_changed && state.layout_.matches(m) && same_data(state.positions_, m.positions)) {
    state.revision_ = now;
    state.topology_ = topology;
    return Update::None;
  }
  const bool full = event != Event::Edit || before.object != object || before.parity != now.parity ||
                    (before.mesh == now.mesh && before.looks != now.looks) ||
                    state.topology_ != topology || uv1_changed || !state.layout_.matches(m);
  const bool moved = !same_data(state.positions_, m.positions);
  if (full) {
    state.layout_.capture(m);
    if (uv1) state.uv1_ = *uv1;
    else state.uv1_.clear();
  }
  if (moved) state.positions_ = m.positions;
  state.revision_ = now;
  state.topology_ = topology;

  if (full) return Update::Full;
  return moved ? Update::Positions : Update::None;
}

}  // namespace bl::artist126::mesh
