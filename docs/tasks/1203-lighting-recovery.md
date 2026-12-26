# 1203: Lighting recovery

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 048 belongs to lighting.
- **Requirements:** R-05, R-11, Q-03 through Q-06
- **Decisions:** Apply ADRs 0183 and 0114. Record any new architectural decision before implementation.
- **Implementation:** lighting worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Keep a known good bake until the replacement is valid. Test cancellation, rollback, scene reopen, deleted probes and protected local lighting.

## Scope

Plan 048 covers lighting recovery. Coordinate with 041 Lighting policies, 042 Lightmap binding, 043 Lightmap data, 044 Light probes, 045 Reflection probes, 046 VRChat light volumes, 047 Bake timing. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/lighting`, `tests/artist126/lighting`, `stress/artist126/lighting`, `tools/artist126/lighting_checks`. Use only the relevant subset.

Implement in src/editor/artist126/lighting/a126_lighting_recovery.h with optional matching .cpp and tests/artist126/lighting/a126_lighting_test_recovery.cpp. Use versioned replacement tickets and validated durable references for maps and probes. Check reopen, rollback, cancellation, deletion, replacement races and local edits. Hub owns common call sites and joined builds.

Also stage native BAB1 and BAP1 deltas in a126_lighting_atlas.h/.cpp and test in a126_lighting_test_atlas.cpp. Commit the per-peer history only on a matching positive receipt. Reject wrong geometry, truncated pages and missing content. Reuse acknowledged pages and support a changed owner sharing a page.

## Acceptance criteria

1. Keep a known good bake until the replacement is valid. Test cancellation, rollback, scene reopen, deleted probes and protected local lighting.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1203-lighting-recovery.md with the relevant guide changes under ADR 0123.

## Outcome

Reviewed on codex/artist126-lighting from 727fe12ad. The combined Windows Clang C++17 lighting suite passed all 292 checks, including independent test-engineer cases. The independent code-reviewer approved after fixes for the scheduler, first bake, Engine overrides and protected atlas clears. The native transfer fixture exercised HDR, shared pages, receipts and replacement. See the 1.2.6 lighting handoff for commit IDs and logs. Hub still needs to join the shared patch, exercise the editor on Windows and Linux, and verify persistence and rendered results in the receivers.
