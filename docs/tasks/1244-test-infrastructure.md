# 1244: Test infrastructure

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 089 belongs to quality.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0113 (synthetic inputs supplement real captures) and ADR 0123 (documentation fragments).
- **Implementation:** quality worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Generate known geometry, UVs, textures, probes and reference snapshots. Detect deliberately broken test cases before relying on a passing result.

## Scope

Plan 089 covers test infrastructure. Coordinate with 001 Baseline, 002 Room fixture. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/quality`, `tests/artist126/quality`, `stress/artist126/quality`, `tools/artist126/quality_checks`. Use only the relevant subset.

## Acceptance criteria

1. Generate known geometry, UVs, textures, probes and reference snapshots. Detect deliberately broken test cases before relying on a passing result.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1244-test-infrastructure.md with the relevant guide changes under ADR 0123.

## Implementation contract

Implement tools/artist126/quality/a126_quality_reference.py and tests/artist126/quality/test_reference.py. Document usage and exact fields in module. Provide asymmetric mesh triangles with UV0/UV1, face slots and two distinct patterned PNGs with same basename in separate folders, reflection and light probes with positions. Pin reference independently in tests. Reject stale version/baseline, duplicate JSON keys, nonfinite values, wrong types and deliberate mutations of each channel. Validate adjacent PNG content too. Never overwrite existing outputs. Run python -B -m unittest discover -s tests/artist126/quality and CLI selftest. Keep this CPU calibration independent of engine captures.

## Joined calibration

From a checkout with 001 and 002, verify the pinned source with
`python -B tools/artist126/metrics/a126_baseline_pin.py source`.
Run `python -B tools/artist126/room/a126_room_fixture.py prepare NEW_DIRECTORY`
and repeat with `verify` on the same directory. Keep that room separate
from the small seam fixture. Use `selftest` before comparing snapshots.
Ceiling and wall images share a basename in both fixtures. Preserve the
relative directory when matching textures.

## Outcome

- Implemented the v1 reference fixture and corruption controls in
  `tools/artist126/quality/a126_quality_reference.py`.
- Windows Python 3.14: `py -3 -B -m unittest discover -s tests/artist126/quality -v`
  passed all eight tests in `test_reference.py`. The CLI selftest passed.
  Generation and checking also passed for a Unicode directory with cp1252 stdout.
- The applicability of matrix data-fidelity checks here is limited to the
  synthetic triangle, slot, corner UV, texture and probe data. Receiver transfer,
  real render, large texture and GPU checks need the corresponding joined rounds.
- Independent tester added channel and Unicode path regressions. Independent reviewer approved tree 49f5279360. If generation is interrupted, leave the incomplete directory intact and retry with a new destination.
