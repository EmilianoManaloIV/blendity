# 1360: Exercise every deformation in the four-client Live Link regression

- **Status:** in review
- **Authorization:** Approved 1.2.6 Hub assignment sync1360, hosted regression at tests/test_livelink.cpp line 2498
- **Requirements:** Q-03, Q-04
- **Decisions:** ADR 0056, ADR 0123
- **Implementation:** sync1360
- **PR:** #556 via Hub

## Goal
Exercise 120 actual position changes on the dense mesh while four clients receive animation updates. Hosted runs count only 119 deforms.

## Scope
Investigate the round 382 fixture against the mesh change detector. Keep unchanged geometry suppression, all thresholds, timing diagnostics, clip and pose workloads and the topology replacement. Exclude stream test 575 and unrelated wiring.

## Likely files
- tests/test_livelink.cpp, tests_round382
- changelog.d/1360-deformation-sync.md

## Acceptance criteria
1. Frame zero differs from the synced mesh and all 119 following frames differ from their predecessors, including wraps back to rest.
2. The sender must report a deformation on each edited tick. Keep the combined assertion for at least 120 deforms, 119 poses and six clips.
3. Preserve no-op handling and the original scale range.

## Tests and checks to run
Compare old and new schedules against position change detection, compile the focused test translation unit, check fragments and whitespace. Hub runs the four-client test and sanitizer shard 6 on the joined build. No broad builds or stress runs in this test-only assignment.

## Risks and edge cases
Copy-on-write changes identity even when coordinates stay equal. A worker catch-up send could mask a missed tick in the aggregate count.

## Documentation to update
Round fragment only. No product behavior change.

## Outcome
Four hosted logs showed 119 deforms, 119 poses and nine clips. A focused Clang harness using the production mesh detector and extracted sphere and copy routines reproduced Update::None on frame zero and 119 position changes. Advancing the cycle one step produced 120 position changes on the same 99,602 vertices. The test translation unit compiled. Independent testing confirmed identical scale frequencies and 12 returns to rest. Joined runtime and CI remain with Hub.
