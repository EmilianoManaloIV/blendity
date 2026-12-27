# 1435: Walk count consistency and traversal feasibility

- **Status:** in review
- **Authorization:** Hub assignment for 1252/1253 on ebcda0587 following the independent 093 CPU rerun.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** [ADR 0123](../decisions/0123-changelog-fragments.md). No architecture or wire changes.
- **Implementation:** implementer in walk1435 on ebcda0587.
- **PR:** Hub integration pending

## Goal

Close two validator gaps that allowed an unchanged fit to gain parts and a controller to cross a stair in one tick.

## Scope

Preserve the v1 schema, fixture provenance and blocked qualification when evidence is incomplete. Native verification belongs to the Hub.

## Likely files

`tools/artist126/walk/check.py`, `fixture.py`, `README.md` and `tests/artist126/walk`.

## Acceptance criteria

1. Reject a straight automatic descent reporting 66 owned parts when ascent has five. Compare both directions and all retained stages of the same receiver, stair and unchanged fit, including Blender metadata across stages. Keep distinct receivers, routes and manual versus automatic counts independent. Specify unchanged inputs and representation for comparison and how changed runs are handled.
2. Reject one simulated tick for any controller walk. Derive conservative horizontal travel minima from the documented flights, player speed and tick rate. Account for endpoints and turns without assuming an exact controller trajectory or time budget. Document the physical assumptions, rounding, and why independent native trace inspection remains necessary. Preserve valid boundary, longer and unequal durations and metadata-only Blender.
3. Test malformed or missing fields without crashes, the original negative controls and valid variations. Do not conflate timing sample counts, support tolerances or CPU costs with motion. Use isolated Python fixtures only.

## Tests and checks to run

Run py -3 -B -m unittest discover -s tests/artist126/walk, py -3 -B tools/dev/changelog.py check, diff checks and independent testing and review. Hub owns native verification. No product builds or deployment.

## Risks and edge cases

Malformed observations, reordered rows, missing captures, changed representations, unequal durations and metadata-only receivers. The v1 summary cannot establish motion or fit identity independently of native evidence.

## Documentation to update

Update the capture protocol and `changelog.d/1435-walk-counts-and-traversal.md`.

## Outcome

The validator compares owned counts per receiver, route and fit across directions and stages. The documented 2 m/s horizontal travel cap at 60 Hz gives minimum ticks of 81 for straight, 72 for each turning route and 191 for spiral. The native reviewer must verify flight crossings and corrections in the raw trace.

On ebcda0587 with the local changes, the focused discovery command passed 31 tests, including the five-to-66 mismatch and one-tick walks. The changelog check passed all 446 fragments and `git diff --check` passed with Git line-ending notices. Three independent CLI checks passed. The Hub handoff records the independent review verdict. Native builds and stress runs are outside this validator task.
