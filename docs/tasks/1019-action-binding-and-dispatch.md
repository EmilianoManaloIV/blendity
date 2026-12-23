# 1019: Action binding and dispatch

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Resolve explicit project-local handlers for filtered events. Support cadence, cooldown, once per visit and once per session with typed payloads.

## Scope

Own Action binding and dispatch within Data and runtime. Start inputs from 1008, 1012. Additional acceptance inputs from 1015. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/dispatch.h
- src/scene/vg124/dispatch.cpp
- tests/vg124/test_1019.cpp
- docs/tasks/1019-action-binding-and-dispatch.md
- changelog.d/1019-action-binding-and-dispatch.md

## Acceptance criteria

1. Reentrant callbacks cannot invalidate iteration. Restore and reconnect do not re-fire rewards. Missing handlers are reported. Test actor destruction, group disable and scene stop.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract and focused fixtures

Use the published 1019 API, a scene-local dispatcher and the 1012 effective profile resolver.
Only an explicit local purpose, nonempty key and version match may run. Track each group,
actor, target and profile reference separately. Visit state ends on exit or cancellation.
Session and cooldown survive re-entry until stop. Use monotonic simulation seconds.
Restored occupancy suppresses entry and one-shot stays until a fresh visit. Check restored
and repeated enters, timed stays, effective typed overrides, invalid clocks, missing and disabled
references, cancellation without exit rewards, callbacks mutating bindings or stopping play,
and stale events. Test with run_vg124_1019_tests. Independent reviewer assigned after tests.

Dispatch matches the effective profile's purpose, local key and version. Trigger overrides
can narrow the local policy through the event flags, cooldown and once per visit.
Checkpoint once per session also applies when authored. Enter policies can opt into
Stay using include_stay. Cadence is measured within a visit, and cancellation and a
fresh visit leave session consumption and cooldown intact. Restore cancels missing
occupants and suppresses exits and one-shot actions for the restored visit. The reducer
accepts step zero and allows teardown followed by a snapshot at the same step.
