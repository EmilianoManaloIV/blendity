## 2026-12-22 (round 1109): Godot surface translation

**Asked:** Preserve packed material channels, cutouts and seam masks on Godot instances.

**Changed (task 1109, ADR 0215)**
- Build a StandardMaterial3D or spatial shader per received surface. Keep previous resources on invalid maps or stale revisions. The wire adapter awaits the joined sender contract.

**Checked:** CPU reference and source checks. Godot rendering, reload and sender integration remain pending.

<!-- README -->
after: Godot Live Link can replace static compound collision with native shapes and overlap areas. Configure matching layers and physics materials in the Godot project.
Godot's surface translator supports packed maps and per-instance cutouts. Live delivery depends on negotiated material support (round 1109).
