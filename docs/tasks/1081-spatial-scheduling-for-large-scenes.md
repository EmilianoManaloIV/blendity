# 1081: Spatial scheduling for large scenes

- **Status:** in review
- **Authorization:** approved for dispatch under the owner-approved 1.2.5 plan, Hub assignment 1081 at 439a18a3
- **Requirements:** R-05 and R-11 retain supplied shadow and lighting dependencies. R-06 and R-10 formats and filters unchanged. Q-03 CPU tests, Q-04 and Q-06 bounded worker planning, Q-05 no authored edits.
- **Decisions:** ADR 0218 (1070 contract), 0123, 0134
- **Implementation:** sender worker
- **PR:** Hub integration

## Goal
Plan per-peer residency across a walk or teleport without duplicating shared instances or dropping a live trigger during handoff.

## Scope
- In scope are selected and visible object IDs, collections, rooms, world cells, one-hop prefetch, retention of already resident two-hop cells, transitive dependencies and acknowledged deltas.
- Sender integration, evaluated scene extraction, wire negotiation, byte queues and receiver effects belong to adjacent tasks. Legacy peers keep full scenes.

## Likely files
- src/editor/ll125/ll125_streaming.h and .cpp
- tests/ll125/test_1081.cpp

## Acceptance criteria
1. Walk four adjacent cells then teleport. Load before retiring, issue shared sensors and assets once, include offscreen parents and shadow dependencies before dependents. Retire in reverse dependency order.
2. Select all five modes independently. Refresh changed revisions. Reject missing dependencies, cycles, overflow and stale acknowledgements without changing the last committed view.
3. Keep one pending transaction per peer. Cancel and retry, replay on reconnect, bound residency through 100 unload cycles with 10,000 regions and 1,000 repeated props.

## Tests and checks to run
Run blendity_tests --group ll125_1081, editor and Live Link groups, editor and responsiveness stress on joined builds through Hub. Verify outdoor receiver continuity, memory and queue bytes with 1135.

## Risks and edge cases
Caller supplies stable per-project IDs, complete dependency edges, evaluated revisions and cell adjacency. Run on serialized worker and commit only after atomic receiver acceptance. Never retire local overrides.

## Documentation to update
changelog.d/1081-spatial-scheduling-for-large-scenes.md with architecture entry.

## Outcome
Independent test cases are in tests/ll125/test_1081.cpp. Review and joined results are tracked in the Hub return for 1081.

## Verification details

The 1070 header at 0726cde5 provides Scope and Ref. Supply a complete immutable catalog from the same evaluated snapshot as the payloads. Use 1072 for revision validation, including changes to prerequisite lists. Use peer-local 1073 resource IDs. Check the atomic batch against 1074 byte and job limits before delivery. Transport acceptance alone does not acknowledge receiver application.

The CPU planner caps requests, members per scope, resident refs and cells at 65,535 each. It allows 1,048,560 combined reference and adjacency visits. On overflow, cancel delivery and rescope the request. A successful stage consumes its serial even on cancellation.

The Python reference model in the Hub return exercised 100 load, walk, teleport and unload cycles on a 10,000-cell chain with 1,000 shared props. Its shared-reference and ring assertions passed. This checks the fixture expectations only. Run py tools/dev/changelog.py check for fragment validation and blendity_tests --group ll125_1081 for the native cases on the joined tree. The standalone worktree lacks the 1070 header.

## Joined integration approved for dispatch
Hub assignment j1081 at 1d61cbe49 extends scope to ll125_session, ll125_asset_adapter, ll125_streaming, transport and corresponding tests. Apply per-peer presets to real supplemental asset scheduling. Room and collection select hierarchy roots by object ID, cell selects a 32-unit XZ grid neighborhood. Include eligible ancestors and world transforms, keep shared assets through acknowledged transfers. Preserve legacy scene and global lighting dependencies. Enforce declared payload memory, pacing and CPU duty budgets. Check invalid scopes, idle reconfiguration, prefetch, cancellation and throttling. Hub owns native runs and live verification.
