# 0166: Enforce widget coverage against a recorded gap list

- **Status:** accepted under standing Hub approval
- **Date:** 2026-12-04
- **Requirements:** R-14

## Context

ADR 0085 started reporting widget labels before the area rounds covered them. The local chain subsequently requested strict widget coverage through a pipeline that printed the report summary. Task 0608 made the chain return the audit's failure. On #528, required route coverage passes while the strict widget audit reports 173 existing gaps. The flat-normal candidate produces the same report.

## Decision

The local chain must reject any uncovered required route and any checked widget key absent from a tracked list of existing gaps. Key each widget by its detected kind and exact label. Report newly uncovered keys and stale known gaps. Establish the initial list from #528 and keep changes to that list explicit in review. The standalone strict mode continues to reject every uncovered widget and the normal full report continues to show the entire inventory.

## Consequences

A new uncovered widget fails verification even when the total gap count stays the same. Covering or removing a listed widget calls for deleting its entry. Dynamic widgets and repeated labels still have the coverage map's existing limits. Those gaps in enumeration need separate interaction testing and are outside this decision.

Sources: [ADR 0085](0085-hci-methods-and-foundations.md) · [Task 0251](../tasks/0251-hci-baselines-and-measuring-sticks.md) · [Task 0698](../tasks/0698-widget-coverage-regression.md) · [Coverage map](../../tools/test_coverage_map.py) · [Local chain](../../tools/dev/chain.sh)
