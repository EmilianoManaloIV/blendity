## 2026-12-31 (round 1689): Open the selected Board paper

**Fixed** Double-clicking a paper on the Board could create an extra blank file before showing the drawing. Draw now switches to the selected paper after it opens successfully. A missing or damaged paper leaves the current source in place.

**Checked** The Board regression counts files through creation, double-click, drawing, reopening and a second intentional creation. It checks the saved stroke and undo history. A separate case exercises missing and damaged files.

<!-- docs/USABILITY.md -->
append:
| Opening a Board paper could leave an extra blank file in Papers. (round 1689) | Fixed | Draw opens the selected paper before switching sources. |
