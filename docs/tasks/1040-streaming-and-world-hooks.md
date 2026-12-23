# 1040: Streaming and world hooks

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Publish local hooks for load, unload, navigation cost or exclusion and visibility or occlusion. Include preload distance, release delay and shared-resource ownership.

## Scope

Own Streaming and world hooks within Gameplay and effects. Start inputs from 1012. Additional acceptance inputs from 1017, 1019. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/world.h
- src/scene/vg124/world.cpp
- tests/vg124/test_1040.cpp
- docs/tasks/1040-streaming-and-world-hooks.md
- changelog.d/1040-streaming-and-world-hooks.md

## Acceptance criteria

1. Two groups can request the same chunk. The last request releases it. Border oscillation does not thrash. Unsupported automatic streaming, baking or culling is clearly identified.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Gameplay and effects acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Local contract and checks

Use one transient WorldHooks per scene with explicit local purpose/key/version opt-in.
Feed complete minimum distance snapshots after target and membership filtering, with zero inside.
Resolve enabled catalog overrides. Hold each streaming request through its own release delay,
coalesce by chunk key and cancel pending release on reentry. Clear immediately on stop.
Test two groups, boundary return, delayed last exit, missing and disabled profiles, invalid times,
navigation and visibility apply/clear. No automatic loading, baking or culling.

Independent test engineer supplied the acceptance cases. Independent code review identified
purpose changes during delayed release and fast-math finite checks. Request identity includes
purpose, and clock and distance validation use finite_bits. The focused Windows Clang run
passed 43 checks. Runtime supplies preload distances for axis-aligned boxes. Joined application
and cross-platform checks remain with the Hub.
