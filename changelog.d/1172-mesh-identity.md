## 2026-12-25 (round 1172): Track evaluated mesh instances

**Asked:** Track shared meshes, unique copies, modifier results and mirrored objects in Live Link.

**Changed (task 1172, ADR 0055)**
- Track an evaluated mesh's instance and revision per object. Record world transform parity independently of the GLB coordinate conversion.

**Checked:** The isolated Windows mesh suite passed 297 checks, including GLB decoding and a clean snapshot comparison. Joined bridge checks are tracked by the hub.

<!-- README -->
after: Unity saves linked meshes under
Live Link tracks evaluated meshes per scene object, including shared instances and unique copies.

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `revision_of`, `parity_of` (`editor/artist126/mesh/a126_mesh_identity.*`) | Evaluated mesh revisions and world parity per sent object | Live Link mesh updates | task 1172 |
