## 2026-12-26 (round 1225): Compare and resolve asset conflicts

**Asked:** Compare local and incoming asset versions and choose how to resolve a conflict.

**Changed** (task 1225, ADR 0169)
- Version Control compares the local and incoming versions side by side and keeps the base metadata in the review. Choices require a completed comparison for the selected path and current snapshot.
- The review names choices that delete the original path and shows the unused destination when preserving the opposite version.

**Checked:** The disposable binary merge fixture passed against the Git producer core. Joined editor verification is tracked in task 1225.

<!-- README -->
after: The Changes panel groups assets and previews the commit count as files are excluded (round 1224).
Version Control compares local and incoming asset conflicts and can preserve both versions (round 1225).

<!-- docs/USABILITY.md -->
after: | Reviewing a scene conflict required leaving the editor. |
| Comparing asset conflicts showed metadata and short plain-text excerpts. (round 1225) | Version Control also shows supported local and incoming previews, labels deletion choices and confirms the destination for the opposite version. |
