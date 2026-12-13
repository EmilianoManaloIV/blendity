# 0740: Project Git operations

- **Status:** in review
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
The first checkpoint provided `parse_status` and `same_root` in `src/core/project_git_status.cpp`. MSVC and WSL GCC each passed 18 checks in three cases. The Windows and Linux logs are in `D:/Blendity-agent-scratch/0740-project-github/`.

`src/core/project_git.h` is the UI contract. `project_git::execute` runs a fixed operation on the worker, with a snapshot bound to the canonical project, configuration, HEAD, local and remote-tracking refs, index stages, status and changed file contents. The service rechecks config before each subprocess. An ordinary repository and a linked worktree with a reciprocal registration are supported. Init refuses nested projects. Commit records the reviewed index or selected staged versions while retaining other staged files. Explicit commit/merge identity applies to that one process.

Fetch updates the current branch's remote-tracking ref. Pull integrates that reviewed tip and must follow a fetch to see new GitHub changes. Branch switching and pull require the editor's saved-scene guard and a clean project. A divergent merge needs confirmation, uses Git's binary merge driver for concurrent whole-file changes, disables recorded resolution reuse and remains open for review. Resolution uses raw stage blobs, distinguishes deletion, takes the index lock and creates an optional opposite-side copy exclusively. A file/index publication failure can leave working files or a preserved copy in place; refresh and inspect before retrying. Blob previews above 8 MiB return object ID, mode and size; writing such a version is held for external Git.

The installed Git runs with typed arguments, literal pathspecs, system/global configuration disabled, sanitized Git environment and a narrow allowlist for repository configuration. Standard installed paths on Windows, Linux and macOS are supported. The only enabled credential helper is the explicitly located GitHub CLI running `gh auth git-credential`; with it absent, prompting is disabled and Git can still fetch public repositories. AttachRemote requires confirmation, a matching HEAD and no existing remotes. A push addresses the reviewed commit and current branch explicitly. The publication manifest reports whether one parentless commit contains only regular files. Shallow history, grafts and replacement refs are refused.

This implementation assumes another process with the user's privileges does not maliciously rewrite repository metadata between validation and Git opening it. It uses Git's native locks, configuration rechecks and stale-state rejection for ordinary concurrent activity. Unsupported config, linked metadata or assets, sparse/partial repositories, submodules, special index modes and advanced in-progress operations require external handling. Checkout additionally rejects ignored working files and trees with attributes. Metadata inspection is capped at 200,000 entries, changed-file content at 512 MiB, selected commits at 256 paths, and command output at the runner's 8 MiB limit. The service never installs a CLI. Full joined registration, editor interaction, platform builds, hosted CI and release belong to the Hub.

Git's porcelain v1 with `-z` preserves literal paths; Git documents the configuration scopes and per-process overrides. The binary driver retains the local worktree file and exposes unmerged stages. Git documents fast-forward-only refusal and the limits of `--no-commit` on fast-forwards. [Status porcelain](https://git-scm.com/docs/git-status) · [Git configuration](https://git-scm.com/docs/git-config) · [Environment](https://git-scm.com/docs/git) · [Merge drivers](https://git-scm.com/docs/gitattributes) · [Merge](https://git-scm.com/docs/git-merge) · [GitHub CLI credential setup](https://cli.github.com/manual/gh_auth_setup-git)

The focused runner calls `run_project_git_tests()` from `tests/test_project_git.cpp`. Tests use new scratch projects and raw local Git objects. Fetch and push reach an injected transport response, with network protocols disabled for the fixture's real Git commands. Authenticated GitHub transport and remote writes were not exercised. Evidence is under `D:/Blendity-agent-scratch/0740-engine/`.


Independent read-only review approved the selected-commit and exact-registration revisions. The final WSL GCC run passed 151 checks in seven cases (`linux-selected.log`). Windows MSVC passed 144 checks in the preceding seven-case run (`win-final.log`); the corresponding selected-commit run records its result in `win-selected.log`. Git versions observed were 2.54.0.windows.1 and WSL 2.53.0.

PR #538 macOS follow-up. In the hosted log for c7cc06bb, lines 5546–5558 first report a scratch Git command failure in each affected case, then fail the dependent fast-forward or conflict assertions. The hosted checkout selected Homebrew Git 2.56.1, while the service prefers /usr/bin/git. The old fixture selected its own executable from PATH and inherited Git variables. The log contains neither the failing subcommand nor its diagnostic, so the precise hosted cause remains unconfirmed. The revised fixture reuses the service executable and child environment, disables maintenance for setup, and sets the remote-tracking refs directly from named local branches. Independent review approved test blob bbd70be4. WSL passed all 152 checks with the ordinary environment and again with an invalid inherited index and no Git in PATH. The prior Windows branch test produced nine failures under the inherited index override. Evidence is in D:/Blendity-agent-scratch/0740-engine/macos-fix/ (linux.log, baseline-adverse.log, windows.log and windows-adverse.log). The Hub owns the hosted macOS rerun.