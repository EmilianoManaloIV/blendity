## 2026-12-28 (round 1505): Godot save, reimport and restart checks

**Asked:** Qualify the paired Godot adapter while keeping artist content and native lighting intact.

**Changed (task 1505)**
- Added saved native mesh reference extraction, scoped recovery reads and a paired PNG import status in the Godot dock. Automatic handling preserves a replacement texture. Export only keeps the existing binding.
- Added a disposable Godot runner that checks scene persistence and compares imported texture artifacts across launches.

**Checked:** Six offline checks and the Godot 4.7.2 headless suite passed, including 41 save, reimport and restart checks. Symbolic link creation was unavailable. Live sender verification remains open.

<!-- README -->
after: Godot Live Link can replace static compound collision with native shapes and overlap areas. Configure matching layers and physics materials in the Godot project.
The Godot dock reports paired PNG dimensions and transfer size or explains why it kept a local texture (round 1505).
