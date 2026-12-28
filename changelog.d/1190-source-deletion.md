## 2026-12-26 (round 1190): Retire linked copies on source deletion

**Asked:** Remove owned staircase output and prevent late jobs from rebuilding it.

**Changed (task 1190, ADR 0212)**
- Scope retirement and queued work to persistent project, branch, scene, destination and owner IDs.
- Commit the per-owner revision and native retirement together. Preserve unrelated children and retain deletion history until a newer explicit restore.

**Checked:** Focused source retirement and replay fixtures. Joined Windows, Linux and destination checks are pending.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Live Link tracks owned objects, helpers, levels of detail, colliders and volumes by stable IDs for source deletion (round 1190).

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `SourceLedger` (`editor/artist126/deletion/a126_deletion_source.*`) | Scoped revision checkpoints and native retirement effects for linked ownership | Receiver transactions and catalog reference release | task 1190 |
