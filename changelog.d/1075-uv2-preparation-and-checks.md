## 2026-12-22 (round 1075): Live Link lightmap chart preparation

**Asked:** Preserve custom secondary UVs and source mapping on evaluated geometry.

**Changed (task 1075, ADRs 0010 and 0183)**
- The sender can inspect triangle UV2 for overlap and texel padding or generate separate triangle charts on a detached copy before baking. Invalid data or insufficient resolution returns a reason with no partial mesh.

**Checked:** CPU packing arithmetic. Native group ll125_1075 and receiver checks await joined verification.
