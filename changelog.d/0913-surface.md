## 2026-12-20 (round 913): Select a flat surface

**Asked:** Treat a split planar surface as one selection while preserving its authored data.

**Added (task 0913)**
- Select Surface expands a face selection across connected flat polygons, including adjacent material slots. It leaves disconnected islands and bends alone.

**Checked:** Full and reduced Windows and reduced Linux passed the focused modeling cases for seam crossing, topology, Undo and invalid inputs.

<!-- README -->
after: **sculpt** with brushes, DynaMesh and Dyntopo.
In Face mode, pick a triangle and choose **Select Surface** to include the entire connected flat patch. Material slots, UV seams and internal edges stay intact.
