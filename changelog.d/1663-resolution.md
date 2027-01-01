## 2026-12-31 (round 1663): Decal resolution in the Inspector

**Fixed** The resolution field stays editable at high UI scales. The controls wrap when space is tight. The half and double buttons describe pixel dimensions, and the preset list runs from 16 to 4096.
**Checked** Added mouse tests for resolution, preset limits, direct entry and Undo at three Inspector widths. Full and Lite passed 156 resolution checks each. Linux passed the same mouse workflow.

<!-- README -->
append:
Decal Advanced offers custom texture dimensions and power-of-two resolution presets.

<!-- docs/USABILITY.md -->
append:
| Decal resolution field hidden at high UI scales | Fixed | Wrap the controls and give the pixel dimensions their own space. |
