## 2026-12-25 (round 1178): Restore the full mesh when an edit ends

**Asked:** Resend an authoritative mesh after release, cancel, Undo, Redo and reconnect.

**Changed (task 1178, ADR 0055)**
- Require a full evaluated snapshot at each final event. Provide per-object baseline invalidation after failed delivery.

**Checked:** The isolated Windows mesh suite passed 297 checks, including GLB decoding and a clean snapshot comparison. Joined bridge checks are tracked by the hub.

<!-- README -->
after: Unity saves linked meshes under
Live Link sends the full resolved geometry after edits, cancels, Undo, Redo and reconnection.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity
| Interactive mesh previews can temporarily differ from a fresh import. | Live Link resends the complete mesh when editing ends, when the edit is reverted or replayed, and when a bridge reconnects (round 1178). |

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `State`, `update`, `invalidate` (`editor/artist126/mesh/a126_mesh_updates.*`) | Full, deform or unchanged classification per object, with final snapshots and baseline reset | Live Link mesh sender | task 1178 |
