## 2026-12-31 (round 1693): Update editor command coverage

**Changed** The command sweep now covers decal cancellation and omits retired sketch and paper commands. Brush stress testing retains texture, vertex and weight painting. The drawing guide explains how to view existing papers.

**Checked** The generated command table matches the registered verbs.

<!-- README -->
replace: - **[Draw](docs/guides/drawing.md)** with brushes, guides, an eraser and layers on paper or over a scene or game camera in Window > Draw.
with: - **[Reference Board](docs/guides/drawing.md)** displays images and existing paper files.
replace: - [Check the drawing target](docs/tasks/0857-drawing-context.md#reading-the-drawing-context) and active layer before drawing.
with: - Existing scene sketches are preserved when you save.
