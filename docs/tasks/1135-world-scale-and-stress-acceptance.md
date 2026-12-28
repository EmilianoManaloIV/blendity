# 1135 World scale and stress acceptance

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1135
- **Requirements:** Q-03 through Q-06. R-01, R-06, R-07 and Q-05 remain unchanged because the harness adds no editor command, importer or persisted edit.
- **Decisions:** ADR 0055, 0056, 0209 and 1070 spatial contract
- **Implementation:** independent verification tooling
- **PR:** Hub integration

## Goal
Expose per-peer lifecycle failures and compare matched Live Link workloads with pinned 439a18a37aaf1b1869e652c4be4fb89f9c56d363.

## Scope
Exercise the joined scheduler in memory and validate external measurements for full and scoped updates, duplication, backpressure and cell churn. Preserve legacy full fallback. No product, project or install changes.

## Likely files
tools/ll125/stress/ and changelog.d/1135-world-scale-and-stress-acceptance.md

## Acceptance criteria
1. Exercise 10,000 regions and 1,000 shared-mesh props, one and four independent peers, scoped crossing, cancellation, slow peer and reconnect. Check exact installed resources and 100 unloads.
2. Reject missing cycles, stuck queues, stale actors or triggers, duplicate events, retained growth and lost overrides. Require heavy transfer frame and queue limits.
3. Bind repeated comparisons to baseline and candidate revisions and matched workload. Keep synthetic checks separate from live measurements.

## Tests and checks to run
Python positive, rejection and recovery checks. Hub schedules joined C++ probe, isolated 1128 comparisons, Editor, Live Link and responsiveness runs on supported builds.

## Risks and edge cases
Legacy peers need a full fallback. Logical references cannot prove GPU release or receiver callback safety. Use isolated Outdoor copies and record per-peer observations.

## Documentation to update
Tool instructions and changelog fragment.

## Outcome
Seven independent synthetic tests and a paired synthetic slow-peer run passed. Joined builds, isolated performance and receiver checks remain with Hub.

## Joined integration j1135
Approved at 0a5b077c530539621c0545a39aa0cb35a7eb5958. Add only tools/ll125/live/readback/unreal* and disposable callsite instrumentation. Collect actual Unreal component and object identity observations at all five 1130 stages. Follow j1124 canonical fields. Preserve missing values as explicit gaps and reject stale or incomplete observations. No source substitution. Test scratch staging, negative controls and recovery with CPU scripts. Hub owns native compile, live capture and joined verify.py.
