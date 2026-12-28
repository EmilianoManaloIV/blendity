## 2026-12-25 (round 1218): Save and restore a branch workspace

**Asked:** Keep unfinished project work available when switching branches.

**Changed (task 1218, ADR 0169)**
- Save the active worktree and index after the editor confirms a clean save boundary. Restore a branch workspace explicitly and keep its saved version available on failure.

**Checked:** Added a fixture that saves staged, unstaged and untracked changes, switches away and restores them on the original branch. Joined verification pending.
