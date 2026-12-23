# 1017: Spatial lookup and targets

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** #553 (Hub integration)

## Goal

Index bounds by changed region. Support point queries for cameras and listeners, shape tests for actors and explicit target filters.

## Scope

Own Spatial lookup and targets within Data and runtime. Start inputs from 1008. Additional acceptance inputs from 1009. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/query.h
- src/scene/vg124/query.cpp
- tests/vg124/test_1017.cpp
- docs/tasks/1017-spatial-lookup-and-targets.md
- changelog.d/1017-spatial-lookup-and-targets.md

## Acceptance criteria

1. Test rotated and scaled boxes, convex regions, negative transforms, partial unload, movement and split screens. Camera entry needs no physical collider. No all-pairs scan when idle.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification plan

Use a persistent multilevel spatial grid keyed by analytic member ID. Replace or erase
one member at a time, including rejection of a stale replacement. Transform the
box or Blockout hull (4–64 points) by owner world times member local. Compute
interior depth in metres per member. Test sphere overlap against faces and edges,
including corner misses. Return sorted hits independent of the group target filter.
1020 joins hits to enabled groups and updates dirty members. Native contacts,
union blending and cancellation belong to 1016, 1018 and 1015 respectively.

Exercise rotated, mirrored, scaled and moved members, invalid replacements,
partial unload, overlapping members, lobby seam, two camera IDs, layer 31 and
out-of-range layers, disabled targets and a tetrahedron AABB false positive.
Independent test-engineer and code-reviewer follow implementation.
