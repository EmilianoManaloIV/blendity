# 1009: Reference scenes

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202-0204 and proposed 0208-0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Record analytical bounds, actor paths, expected event ticks and weight samples independently of the implementation. Include all three 1006 scenes and new bake variants.

## Scope

Own Reference scenes within Data and runtime. Start inputs from none. Additional acceptance inputs from none. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tests/fixtures/vg124/
- tools/vg124/fixtures.py
- tests/vg124/test_1009.cpp
- docs/tasks/1009-reference-scenes.md
- changelog.d/1009-reference-scenes.md

## Acceptance criteria

1. Publish hashed, reproducible inputs for a 3-room mansion, disconnected interiors, cross-floor leakage, courtyards, stairs and a many-building stress layout.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Fixture contract and focused checks

Use explicit XYZ bounds in metres, point paths indexed by tick and manually specified Enter, Exit and linear inside weights. Keep the source scenes external and immutable. Pin their hashes and counts, regenerate deterministic JSON in memory and reject missing or changed bytes. Test the complete lobby route including its seam, bake exclusions, stairs and stress cardinality. Check missing and modified inputs using scratch only. Independent tester and reviewer per METHOD, joined execution by Hub.
