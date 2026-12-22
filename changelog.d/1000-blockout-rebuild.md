## 2026-12-22 (round 1000): Preserve a fit across equivalent Blockout rebuilds

**Asked:** Verify the generated gallery collider.

**Changed (task 1000, ADR 0196)**
- Bind new Basic Blockout fits to their oriented polygons when the vertex positions are unique. Keep legacy records readable. Rebuilding the same polygons in a different order preserves collision.

**Checked:** Compared the geometry before and after a full-editor rebuild. Added tests for reindexing, winding, moving a vertex, Bake and Unbake.
