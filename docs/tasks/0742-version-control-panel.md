# 0742: Version Control panel and scene conflicts

- **Status:** approved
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
Pending implementation and verification.
