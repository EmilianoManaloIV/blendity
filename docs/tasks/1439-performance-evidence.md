# 1439: Performance evidence validation

- **Status:** in review
- **Authorization:** Hub assignment 1439 following returns/perfe9ae.md, including both operator guides.
- **Requirements:** Q-03, Q-06
- **Decisions:** ADR 0123 for the changelog. No architecture change.
- **Implementation:** project implementer
- **PR:** Hub integration pending

## Goal
Keep stale receiver observations and inconsistent texture revisions out of performance coverage.

## Scope
Python trace and report validators, focused tests, operator guides and fragment. No runtime, wire or deployment changes.

## Likely files
tools/artist126/metrics/a126_baseline_trace.py, tools/artist126/perf/a126_perf_report.py, tests/artist126/baseline/test_baseline_trace.py and tests/artist126/perf/test_a126_perf_acceptance.py.

## Acceptance criteria
1. Reject stale receiver epochs across aliases and overlapping edits within a run/destination in 095 as 007 does. Check every stage by time, regardless of file order. Preserve independent peers/runs, equal timestamp ordering, valid reconnects and partial diagnostics. Invalid runs must never receive matched coverage.
2. Follow 024 queue_texture in src/editor/artist126/transport/a126_transport_texture.cpp lines 52–62. Both stages share one revision. Reject an advanced texture final in 007 and 095 even when a readback agrees. Correct the old 007 positive test for this case with an explicit negative assertion. Preserve same-revision textures and complex preview advancement at release.
3. Run py -3 -B -m unittest discover -s tests/artist126/perf and the analogous baseline suite limited to test_baseline_trace.py. Exercise both CLIs against synthetic controls and negative cases, including the two e9ae reproductions. Run tools/dev/changelog.py check and independent review. No native or live performance claims.

## Tests and checks to run
Run both focused suites, both CLI controls and negative fixtures, changelog.py check and git diff --check. The Hub owns native verification. No builds or stress runs for this offline validation change.

## Risks and edge cases
Retain per-peer diagnostics when only one receiver regresses. Equal timestamps order the older epoch first. This task supersedes the generic preview revision rule in task 1162 for textures only.

## Documentation to update
Update stress/artist126/baseline/README.md and tools/artist126/perf/README.md. Add changelog.d/1439-performance-evidence.md.

## Outcome
On base c9db8f689881acd8360aaaeeb1badf1e5ad76cff, 21 performance and 17 baseline trace tests passed with the stated discovery commands. The 095 report now uses the 007 epoch check for all observations per run and destination. The existing 095 texture rule agrees with 024. The 007 trace and both guides now require the same texture revision.

The test_both_clis_reject_stale_epochs_and_advanced_texture_with_matching_readback fixture recreates the two e9ae cases with reversed four-peer records. Both CLIs returned 0 for the control and 1 for each failure. A stale Unity run left the other peers and runs intact but prevented matched coverage. The independent tester exercised split and reversed records across all receivers, including tied timestamps and a one-nanosecond late frame. Independent code-reviewer approved after five focused reruns. Native timing remains unmeasured.
