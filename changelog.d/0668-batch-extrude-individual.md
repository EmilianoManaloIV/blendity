## 2026-12-03 (round 668): Batch Extrude Individual mesh construction

**Asked:** Remove repeated region scans when extruding many selected faces.

**Changed (task 0668)**

- Construct independent extrusions in original face order and share wall construction with Extrude Region. Use the Region-per-face path when selected geometry may need intermediate compaction or specialized wedge handling.

**Checked:** All 229 focused checks passed on Windows with and without the optional libraries and on WSL Linux. Extruding 5,000 quads took 7.9–8.1 ms versus 501–537 ms in the matched two-core profile. The default overlap scan can still delay the repeated redraw. The saved mesh payload matched exactly in the six-run overlap diagnostic.
