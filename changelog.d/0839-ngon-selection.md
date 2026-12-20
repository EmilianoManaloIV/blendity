## 2026-12-19 (round 839): N-gon selection and hard edges

**Asked:** Hide triangulation during selection, handle a flat selection as a face and simplify hard edges for UV work.

**Changed (task 0839, ADR 0186)**
- The Edit cage hides flat internal edges even when selected. Click a face or box its dot to select the entire same-material region. Inset, Extrude and Push/Pull start in region mode with separate Individual switches.
- Under Mesh > UV, Mark Sharp + Seam and Clear Sharp + Seam change both flags in one step. Separate Sharp and Seam actions remain available. Turn N-gon mode off to edit internal diagonals.

**Checked:** See task 0839 for verification status.

<!-- README -->
after: **sculpt** with brushes, DynaMesh and Dyntopo.
  In **N-gon Mode**, click a flat face or box its dot. Use **Mesh > UV > Mark Sharp + Seam** to harden and cut the visible edges together, or **Clear Sharp + Seam** to remove both marks.
