## 2026-12-13 (round 740): Git operations for the open project

**Asked:** Inspect and commit project changes, work on branches, and resolve conflicting scene versions as whole files.

**Added (task 0740, ADR 0169)**

- Bind operations to the exact open worktree. Refresh and compare staged and working files before changing the index, branch or remote.
- Fetch the current branch, fast-forward to a reviewed fetched tip, or explicitly start a local merge. Preserve another conflict version only at an unused project path.
- Require confirmation and a verified GitHub HTTPS destination for attaching an origin or pushing. The commit identity can be supplied for one operation.

**Checked:** Focused scratch repositories cover initial commits, literal filenames, stage and unstage, linked worktrees, refusal of custom configuration, branch changes, merge conflicts and intercepted GitHub transport. The Hub owns joined editor builds and hosted checks.

The fast-forward and divergent-merge fixtures use the service's Git installation and environment for setup and report the failing Git subcommand on error.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Project Git tracks staged and working files and exposes whole-file conflict versions.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `project_git::execute` | Run typed Git operations for one project, recheck its snapshot and return bounded results to the editor worker | ADR 0169 |
