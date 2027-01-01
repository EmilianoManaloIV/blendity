## 2026-12-31 (round 1688): Reach every Sequencer track and trigger

**Fixed** Short Sequencer docks could hide tracks and Add Trigger. A sequence with five or more triggers could hide entries even in a tall dock. Scroll below the toolbar to reach every track, clip setting and trigger. Adding a trigger keeps the button in reach. Clip drops use the visible part of each track.

**Checked** The desktop reproduction used a three-track sequence with a trimmed animation and four triggers. The mouse regression covers adding six triggers, changing a shortcut, removing a trigger, clipping drops outside the dock and returning to the ruler. The hub records the run results in the task.

<!-- README -->
after: - **Animation and Sequencer** show the frame above the tracks. Hover there to check the clip or sequence before editing.
  Scroll below the Sequencer toolbar to reach all tracks and triggers in a short dock.

<!-- docs/USABILITY.md -->
append:
| Short Sequencer docks hid tracks and trigger controls. (round 1688) | Fixed | Scroll below the toolbar to reach the full sequence and Add Trigger. |
