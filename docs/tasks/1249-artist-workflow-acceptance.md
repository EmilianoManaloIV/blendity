# 1249: Artist workflow acceptance

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 094 belongs to journey.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0123. No architecture change.
- **Implementation:** journey worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Test a first-time contributor and an experienced artist through modeling, Git, conflict recovery and workspace reset. Record failed tasks and repeat after fixes.

## Scope

Plan 094 covers artist workflow acceptance. Coordinate with 072 Connected workflow, 088 Accessibility, 089 Test infrastructure. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/journey/journey.py`, `tools/artist126/journey/README.md` and `tests/artist126/journey/test_journey.py`.

## Acceptance criteria

1. Test a first-time contributor and an experienced artist through modeling, Git, conflict recovery and workspace reset. Record failed tasks and repeat after fixes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

Journey v1 (#1249 -> 098). Run python tools/artist126/journey/journey.py template > sheet.json (use UTF-8) then check sheet.json --revision FULL_GIT_SHA on joined candidate. Exit 0 only for complete observed passing evidence, nonzero on missing, stale or failed tasks. Fresh contributor and experienced artist each model, commit, recover a conflict and reset workspace on disposable patterned-room copies. Keep anonymous observed attempts and link fixes on repeats. Use 072 connected Git and 088 UI matrix evidence plus 089 fixture references. Synthetic worksheets are unit tests only. Hub must schedule participant sessions and validate references independently.
Use Python standard library and synthetic negative controls. Run python -B -m unittest discover -s tests/artist126/journey. Reject missing observations, incomplete persona coverage, stale revision, and unsupported claims of recovery. Preserve failed and cancelled attempts and require evidence for retests. Include a facilitator guide with exact actions, expected outcomes, Git and UI matrix cross-checks and non-destructive setup. Human acceptance remains open until observed on the joined build.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1249-artist-workflow-acceptance.md with the relevant guide changes under ADR 0123.

## Outcome

The Windows Python suite passed all 18 checker tests via `py -B -m unittest discover -s tests/artist126/journey`. The participant sessions, joined Windows and Linux editor verification and verification of the three dependency reports are pending. No native behavior changed. Independent test-engineer added three cases and ran all 18. A disposable local Git smoke check preserved both binary versions after abort and retry. No geometry stress section applies. Hub tracks independent review and the exact commit in the round 094 return.
