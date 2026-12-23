## 2026-12-23 (round 1025): Inspect volume occupancy and dispatch in Play

**Asked** to explain current volume occupancy, priority, stale members and ignored events.

**Added** a Trace page with current spatial weights and bounded Play history, including profile dispatch outcomes. The analytic path probe samples world points as an actor, camera or listener with private occupancy state.

**Checked** focused fixtures cover overlap priority, forward and reverse scrub, callback isolation, missing references and bounded event capture. Joined execution is pending Hub verification.

<!-- README -->
after: - **Inspect Auto Colliders** in the Scene view with collision wires and labeled observations (round 954).
- **Trace Volume Groups** in Play and scrub an analytic path to inspect overlap without running gameplay actions (round 1025).

<!-- docs/ARCHITECTURE.md -->
after: | `Editor::hint_rows`
| `vg124::capture_trace`, `vg124::draw_trace`, `vg124::scrub_probe` | `src/editor/vg124/trace.cpp` | Volume Group Play diagnostics and bounded event history. The path probe owns its query and occupancy reducer (round 1025). |
