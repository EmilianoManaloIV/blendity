## 2026-12-19 (round 841): Sketching in the Draw tab

**Asked:** Gather sketch tools in one tab, leave modeling controls available outside it and reduce repeated redraw work.

**Changed (task 0841, ADR 0187)**
- Window > Draw keeps pen input on the pad. Ink and Erase switch tools, Canvas changes the source, and Layers adds or switches layers directly.
- Stroke redraw reuses temporary point and pressure storage and computes camera fade once per affected layer.

**Checked:** Task 0841 lists the input and redraw checks for joined verification. No timed speedup claimed.

<!-- README -->
after: stairs, arches and columns; SketchUp-style drawing and Push/Pull.
- **[Draw](docs/guides/drawing.md)** with brushes, guides, an eraser and layers on paper or over a scene or game camera in Window > Draw.
