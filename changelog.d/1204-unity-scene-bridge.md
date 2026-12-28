## 2026-12-26 (round 1204): Unity Live Link checks ownership before reconnecting

**Asked:** Preserve the Unity scene and generated mesh references across reconnects.

**Changed (task 1204, ADR 0178)**
- Unity stops reconnecting when copied links claim the same object ID or generated mesh. Resolve the duplicate link in the hierarchy and reconnect.
- Scene updates check the linked owner before applying edits. A snapshot with fewer distinct objects than announced cannot prune missing objects or their omitted colliders.

**Checked:** The production GLB reader decoded the two-submesh test mesh with and without separate lightmap UVs. Unity EditMode and joined checks are pending.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
  Unity Live Link checks for duplicate object IDs and generated mesh references before reconnecting (round 1204).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| A duplicated Unity link could receive the original object's mesh update or deletion. (round 1204) | Unity reports the conflicting ID or mesh GUID before reconnecting. Resolve the duplicate in the hierarchy and reconnect. |
