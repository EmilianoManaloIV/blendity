# 0975: Connect branch selection, project Git and GitHub

- **Status:** in review
- **Authorization:** Owner requested improved Version Control, GitHub, repositories and a branch picker on 2026-12-22.
- **Requirements:** R-01, R-07
- **Decisions:** ADR 0180

## Scope

Give the current branch a direct entry to the branch picker from Project Git. Surface staged, unstaged and conflict counts. Identify the repository, current revision and destination before sync, and distinguish an existing unsupported origin from no origin. Connect GitHub to the selected project and make the destination explicit. Preserve typed URLs, reviews, saved scene protection and confirmation before changes.

## Acceptance

Exercise the panel using fake Git and GitHub requests. Check review and cancellation, project and remote navigation, empty and unsupported destinations, and staged plus unstaged files. Verify the joined editor and backend, including the picker from 0974 and the branch state from 0973. No live GitHub writes during testing.
