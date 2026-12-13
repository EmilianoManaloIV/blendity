# 0741: GitHub project service

- **Status:** approved
- **Authorization:** owner approved the GitHub editor plan, Git and PRs, and safe whole-file scene resolution.
- **Requirements:** R-01, Q-06
- **Decisions:** ADR 0169
- **Implementation:** implementer, followed by independent test engineer and reviewer
- **PR:** pending

## Goal
Sign in, clone or publish a project, and inspect or create GitHub pull requests from Blendity.

## Scope
GitHub.com account, HTTPS clone, private-by-default publish, PR listing and details, checks, and explicit draft creation. Opens browser for submitting reviews and merging.

## Likely files
`src/core/project_github.*`, integration tests and a scratch live-service check.

## Acceptance criteria
1. Reuse external GitHub CLI credentials without reading or storing their tokens. Local Git continues to work when GitHub CLI is absent.
2. Clone to a new or empty destination and publish only after the user confirms the owner, repository, visibility and initial files. Report any partial creation so retry cannot create a second repository.
3. List PRs and show descriptions, commits, changed files and check states. Submit an explicit draft PR for a pushed branch. On an ambiguous response, look up the matching PR before offering retry.
4. Test signed-out, missing tooling, permission failure, private publishing, existing remotes and duplicate draft creation with fixtures. Verify against an authorized disposable GitHub repository.

## Tests and checks to run
Run focused tests, the affected groups and editor on Windows and Linux, the relevant editor and responsiveness checks, and full hosted CI including macOS. Run in scratch project folders.

## Risks and edge cases
Bind operations to a normalized GitHub.com repository and an explicit account. Sanitize command errors, reject unsupported remote schemes and render returned descriptions as data.

## Documentation to update
Add a task changelog fragment and corresponding README, architecture or usability entries through the fragment workflow. Update the guide and Learn for user-facing changes.

## Outcome
Pending implementation and verification.
