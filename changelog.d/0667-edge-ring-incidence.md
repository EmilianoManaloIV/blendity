## 2026-12-03 (round 667): Stop Edge Ring at ambiguous crossings

**Asked:** Fix Edge Ring handling on high-incidence topology and reuse the established adjacency construction.

**Changed (task 0667)**

- Keep total distinct face incidence separate from bounded iteration. Stop ring traversal at an ambiguous edge. Build vertex-to-face tables with shared code and reuse the main-thread cache for Edge Loop and Edge Ring.

**Checked:** All 75 focused checks passed on Windows with and without the optional libraries and on WSL Linux. On a 65,536-face grid, warm traversal fell from 0.687–0.711 ms to about 0.009 ms after building the reusable adjacency table. Cold traversal rose from 1.105–1.117 ms to 1.574–1.580 ms.
