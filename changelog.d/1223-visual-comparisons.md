## 2026-12-26 (round 1223): Visual comparisons for project changes

**Asked:** Preview both sides of an asset or scene change from Version Control.

**Changed** (task 1223, ADR 0169)
- Review OBJ silhouettes, Blendity material base color, MTL diffuse colors, image thumbnails and Blendity scene object layouts side by side.
- Show a reason when a file is missing, beyond preview limits or in an unsupported format. Previewing leaves the project and Git index as they were.

**Checked:** 17 dependency-free Windows preview checks passed. Joined verification is tracked in task 1223.

<!-- README -->
after: Project Git tracks staged and working files and exposes whole-file conflict versions.
Version Control compares asset and scene previews side by side (round 1223).

<!-- docs/USABILITY.md -->
after: | Reviewing a scene conflict required leaving the editor.
| Comparing asset versions required opening the files separately. (round 1223) | Version Control shows both previews or explains why a version is unavailable. |

<!-- docs/ARCHITECTURE.md -->
after: | `project_git::execute`
| `bl::artist126::visualgit::preview` | Bounded, memory-only asset thumbnails and scene layout previews on the Version Control worker | ADR 0169 (task 1223) |
