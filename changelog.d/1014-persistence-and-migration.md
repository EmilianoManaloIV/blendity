## 2026-12-22 (round 1014): Save and copy Volume Groups

**Asked:** Keep authored volume memberships and behavior settings through scene reloads and copies.

**Changed (task 1014)**
- Scenes retain stable group and member IDs, owner and part references, analytic shapes, profile fields, overrides and edit provenance. An empty legacy scene needs no new record.
- Copies use the selected owners and fresh member and group IDs. A conflicting destination profile keeps its settings. Malformed records fail before replacing the open scene.

**Checked:** Added focused native coverage for legacy scenes, round trips, malformed records, history and copy remapping. Joined runtime verification belongs to the integration pass.

<!-- README -->
after: - **Inspect Auto Colliders**
- **Save Volume Groups** with their profiles and overrides. Duplicating a hierarchy gives the copied members separate identities (round 1014).

<!-- docs/ARCHITECTURE.md -->
after: | `scene/scene_io.cpp` | Text scene format
| `scene/vg124/save.*` | Optional scene registry, validated before scene replacement. Snapshot and hierarchy copies remap owner IDs and profile conflicts together. | Scene serialization and ID remapping |
