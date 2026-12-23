# 1141: Joined release qualification

- **Status:** in review
- **Authorization:** owner-approved 1063–1142 plan, Hub assignment on 439a18a37aaf1b1869e652c4be4fb89f9c56d363
- **Requirements:** R-01 and R-07 editor journeys, R-06 import/export, Q-03 native coverage, Q-04 and Q-06 performance, Q-05 recovery
- **Decisions:** ADR 0123, 0134, 0183
- **Implementation:** implementer
- **PR:** Hub integration pending

## Goal
Give 1142 a reproducible decision and inspectable evidence index for one joined editor and its package set.

## Scope
Reconcile Hub attestations for 1123, 1124 and 1130–1140, live and renderer matrices, target features, CI, upgrade and rollback. Hub owns actual execution, publication and installation. No editor or project changes.

## Likely files
tools/ll125/qualification/qualify.py and sibling tests and instructions.

## Acceptance criteria
1. Generate the complete required inventory. Missing, duplicate, skipped, failed, stale or altered evidence and unresolved critical issues block qualification.
2. Bind observations to a pinned candidate, packages, source inputs and independent test and review. Keep 40 live cells separate from 110 profiles. Display documented optional exceptions separately from passes.
3. Require clean builds, discovery, regression and stress, native CI including macOS, docs, packaging, migration and rollback. Require final independent sign-off bound to the reviewed index.

## Tests and checks to run
Python synthetic complete, rejected and restored bundles, compare inventory to planning CSVs, changelog check. Hub schedules joined Windows, Linux, macOS and engine tests.

## Risks and edge cases
Historical runs cannot count as new results. Human review must verify the content of cited reports. A changed candidate requires fresh evidence.

## Documentation to update
1141 changelog fragment and tool instructions.

## Outcome
Local tooling verified. Six synthetic tests passed with py -3 -B tools/ll125/qualification/test_qualify.py.
The generated live and profile key sets matched all 40 and 110 planned CSV rows respectively.
Independent tester /root/tester found duplicate packages and mismatched editor SHA accepted.
Both fixes passed independent retest. /root/review approved staged tree
4e728fbf85c6c96e8911fcedee3d9022adb4d611 before this outcome update. Changelog check passed.

**Joined qualification blocked.** The initial 1132 matrix recorded 110 blocked cells.
Hub must supply joined revisions, run reports, package hashes, migration and rollback evidence,
CI and signed review before 1142 can use this index. No publication or installation performed.

## Joined follow-up on 48a814e14367839c7c8263d4d03d0cda3d21a0c3
Approved by Hub for j1141. Audit joined source paths and available reports against
release gates. Route integration defects to owners. Change only qualification tools
and this specification. Test real producer formats with isolated CPU fixtures,
including stale, missing, blocked and recovered evidence. Prioritize blockers
with reproducible references. No engine runs, builds, publication or installation.

### Joined audit outcome
The checker now reconciles 1130, 1131 and 1132 reports with the reviewed case rows.
All ten Python tests passed. Independent tester /root/tester found missing bake
metrics and a visual mismatch waiver. Both fixes passed retest. Independent
reviewer /root/review approved the change and reran the tests and diff check.
Actual missing-input reports blocked all 40 live and 110 profile cases.
The 1131 demo was rejected as a control. Release remains blocked pending the
final Hub candidate, runtime and CI evidence, packaging and rollback. On this
base the changelog check stops at the 1096 README directive. See the j1141
Hub return for priorities and owner assignments.

### Live receipt follow-up on 0a5b077c530539621c0545a39aa0cb35a7eb5958
Hub requests independent CPU re-evaluation of all2, the four receiver reports
and j1087. Reconcile audit_driver partial observations with the raw session offers
and acknowledgements, preserving rejected, missing and stale observations.
Require separate evidence for both Blender sessions. Never promote partial
inspections into normalized live passes. Test a clean synthetic capture, refusals,
omissions, revision drift and recovery. Recheck retained evidence without native jobs.

### Live receipt follow-up outcome
The candidate driver reproduced the historical audit exactly. All 50 historical
connections lacked the new environment offer. The retained run had 40 rejected
and 10 applied environment receipts. The normalized verifier blocked all 40 cells.
The new receipts.py supplement gives no normalized credit. Independent testing
found duplicate acknowledgement fields and truncated attachments. Both fixes
passed retest. Independent review approved the supplement. Fifteen CPU tests
passed with the joined driver staged in scratch. No candidate engine runs here.
