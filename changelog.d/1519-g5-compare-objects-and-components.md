## 2026-12-28 (round 1519): Compare saved and staged scene edits

**Asked:** Show which object and component edits are staged and which are still on disk.

**Changed (task 1519)**
- Compare the last commit with the index, then the index with the saved scene. Match object IDs across renames and report shared geometry changes on affected components. Refuse ambiguous selections before returning either list.
- Show staged scene edits as read-only rows even when the artist has no further saved changes. Allow unrelated edits in scenes with linked blockouts and require whole-file review when the links change.

**Checked:** Inspected the shared room fixture for unique object IDs and six wall placements using mesh 0. Native scene comparison tests await the coordinated build.

<!-- docs/ARCHITECTURE.md -->
after: | `project_git::execute`
| `scene_git_diff::compare` (`scene/scene_git_diff.*`) | Read three scene snapshots for staged and unstaged component changes, using persisted object IDs and reflected resource bindings | task 1519 |
