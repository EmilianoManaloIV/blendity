# 0833: Version history and GitHub setup

- **Status:** in review
- **Authorization:** Owner assignment for project workflow and architecture improvements, 2026-12-19.
- **Requirements:** R-01, R-07
- **Decisions:** ADR 0180
- **Implementation:** Dedicated workstream, separate test engineer and independent review. Hub joins shared files.
- **PR:** [#544](https://github.com/EmilianoManaloIV/blendity/pull/544)

## Goal
Make GitHub linking discoverable when starting a project and draw an interactive branch graph with local and remote refs, merge parents and commit details.

## Scope
Offer guided initialization or link an existing GitHub origin with project-specific .gitignore preview, no overwrite and explicit confirmation. Preserve existing review and upload safeguards. Keep unrelated tools and project data intact.

## Likely files
src/core/project_git*, src/editor/version_control*, tests/test_project_git.cpp, tests/test_version_control.cpp, docs/guides/version-control.md. Coordinate editor entry points and Learn with the Hub.

## Acceptance criteria
1. Make GitHub linking discoverable when starting a project and draw an interactive branch graph with local and remote refs, merge parents and commit details.
2. Offer guided initialization or link an existing GitHub origin with project-specific .gitignore preview, no overwrite and explicit confirmation. Preserve existing review and upload safeguards.
3. Use isolated local repositories. Verify branching, merge edges, selection, empty history, stale state, ignore preservation and refusal paths. No network mutation.

## Tests and checks to run
Use isolated local repositories. Verify branching, merge edges, selection, empty history, stale state, ignore preservation and refusal paths. No network mutation. Run the affected groups and editor on Windows and Linux, the full suite in CI and relevant geometry stress with a baseline. Use disposable projects.

## Risks and edge cases
Refreshing may be necessary for older commits. Ignore generated recovery files but retain project metadata, scenes and authored assets.

## Documentation to update
ADR 0180, Learn, user instructions and changelog.d/0833-project-git-graph.md with the README section under ADR 0123.

## Outcome
[Version Control](../guides/version-control.md) now draws the local history and fetched refs with parent links and a commit detail view. Repository Setup previews the ignore file, preserves existing rules and separates remote attachment from publication. It excludes recovery data and private session state from the proposed file.

The Windows editor with optional libraries passed 166 Project Git checks and 121 Version Control checks. See tests/test_project_git.cpp and tests/test_version_control.cpp for temporary repositories, history, ignores and guarded actions. No user repository was created or published by the setup tests.
