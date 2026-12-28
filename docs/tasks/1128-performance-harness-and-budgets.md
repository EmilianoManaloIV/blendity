# 1128: Performance harness and budgets

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1128 at 439a18a3
- **Requirements:** Q-03 independent tests, Q-04 and Q-06 frame budgets. R-01, R-06, R-07 and Q-05 unchanged (external tooling, no editor edits or import changes).
- **Decisions:** ADR 0123 fragments, 0134 joined checks
- **Implementation:** task implementer
- **PR:** Hub integration

## Goal
Compare 1.2.4 and candidate captures by application and resource with attributable raw evidence.

## Scope
Python runner and report for paired scripted workloads. Hub controls timed slots and engine adapters.
No shipping code, project changes or installer work.

## Likely files
tools/ll125/metrics/ and changelog.d/1128-performance-harness-and-budgets.md

## Acceptance criteria
1. Exclude concurrent runs across worktrees. Warm up both sides then match five or more pairs by workload, hardware, cache, profile, receiver and input. Reject incomplete evidence.
2. Retain raw records and revisions. Report median, nearest-rank p95, worst frames, stalls, latency, peak CPU/GPU memory, queue depth, idle CPU, bake work and stream bytes per application.
3. Flag proposed idle, room transform, page reuse, dirty page and heavy transfer violations per receiver. Keep synthetic evidence distinct. World lifecycle assertions belong to 1135.

## Tests and checks to run
CPU fixture driver, invalid data, overlapping invocation and recovery. Independent tests then review.
Hub runs joined suites, responsiveness and exclusive timed captures with 1072/1074 and 1135.

## Risks and edge cases
Require aligned monotonic timestamps, explicit zero counters and measured peaks. Separate cold and warm invocations. Unsupported telemetry blocks comparison.

## Documentation to update
Fragment and local driver guide.

## Outcome
At base 439a18a3 plus this diff, py -B measure.py --synthetic -- py -B example.py
from tools/ll125/metrics produced 12 raw records (two warm-ups) and fixture Unity
latency median and p95 of 27 ms. This is simulated data. Run py -B -m unittest
discover -s tools/ll125/metrics -v from the root for independent cases. Hub return
1128 tracks review, joined timing and CI. No live performance claim.

## Joined follow-up j1128 (approved by Hub at 0a5b077c5)
Implement Unity scratch-only native stage readback under tools/ll125/live/readback/unity*
and supply call-site patch separately. Observe survivor and deletion target separately,
native transform, material, camera, light, groups, mesh and UV2, identity, local control
and sequence. Coordinate canonical representation via j1124. Preserve incomplete
evidence and block unverifiable claims. No sender values as substitutes. CPU-only
contract, patch and negative tests here. Hub reserves Unity compilation and five live
observations on isolated project copies, followed by normalized verification.

The scratch adapter writes canonical measurements inside each unityN.json. The
source group ID selects a receiver group. Only its Unity Active value is recorded.
Editor ticks order observations and LiveLinkClient.Messages is retained separately.
The control digest covers an independent local object before connection and at
every read. Missing identity, absent control or missing telemetry blocks qualification.
Hub applies D:/blab/p125/s1128/unity.patch to the j1130 call sites. CPU checks use
UNITY_PROBE pointing at patched JoinedProbe.cs and py -B tools/ll125/live/readback/unity_test.py.
Three static tests passed. No Unity compile or observed stage result is claimed.
