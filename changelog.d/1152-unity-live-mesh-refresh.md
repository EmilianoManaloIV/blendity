## 2026-12-22 (round 1152): Refresh Unity lightmap UVs on live mesh changes

**Asked** Resolve misplaced lighting after an ordinary mesh renders before the baked update.

**Changed (task 1152)**
- Explicitly write or clear the lightmap channel after replacing a linked mesh in place, preserving its asset ID. This refreshes the GPU data Unity can keep from the earlier draw.
- Added a graphics test that draws the base mesh first, changes the bake twice, and checks the rendered colors and channel removal.

**Checked** The graphics test failed on the previous receiver and passed with the fix. All 21 selected Unity 2022.3 EditMode tests passed on Direct3D 11. The delayed update and reconnect matched a fresh mesh pixel for pixel in an isolated replay.
