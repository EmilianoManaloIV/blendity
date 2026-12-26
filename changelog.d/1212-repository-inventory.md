## 2026-12-25 (round 1212): Inventory Git changes from the active project

**Asked:** Show the containing repository and distinguish staged, unstaged, new, ignored and conflicted files.

**Changed (task 1212, ADR 0169)**
- Resolve the nearest worktree, identify the active project directory inside it, and inspect changes through the guarded Git worker.

**Checked:** Added a disposable Git repository test covering partial staging, untracked and ignored files, and cancellation. Joined verification pending.

<!-- docs/ARCHITECTURE.md -->
after: | `project_git::execute`
| `artist126::git::inspect_repository` | Resolve the active project inside its nearest repository and obtain its Git inventory | ADR 0169 |
