# 1051: Stress and fault injection

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Exercise dense overlap, 10,000 regions, rapid topology changes, chunk unload, actor destruction, invalid records, missing peers and cancel storms.

## Scope

Own Stress and fault injection within Quality and delivery. Start inputs from 1009. Additional acceptance inputs from 1014, 1015, 1017, 1031, 1034, 1041. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- stress/vg124/
- tools/vg124/stress.py
- tests/vg124/test_1051.cpp
- docs/tasks/1051-stress-and-fault-injection.md
- changelog.d/1051-stress-and-fault-injection.md

## Acceptance criteria

1. Record memory and timing, assert no growing queues or duplicate one-shots, no partial group on interruption and no old action after reconnect. Run applicable sanitizers.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Verification design

Use the 1009 lobby and stress traces as independent closed-box occupancy oracles.
Exercise a small native sample in vg124_1051 and 10,000 coincident regions in
stress --only vg124. Check exact occupants through duplicate hits, replacement,
unload, destruction and restore. Reject interrupted loads and stale previews.
Check cancellation and peer backlog against producer APIs. The Hub measures
child elapsed time and peak resident bytes in an exclusive window and runs
the joined no-libraries sanitizer build. Independent test and review follow implementation.
