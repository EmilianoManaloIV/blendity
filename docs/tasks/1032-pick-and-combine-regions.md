# 1032: Pick and combine regions

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Add Select Volumes on a mesh, room seed picking, add or subtract selection, box selection, depth cycling and floor slicing. Combine selected regions logically, assign a label, split and reassign.

## Scope

Own Pick and combine regions within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1021, 1024, 1030, 1031. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/pick.h
- src/editor/vg124/pick.cpp
- tests/vg124/test_1032.cpp
- docs/tasks/1032-pick-and-combine-regions.md
- changelog.d/1032-pick-and-combine-regions.md

## Acceptance criteria

1. Select rooms A and C inside one baked object while B stays separate. Mix a room from another owner. Confirm via list and Undo without joining, reparenting or altering triangles.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification choices

Expose a per-editor PickState and draw_pick(Editor &, ui::Context &, Recti, PickState &) to 1026.
Provide a top-down map of existing analytic room volumes with point selection, box drag,
depth cycling for stacked rooms and optional world Y slice. Filter by selected object
without dropping other owners from the selection. Keep a selectable member list.
Use stable member IDs and 1021 commands for labeled combine, split from active group and
atomic reassignment between groups. Route changed operations through one editor Undo.
Test rooms A/B/C plus D, overlapping floors, misses, disabled and unresolved members,
locked and invalid moves, cancellation, legacy empty scenes and unchanged owner geometry.
Joined editor events and Undo replay require Hub integration. Independent testing and
review follow implementation.

## Implementation evidence

- The Pick page reads the shared floor slice and uses world X/Z footprints of
  existing or recovered box regions. A slice intersects each box at world Y.
  Floor and owner filters preserve the selected IDs.
- Preview Baked Rooms reads retained room data from the selected mesh owners.
  Combine rechecks the selected previews and adds only those boxes to the
  scene model before creating the group. Split and Reassign delegate to the
  group commands. Each successful edit calls the editor Undo adapter once.
- Generated box regions can be picked after they are applied in Generate.
  Mesh inference, trigger parts and convex regions have their own authoring
  paths and are outside the box room map.
- Baseline tests cover mixed owners, stack heights, a transformed slice,
  invalid inputs, locked destinations and cancellation. Joined real-event,
  Undo and geometry-preservation checks are pending.
- Preview refresh clears stale previews for the requested owners and reports
  recovered rooms, unsupported skips and individual owner failures together.
  The full status is available on hover.

## Verification and review

- The independent test engineer extended the room and command cases. Six focused
  tests passed 45 checks with Clang on Windows using the model, profile catalog,
  group commands and the non-UI portions of pick.cpp and test_1032.cpp.
- The seventh test bakes two owners, clicks Preview, selects A, C and D in
  the list, checks the warning for an unsupported owner, combines the rooms
  and verifies mesh hashes through Undo and Redo. Execution requires the
  joined editor. Hand off map drag, modifier and wheel events to integration.
- Independent code review approved the revised picker with 1021 revision
  3e96da0e9650, which clears selected previews when Manage replaces selection.
  The Hub also needs to verify that duplicate remapping preserves room keys.
