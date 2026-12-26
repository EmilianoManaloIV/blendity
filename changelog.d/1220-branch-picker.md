## 2026-12-25 (round 1220): Search and pin branches

**Asked:** Make branches easy to find from the editor toolbar.

**Changed (task 1220, ADR 0169)**
- Show the current branch and upstream counts. Search local and cached remote branches, pin favorites, and revisit recent branches with the keyboard or mouse.

**Checked:** Native UI search, Tab, Enter, Escape, long names, favorites and recent branches passed. The disposable Git room verified upstream counts. Favorites and recents last for the current Version Control state. Joined editor verification is pending.

<!-- README -->
after: Branch checkout pauses Live Link
  The branch picker shows upstream status, recent branches and favorites alongside local and remote branch search.
