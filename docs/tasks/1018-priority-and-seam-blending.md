# 1018: Priority and seam blending

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Resolve each effect channel against the union boundary with deterministic priority ties, weight, distance, easing, enter and exit durations and hard cuts.

## Scope

Own Priority and seam blending within Data and runtime. Start inputs from 1008. Additional acceptance inputs from 1009, 1012. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/blend.h
- src/scene/vg124/blend.cpp
- tests/vg124/test_1018.cpp
- docs/tasks/1018-priority-and-seam-blending.md
- changelog.d/1018-priority-and-seam-blending.md

## Acceptance criteria

1. Sample paths through a shared doorway, nested groups and overlapping floors. No internal fade. Recover the original value on exit. Match results at 30, 60 and 120 Hz.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Runtime contract and focused checks

For each target and scalar effect channel, composite over its current baseline in ascending priority,
largest numeric group ID first on ties. Reject ambiguous duplicated group IDs. Missing inputs exit using
the previous sampled spatial weight and exit time. Reset state on cancellation. Linear temporal progress
advances by elapsed seconds divided by the selected duration, reversing from current progress.
Apply linear or smoothstep easing independently to spatial and temporal progress. Hard cuts bypass both fades.
Use exact Euclidean depth to exposed world axis-aligned box faces, including partially covered faces.
For rotated and convex members, clip query faces against all other participating solids. Test a rotated shared doorway and a partially covered oblique wall. Never infer a union from the maximum member depth.

Test the 1009 lobby path, partial doorway, nested priorities, overlapping floors, independent baselines,
invalid boxes, duplicate groups, cancellation, hard cuts and equal elapsed samples at 30/60/120 Hz.
Consumer wiring and joined platform checks belong to Hub.

## Evidence

The 1009 lobby path through the 1012 catalog and 1036 sample_postfx produced exposure
0, 1, 2, 2, 2, 2, 1, 0 for an authored 2 EV effect and a one metre fade.
The camera adapter owns its channels. The 1020 runtime gathers 1017 axis_box bounds for union_depth.
The axis-aligned fast path uses rectangles. Rotated and convex face supply
remains the responsibility of the query provider. No scene data or profile assets are changed.
See tests/vg124/test_1018.cpp and the Hub return for focused test and independent review records.

Independent review identified the runtime gap for oblique faces. solid_union_depth accepts
the spatial index convex face loops and measures distance to their exposed fragments.
The proposed query and runtime hooks are reserved to Hub for integration. Verify them with a
45 degree shared doorway in addition to the focused test of the same geometry.
