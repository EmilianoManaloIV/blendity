## 2026-12-31 (round 1678): Give automatic doors and windows separate positions

**Fixed** Adding a window after a door from Modeling Tools could put both in the same spot. On an upright box room, Blendity looks for the nearest free span on the first wall, leaving 5 cm between overlapping heights. The calculation includes revolving rings and open sliding leaves. When the opening cannot fit, the warning suggests Draw Piece on another wall or a smaller width.

**Checked** The regression covers a Single door and Grid window in a 4 m room, one-step undo, a full wall and a rotated and scaled room. See task 1678 for build evidence.

<!-- README -->
after:   Bend individual Blockout pieces along a path with the Curve modifier.
  Add doors and windows side by side on the first wall of a box room with the Modeling Tools buttons.

<!-- docs/USABILITY.md -->
append:
| Automatic doors and windows could overlap on a box room's first wall. (round 1678) | Fixed | Blendity chooses the nearest free span or suggests a different wall when there is no space. |
