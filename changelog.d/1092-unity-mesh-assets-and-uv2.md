## 2026-12-22 (round 1092): Preserve Unity lightmap corners on mesh updates

**Asked:** Keep Unity native mesh assets, UV2 seams and skinned material slots intact across updates.

**Changed:** Read strided vertex channels and normalized data. Reject partial lightmap charts, invalid triangle references, mismatched skin and morph channels and invalid deformation data before replacing mesh contents. Keep the existing per-renderer and LOD asset ownership rules.

**Checked:** Standalone C# two-material mesh, mirrored winding, UV2 seam, skin, morph, deformation, malformed input, legacy and replay. Unity persistence, player, platform suites and stress pending Hub slots.
