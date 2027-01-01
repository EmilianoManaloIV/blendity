## 2026-12-28 (round 1501): Share Godot geometry across a paired scene

**Asked:** Keep one active mesh for intentional instances through save, reload and reconnect, with recovery outside the import scan.

**Changed (task 1501, ADR 0211)**
- A paired Godot receiver offers managed127 when the hello fits. Static geometry tagged with a shared source updates one ArrayMesh per level. Frozen and unlinked placements keep separate meshes.
- Only the elected owner can replace shared geometry. A frozen former owner keeps its copy when another placement takes over. Ignore terminal replay before staged publication.
- Reuse saved resources only after the paired snapshot passes ownership checks. The existing private catalog keeps recovery under user://.

- Reject stale follower, frozen, unlinked and misrouted mesh previews before hiding a Godot instance or recording a revision.

**Checked:** Static wiring and fragment checks. Native disk round trip and reconnect await the Hub's Godot slot.

<!-- README -->
after: Godot Live Link can replace static compound collision
Paired Godot placements with the same managed source share a static mesh per detail level (round 1501).

<!-- docs/ARCHITECTURE.md -->
after: | Godot `link_colliders.gd`, `link_applier.gd`
| Godot `managed_geometry.gd`, `link_applier.gd`, `link_client.gd` | Rebind source and level after paired scene admission and update static ArrayMesh followers together | task 1501 |
