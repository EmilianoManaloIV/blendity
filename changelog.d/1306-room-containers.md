## 2026-12-25 (round 1306): Inspect Unity room containers safely

**Asked:** Fix the native room check on parent objects without mesh components.

**Fixed (task 1306)**
- The Unity probe checks for a live MeshFilter before reading its mesh. Renderer and assignment checks still apply to the three mesh owners.

**Checked:** Fourteen offline controls passed. A fresh Unity run is pending.
