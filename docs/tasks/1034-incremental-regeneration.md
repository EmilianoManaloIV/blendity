# 1034: Incremental regeneration

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Match generated regions by provenance, preserve hand shapes, exclusions and labels, and preview only affected regions. Coalesce jobs and reject stale geometry.

## Scope

Own Incremental regeneration within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1027, 1028, 1029, 1030, 1031, 1033. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/regenerate.h
- src/editor/vg124/regenerate.cpp
- tests/vg124/test_1034.cpp
- docs/tasks/1034-incremental-regeneration.md
- changelog.d/1034-incremental-regeneration.md

## Acceptance criteria

1. Move one wall, widen a door, delete a source and edit while computing. Unaffected IDs persist, deleted shapes retire, conflicts require review and Cancel changes nothing.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification contract

Use one complete region per request, keyed by target group and slash-terminated provenance prefix with a single leaf per box. The generator supplies confirmed owner-local boxes and a nonzero snapshot token, validates source freshness and passes empty output only for confirmed removal. Disabled boxes represent exclusions and stay disabled, including when absent. Leave unrelated provenance, hand shapes, group settings and existing labels intact. Reject locks, missing target links, duplicate keys, owner changes and edits to shared shapes. Reserve unresolved IDs. Compare the full original model and snapshot before applying. A latest-request queue coalesces pending work and invalidates obsolete completions on replacement or cancellation.

Exercise wall translation, door clearance resize, confirmed deletion, repeated no-op, stale source and model edits, cancellation, exclusions, locks and duplicate or invalid input with the registered native test group. Independent test-engineer and code-reviewer roles verify this round. Hub owns joined source and editor journey verification.
For numbered room output, anchor unchanged boxes by key and geometry. Request review when a survivor could inherit another identity after reordering, splitting or removal. Check an excluded first box disappearing before a surviving second box.
