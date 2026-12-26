## 2026-12-25 (round 1269): Review branch changes before syncing Live Link

**Asked:** Preserve unfinished work across branch switches and let artists choose when to update linked scenes.

**Changed (task 1269)**
- Search branches from the toolbar, preview the affected files and review history in pages. Save work with the current branch and restore it when you return.
- Pause outgoing updates before checkout or workspace changes. Remember the pause across restarts and verify the checkout again before resuming.

**Checked:** Disposable local Git checks covered a 67-commit history, stale targets, cancellation, branch isolation and exact workspace restoration. Joined editor and live receiver checks remain with Hub.
