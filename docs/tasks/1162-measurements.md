# 1162: Measurements

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 007 belongs to baseline.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0219, building on ADRs 0056 and 0212.
- **Implementation:** baseline worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Stamp edits, transfers, applied revisions and rendered frames. Link the same edit across processes without logging private paths.

## Scope

Plan 007 covers measurements. Coordinate with 001 Baseline, 003 Identity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/metrics`, `tests/artist126/baseline`, `stress/artist126/baseline`, `tools/artist126/baseline_checks`. Use only the relevant subset.

## Acceptance criteria

1. Stamp edits, transfers, applied revisions and rendered frames. Link the same edit across processes without logging private paths.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1162-measurements.md with the relevant guide changes under ADR 0123.

## Outcome

- Candidate: working tree on `codex/artist126-baseline`. Independent reviewer review007 approved tree fab2a0ff5cb4f23c72b62accdaf94d789b1e3df2 and reran all 12 TraceRows tests. Added the timestamp tie convention to the producer guide.
- Implementer checks: all 24 baseline tests passed with `py -3 -B -m unittest discover -s tests/artist126/baseline -v`, including all 17 trace tests. Independent reconnect and overlapping-frame fixtures passed after tracking the destination epoch from input and the current applied revision and phase from both apply stages. The subprocess fixture exercised real byte transfer and used deterministic stamps for arithmetic.
- The joined editor suite, native receiver callbacks, actual frames and timing matrix are Hub verification.

## Implementation and checks
Implement the 007 v1 local diagnostic contract (ADR 0219) as a standard-library Python capture API and JSONL merge CLI in tools/artist126/metrics/a126_baseline_trace.py. Use the 001 scratch procedure, preserve tools/ll125 and wire compatibility. See tests/artist126/baseline for unittest discovery. Test an actual subprocess exchange on isolated data, all destinations, stale or missing stages, reconnect separation, clock reversal, revision drift, path suppression and preview versus exact latency. Use deterministic stamps for duration arithmetic. Keep real timing and rendering for the Hub. Document producer hooks and limitations under stress/artist126/baseline. Follow ADR 0056 and 0212.

### 007 v1 observations

Use the exact fields and API in the published samples/baseline.md. Numeric identifiers and revisions must be positive uint64, timestamps and byte counts nonnegative uint64. Reject bools, extra keys, duplicate JSON keys and malformed records. Group by run, destination, epoch, object and edit. Require one kind per group. Reconstruct order by stage and timestamp independent of file order. Require input <= transfer <= applied <= rendered. For complex require input <= release <= transfer. Optional all-or-nothing complex or texture preview has input <= preview_transfer <= preview_applied <= preview_rendered < applied. A complex preview must be sent by release. Allow preview rendering after release. Initial revision covers input and preview. Final revision covers release if present and all final stages, equals initial or advances after preview. Reject stale final revision reuse/regression across edits in the same trial, alias and destination, including reconnects (identity 003). Count transfer and preview_transfer bytes once each. Tests use scripted observations, never rate an actual build from these. All records use a shared monotonic clock. Emit sanitized errors even for bad filenames. Real native callback and frame validation remain with Hub and receivers.

### Example trace row

A single sender input for a transform uses the following schema. Repeat the same keys for transfer, applied and rendered observations, substituting the actual stage, timestamp and payload size. The example numbers describe a fixture.

~~~json
{"v":1,"run":1,"epoch":1,"destination":"unity","object":42,"edit":7,"revision":8,"kind":"transform","stage":"input","ns":1,"bytes":0}
~~~

Use unity, unreal, godot or blender as the destination. The supported edit kinds are transform, mesh, material, delete, texture and complex. In the Python API pass the event fields except v as keyword arguments to stamp. Pass the resulting dictionaries to summarize in any file order. The command-line input uses one UTF-8 JSON object per line. Store profile, hardware, scene size, cold or warm cache, independent final readback and missed edits separately in the performance run manifest.

### Reconnect and overlapping edits

A new epoch starts with the first input under that connection. Reject earlier epoch observations after that boundary even when the new alias differs. For one alias, a preview apply supersedes the older display immediately. Neither its older preview nor a lower exact revision can be credited afterward. A matching final can promote the same edit's preview at the same revision. Preserve valid concurrency between distinct aliases, runs and destinations.
