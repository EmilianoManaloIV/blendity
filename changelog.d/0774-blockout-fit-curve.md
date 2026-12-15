## 2026-12-15 (round 774): Fit Blockout piece Arrays to scene curves

**Asked:** Support reference-dependent modifiers on architectural Blockout pieces.

**Changed (task 0774, ADR 0138):** Offset Array Fit Curve samples the referenced curve at snapshot time and carries a detached length to the build. Standalone and Blockout Arrays now calculate the same length even for curves far from the origin. Curve changes invalidate evaluated geometry. An invalid reference identifies the source piece and keeps its previous mesh.

**Checked:** See task 0774 for standalone native verification.
