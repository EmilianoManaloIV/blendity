## 2026-12-21 (round 930): Preserve hair rig placement and spring settings

**Asked** Review hair rigging and fix confirmed failures.

**Changed** Rig Hair from Mesh keeps the scalp pivot and bone tips aligned under transformed parents. Sparse sectors use the nearest viable strand so their vertices keep weights. Apply preserves custom spring settings. Undo and Redo update the list, and opening or creating a scene clears the old list.

**Checked** Five regression cases cover manual tuning, Undo, reused scene IDs, transformed cards and sparse head skin replacement. The physics group passed on Windows and Linux.
