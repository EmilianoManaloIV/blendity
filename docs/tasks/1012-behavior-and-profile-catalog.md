# 1012: Behavior and profile catalog

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** Hub integration on draft #553

## Goal

Define typed parameters, units, defaults, versions, local asset keys and per-target support status for every requested purpose. No executable payloads.

## Scope

Own Behavior and profile catalog within Data and runtime. Start inputs from none. Additional acceptance inputs from 1008. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/profiles.h
- src/scene/vg124/profiles.cpp
- docs/decisions/0210-volume-bindings.md
- tests/vg124/test_1012.cpp
- docs/tasks/1012-behavior-and-profile-catalog.md
- changelog.d/1012-behavior-and-profile-catalog.md

## Acceptance criteria

1. Round-trip custom fields, refuse invalid numbers and unknown action execution. Missing project assets stay visible and inactive. Two groups can share a profile or override one field.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Contract and focused cases

The cross-cutting implementation belongs to the task chat, followed by a separate test engineer and code reviewer. Use a dependency-free scene catalog. Keep profile identity separate from opaque local keys. Resolve v1 defaults, authored fields and same-type group overrides on a copy. Preserve unsupported purposes and versions for repair. Validate field names, counts, types, finite numbers and parameter ranges before activation. Require explicit local confirmation for keyed requests and game actions. Blender retains metadata only. Group priority, time, distance and filters stay in 1008. Persistence, wire framing, UI, adapters and callback execution belong to other rounds.

Run vg124_1012 with an isolated driver. Check each catalog default and target, typed custom record conversion in both directions, duplicate fields, invalid ranges and nonfinite values, stale and duplicate IDs, missing keys, unknown purposes and versions, disabled references, and two bindings sharing one immutable preset. Hub checks joined scene save/load and vg1 transport, including old scenes without profiles. No geometry stress applies.

## Outcome

The focused Windows Clang runner passed 358 checks. Independent testing and review are recorded in the Hub return. Joined scene and protocol checks, CI and publication remain with the Hub.
