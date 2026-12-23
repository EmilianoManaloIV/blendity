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
