# 0740: Project Git operations

- **Status:** approved
- **Authorization:** owner approved the GitHub editor plan, Git and PRs, and safe whole-file scene resolution.
- **Requirements:** R-01, Q-06
- **Decisions:** ADR 0169
- **Implementation:** implementer, followed by independent test engineer and reviewer
- **PR:** pending

## Goal
Make everyday Git operations available for the open Blendity project.

## Scope
Project root validation, status and diffs, history, staging, commits, branches, fetch, merge-based pull and push. Keep scene conflict policy and GitHub API calls in their owning tasks.

## Likely files
`src/core/project_git.*`, the shared process runner, and focused Git tests.

## Acceptance criteria
1. Opening a project inside an unrelated checkout has no writable Git target. Worktrees of the exact project root are accepted.
2. List distinct staged and unstaged state with NUL-safe paths. Stage and commit selected work, preserve unrelated index state, and report stale snapshots and rejected operations without discarding work.
3. Fetch leaves project files alone. Pull and branch switching preflight the editor and working tree, use fast-forward where possible, and surface an explicitly started divergent merge.
4. Exercise paths with spaces, Unicode, leading hyphens and newlines, targeted staging, interrupted operations, a clean pull, divergence and a rejected push in scratch repositories.

## Tests and checks to run
Run focused tests, the affected groups and editor on Windows and Linux, the relevant editor and responsiveness checks, and full hosted CI including macOS. Run in scratch project folders.

## Risks and edge cases
Keep command arguments typed. Harden Git configuration and process boundaries before enabling writes and network operations. Never infer checkout ownership from a parent directory.

## Documentation to update
Add a task changelog fragment and corresponding README, architecture or usability entries through the fragment workflow. Update the guide and Learn for user-facing changes.

## Outcome
The first local checkpoint adds the NUL-delimited status decoder and exact-worktree identity check. It preserves the previous snapshot on malformed or truncated output. Focused MSVC and WSL GCC runs each passed 18 checks in three cases. The shared command runner, Git operations and joined editor verification remain open. Scratch evidence is under `D:/Blendity-agent-scratch/0740-project-github/` in `windows.log` and `linux.log`.
