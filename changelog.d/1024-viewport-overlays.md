## 2026-12-22 (round 1024): Inspect volume groups through walls

**Asked:** Distinguish volume groups, their members and falloff while inspecting crowded floors.

**Changed (task 1024, ADRs 0202, 0204)**
- Turn on the volume overlay for named, hatched silhouettes. Thin edges show individual members and a stronger outline follows their combined footprint on screen. The inner band estimates falloff. Floor Y (m) isolates members crossing a chosen world height.
- Clipped or unresolved volumes show warnings. Visibility controls leave collision settings and the red solid and green trigger preview unchanged.

**Checked:** CPU canvas fixtures cover overlaps, separate islands, floor filtering, invalid values and clipping. Joined editor and GPU checks pending.
