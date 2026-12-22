## 2026-12-22 (round 0974): Find a project branch from the status bar

**Asked:** Search project branches and review switching or creating one.

**Changed (task 0974, ADR 0169)**
- Open Project Git from the status bar, search local branches and cached origin branches, then review a switch or create a local branch at the current commit. The picker shows the current branch and keeps the existing checkout safeguards.

**Checked:** Added editor tests for branch filtering, unavailable rows, review, cancellation, dirty state and creation. Joined verification pending.
