# 1011: Live Link contract

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Design an optional versioned group channel beside AC2. Publish schema, capability offers, examples, sequencing and retirement rules with the model and profile owners.

## Scope

Own Live Link contract within Data and runtime. Start inputs from none. Additional acceptance inputs from 1008, 1012. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/wire.h
- src/scene/vg124/wire.cpp
- docs/decisions/0209-volume-transfer.md
- tests/vg124/test_1011.cpp
- docs/tasks/1011-live-link-contract.md
- changelog.d/1011-live-link-contract.md

## Acceptance criteria

1. Round-trip multiple owners and subsets. Reject duplicate or stale IDs and truncated updates. Keep hello within 511 bytes, v2 lines within 1 MiB and older clients operational.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Contract and verification plan

Use the optional numeric vg offer alongside AC2. Transfer per-group snapshots in ordered, bounded JSON chunks. Keep a per-stream high-water mark across retirement and interruption. Test a shared owner subset, an analytic region, profile field types, malformed records, stale sequences, missing chunks, size limits and legacy greetings. Verify live geometry dependencies and actual client behavior with 1041–1050 through Hub. Independent test and review roles follow implementation.
