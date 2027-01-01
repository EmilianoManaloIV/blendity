## 2026-12-28 (round 1518): Stage project changes by folder or file

**Asked:** Let artists stage or unstage a project, a folder or individual files while preserving other staged work.

**Changed (task 1518, ADR 0169)**
- The Git worker expands reviewed selections into literal changed paths. It skips ignored files and conflicts and rejects stale or missing selections before the index write.

- Before the first commit, unstaging a file edited again keeps the earlier staged tree under refs/blendity/unstaged/ and reports its name. The working copy stays intact.

- Select staged files to review a whole project, folder or individual file before unstaging. Both file pickers omit ignored changes.

**Checked:** Added scratch repository and editor tests in test_git_stage.cpp and test_git_change_panel.cpp. An isolated Git 2.54.0.windows.1 script verified recovery, abort and sibling preservation. Native runs await the Hub build slot. Geometry stress does not apply.

<!-- README -->
after: Project Git tracks staged and working files and exposes whole-file conflict versions.
  Stage or unstage the project, selected folders or individual files (round 1518).

<!-- docs/ARCHITECTURE.md -->
after: | `project_git::execute` |
| `project_git::execute_stage` (core/git_stage.h) | Expand reviewed project, folder and file selections on the Git worker and recheck the snapshot before writing the index | ADR 0169 |

<!-- docs/USABILITY.md -->
after: | Tracking a shared scene's work required a separate task list.
| Staging a folder required selecting each changed file separately. (round 1518) | Select the folder to stage or unstage its eligible changes together. |
