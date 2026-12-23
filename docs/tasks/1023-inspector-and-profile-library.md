# 1023: Inspector and profile library

- **Status:** approved
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Expose type, shared preset, local override, priority, blend settings, target layers, cooldown, engine mapping and member controls.

## Scope

Own Inspector and profile library within Authoring. Start inputs from 1008, 1012. Additional acceptance inputs from 1021. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/inspector.h
- src/editor/vg124/inspector.cpp
- tests/vg124/test_1023.cpp
- docs/tasks/1023-inspector-and-profile-library.md
- changelog.d/1023-inspector-and-profile-library.md

## Acceptance criteria

1. Mixed selections preserve untouched fields. Preview effects, reset overrides and warn before editing a shared preset. Show missing assets and unsupported targets inline.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Authoring acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification contract

Use a per-editor selection anchored to the active group. Commit one explicit field at a time to a validated copy, rejecting stale or locked selections atomically. Delegate membership changes to 1021. Resolve preview values and target status through 1012 without invoking handlers. Confirm shared edits separately and retain unrelated local fields. Check mixed priority, invalid ranges, locks, override/reset, shared confirmation, target diagnostics, missing references, membership and revision changes in run_vg124_1023_tests. Independent test engineer and reviewer per METHOD.
