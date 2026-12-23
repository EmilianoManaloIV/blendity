## 2026-12-22 (round 1019): Local Volume Group actions

**Asked:** Connect filtered Volume Group events to typed, project-local gameplay handlers.

**Added (task 1019)**
- Resolve effective profile fields before calling a registered purpose, key and version.
- Track cadence, cooldown, once per visit and once per session by group, actor, target and profile.
- Suppress reward replay during restore and reconnect, and clear occupancy on cancellation without running exit actions.

**Checked:** Focused C++17 tests and joined runtime checks are tracked in task 1019.

<!-- docs/ARCHITECTURE.md -->
after: | Godot `link_colliders.gd`, `link_applier.gd`
| `vg124::ActionDispatcher` | `src/scene/vg124/dispatch.cpp` | Resolve local typed handlers for filtered Volume Group events and enforce visit and session gates (round 1019) |
