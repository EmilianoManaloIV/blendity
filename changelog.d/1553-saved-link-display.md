## 2026-12-28 (round 1553): Quiet Live Link and refresh unbaked Unity geometry

**Asked:** Check a wall extension that remains visible after removal and stop the editor flooding the Console while connected.

**Changed (task 1553, ADR 0244)**
- Keep adaptive pacing internal, preserving queue budgets. Continue to send the last saved state on connection and changed geometry on save.
- On a verified change to an existing uncharted Unity mesh, update the position buffer explicitly and request a Scene view repaint.

**Checked:** See the task record for live and scratch evidence.

<!-- README -->
after: - **Block out** rooms and buildings
  save-triggered Unity mesh updates,
