## 2026-12-28 (round 1520): Review dependencies before staging a scene selection

**Asked:** Explain which other scene changes a selection needs and let the artist review them.

**Added (task 1520, ADR 0169)**
- Check selected changes against the staged and saved scenes. List affected parents, children, object metadata, shared geometry and material users with reasons. Require explicit selection of each additional row.
- Refuse stale rows, broken mesh colliders and unsupported scene settings without writing files.

**Checked:** Added six dependency review cases. Native execution awaits the coordinated build.

<!-- README -->
after: Project Git tracks staged and working files
Scene selections identify related hierarchy, geometry and material changes for review.

<!-- docs/ARCHITECTURE.md -->
after: | `project_git::execute`
| `git_dependencies::review` | Check unstaged scene rows and return additional changes with reasons before partial staging | ADR 0169 |
