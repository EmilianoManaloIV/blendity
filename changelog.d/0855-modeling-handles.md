## 2026-12-20 (round 855): Read Blockout dimensions before dragging

**Asked:** See what a handle controls, reach overlapping dimensions and understand modeling prerequisites.

**Changed (task 0855)**
- Hover a Blockout handle to read its value. Where handles overlap, click to choose a dimension and then drag. You can still drag the nearest resize handle directly.
- Apply Modifiers explains what is missing. N-gon mode describes which faces group together.

**Checked:** Added six focused cases for dimensions, coincident handles, snapping, cancel, Undo, reopen, N-gons and modifiers. See task 0855 for runtime status.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Read Blockout dimensions](docs/tasks/0855-modeling-handles.md#using-the-handles) before dragging and choose between overlapping handles.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| Overlapping handles made a dimension hard to reach. | Hover to see the value and click to choose which dimension to drag (task 0855). |
