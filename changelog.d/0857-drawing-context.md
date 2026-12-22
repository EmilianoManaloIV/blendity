## 2026-12-20 (round 857): Drawing targets and pen boundaries

**Asked:** Identify where a stroke will land and keep Draw input out of other tabs.

**Changed (task 0857)**
- Draw shows the camera or Paper, current tool and active layer. Layers shows the matching number. Move off the pad and ink ends at the last point inside.
- Board identifies reference selection and its own Undo. Editing names the image and its adjustment or mask mode.

**Checked:** Added simulated pen pressure, eraser, touch, source and tab changes, Board boundaries and independent image Undo cases. Task 0857 separates these from physical device checks.

<!-- README -->
after: stairs, arches and columns; SketchUp-style drawing and Push/Pull.
- [Check the drawing target](docs/tasks/0857-drawing-context.md#reading-the-drawing-context) and active layer before drawing.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| Which layer will take this stroke? | Read the tool, drawing target and numbered layer in Draw and match the number in Layers (task 0857). |
