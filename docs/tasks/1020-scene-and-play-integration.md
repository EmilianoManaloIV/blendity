# 1020: Scene and Play integration

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Own component registration, scene remaps, Play clone, target sampling, physics flush and teardown. Expose stable APIs to editor and adapters.

## Scope

Own Scene and Play integration within Data and runtime. Start inputs from 1008. Additional acceptance inputs from 1014, 1015, 1016, 1017, 1018, 1019. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/runtime.h
- src/scene/vg124/runtime.cpp
- src/scene/scene.h
- src/scene/scene.cpp
- tests/vg124/test_1020.cpp
- docs/tasks/1020-scene-and-play-integration.md
- changelog.d/1020-scene-and-play-integration.md

## Acceptance criteria

1. One runnable two-box crossing, clean Play restart and no saved preview effects. No-Jolt builds expose analytic preview and mark unavailable physics features accurately.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Integration choices and focused fixtures

Use the scene registry from 1008 and the separate 1012 ProfileCatalog. Preserve unknown records, copy authored data on clone, move session state on scene moves and invoke 1014 owner remapping once per duplication batch. Use active PlayerController and Rigidbody objects for actor origins, camera points and the game camera for listener fallback. Flush 1016 pairs after physics and reduce complete snapshots with 1015. Only Play dispatches local handlers. Preview receives analytic points and keeps no authored effects.

Test a two-box walk with one Enter, seam Stay and final Exit, a missing owner, independent clone and restart, registered camera sampling, clear and duplication. Check a dependency-free translation against live producer declarations. Joined engine, Jolt and editor tests run under Hub coordination.

## Review and producer integration

Use the installed AC2 trigger set and reject mismatched source revisions. Cache decoded membership against the component record, enabled flags and evaluated mesh identity, version and deformation. Preserve the accepted contact layer for retirement. Reserve unresolved volume owners when allocating new scene IDs. A restored snapshot suppresses one-shot callbacks. The environment prefers the first enabled player, then the first active body. Axis-aligned boxes supply union depth and outside preload distances. Other geometry supplies individual analytic depths or native inside contact only.

Independent test-engineer fixtures cover camera Play, preview, malformed data and duplication. Additional regressions cover restored local actions, player selection, owner allocation, layer-three AC2 exit and stale trigger cancellation. Independent code review requested trigger and layer validation, owner reservation and enabled-player selection, and approved those fixes on recheck. Joined runs remain with the Hub.

## Camera effects during retirement

Preserve a smooth exit when the camera leaves an active volume. Clear an in-progress fade on the next sample if an owner disappears, a group is disabled or the camera becomes ineligible. Check each camera independently, including an edit after exit. Verify the rendered camera filters and environment on the main view and a second preview without changing authored settings.

Also retire a pending fade when its post-processing profile is detached from this group but remains in the shared catalog.

## Joined group boundaries

Evaluate depth across internal seams of adjacent rotated or convex rooms. When an actor leaves several members at once, emit Exit if any previous membership remains eligible, otherwise cancel. Check overlapping support with simultaneous unload and departure, and a 45-degree shared seam.
