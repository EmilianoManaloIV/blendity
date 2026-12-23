# 1030: Baked room recovery

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Read retained BlockoutBaked sources and validate the mesh hash, evaluated modifiers and transforms. Expose stable source room IDs without reactivation or Unbake.

## Scope

Own Baked room recovery within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1009, 1027. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/baked.h
- src/scene/vg124/baked.cpp
- tests/vg124/test_1030.cpp
- docs/tasks/1030-baked-room-recovery.md
- changelog.d/1030-baked-room-recovery.md

## Acceptance criteria

1. Pick separate interiors on a single intact baked mesh, including renamed holders. Never trust stored pieces after geometry changes or missing source data. Preserve mesh, materials, UVs and collision.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification

Recover centered box air in owner coordinates through the disabled, identity holder identified by pieces_id. Refuse stale hashes for either base or evaluated mesh, missing IDs, duplicate sources and invalid transforms. Skip disabled pieces and unsupported shapes without approximating their air. Legacy bakes store no separate fingerprint of the source subtree. Return current retained dimensions and transforms for comparison by consumers. No serialization changes.

Exercise A/B/C under a renamed holder and mirrored parent, independent IDs, hash and modifier changes, invalid holder, singular transforms, missing data and preservation of mesh and source state. Independent test-engineer and code-reviewer checks precede Hub verification with 1009 and 1027.
Reject retained room corners outside the baked local bounds. A moved source far outside the baked mesh must fail. In-bounds source edits cannot be authenticated by legacy metadata.
