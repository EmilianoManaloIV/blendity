## 2026-12-26 (round 1356): Keep wall openings clear after manual collider edits

**Asked:** Restore the detached rear wall regression in the Auto Collider fit tests.

**Fixed (task 1356)**
- A box fit could lose every detected opening, allowing a later manual edit to fill a doorway. The fitter now retains clear openings and discards only samples that overlap a proven unpadded reconstruction.

**Checked:** The focused Windows CPU run reproduced four failures before the change. All 660 checks passed afterward, including the new side opening and safe edit assertions, across 27 fit, angled surface and stair choice cases. Joined suites and stress remain with Hub.
