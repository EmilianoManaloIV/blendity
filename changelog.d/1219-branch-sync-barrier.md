## 2026-12-25 (round 1219): Review branch changes before Live Link sync

**Asked:** Hold Live Link output while checking out another branch.

**Changed (task 1219, ADR 0055)**
- Gate queued sends with an editor-wide epoch, drain before checkout, and wait for explicit Sync after the project has reloaded.
- Show added, changed and deleted assets. Keep output paused after a failed checkout until rollback is verified.

**Checked:** Barrier transition, concurrent checkout, stale ticket and verified recovery tests passed. The disposable Git room exercised a real switch under the gate. Receiver delivery remains unverified. Joined editor verification is pending.

<!-- README -->
after: Project Git tracks staged and working files
  Branch checkout pauses Live Link until the reloaded project's changes are reviewed and approved for sync.

<!-- docs/ARCHITECTURE.md -->
after: | `VersionControlState` | Project-bound worker
| `artist126::branch::Barrier` | Live Link admission epoch and checkout, review, sync and rollback state | task 1219 |
