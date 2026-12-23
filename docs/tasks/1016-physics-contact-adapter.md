# 1016: Physics contact adapter

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Map body generations and subshapes to owner and part, retaining existing filter bits. Collect contacts off worker threads and deliver a stable snapshot after the step.

## Scope

Own Physics contact adapter within Data and runtime. Start inputs from 1008. Additional acceptance inputs from 1009. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/contacts.h
- src/scene/vg124/contacts.cpp
- src/scene/physics_jolt.cpp
- src/scene/physics.h
- tests/vg124/test_1016.cpp
- docs/tasks/1016-physics-contact-adapter.md
- changelog.d/1016-physics-contact-adapter.md

## Acceptance criteria

1. Check sleeping actors, contact removal, body replacement, shape edits and recycled body IDs. No calls into gameplay from physics threads. Verify existing solid contacts unchanged.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and independent verification

After Update, query each installed moving shape against AC2 sensors including sleeping overlaps.
Use world-local sequenced body IDs for owners and 64-bit leaf user data for parts.
Retain body filter words. Publish a sorted unique actor/owner/part/layer vector until next step.
Refresh on encoded compound or primitive dimensions changing. Scene runtime resolves logical roots.
Test the 1009 lobby seam, dwell through sleep, departure, world replacement with reused slots,
changed part IDs and dimensions, disabled triggers, mutual masks, old solids and empty fallback.
Independent test-engineer and code-reviewer roles precede Hub joined verification.

### Review follow-up

Track the shape frame after removing moving-body translation and rotation, including parent
scale. Compare only used primitive dimensions by representation so stable invalid values do
not force repeated rebuilds. Include shape weights via evaluated_keys and background adoption
via eval_generation. Verify world stability and fresh occupancy after these edits in vg124_1016.
Joined tests with and without Jolt, the physics and editor groups and platform verification
are reserved for the Hub. The test observes sustained rest and world replacement indirectly,
without exposing native sleep flags or slot numbers.
