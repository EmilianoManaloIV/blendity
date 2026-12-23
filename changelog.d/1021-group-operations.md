## 2026-12-22 (round 1021): Volume group editing

**Asked** Edit volume groups across unrelated owners with one Undo per operation.

**Changed (task 1021)**
- Create, rename, assign, select, split, merge, duplicate, lock and delete Volume Groups. Resolve label collisions and require confirmation before merging different settings.
- Preserve source shapes and other memberships when removing links or deleting a group.

**Checks** Cover multi-owner assignment, shared memberships, missing members, lock behavior, split and duplicate, and merge conflict resolution.

<!-- README -->
after: Preview Auto Colliders across objects
  Use Volume Groups > Manage to group picked regions across objects, split a group or merge groups while keeping the target settings (round 1021).

<!-- docs/ARCHITECTURE.md -->
after: | `LightVolumeComponent`, `light_volume_resolution`
| `apply_group_command` (`src/editor/vg124/commands.cpp`) | Edits scene volume groups and overrides together. Manage commits one Undo for each changed result (round 1021). |
