## 2026-12-22 (round 0976): Show collider previews and switch saved collision independently

**Asked:** Distinguish solids and trigger volumes while previewing, and switch visibility and collision independently.

**Changed (task 0976)**
- Basic preview outlines are red. The advanced Collision preview shows red solids and green trigger volumes with counts. Ordinary Scene wires keep their existing colors.
- Show Preview hides pending shapes without discarding edits. Collision Enabled uses the saved component flag and supports Undo. Add Box Collider creates a single shape on a mesh.

**Checked:** The isolated raster suite passed 650 checks. Added editor coverage for pending data, Undo, Redo, persistence and single Collider precedence. Joined suites are tracked by the Hub.
