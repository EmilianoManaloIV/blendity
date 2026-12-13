# 0739: Share a Scrum board inside Blendity

- **Status:** approved
- **Authorization:** owner instructed implementation of the approved hosting, permissions, succession and Scrum plan after confirming join and access preferences.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0168
- **Implementation:** Named implementer, test engineer and reviewer in sequence.
- **PR:** pending joined verification.

## Goal
Track project work with shared cards and offline history in Blendity.

## Scope
Four workflow columns, title and description, named assignee, priority, labels, sprint, optional scene link, and sprint and assignee filters. Store card fields individually and use ordinary shared edits and merge resolution. External integrations are out of scope.

## Likely files
Own new `src/core/collab_board.*`, `src/editor/collaboration_board.*` and focused tests. Hub owns existing collaboration worker, dialog and registry files. Use `board/` record keys and deliver contracts first.

## Acceptance criteria
1. Editors add, assign and move cards. Viewers can browse. Filters and scene links work through normal UI controls.
2. Independent offline fields merge, edits of the same field reach conflict resolution, and unrelated card deletion and creation preserve identity and order.
3. Old replicas open without board migration and keep existing records.

## Tests and checks to run
Run focused collaboration tests through built Windows and Linux executables, joined editor and relevant stress checks, and Windows/Linux/macOS CI on the cumulative head. Use isolated scratch replicas and coordinate build leases through the Hub.

## Risks and edge cases
Account for disconnects, restart and queued edits, conflicting offline changes, stale capabilities and dependency-free builds. Preserve local drafts. Record physical-network checks separately from loopback proof.

## Documentation to update
Update the collaboration guide and `changelog.d/0739-collab-scrum-board.md` with required shared-doc fragment sections. Add a Learn walkthrough where user-facing controls are introduced.

## Outcome
Pending implementation and independent verification.
