# 1029: Doorways and grouping

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Build a room adjacency graph using actual openings. Propose group by room, connected suite, floor or building. Allow manual inclusions, splits and exclusions.

## Scope

Own Doorways and grouping within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1009, 1027. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/portals.h
- src/scene/vg124/portals.cpp
- tests/vg124/test_1029.cpp
- docs/tasks/1029-doorways-and-grouping.md
- changelog.d/1029-doorways-and-grouping.md

## Acceptance criteria

1. Windows, closed partitions, a ceiling, a nearby exterior and a blocked doorway do not merge rooms. Hallways, open doors and explicit vertical links work.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract and checks

Use portals.h and portals.cpp for a detached proposal. See the published 1029 interface for signatures.
Sort room IDs and normalized edges, reject duplicate IDs, invalid bounds and stale edits, and discard all
output on cancellation. Suite follows floor-level clear openings across opposing faces, with positive
common width and headroom. Require explicit vertical clearance across storeys. Floor keys are scoped
by building. Missing keys isolate. Exclusions remove a node, splits isolate before manual pair joins.
Never write scene data or create physics.

group_source_rooms(snapshot, mode, edits, cancel) derives box rooms and subtractive door or hall
cuts from one owner-local frame per Blockout. Use source IDs, owner as building and matching base
elevations as floors. Reject ambiguous openings and obstructed passages conservatively. Leave
unsupported geometry for review. Baked callers can supply measured clearances directly via group_rooms.
Test all four modes, ordering, edits, invalid and empty inputs, cancellation, disconnected and stacked
rooms, a blocked opening and the live snapshot path. Hub checks joined editor and platforms.

## Verification

Independent test engineer supplied the initial test file. Independent code reviewer identified
quarter-turn roundoff. Snap off-axis drift only within 1e-6 relative and 1e-5 units across
the full piece. Added quarter-turn, diagonal refusal and one-sided recess regressions.
MSVC focused scratch runner passed all 39 checks across five tests with 1008 and 1027 headers.
Only fully open single, double and sliding leaves or opening-only door cuts are accepted.
The editor consumer remains responsible for rechecking snapshot freshness and presenting diagnostics.
Joined editor and cross-platform verification remain with Hub.
