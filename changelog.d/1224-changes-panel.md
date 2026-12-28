## 2026-12-26 (round 1224): Group project changes for commit review

**Asked:** Review asset changes by category, preview them and control what goes into a commit.

**Changed** (task 1224, ADR 0169)
- The Version Control Changes panel groups files by asset type and shows thumbnails for supported assets.
- Excluding a file updates the commit count while leaving the file visible for review. Existing staged changes take precedence, including the staged content of a partially staged file.

**Checked:** Joined Windows and Linux editor verification is tracked in task 1224.

<!-- README -->
after: Version Control compares asset and scene previews side by side (round 1223).
The Changes panel groups assets and previews the commit count as files are excluded (round 1224).

<!-- docs/USABILITY.md -->
after: | Comparing asset versions required opening the files separately. (round 1223)
| Reviewing a mixed set of changed assets required tracking individual files. (round 1224) | Version Control groups changes, shows available thumbnails and updates the commit count as files are excluded. |

<!-- docs/ARCHITECTURE.md -->
after: | `bl::artist126::visualgit::preview`
| `bl::artist126::visualgit::changes` | Stable project Git display groups and paths selected by the Commit defaults policy | ADR 0169 (task 1224) |
