## 2026-12-25 (round 1222): Page the history graph

**Asked:** Browse merge history across branches in Version Control.

**Changed (task 1222, ADR 0169)**
- Browse topological commit pages with merge parents, branch labels, authors and dates. Continue parent lanes across pages and detect ref changes during paging.

**Checked:** A merge fixture and 1,025-commit graph passed native canvas tests. Real Git paging returned 67 commits and rejected changed refs. The existing 128-ref cap remains. Joined editor verification is pending.

<!-- README -->
after: Preview affected files before confirming branch creation
  Version Control pages commit history with branch labels, authors and merge ancestry.
