# 1199: Light probes

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 044 belongs to probes.
- **Requirements:** R-05, R-11, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** probes worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Transfer group membership, individual positions, settings and compatible samples. Move or remove one probe and check the result.

## Scope

Plan 044 covers light probes. Coordinate with 003 Identity, 041 Lighting policies. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/probes`, `tests/artist126/probes`, `stress/artist126/probes`, `tools/artist126/probes_checks`. Use only the relevant subset.

## Acceptance criteria

1. Transfer group membership, individual positions, settings and compatible samples. Move or remove one probe and check the result.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1199-light-probes.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

## Focused verification

Use ADR 0119. Encode actual LightProbeGroupComponent with world positions and validated matching SH. Check replacement after move, deletion, empty and nonfinite positions, stale or partial samples and placement only.
Exercise src/editor/artist126/probes/a126_probes_1199.cpp through tests/artist126/probes/a126_probes_test_1199.cpp. Keep policy decisions at the caller. Joined receiver, UI, Undo and render evidence remains with Hub.
Hub assigned src/editor/lighting.cpp for bake capture, invalidation and publication after job completion. Verify against the companion editor.h and session integration patch using a compiler overlay.

Independent test1199 and review1199 workers verified the sender. Linux focused harness passed 105 checks. Windows Clang syntax passed with the companion Hub patch and 041 timing fields. Joined receivers and UI checks remain pending.
