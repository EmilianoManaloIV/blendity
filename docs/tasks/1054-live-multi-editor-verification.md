# 1054: Live multi-editor verification

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Use the final sender and updated receivers. Run the three scenes and baked mansion per engine plus a simultaneous mixed-peer test. Record actual receiver state independently of send logs.

## Scope

Own Live multi-editor verification within Quality and delivery. Start inputs from 1009. Additional acceptance inputs from 1041, 1042, 1044, 1046, 1048, 1050. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tools/vg124/live/
- tests/vg124/test_1054.cpp
- docs/tasks/1054-live-multi-editor-verification.md
- changelog.d/1054-live-multi-editor-verification.md

## Acceptance criteria

1. Verify 112 existing owners, 1,265 parts, 41 triggers, all 24 mesh assignments, stair support and newly added group events. Separate real sessions, captured replay, metadata and unavailable checks.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Verification design
Use a read-only Python CLI under tools/vg124/live. Parse pinned cc1 and cc2 source files independently for exact owner, part, trigger and mesh sets. Compare original engine state before edits and intact baked mansion memberships and traces after reconnect. Require mixed live peers to observe the same session and overlapping interval through group and member disable, owner removal and restoration. Blender earns metadata credit only. Exercise missing, malformed, replay-only, duplicate and stale evidence and tolerance boundaries. Native registration is unnecessary for this external harness. Independent test and review follow implementation.

## Candidate evidence
See tools/vg124/live/README.md for exports, edited sensor crossings and commands.
Independent testing passed 35 checks using the pinned scenes and synthetic observations.
Blender 5.2.2 and Godot 4.7.2 read the generated 1050 mansion stream and exposed
the four expected memberships. The independent reviewer approved after corrections
for missing edited transfers and stale Blender inventory. Joined sender, physics,
Unity, Unreal, simultaneous sessions and installed copies remain pending Hub checks.
