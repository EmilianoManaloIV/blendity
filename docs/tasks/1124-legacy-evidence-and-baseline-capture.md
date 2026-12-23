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

## Joined extension (Hub approval, 0a5b077c5)
Instrument the scratch C++ sender only. Export observed target IDs, five editable values and mesh/UV2 evidence at each stage. Create a valid scoped trigger group when absent. Publish shared normalization definitions and comparison tests, supply callsite patch in scratch for 1130. Require complete stage identities, distinguish victim deletion from surviving geometry, reject unknown measurements and exercise drift and recovery on CPU. Hub owns native execution, cross-engine agreement and qualification. Files tools/ll125/live/readback/source* only plus this spec.

### Joined handoff
The source helper reads world X magnitude, slot-zero linear RGB, light intensity, camera FOV, first group identity and enablement, linked survivor ID, disposable target presence, evaluated local positions and baked triangle UVs. Only a missing group triggers addition of an analytic box member on the survivor. No asset files change.

Apply the sender and driver patches from the 1124 scratch handoff before staging. For each relay stage the driver requests source-readN, waits for the atomic sourceN.json and then requests readN from receivers. Use readback.source.source_states(folder, ms) on the raw run and readback.source.state(row["measurements"]) independently for each receiver. IDs are unsigned nonzero decimal strings. Round measurements to nearest thousandth with ties to even. Compare sorted distinct local XYZ metre triples and UV pairs via SHA-256 over compact JSON integer arrays. This tolerates vertex splitting on the symmetric cube. It cannot detect index order, winding, UV association, signed translation or a missing channel falsely reported as empty. Omit unknown observations to block acceptance.

Independent CPU tests passed with python -B tools/ll125/live/readback/source_test.py. Inspected the historical all2 Unity wire payloads for the ten LL1130Box probes. Each had eight distinct corners and no TEXCOORD_1. An empty UV2 signature tests absence only. This does not qualify baked transfer. Native compilation, fresh driver observations and independent receiver comparison remain Hub gates.
