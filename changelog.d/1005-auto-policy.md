## 2026-12-22 (round 1005): Estimate collider cost for each static object

**Asked:** Choose simple or mesh collision automatically, preserve overrides and clear disabled colliders on Live Link.

**Changed (task 1005, ADR 0196 and 0204)**
- Added per-object Auto Fit and a selection action for unassigned meshes.
- Retire inactive and disabled collision on link updates and reconnects.

**Checked:** Added editor and native Live Link regressions for automatic selection, manual overrides, disabled parts and reconnects.
