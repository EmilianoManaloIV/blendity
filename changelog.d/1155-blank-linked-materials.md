## 2026-12-23 (round 1155): Restore missing maps on older Unity scenes

**Asked** Investigate blank surfaces in an existing linked room.

**Changed (task 1155)**
- Recognize empty scene-local Standard placeholders left by older links. Replace them only when a textured material arrives. Keep project assets, populated slots, custom shaders, tint edits, instancing and render queue overrides.

**Checked** 27 Unity tests passed. Reproduced two blank surfaces on a disposable saved scene. Both recovered their exact source color pixels, changed rendered output and left the textured wall assigned.
