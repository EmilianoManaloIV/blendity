# 1124: Legacy evidence and baseline capture

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1124
- **Requirements:** Q-03 repeatable tests, Q-04 and Q-06 isolated performance evidence and frame maxima. Offline verification leaves R-01 editor, R-06 IO, R-07 commands and Q-05 undo unchanged.
- **Decisions:** ADR 0055 Live Link, 0123 fragments, 0134 verification
- **Implementation:** verification worker
- **PR:** Hub integration pending

## Goal
Recheck the five retained 1.2.4 cases and identify exactly what comparisons they support before scoring changes.

## Scope
Freeze source, sender, scene identities, historical failures, settings and omissions. Collect isolated per-host timing records when scheduled. Exclude runtime changes, installations and candidate scoring.

## Likely files
tools/ll125/baseline/ and the corresponding task and fragment.

## Acceptance criteria
1. Re-evaluate all twenty retained receiver exports against pinned inputs. Preserve metadata-only coverage and separate historical evidence from fresh runs.
2. Missing inputs stay unavailable. Reject drift, replay and incomplete evidence. Separate abandoned jobs from observed failures.
3. Keep isolated host, renderer settings, cache and raw samples together. Require at least five repeats and report median, p95 and maximum. Missing timings cannot justify a gain.

## Tests and checks to run
Use Python unit tests with isolated copies, rerun the prior verifier, check persisted JSON and fragments. Hub schedules fresh live sessions, timed runs and joined platform checks. No native code or stress workload changes.

## Risks and edge cases
The installed sender predates metadata corrections. Mixed uses the mansion input. Historical live coverage cannot establish visual parity.

## Documentation to update
changelog.d/1124-legacy-evidence-and-baseline-capture.md and tool usage.

## Outcome
The independent test engineer passed four tests with retained exports and original scenes using the commands in [the tool guide](../../tools/ll125/baseline/README.md). All 20 historical observations verified. Independent review, fresh live sessions, isolated timings and joined platform evidence remain pending.
