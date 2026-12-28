# 1175: Transfer queue

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 020 belongs to transport.
- **Requirements:** R-02, R-04, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** transport worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Prioritize the active mesh per receiver over bulk maps. Drop superseded previews and verify that a stalled receiver cannot delay another.

## Scope

Plan 020 covers transfer queue. Coordinate with 005 Revision rules, 007 Measurements. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/transport`, `tests/artist126/transport`, `stress/artist126/transport`, `tools/artist126/transport_checks`. Use only the relevant subset.

## Acceptance criteria

1. Prioritize the active mesh per receiver over bulk maps. Drop superseded previews and verify that a stalled receiver cannot delay another.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1175-transfer-queue.md with the relevant guide changes under ADR 0123.

## Outcome

Focused Windows Clang C++17 transport suite passed 292 checks across 13 tests for rounds 1175, 1176, 1177 and 1179. The isolated harness used the Mesh::Uid::next definition from src/scene/mesh.cpp. See C:/blab/p126/returns/transport.md for the reviewed revision, reviewer and integration gates. Joined builds and actual receivers remain unverified.

## Transport verification

Use src/editor/artist126/transport/a126_transport.h and tests/artist126/transport/a126_transport_tests.cpp. Queue two sessions, stall one, interrupt map chunks with active mesh, invalidate stale work at delete and reconnect. Check bounded admission and retry. Run isolated CPU checks locally. Hub verifies joined editor and endpoint matrix.

Review regression. A newer preview alone must never remove a pending accurate result. Reject that optional preview while the exact transfer is queued, including after an interrupted chunk. A newer exact result or deletion may supersede both.
