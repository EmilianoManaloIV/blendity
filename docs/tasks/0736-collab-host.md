# 0736: Host and join shared projects

- **Status:** approved
- **Authorization:** owner instructed implementation of the approved hosting, permissions, succession and Scrum plan after confirming join and access preferences.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0168
- **Implementation:** Hub for cross-cutting admission; independent testing and review.
- **PR:** pending joined verification.

## Goal
Host a bounded session and join in one action over LAN or a configured remote route.

## Scope
Three access modes, host limit 2–8, one-time hashed private code, generated public passcode, verified WebRTC offer/answer in the background, optional direct and HTTPS rendezvous, admission and role lifecycle. Public modes depend on 0737 passing the data boundary gate.

## Likely files
Hub owns existing editor collaboration, transport, peer and wire integration. New admission, signaling and rendezvous modules belong to this round. Hub reserves `tests/test_main.cpp` and build scripts.

## Acceptance criteria
1. Default four, lower without dropping peers, atomic limit and lease release on timeout or failure, eight participants through joined changes.
2. Successful and rejected invites, expiry, revocation, replay, malformed signaling, authenticated protected join, no project bytes before admission, LAN, direct address and forced TURN.
3. Viewer role cannot publish or backfill local edits. Public modes active only with the permission-aware route.

## Tests and checks to run
Run focused collaboration tests through built Windows and Linux executables, joined editor and relevant stress checks, and Windows/Linux/macOS CI on the cumulative head. Use isolated scratch replicas and coordinate build leases through the Hub.

## Risks and edge cases
Account for disconnects, restart and queued edits, conflicting offline changes, stale capabilities and dependency-free builds. Preserve local drafts. Record physical-network checks separately from loopback proof.

## Documentation to update
Update the collaboration guide and `changelog.d/0736-collab-host.md` with required shared-doc fragment sections. Add a Learn walkthrough where user-facing controls are introduced.

## Outcome
Pending implementation and independent verification.
