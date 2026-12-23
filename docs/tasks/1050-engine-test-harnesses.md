# 1050: Engine test harnesses

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Build independent expected event traces, profile samples, large-set streams, negative fixtures and per-engine replay and packaging scripts in isolated projects.

## Scope

Own Engine test harnesses within Transfer and engines. Start inputs from 1009. Additional acceptance inputs from 1011, 1012. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tools/vg124/receivers/
- tests/fixtures/vg124-wire/
- tests/vg124/test_1050.cpp
- docs/tasks/1050-engine-test-harnesses.md
- changelog.d/1050-engine-test-harnesses.md

## Acceptance criteria

1. Inject reorder, late data, disabled members, unbound effects and old peers. Detect fixtures with a missing owner, duplicate entry or stale action instead of accepting matching totals alone.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification

Generate analytic box vg1 and unbound audio samples from all seven reference scenes. Independently compute fixed-tick events and linear fade to exposed box faces and cross-check reference expectations. Compare ordered traces including owner IDs and action keys, allowing 0.01 only on normalized weights. Stage bridge sources into new directories and replay via loopback to isolated clients. Exercise split stress, reorder, stale revision, missing owner, duplicate, disabled, old peer and retirement. Check malformed traces and refusal to overwrite. Keep source packaging, stream delivery, observed runtime and offline build results separate.
