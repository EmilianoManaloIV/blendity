# 1028: Interior fitting

- **Status:** approved
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Compute simple nonblocking volumes from room air, subtract interior solids, preserve irregular outlines and decompose concave regions with error bounds.

## Scope

Own Interior fitting within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1009, 1027. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/interior.h
- src/scene/vg124/interior.cpp
- tests/vg124/test_1028.cpp
- docs/tasks/1028-interior-fitting.md
- changelog.d/1028-interior-fitting.md

## Acceptance criteria

1. Check thin walls, sloped roofs, arches, columns, stairs and atria. No wall thickness double inset, leakage through floors or covering solid walls. Mark uncertain areas for review.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification decision

Use immutable owner-local SourcePiece records from 1027. Fit each room independently by source ID. Reuse Blockout convex parts, retaining only air. Subtract Add obstructions and conservatively exclude neighbouring Keep shells. Ignore cuts for expansion. Report approximations, unsupported geometry and bounded-work failures. For box inputs use exact axis splits with disjoint interiors, no epsilon or shell inset. For non-box convex air subdivide against face planes and omit uncertain boundary cells. Bound omitted volume in owner units cubed against the input envelopes. Produce no colliders, IDs or edits. 1035 owns conversion and stale checks.

Test overlapping boxes, thin separators and floors, solid columns, atrium, stairs, arch clearance, L outline, wedge containment and review, bad input, cancellation and missing source. Independent test engineer then independent reviewer, joined build through Hub.
The omission bound uses the uncut Add solids. Door and window cuts never enlarge sensor air through an obstruction. Portal connectivity is resolved separately. Bare Keep rooms remove nothing. Aligned Keep boxes remove only their shell.
