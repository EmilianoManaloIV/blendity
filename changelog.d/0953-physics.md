## 2026-12-21 (round 953): Use Auto Colliders in Jolt Play

**Asked:** Preserve custom collision shapes, triggers and filters in Play.

**Changed (task 0953)**
- Jolt uses validated saved parts, including convex hulls. Moving bodies require explicit opt-in and solid parts with matching filters and material properties.
- Static triggers count overlaps without pushing bodies. Both collision masks must allow contact. Unresolved named materials and unsupported sets produce a warning and skip the set.
- Without Jolt, Play warns that sphere physics ignores compound collision settings.

**Checked:** See task 0953 for the status of contact, inertia, scale, material and filtering tests.
