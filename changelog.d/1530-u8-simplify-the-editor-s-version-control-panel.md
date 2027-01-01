## 2026-12-28 (round 1530): Review project and scene changes in Project Git

**Asked:** Show who will author and push changes, and let artists stage a small edit without including other work.

**Changed (task 1530, ADR 0180)**
- Project Git shows the branch, commit author, push account and change counts together. Select project files by folder or file, or choose objects and components in a modified scene.
- Mixed selections have a text label. Review required changes and their reasons, include them explicitly, then confirm the exact selection. Refresh clears the review. An unsuccessful stage points back to status and the index.

**Checked:** Local source and fragment checks only. Joined Windows and Linux editor tests await Hub verification. No geometry changes.

<!-- README -->
after: Project Git tracks staged and working files and exposes whole-file conflict versions.
Select project folders, files or saved scene components and review dependencies before staging (round 1530).

<!-- docs/USABILITY.md -->
after: | Reviewing a scene conflict required leaving the editor.
| A collider and lighting edit in one scene were hard to separate. (round 1530) | Choose scene components, review required changes and confirm only the intended edits. |
