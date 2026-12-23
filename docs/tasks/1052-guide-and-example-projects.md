# 1052: Guide and example projects

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Ship a guided baked mansion, overlapping underwater room and two independently triggered checkpoints. Document compatibility, binding setup, bridge refresh and repair.

## Scope

Own Guide and example projects within Quality and delivery. Start inputs from 1009. Additional acceptance inputs from 1026, 1035, 1041, 1042, 1044, 1046, 1048, 1049. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- docs/guides/volume-groups.md
- examples/vg124/
- tests/vg124/test_1052.cpp
- docs/tasks/1052-guide-and-example-projects.md
- changelog.d/1052-guide-and-example-projects.md

## Acceptance criteria

1. A new user groups rooms, previews a seam, binds one action, saves, reconnects and removes the group without affecting solid collision. Include user-visible limitations.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification contract

Ship three native text scenes under examples/vg124. Mansion uses 1009 mansion walls on two baked owners and groups 100 (A,C,D) and 101 (B). Underwater uses the 1009 lobby seam plus an overlapping water box. Checkpoints use two separate groups with distinct checkpoint keys. Keep solid mesh collision separate from analytic membership. Compare generated inputs and sampled transitions to fixture data with verify.py. Native group 1052 loads all three, checks membership, profiles, solid survival through group removal and round trip, and legacy loading. Guide covers opt-in binding, reconnect, repair and manual editor checks. Independent tester and code reviewer report to task owner, joined execution via Hub.

## Verification record

- The fixture comparison passed for all three scenes with py -3 -B examples/vg124/verify.py --fixtures tests/fixtures/vg124 using the producer fixture directory before integration.
- Run blendity_tests --group vg124_1052 from the joined checkout root. Five cases cover all scenes, deletion, persistent solids, independent profiles, seam occupancy and weight, rejected malformed data and legacy loading.
- Walk the guide in a scratch editor and connected Godot project. Confirm undo, Probe path, local action, persistence, reconnect and delete. Check receiver-specific refresh against each matching bridge. Pending Hub execution and independent review.
