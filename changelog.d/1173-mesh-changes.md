## 2026-12-25 (round 1173): Choose a mesh replacement when layout changes

**Asked:** Stream position-only edits and replace geometry after edits to indices, seams or material slots.

**Changed (task 1173, ADR 0055)**
- Compare the actual evaluated mesh layout before reusing a deform stream. Reject malformed face ranges, vertex indices and nonfinite geometry.

**Checked:** The isolated Windows mesh suite passed 297 checks, including GLB decoding and a clean snapshot comparison. Joined bridge checks are tracked by the hub.

<!-- README -->
after: Unity saves linked meshes under
Live Link can stream positions alone during an edit and sends a replacement mesh when the layout changes.

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `Layout`, `valid_geometry` (`editor/artist126/mesh/a126_mesh_changes.*`) | Exact layout comparison and structural checks before a Live Link deform or full mesh | Live Link mesh updates | task 1173 |
