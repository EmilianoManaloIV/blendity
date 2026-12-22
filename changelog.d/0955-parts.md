## 2026-12-21 (round 955): Edit individual Auto Collider parts

**Asked** Adjust a single collider, protect openings and mark faces to omit.

**Changed** Part tools preview snapped edits, track selection by ID, lock and unlock parts and prepare a single change for Undo. Split halves a box along its own axis. Split and merge retire the original IDs and assign fresh IDs to every result. Merge requires adjacent boxes with matching cross-sections, orientations and physics settings. Protected boxes and excluded faces supply distinct outlines to the viewport.

**Checked** Native tests and editor interaction checks await Hub integration.

<!-- README -->
after: - **Rig and animate**
- **Edit Auto Colliders** by part, lock a shape, split a box or join matching neighbors. Mark protected openings and excluded faces (round 955).
