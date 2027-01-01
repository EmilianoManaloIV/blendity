## 2026-12-28 (round 1521): Stage reviewed scene components

**Asked:** Commit a staircase collider while keeping lighting changes in the saved scene.

**Added (task 1521, ADR 0169)**
- Build a candidate from the reviewed index, reload it and verify its changes against the selection. Refuse unsupported combinations and offer explicit whole-file staging.
- Preserve saved modifier order when staging additions and check the remaining edits after reload.
- Check the saved and staged bytes again under the Git index lock. Replace just the selected entry and leave working files untouched.

**Checked:** A scratch Git script exercised the index transaction and selected-path commit using byte fixtures. The native scene regression awaits joined verification.

<!-- README -->
after: Project Git tracks staged and working files and exposes whole-file conflict versions.
Review component dependencies before staging selected edits from a saved scene.

<!-- docs/ARCHITECTURE.md -->
after: | `project_git::execute`
| `git_partial::stage` | Validate reviewed scene edits and reload a candidate before updating one Git index entry on the worker | ADR 0169 |
