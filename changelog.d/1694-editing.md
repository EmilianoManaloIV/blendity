## 2026-12-31 (round 1694): Keep edits on the last render

**Asked:** Open Editing from the guide and keep its controls readable in a narrow dock.

**Fixed (task 1694, ADR 0058)**

- Develop the Last Render selects Editing. Reopening the same render keeps the adjustment stack, masks, Undo, Redo and comparison position. Changed pixels start a new document.
- Preset, Before / After, Undo and Redo wrap according to the available width and the text size.

**Checked:** Eight focused runs passed on Windows Full and Lite (279 checks each) and Linux. Includes live UI sweep, History, Editing and masks.

<!-- README -->
after: The console reports unavailable camera view transforms
Develop the Last Render opens Editing and keeps the edits and history when the pixels match the current render (round 1694).

<!-- docs/USABILITY.md -->
after: | A render needed another program for its last touches
| Developing the last render again could erase the adjustments and leave Render selected. Narrow docks cut off the controls. | Editing opens with the existing work on the same render. Preset, Before / After, Undo and Redo wrap to fit (round 1694). |
