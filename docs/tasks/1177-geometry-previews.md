# 1177: Geometry previews

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 022 belongs to transport.
- **Requirements:** R-02, R-04, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** transport worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Offer simplified, last accurate and full modes per object. Preserve object identity and prevent previews from replacing final bake or physics assets.

## Scope

Plan 022 covers geometry previews. Coordinate with 018 Mesh changes, 020 Transfer queue, 021 Adaptive profiles. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/transport`, `tests/artist126/transport`, `stress/artist126/transport`, `tools/artist126/transport_checks`. Use only the relevant subset.

## Acceptance criteria

1. Offer simplified, last accurate and full modes per object. Preserve object identity and prevent previews from replacing final bake or physics assets.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1177-geometry-previews.md with the relevant guide changes under ADR 0123.

## Outcome

Focused Windows Clang C++17 transport suite passed 264 checks across 12 tests for rounds 1175, 1176, 1177 and 1179. The isolated harness used the Mesh::Uid::next definition from src/scene/mesh.cpp. See C:/blab/p126/returns/transport.md for the reviewed revision, reviewer and integration gates. Joined builds and actual receivers remain unverified.

## Transport verification

Use src/editor/artist126/transport/a126_transport.h and tests/artist126/transport/a126_transport_tests.cpp. Exercise all three modes on a complex mesh and exact end edit. Check stable keys, UV/material retention, stale and unsupported peers, display-only previews. Run isolated CPU checks locally. Hub verifies joined editor and endpoint matrix.
