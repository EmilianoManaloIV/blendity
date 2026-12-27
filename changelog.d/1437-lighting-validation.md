## 2026-12-27 (round 1437): Validate deferred lighting work and bake guidance

**Asked:** Align the lighting acceptance checker with the bake queue and ownership policy.

**Fixed (task 1437)**
- Fully Automatic queues expensive edits during a drag and rebuilds after release.
- The checker distinguishes local and source bake guidance from completed work and metadata-only support.
- The capture guide requires original display evidence for live review.

**Checked:** 23 CLI tests passed. All 384 policy decisions and three queue traces matched production C++. Live receiver evidence remains open.
