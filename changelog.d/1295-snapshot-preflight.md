## 2026-12-26 (round 1295): Wait for complete Live Link snapshots

**Asked:** Keep a valid destination scene when a source owner cannot transfer yet.

**Changed (task 1295)**
- Check all owners before starting a snapshot. Explain the first invalid binding or mesh in the log and retry after repair. Missing texture pixels can arrive separately without discarding existing images.

**Checked:** Focused CPU checks. Joined editor and receiver verification remains with the Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  If a Live Link snapshot is deferred, check the log for the affected owner. Repair its material slots or geometry to retry automatically.
