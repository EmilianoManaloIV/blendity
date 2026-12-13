# 0742: Version Control panel and scene conflicts

- **Status:** in review
- **Authorization:** owner approved the GitHub editor plan, Git and PRs, and safe whole-file scene resolution.
- **Requirements:** R-01, Q-06
- **Decisions:** ADR 0169
- **Implementation:** implementer, followed by independent test engineer and reviewer
- **PR:** pending

## Goal
Expose Git and GitHub workflows in Blendity and resolve scene conflicts safely as whole files.

## Scope
A dockable Version Control panel plus Clone from GitHub entry, background task orchestration, project-switch and scene-reload guards, isolated comparison, and user guide and Learn updates.

## Likely files
`src/editor/*version_control*`, docking registration, scene preview, and editor input tests.

## Acceptance criteria
1. Use actual editor interactions to inspect changes, stage selected files, commit, sync, browse PRs and start draft creation.
2. A background result from an old project cannot target a newly opened project. Pull or switching branches with unsaved scenes is stopped. Files changed on disk are reloaded only after confirmation.
3. Show base, local and incoming conflict versions, including deletion. Preview in an isolated, bounded path with metadata fallback. Resolve with a selected version, or preserve the other in a new file without overwriting an existing file.
4. Confirm keyboard navigation, status and retry feedback, and exercise clone through draft PR on supported platforms.

## Tests and checks to run
Run focused tests, the affected groups and editor on Windows and Linux, the relevant editor and responsiveness checks, and full hosted CI including macOS. Run in scratch project folders.

## Risks and edge cases
Keep Git history and live collaboration independent. Do not exchange or activate native scene data through comparison. Synchronize version control mutations with scene writes and collaboration on the same files.

## Documentation to update
Add a task changelog fragment and corresponding README, architecture or usability entries through the fragment workflow. Update the guide and Learn for user-facing changes.

## Outcome
The Window menu opens the dockable Version Control panel. File → Clone from GitHub opens the clone form and can launch the cloned project in a separate editor. The panel drives the exact-project Git service and GitHub service from one background worker. Users confirm the selected paths, branch or remote destination before changes. Private publication reviews one parentless commit with regular files, creates the private repository, attaches origin and pushes in separate steps. See the [user guide](../guides/version-control.md).

The local implementation is in `src/editor/version_control.cpp`, `version_control_github.cpp` and `version_control.h`. The first-release conflict comparison shows bounded text excerpts or size, mode and object ID for large blobs. Checkout refuses unsaved work and active collaboration, closes saved Board/Paper documents with confirmation, and holds scene saves until the user chooses how to handle the on-disk version. GitHub CLI manages browser login, and explicit draft creation uses the confirmed branches. [Git index stages](https://git-scm.com/docs/git-merge#_true_merge) · [GitHub CLI browser login](https://cli.github.com/manual/gh_auth_login) · [GitHub CLI draft pull requests](https://cli.github.com/manual/gh_pr_create)

Independent tests in `tests/test_version_control.cpp::run_version_control_tests` drive the editor with injected local services. They cover staging, keyboard commit, sync, conflict metadata and deletion, save/reload, clone/open, private creation and origin attachment, draft PRs, collaboration pause and stale project responses. The read-only reviewer approved after the implementers fixed three findings involving scene and document writes, persistent collaboration state and large-blob metadata.

Focused MSVC 14.51 syntax checks used the sibling 0740/0741 headers. A scratch executable exercised the extracted worker lifecycle methods and passed off-thread execution, exclusive requests, stale-result rejection, current-result delivery, cancellation and root revalidation. See `D:/Blendity-agent-scratch/0742-version-control-ui/worker-smoke.log` and `syntax.log`. Joined Windows/Linux editor runs and hosted CI are Hub gates. No live GitHub write was exercised by this lane.
