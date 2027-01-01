## 2026-12-28 (round 1489): Recover deleted engine references

**Asked:** Allow recovery after a confirmed deletion and offer a choice before removing a reference.

**Added (task 1489)**
- Keep a local geometry copy for seven days by default. Projects can set a different interval, keep missing references or review removals individually.
- Restore a reference locally with its placement and geometry. A newer engine change invalidates an older review or recovery action.
- Discarding a restore or review decision returns to the saved scene's recovery choices. A failed save leaves the original copy available until its deadline.

**Checked:** Added tests for failed scene publication, discard, retry, reload, expiry, missing references, review decisions, failed writes, damaged copies and one-way restoration. Joined execution awaits the Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Deleted engine references have a seven-day recovery window by default. Projects can change the window, keep missing references or review removals first (round 1489).

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `reference_recovery::Store` (`src/scene/reference_recovery.cpp`) | Caches one-way geometry before confirmed reference removal and guards review and restore by placement and deletion revision | R4 scene bindings, R6 inventory and C3 project settings | task 1489 |
