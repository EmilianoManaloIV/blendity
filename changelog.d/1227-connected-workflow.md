## 2026-12-26 (round 1227): Exercise the connected project Git workflow

**Asked:** Verify the branch, commit, push and pull request workflow, including recovery from a rejected push.

**Changed** (task 1227, ADR 0169)
- Review the repository, commit scope, preferred account and push destination. A failed push keeps local commits and offers a separate retry. Save or restore branch work after saving open documents.
- Added a disposable local Git fixture covering branch creation, staged content, divergent push rejection, fetch, integration and a successful retry. The peer clone verifies the transferred files and commit, and the artist clone verifies preservation of local-only files.

**Checked:** The disposable two-clone fixture passed with Git for Windows. Intercepted GitHub CLI responses exercised account changes, draft creation and review. Joined editor and hosted verification are tracked in task 1227.

<!-- tools/README.md -->
after: | `ac123/replay.py`
| `artist126/visualgit_checks/connected.py` | Verify staged content and divergent push recovery using a local bare remote and two disposable clones (round 1227) | `py -3 -B tools/artist126/visualgit_checks/connected.py` |
