## 2026-12-20 (round 884): Object selection through Undo

**Asked:** Keep large object selections and their history responsive.

**Changed (task 0884)**
- Duplicate and Delete look up selected parents only when filtering descendants. Undo restores selection order and the active object. Redo counts restored snapshots against the history budget.

- Opening or creating a scene discards pending history from the previous scene.

**Checked:** 37 joined full Windows checks passed for selection, Undo, Redo and scene replacement. Joined benchmarks remain open.

<!-- README -->
after: Select Overlaps in Face Mode switches to Vertex Mode
  Undo after Duplicate or Delete restores the previous object selection and active object (round 884).

<!-- docs/USABILITY.md -->
after: | A baked tunnel lit by many small lamps
| Undo after Duplicate or Delete lost the object selection. | Undo restores the selected objects in order and keeps the same object active (round 884). |
