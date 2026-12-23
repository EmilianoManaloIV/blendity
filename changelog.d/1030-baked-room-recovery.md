## 2026-12-22 (round 1030): Recover rooms from a baked Blockout

**Asked** Identify separate interiors inside one baked mesh while keeping construction pieces disabled.

**Added (task 1030, ADR 0204)**
- Recover retained box rooms by object ID even after renaming their holder. Check the original and evaluated mesh against the bake before offering rooms. Leave geometry, UVs, materials and collision unchanged.

**Checks** Cover multiple rooms, mirrored parents, stale meshes, changed modifiers and missing sources.
