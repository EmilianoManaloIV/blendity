# 1082: Incoming changes and Undo

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub 1082 on 439a18a3
- **Requirements:** Q-03 tests, Q-04/Q-06 bounded event work, Q-05 single Undo. Preserve R-05 rendering, R-06 snapshot IO, R-10 camera filters and R-11 bake data outside selected fields.
- **Decisions:** 0217 return edits (1069), 0123 fragments, 0134 checks
- **Implementation:** assigned planning worker
- **PR:** Hub integration

## Goal
Review incoming property changes or trust specific peer fields. Keep local work intact on conflict.

## Scope
- In: local session and field checks, exact review, subset, transactional adapter, Undo/redo and origin filtering.
- Out: transport, review UI, persistent project bindings and editor dispatch owned by consumers. Preserve legacy snapshot import.

## Likely files
- src/editor/ll125/ll125_incoming.{h,cpp}, tests/ll125/test_1082.cpp

## Acceptance criteria
1. Apply a validated batch once, suppress origin echoes, undo as one operation and advance revisions.
2. Refuse obsolete mesh topology, stale approval, local overrides and receive-only writes without mutation.
3. Persist terminal sequence with commit, reject replay on recovery and roll back failed commits.

## Tests and checks to run
- Unit group ll125_1082 and editor on joined Windows and Linux, CI full suite via Hub.
- Stress editor and responsiveness via Hub.

## Risks and edge cases
Refresh authoritative fields before each operation. Validate topology against live geometry. Avoid retaining references across scene replacement.

## Documentation to update
- changelog.d/1082-incoming-changes-and-undo.md with architecture entry.

## Outcome
Five native cases cover the transaction contract. Independent test and review passes identified and rechecked baseline validation and sequence exhaustion. Partial 1123 inventory passed. Native execution, editor Undo, session journal recovery, origin filtering and 1072 invalidation need joined Hub verification. The concrete adapter handles transforms. Other fields require a validator and atomic writer supplied by their owner.
