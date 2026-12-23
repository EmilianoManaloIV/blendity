# 1024: Viewport overlays

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Draw X-ray regions, names, member boundaries, union outlines, falloff bands and clipping warnings. Support floor isolation and an independent overlay toggle.

## Scope

Own Viewport overlays within Authoring. Start inputs from 1008. Additional acceptance inputs from 1017. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/overlay.h
- src/editor/vg124/overlay.cpp
- tests/vg124/test_1024.cpp
- docs/tasks/1024-viewport-overlays.md
- changelog.d/1024-viewport-overlays.md

## Acceptance criteria

1. Red solids and green triggers retain the existing collision legend. Group colors, labels and hatch patterns remain readable through walls and in color-blind modes.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Authoring acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification

1026 calls the canvas pass in the Scene view when enabled. 1022 exposes Floor Y (m), hide and solo.
Filter by member height range. Draw projected convex silhouettes with thin member edges,
a stronger union contour, contrasting diagonal hatching and named badges. A schematic inner
band scales with blend metres at a representative depth. Flag partial projection and
unavailable references. Leave collision geometry and legend untouched.
Test CPU projections including overlapping and disconnected boxes, clipping, empty inputs,
floor filtering and patterned pixels. Hub coordinates joined scene, GPU, interaction and
independent review checks.

Independent test-engineer supplied the canvas fixtures. Independent code review confirmed
the per-owner AC2 cache, runtime convex validation, release-safe finite checks and browser
visibility hook after corrections. Joined interaction and performance remain with the Hub.
