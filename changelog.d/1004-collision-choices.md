## 2026-12-22 (round 1004): Choose collision per object

**Asked:** Control the cost of trigger boxes, simple shapes and mesh fallback.

**Changed (task 1004, ADR 0196 and 0204)**
- Added per-object Auto Colliders controls for overlap volumes, simple solids and static mesh fallback. Switching back restores the authored fit.
- Exclude disabled advanced categories from Play, saved preview and Live Link.

**Checked:** Added regression tests for switching, Undo, reload, solid contacts and trigger overlaps.
