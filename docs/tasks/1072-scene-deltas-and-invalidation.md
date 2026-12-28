# 1072: Scene deltas and invalidation

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, sender task 1072
- **Requirements:** R-05 and R-11 lighting dependencies, R-06 linked assets, Q-03 tests, Q-04 and Q-06 bounded interactive work, Q-05 undo as newer revision. R-10 filters unchanged.
- **Decisions:** ADR 0178, 0183, planned 0211 and 0212
- **Implementation:** planning task for cross-cutting sender contract
- **PR:** Hub integration

## Goal
Moving a chair should send its transform and invalidate dependent work without sending unchanged geometry, images or lighting pages. A replacement chair must never inherit a deleted binding by name.

## Scope
- Compare evaluated field signatures per persistent binding and session. Separate changed fields from invalid dependencies. Include previous asset for retirement. No wire, editor hook, receiver asset writes or changes to old peers. Sender supplies signatures and fans shared edits out to affected instances. Transport and page deduplication belong to other rounds.

## Likely files
- src/editor/ll125/ll125_delta.h and ll125_delta.cpp
- tests/ll125/test_1072.cpp

## Acceptance criteria
1. First observation sends present fields. Exact replay and unchanged newer revision send nothing. Moving only changes transform and invalidates placement, plus baked lighting for GI contributors. Dynamic motion leaves baked lighting alone.
2. Mesh, UV, shader, image, collider and lighting edits and removals report separately. Mesh or UV invalidates bake mapping, mesh invalidates collision fit. Relinking forces geometry and UV binding refresh. Independent instances sharing an asset retain separate state.
3. Reject invalid ownership, stale or conflicting revisions and implicit restoration without advancing state. Delete retires prior binding, repeat is inert, same name with a new ID starts fresh. Explicit newer undo restores a full binding.
4. A new session starts cold. Existing Live Link and editor checks stay green.

## Tests and checks to run
Run ll125_1072 CPU cases, changelog check and diff check. Hub runs joined Windows and Linux tests, Editor, Live Link, responsiveness stress and transfer measurements.

## Risks and edge cases
Fingerprints must include evaluated changes and distinguish absence. Keep tombstones through session end. Reset on reconnect. Never advance a peer baseline on canceled delivery.

## Documentation to update
changelog.d/1072-scene-deltas-and-invalidation.md

## Outcome
Implemented per-binding comparison against 1064 identity records. Cold deletes conservatively invalidate lighting. A CPU source check covered eight field comparisons and 2,048 invalidation combinations. Native execution, transport integration and frame measurements await Hub slots.
