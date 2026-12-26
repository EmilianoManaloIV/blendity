## 2026-12-26 (round 1192): Offer additional deletion policies

**Asked:** Support confirmed reverse deletion and automatic restore.

**Changed (task 1192, ADR 0212)**
- Two-way sync asks before deleting a source object. The confirmation is bound to the recorded local removal and source revision.
- Automatic restore requests recreation once for each proven local removal.

**Checked:** Focused rejection, confirmation, offline observation and replay fixtures. Joined destination checks are pending.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Projects can also ask before deleting the source or restore a missing copy automatically (round 1192).
