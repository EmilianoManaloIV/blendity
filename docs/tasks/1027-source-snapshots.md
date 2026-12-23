# 1027: Source snapshots

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Capture immutable room air, doors, openings, obstruction solids, transforms, evaluated mesh revisions and owner paths from selected objects or folders.

## Scope

Own Source snapshots within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1009. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/sources.h
- src/scene/vg124/sources.cpp
- tests/vg124/test_1027.cpp
- docs/tasks/1027-source-snapshots.md
- changelog.d/1027-source-snapshots.md

## Acceptance criteria

1. Resolve nested and repeated selections once. Skip disabled live sources and keep generated sensors independent of hidden construction pieces. Reject stale jobs.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract and independent verification
Capture selected subtrees by stable ID in scene order. Use blockout_snapshot for live geometry and evaluated mesh copies for mesh owners. Keep owner and piece IDs separate and preserve owner-local shape placement, world transforms and hierarchy ID paths. Baked recovery and validation of disabled holders belong to 1030. Recheck the selection and revision before applying results.
Test repeated folder and child selection, direct piece selection, disabled parents and components, live room, opening and obstruction data, immutable evaluated geometry, edits after capture, invalid IDs, empty input and cancellation. Independent test and review roles follow implementation.

Direct room selections include the same Blockout’s non-room geometry for fitting. Cached stack results are required for modified pieces. Pending evaluations or refused operands invalidate the capture. Door positions use blockout_door_open. Check sources_current before apply and repeat 1030 recovery separately for retained rooms. No scene or Undo writes.
The independent test engineer supplied four tests in tests/vg124/test_1027.cpp for group vg124_1027. Joined runtime checks belong to the Hub.
A direct room capture that omits a neighbouring Keep shell fails with guidance to capture the full Blockout. The Generate adapter captures the full owner before filtering requested rooms. Review follow-up covers invalid cylinder radius and mesh operands, and avoids recopying live meshes during revision checks.
