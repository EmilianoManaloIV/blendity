## 2026-12-22 (round 0999): Reduce Blockout collider counts

**Asked:** Check whether a complex layout gets efficient colliders and preserves room volume.

**Changed (task 0999, ADR 0196)**
- Compare six ways of partitioning manageable solid grids. Keep the fewest valid boxes and retry the original ordering for existing manual edits if necessary.

**Checked:** The 20-room gallery went from 157 boxes to 76 with 421.5 cubic metres of solid material and 1,374 cubic metres of air. The geometry probe passed 162 route checks after reopening. Added a Play regression for doorway, wall and lintel contact.
