## 2026-12-22 (round 1119): Blender lighting previews and scratch bakes

**Asked:** Inspect transferred lighting and bake diffuse images without replacing authored materials.

**Changed (task 1119, ADR 0183)**
- Added Blender helpers for checked color pages, packed linear images and a UV2 emission graph. Directional and shadow-mask pages report a fallback reason.
- Added explicit Cycles baking on a scratch target with copied materials. The caller controls attachment and checks whether the result is still current.

**Checked:** Eight CPU tests passed, including simulated cancellation. Blender bake, cancellation and reopen checks await the joined run.
