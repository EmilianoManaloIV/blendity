## 2026-12-28 (round 1515): Keep Git status with the selected repository

**Asked:** Keep Setup, Project Git and GitHub in agreement when switching repositories.

**Changed (task 1515, ADR 0169)**
- Associate each status read with the selected directory and a single refresh. Discard late replies even after returning to the same directory. Clear partial branch, origin and file information after a failed read.

- Route reviewed files to staging and verify the selected GitHub profile for commit authorship. Keep scene dependency review and push confirmation in the existing editor worker flow.

**Checked:** Added scratch checkout, staging and delayed completion tests in test_repository_state.cpp and an injected browser fixture in the integration patch. The patch applied to isolated source copies. Joined editor verification awaits Hub wiring and a build slot.

<!-- README -->
after: Project Git tracks staged and working files and exposes whole-file conflict versions.
Setup, Project Git and GitHub share the selected repository and discard late status replies.

<!-- docs/USABILITY.md -->
after: | Reviewing a scene conflict required leaving the editor.
| A delayed status reply could show another checkout's files or remote. (round 1515) | Switching repositories clears the old details and only the latest refresh can supply new ones. |

<!-- docs/ARCHITECTURE.md -->
after: | `project_git::execute`
| `project_git::RepositoryState` (`core/repository_state.*`) | Bind each status request to a selection and refresh the branch, origin and file lists together. | ADR 0169 |
