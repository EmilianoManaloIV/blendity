# 0737: Protect shared folders and scene objects

- **Status:** approved
- **Authorization:** owner instructed implementation of the approved hosting, permissions, succession and Scrum plan after confirming join and access preferences.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0168
- **Implementation:** Named implementer, test engineer and reviewer in sequence.
- **PR:** pending joined verification.

## Goal
Configure inherited permissions for roles and named participants and serve a filtered replica.

## Scope
Stable principals, Hidden/View/Read/Write, host write checks, policy-change fencing, derived per-principal history with filtered dependencies, and recovery of unauthorized offline drafts. View can transmit renderable geometry and host explains retained data.

## Likely files
Own new `src/core/collab_access.*`, `src/core/collab_projection.*` and focused tests. Hub integrates existing peer, wire, scene and editor files. Communicate the authorization and projection contracts before shared integration.

## Acceptance criteria
1. At each resource the closest explicit rule wins and a named rule wins over a role at the same scope. Inherit through scene parents and folder ancestors.
2. Hidden names, records, blobs and dependencies stay out of live sync and late join. View allows rendering while denying source actions. A move validates source and destination. Ambiguous shared geometry uses the strictest dependency policy.
3. Offline conflicts cannot publish unauthorized changes. A narrowed policy invalidates old streams and sessions. Previously downloaded data can be retained.

## Tests and checks to run
Run focused collaboration tests through built Windows and Linux executables, joined editor and relevant stress checks, and Windows/Linux/macOS CI on the cumulative head. Use isolated scratch replicas and coordinate build leases through the Hub.

## Risks and edge cases
Account for disconnects, restart and queued edits, conflicting offline changes, stale capabilities and dependency-free builds. Preserve local drafts. Record physical-network checks separately from loopback proof.

## Documentation to update
Update the collaboration guide and `changelog.d/0737-collab-permissions.md` with required shared-doc fragment sections. Add a Learn walkthrough where user-facing controls are introduced.

## Outcome
Pending implementation and independent verification.
