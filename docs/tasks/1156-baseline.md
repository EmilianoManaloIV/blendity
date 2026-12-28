# 1156: Baseline

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 001 belongs to baseline.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** baseline worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Pin the last verified 1.2.5 build and each bridge. Record a repeatable edit, reconnect and timing run before changes.

## Scope

Plan 001 covers baseline. Coordinate with None. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/metrics`, `tests/artist126/baseline`, `stress/artist126/baseline`, `tools/artist126/baseline_checks`. Use only the relevant subset.

## Acceptance criteria

1. Pin the last verified 1.2.5 build and each bridge. Record a repeatable edit, reconnect and timing run before changes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1156-baseline.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

## Local implementation and evidence
Use Python standard library tools/artist126/metrics/a126_baseline_pin.py to check the immutable source commit, VERSION and four Git bridge trees against fixed pins independently of candidate HEAD. Include a reusable SHA-256 inventory command for explicitly supplied scratch executable and four packaged bridges. Reject incomplete inputs and mismatches without exposing paths. Document a repeatable scratch room edit, saved reconnect, deletion and input-to-correct-frame protocol under stress/artist126/baseline. Cover positive and negative fixtures with unittest under tests/artist126/baseline. ADR 0056 applies. Hub holds actual binaries, live and timed runs. Separate source evidence from pending package and timing evidence.

## Implementer evidence

- Source check passed at 727fe12adfed8370659e21271e9b94654251219c with VERSION 1.2.5 and all four trees. Run `py -3 -B tools/artist126/metrics/a126_baseline_pin.py source`.
- Seven Windows Python checks passed with `py -3 -B -m unittest discover -s tests/artist126/baseline -p test_baseline_pin.py -v`. The package inputs were test bytes and the test rechecked them after inventory. Independent testing confirmed that an inherited Git directory cannot override the selected repository. A nonrepository child directory also fails without discovering its parent.
- [Scratch procedure](../../stress/artist126/baseline/README.md) records compatible fixture setup, interrupted-transfer control, saved reconnect, deletion and independent rendered-frame checks. Actual build receipts, package archives, receiver coverage, upgrade observations and isolated timing are pending Hub runs. This round changed no native source.
- Independent reviewer review001 approved tree 30d8f0135c91becfec22520dd4d1104d628171cf after Git context and receipt encoding fixes. Seven tests passed independently.
