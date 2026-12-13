## 2026-12-12 (round 735): Shared scene records preserve native scene data

**Asked:** Share independent scene edits while retaining native project compatibility and shared mesh and material references.

**Changed (task 0735, ADR 0167)**

- Encode detached scene snapshots into separate object, transform, material and mesh records. The receiving editor can keep its local object IDs when reconstructing parents and the active camera.
- Preserve unsupported graphs and layout changes as a whole-scene record. Peer display validates native counts, resource references, component types and display settings before installing a revision.

**Checked:** The dedicated MSVC suite passed 88 checks against the native serializer, including byte-exact binary geometry, shared resources, reference remapping, conflict scope, atomic rejection and file admission. Independent review approved the corrected adapter. Hub owns the joined editor, Store and transport checks.

<!-- docs/ARCHITECTURE.md -->
append:
Scoped to one shared scene, `collab_scene::encode` partitions the native writer's snapshot. `apply_remote` validates peer input before installing the decoded scene. Unsupported graphs remain available as a complete native record. Resource records follow the first referring object's UUID and component/slot position. See task 0735 for lock scope, admission limits and local identity handling.
