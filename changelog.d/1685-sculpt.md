## 2026-12-31 (round 1685): Leave Sculpt after clicking Undo

**Fixed** Escape now leaves idle Sculpt when the pointer is outside the Scene view. A field, picker or active tool still gets its own cancellation first.

**Checked** The desktop workflow exposed the failure after a Draw stroke and status bar Undo. The round adds mouse and keyboard tests for that sequence and for cancellation during a mask gesture, a stroke, a Size edit, a brush selection and a transform.

<!-- README -->
after:   Start a Blockout stack with Array to repeat the room with its door leaves and window fittings.
  Press Escape to leave idle Sculpt even after clicking Undo in the status bar.

<!-- docs/USABILITY.md -->
append:
| Escape after clicking Undo left Sculpt active until the pointer returned to Scene. (round 1685) | Fixed | Escape leaves idle Sculpt from the status bar. |
