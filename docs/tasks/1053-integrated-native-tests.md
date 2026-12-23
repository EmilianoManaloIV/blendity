# 1053: Integrated native tests

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Exercise authoring through Play, change a profile live, exit, Undo and reload. Compare ordered events and effects against independent reference traces.

## Scope

Own Integrated native tests within Quality and delivery. Start inputs from 1009. Additional acceptance inputs from 1026, 1036, 1037, 1038, 1039, 1040, 1041. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tests/vg124/journeys/
- tools/vg124/native.py
- tests/vg124/test_1053.cpp
- docs/tasks/1053-integrated-native-tests.md
- changelog.d/1053-integrated-native-tests.md

## Acceptance criteria

1. Check both build variants, existing collider and stair tests, parent disable, one actor with multiple colliders and two groups sharing a trigger. Match expected counts and tolerances.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract

Use the 1009 lobby trace at eight fixed samples. Check Enter at 1, Exit at 7,
one Stay per occupied intermediate step and exposure equal to weight times
the current EV setting (absolute tolerance 1e-5). Exercise editor command
creation, Play clone, parent deactivation, Stop, Undo and scene text reload.
Test duplicate contacts and shared membership at the complete snapshot
boundary. Reject missing members without changing authored data.

Run py -3 -B tools/vg124/native.py --check for the reference manifest and
trace. Hub supplies separate --full and --lean test binaries on the same
revision to exercise vg124_1053, producer groups and collider regressions.
Independent tester and reviewer report against the final candidate.

In a second Play scene, bind local.lobby after reloading the saved registry.
A two-part kinematic visitor crosses two adjacent trigger parts shared by
groups 100 and 101. Only 100 deals damage. With Jolt, require ordered group
events and damage totals 1, 2, 3, 4, 5, 6, 6 at 60 Hz. Without Jolt require
no trigger events or damage. Both builds must pass the camera trace.
