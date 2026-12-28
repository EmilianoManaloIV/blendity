# 1160: Revision rules

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 005 belongs to identity.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** identity worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Define preview, final, cancel, delete and acknowledgement messages. Replay them out of order without reviving a deleted object.

## Scope

Plan 005 covers revision rules. Coordinate with 003 Identity, 004 Capability exchange. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/identity`, `tests/artist126/identity`, `stress/artist126/identity`, `tools/artist126/identity_checks`. Use only the relevant subset.

## Acceptance criteria

1. Define preview, final, cancel, delete and acknowledgement messages. Replay them out of order without reviving a deleted object.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1160-revision-rules.md with the relevant guide changes under ADR 0123.

## Outcome

The identity handoff records the candidate, independent checks and review. Hub still owns the joined editor and receiver runs.

## Focused verification
Apply ADR 0212 and ADR 0221. Use a126_identity*.h/.cpp under the assigned source directory and a126_identity*.cpp under the assigned tests directory. Run isolated C++17 tests with test_common and changelog check. No geometry, frame polling or UI change. Hub owns joined builds, live endpoint tests, shared wiring and guides.
4. Round-trip negotiated revision126 JSON including max uint64, reject malformed fields, wrong scope and disabled capability. Check final 41, preview 42, final 43, late 42, delete 44, reconnect and restore 45. Check cancellation, repeats, conflicting updates, unseen components, ack isolation and failed native application without advancing state.
