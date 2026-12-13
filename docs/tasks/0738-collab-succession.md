# 0738: Recover hosting through trusted successors

- **Status:** approved
- **Authorization:** owner instructed implementation of the approved hosting, permissions, succession and Scrum plan after confirming join and access preferences.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0168
- **Implementation:** Named implementer, test engineer and reviewer in sequence.
- **PR:** pending joined verification.

## Goal
Continue hosting after host loss when the eligible voting devices can form a majority.

## Scope
Ranked trusted full-replica successors, durable election and commit state, planned transfer, and client authority fencing. Control logs, role grants and project heads commit by majority when succession is configured.

## Likely files
Own new `src/core/collab_succession.*` and focused tests. Hub integrates transport, project snapshots and editor controls, using a separate namespace for trusted replication.

## Acceptance criteria
1. Two connected voters can hand off deliberately. Abrupt loss with only two voters preserves offline work.
2. Three voters withstand one loss, prioritize the current highest available successor, and reject commits by a minority, a stale leader or a stale candidate.
3. Restart never votes twice in one term. Membership changes preserve quorum intersection. New leader exposes all admin functions and does not disclose protected data to ordinary guests.

## Tests and checks to run
Run focused collaboration tests through built Windows and Linux executables, joined editor and relevant stress checks, and Windows/Linux/macOS CI on the cumulative head. Use isolated scratch replicas and coordinate build leases through the Hub.

## Risks and edge cases
Account for disconnects, restart and queued edits, conflicting offline changes, stale capabilities and dependency-free builds. Preserve local drafts. Record physical-network checks separately from loopback proof.

## Documentation to update
Update the collaboration guide and `changelog.d/0738-collab-succession.md` with required shared-doc fragment sections. Add a Learn walkthrough where user-facing controls are introduced.

## Outcome
Pending implementation and independent verification.
