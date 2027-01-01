## 2026-12-28 (round 1507): Keep the Blockout snap choice visible

**Asked:** Keep Free, Blockout and Editor available when selecting and resizing pieces after drawing them.

**Changed (task 1507)**
- Draw Piece, the Scene selection bar and the Inspector use the same project setting. Ctrl temporarily frees a resize. Free skips snapping, Blockout uses architectural targets and Editor follows the editor grid.
- Whole Blockouts and pieces use the same mode during Move gizmo and G moves. Typed distances stay exact. Ctrl requests grid movement in Blockout and Editor.
- Moving a piece ignores the other selected pieces as targets.

**Checked:** Static checks only. The Hub coordinates the native headless tests.

<!-- README -->
after: Bend individual Blockout pieces along a path with the Curve modifier.
  Choose Free, Blockout or Editor snapping while drawing or editing a Blockout.

<!-- docs/USABILITY.md -->
after: | Two Blockouts that touch stayed two meshes
| The placement choice disappeared after drawing a piece. | Selected Blockouts and pieces show the same snap modes in the Scene and Inspector. Ctrl temporarily frees a resize. (round 1507) |
