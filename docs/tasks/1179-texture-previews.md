# 1179: Texture previews

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 024 belongs to transport.
- **Requirements:** R-02, R-04, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** transport worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Send a small preview followed by the chosen quality. A late preview must never replace a newer map or survive as the final saved asset.

## Scope

Plan 024 covers texture previews. Coordinate with 016 Export and reuse, 020 Transfer queue. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/transport`, `tests/artist126/transport`, `stress/artist126/transport`, `tools/artist126/transport_checks`. Use only the relevant subset.

## Acceptance criteria

1. Send a small preview followed by the chosen quality. A late preview must never replace a newer map or survive as the final saved asset.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1179-texture-previews.md with the relevant guide changes under ADR 0123.

## Outcome

Focused Windows Clang C++17 transport suite passed 264 checks across 12 tests for rounds 1175, 1176, 1177 and 1179. The isolated harness used the Mesh::Uid::next definition from src/scene/mesh.cpp. See C:/blab/p126/returns/transport.md for the reviewed revision, reviewer and integration gates. Joined builds and actual receivers remain unverified.

## Transport verification

Use src/editor/artist126/transport/a126_transport.h and tests/artist126/transport/a126_transport_tests.cpp. Queue small encoded preview and selected exact bytes. Verify same revision order, late and failed work, capability fallback and save safety. Run isolated CPU checks locally. Hub verifies joined editor and endpoint matrix.
