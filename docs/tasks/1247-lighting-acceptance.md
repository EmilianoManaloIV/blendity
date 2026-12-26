# 1247: Lighting acceptance

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 092 belongs to lightcheck.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0123 for the changelog and tool index.
- **Implementation:** lightcheck worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Verify displayed status, applied lighting, local rebuilds and protected bakes across the renderer matrix. Review matching captures and failures.

## Scope

Plan 092 covers lighting acceptance. Coordinate with 048 Lighting recovery, 050 Unity lighting and files, 052 Unreal lighting and files, 054 Godot lighting and files, 056 Blender lighting and files, 089 Test infrastructure. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/lightcheck`, `tests/artist126/lightcheck`, `stress/artist126/lightcheck`, `tools/artist126/lightcheck_checks`. Use only the relevant subset.

## Acceptance criteria

1. Verify displayed status, applied lighting, local rebuilds and protected bakes across the renderer matrix. Review matching captures and failures.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

4. Provide a standard-library Python CLI in tools/artist126/lightcheck/check.py and a README with reproducible capture instructions. Enumerate all renderer routes in matrix.md across three policies, three schedules and solo/joined runs. Validate observed statuses against capabilities and policy, probe movement, atlas and HDR readbacks (owner 17 in samples/lighting.md), scheduling and retained bake hashes through failed import, Undo, reconnect and reopen.
5. Compare real binary PPM frames to flat controls and clean references at matching settings, require review and traceable evidence. Reject incomplete, duplicated, malformed and mismatched evidence. Separate blocked, unsupported and failed paths. Synthetic unit inputs never establish live acceptance.

## Tests and checks to run

Run python -B -m unittest discover -s tests/artist126/lightcheck and the CLI matrix command. Include negative pixel, protected bake, schedule and coverage cases.

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1247-lighting-acceptance.md with the relevant guide changes under ADR 0123.

## Outcome

The offline CLI enumerates 234 rows. Independent tests and review follow. Live renderer runs, joined verification and any blocked integrations require Hub scheduling.
