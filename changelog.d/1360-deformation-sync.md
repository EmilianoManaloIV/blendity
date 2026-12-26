## 2026-12-26 (round 1360): Exercise 120 dense mesh changes in Live Link

**Asked:** Investigate the four-client regression that counted 119 deformations in 120 frames.

**Changed (task 1360):** Start the scale cycle one step past the synced sphere. Check the deformation counter on each tick and keep the original deformation, pose and clip thresholds.

**Checked:** Compiled the Live Link test with Clang. An independent float check counted 120 changes including 12 returns to rest. The joined four-client and sanitizer runs remain with Hub. No stress run for this fixture-only change.
