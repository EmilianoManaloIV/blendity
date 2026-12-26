# 1197: Lightmap binding

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 042 belongs to lighting.
- **Requirements:** R-05, R-11, Q-03 through Q-06
- **Decisions:** Apply ADRs 0183 and 0114. Record any new architectural decision before implementation.
- **Implementation:** lighting worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Match the mesh revision, UV channel, atlas page and transform. Reject stale bindings and rebuild them after atlas repacking.

## Scope

Plan 042 covers lightmap binding. Coordinate with 003 Identity, 019 UV channels. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/lighting`, `tests/artist126/lighting`, `stress/artist126/lighting`, `tools/artist126/lighting_checks`. Use only the relevant subset.

Implement in src/editor/artist126/lighting/a126_lighting_binding.h with optional matching .cpp and tests/artist126/lighting/a126_lighting_test_binding.cpp. Build a validated binding from current identity, revisions, UV set, page and scale offset. Check repack, invalid bounds, nonfinite values and stale input. Hub owns common call sites and joined builds.

## Acceptance criteria

1. Match the mesh revision, UV channel, atlas page and transform. Reject stale bindings and rebuild them after atlas repacking.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1197-lightmap-binding.md with the relevant guide changes under ADR 0123.

## Outcome

Reviewed on codex/artist126-lighting from 727fe12ad. The combined Windows Clang C++17 lighting suite passed all 292 checks, including independent test-engineer cases. The independent code-reviewer approved after fixes for the scheduler, first bake, Engine overrides and protected atlas clears. The native transfer fixture exercised HDR, shared pages, receipts and replacement. See the 1.2.6 lighting handoff for commit IDs and logs. Hub still needs to join the shared patch, exercise the editor on Windows and Linux, and verify persistence and rendered results in the receivers.
