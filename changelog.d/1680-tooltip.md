## 2026-12-31 (round 1680): Keep open menus readable

**Fixed** Hover help for Window Style could cover the first choices after a click. Opening a menu now clears the previous hover tip and pauses help from controls underneath. Menu items still explain unavailable actions. The regular hover delay resumes after dismissal.

**Checked** The 1680 tests exercise a delayed hover, a mouse click, Escape and help on an unavailable menu item. See task 1680 for build results.

<!-- README -->
after:   Bend individual Blockout pieces along a path with the Curve modifier.
  Open menus keep their choices visible when the pointer rests on a dropdown arrow.

<!-- docs/USABILITY.md -->
append:
| Window Style help could cover the open list. (round 1680) | Fixed | Hover help stays with the top menu and returns to its opener after dismissal. |
